#!/usr/bin/env python3
"""Stage and package AOSP-style product outputs into a clean release dist bundle."""

from __future__ import annotations

import argparse
import hashlib
import json
import shlex
import shutil
import subprocess
import sys
import zipfile
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPTS_DIR = Path(__file__).resolve().parent
if str(SCRIPTS_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPTS_DIR))
import device_config  # noqa: E402
FIXED_ZIP_TIME = (2026, 1, 1, 0, 0, 0)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def git_short_sha(repo_root: Path) -> str:
    try:
        return subprocess.check_output(
            ["git", "-C", str(repo_root), "-c", f"safe.directory={repo_root}", "rev-parse", "--short=7", "HEAD"],
            text=True,
            stderr=subprocess.DEVNULL,
        ).strip()
    except Exception:
        return "unknown"


def write_deterministic_zip(zip_path: Path, entries: list[tuple[str, bytes]]) -> None:
    zip_path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        for arcname, data in sorted(entries, key=lambda x: x[0]):
            zi = zipfile.ZipInfo(filename=arcname, date_time=FIXED_ZIP_TIME)
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            zf.writestr(zi, data)


def compute_sha256sums(dist_dir: Path, exclude_names: set[str]) -> str:
    lines: list[str] = []
    for p in sorted(dist_dir.iterdir(), key=lambda x: x.name):
        if not p.is_file() or p.name in exclude_names:
            continue
        lines.append(f"{sha256_file(p)}  {p.name}")
    return "\n".join(lines) + ("\n" if lines else "")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Package product build outputs for release distribution.")
    parser.add_argument("--device-spec", default="", help="Device profile '<soc>/<device>' (overrides --soc/--device)")
    parser.add_argument("--soc", default="sm8750", help="Target SoC directory under output/target/product/")
    parser.add_argument("--device", default="lenovo-tb522", help="Target device directory")
    parser.add_argument("--variant", default="nosb_debug", help="Target build variant directory")
    parser.add_argument("--product-tag", default="", help="Product tag used in release asset names (default from device profile or TB522)")
    parser.add_argument("--image-name", default="", help="Built image filename under images/ (default from device profile)")
    parser.add_argument(
        "--build-date",
        default=datetime.now(timezone.utc).strftime("%Y%m%d"),
        help="Build date stamp YYYYMMDD (default: UTC today)",
    )
    parser.add_argument("--output-root", default=str(ROOT / "output"), help="Root output directory")
    parser.add_argument("--dist-dir", default="", help="Destination dist directory (default: <output-root>/dist/<soc>/<device>)")
    parser.add_argument("--module-zip", default="", help="Optional path to pabl_ota_bridge.zip")
    parser.add_argument("--tag", default="", help="Optional Git release tag for update.json")
    parser.add_argument("--generate-update-json", action="store_true", help="Generate update.json in dist-dir")
    parser.add_argument(
        "--include-gpt-tool",
        action=argparse.BooleanOptionalAction,
        default=None,
        help="Copy scripts/gpt_tool.py into dist-dir (default from device profile)",
    )
    parser.add_argument("--llvm-version", default="", help="LLVM version metadata string")
    parser.add_argument("--gcc-version", default="", help="AArch64 GCC version metadata string")
    parser.add_argument(
        "--build-timestamp",
        default=datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        help="UTC build timestamp",
    )
    parser.add_argument("--short-sha", default="", help="Git short SHA")
    parser.add_argument("--meta-out", default="", help="Optional path to write shell-sourceable BUILD_META.env")
    args = parser.parse_args(argv)

    if args.device_spec.strip():
        parts = [p for p in args.device_spec.strip().split("/") if p]
        if len(parts) != 2:
            raise SystemExit(f"ERROR: Invalid --device-spec {args.device_spec!r}; expected <soc>/<device>")
        args.soc, args.device = parts

    cfg = None
    try:
        cfg = device_config.load_device_config(args.soc, args.device)
    except FileNotFoundError:
        cfg = None

    product_tag = args.product_tag.strip() or (cfg["product_tag"] if cfg else "TB522")
    img_filename = args.image_name.strip() or (cfg["bootimg"]["output_image_name"] if cfg else "uefi_tb522_nosb_v4.img")
    include_gpt_tool = (
        args.include_gpt_tool
        if args.include_gpt_tool is not None
        else (bool(cfg["release"].get("include_gpt_tool", True)) if cfg else True)
    )

    out_root = Path(args.output_root)
    product_out = out_root / "target" / "product" / args.soc / args.device / args.variant
    images_dir = product_out / "images"
    interm_dir = product_out / "intermediates"
    dist_dir = Path(args.dist_dir) if args.dist_dir else (out_root / "dist" / args.soc / args.device)

    v4_img = images_dir / img_filename
    if not v4_img.is_file():
        raise SystemExit(f"ERROR: Missing built boot image: {v4_img}")

    if dist_dir.exists():
        shutil.rmtree(dist_dir)
    dist_dir.mkdir(parents=True, exist_ok=True)

    img_name = f"PABL-FB_{product_tag}_{args.build_date}.img"
    interm_zip_name = f"PABL-FB_{product_tag}_{args.build_date}_intermediates.zip"
    short_sha = args.short_sha.strip() or git_short_sha(ROOT)

    shutil.copy2(v4_img, dist_dir / img_name)

    # Collect intermediates + build metadata into a single deterministic archive
    meta_obj = {
        "soc": args.soc,
        "device": args.device,
        "variant": args.variant,
        "product_tag": product_tag,
        "build_date": args.build_date,
        "build_timestamp_utc": args.build_timestamp,
        "short_sha": short_sha,
        "img_name": img_name,
        "img_sha256": sha256_file(dist_dir / img_name),
        "llvm_version": args.llvm_version,
        "gcc_version": args.gcc_version,
    }
    raw_interm_files: list[tuple[str, bytes]] = []
    if interm_dir.is_dir():
        for p in sorted(interm_dir.iterdir(), key=lambda x: x.name):
            if p.is_file():
                raw_interm_files.append((p.name, p.read_bytes()))
    raw_interm_files.append(
        ("build_meta.json", (json.dumps(meta_obj, indent=2) + "\n").encode("utf-8"))
    )

    interm_sums = [
        f"{hashlib.sha256(data).hexdigest()}  {name}"
        for name, data in sorted(raw_interm_files, key=lambda x: x[0])
    ]
    raw_interm_files.append(
        ("INTERMEDIATES_SHA256SUMS.txt", ("\n".join(interm_sums) + "\n").encode("utf-8"))
    )
    write_deterministic_zip(dist_dir / interm_zip_name, raw_interm_files)

    # Optional Android OTA module ZIP
    mod_zip = Path(args.module_zip) if args.module_zip else (out_root / "target" / "common" / "pabl_ota_bridge.zip")
    if mod_zip.is_file():
        shutil.copy2(mod_zip, dist_dir / "pabl_ota_bridge.zip")

    # Optional GPT4 helper script
    if include_gpt_tool:
        gpt_tool_src = SCRIPTS_DIR / "gpt_tool.py"
        if not gpt_tool_src.is_file():
            raise SystemExit(f"ERROR: Missing {gpt_tool_src}")
        shutil.copy2(gpt_tool_src, dist_dir / "gpt_tool.py")

    # Bundle LICENSE and THIRD_PARTY_NOTICES.md alongside release artifacts
    for legal_name in ("LICENSE", "THIRD_PARTY_NOTICES.md"):
        legal_src = ROOT / legal_name
        if legal_src.is_file():
            shutil.copy2(legal_src, dist_dir / legal_name)

    # Optional update.json
    if args.generate_update_json:
        cmd = [
            sys.executable,
            str(SCRIPTS_DIR / "generate_update_json.py"),
            "--pabl-img",
            str(dist_dir / img_name),
            "--pabl-img-name",
            img_name,
            "--module-zip-name",
            "pabl_ota_bridge.zip",
            "--out",
            str(dist_dir / "update.json"),
        ]
        if cfg is not None:
            cmd.extend(["--device-spec", f"{args.soc}/{args.device}"])
        if args.tag.strip():
            cmd.extend(["--tag", args.tag.strip()])
        subprocess.run(cmd, check=True)

    sums_text = compute_sha256sums(dist_dir, exclude_names={"SHA256SUMS.txt", "BUILD_META.env"})
    (dist_dir / "SHA256SUMS.txt").write_bytes(sums_text.encode("utf-8"))

    if args.meta_out:
        meta_path = Path(args.meta_out)
        meta_path.parent.mkdir(parents=True, exist_ok=True)
        gen_update = "1" if (cfg and cfg["release"].get("generate_update_json", False)) else "0"
        env_items = [
            ("DEVICE_SPEC", f"{args.soc}/{args.device}"),
            ("SOC", args.soc),
            ("DEVICE", args.device),
            ("VARIANT", args.variant),
            ("PRODUCT_TAG", product_tag),
            ("GENERATE_UPDATE_JSON", gen_update),
            ("IMG_NAME", img_name),
            ("INTERMEDIATES_ZIP", interm_zip_name),
            ("LLVM_VERSION", args.llvm_version),
            ("GCC_VERSION", args.gcc_version),
            ("BUILD_DATE_UTC", args.build_timestamp),
            ("SHORT_SHA", short_sha),
        ]
        env_lines = [f"{k}={shlex.quote(v)}" for k, v in env_items]
        meta_path.write_bytes(("\n".join(env_lines) + "\n").encode("utf-8"))

    print(f"Staged release artifacts in {dist_dir}:")
    for p in sorted(dist_dir.iterdir(), key=lambda x: x.name):
        if p.is_file():
            print(f"  - {p.name} ({p.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
