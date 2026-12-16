#!/usr/bin/env python3
"""Generate update.json for KernelSU updateJson and PABL-FB WebUI."""

import argparse
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import device_config  # noqa: E402

VERSION_RE = re.compile(r"^v[0-9]+\.[0-9]+\.[0-9]+(-(rc[0-9]+|dev|beta))?$")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def read_version_name(repo_root: Path) -> str:
    ver_file = repo_root / "VERSION"
    if not ver_file.is_file():
        raise SystemExit(f"ERROR: Missing VERSION file at {ver_file}")
    ver = ver_file.read_text(encoding="utf-8").strip()
    if not VERSION_RE.match(ver):
        raise SystemExit(f"ERROR: Invalid VERSION '{ver}' (expected vx.y.z[-rc1|-rc2|-dev|-beta])")
    return ver


def read_commit_count(repo_root: Path) -> int:
    shallow = subprocess.check_output(
        ["git", "-C", str(repo_root), "-c", f"safe.directory={repo_root}", "rev-parse", "--is-shallow-repository"],
        text=True,
    ).strip()
    if shallow == "true":
        raise SystemExit("ERROR: Shallow git clone detected; fetch-depth=0 is required for versionCode.")
    out = subprocess.check_output(
        ["git", "-C", str(repo_root), "-c", f"safe.directory={repo_root}", "rev-list", "--count", "HEAD"],
        text=True,
    ).strip()
    val = int(out)
    if val <= 0:
        raise SystemExit(f"ERROR: Invalid commit count {val}")
    return val


def build_pabl_entry(
    img_path: Path,
    asset_name: str,
    ver_name: str,
    ver_code: int,
    base_dl: str,
    pabl_changelog: str,
    aliases: list[str] | None = None,
) -> dict:
    if not img_path.is_file():
        raise SystemExit(f"ERROR: PABL-FB image not found: {img_path}")
    entry: dict = {
        "version": ver_name,
        "versionCode": ver_code,
        "imgUrl": f"{base_dl}/{asset_name or img_path.name}",
        "sha256": sha256_file(img_path),
        "changelog": pabl_changelog,
    }
    if aliases:
        entry["aliases"] = aliases
    return entry


def parse_device_entry_arg(spec: str) -> tuple[str, Path, str, list[str]]:
    if "=" not in spec:
        raise SystemExit(
            f"ERROR: Invalid --device-entry '{spec}' (expected key=img_path[|asset_name[|aliases_csv]])"
        )
    key, rest = spec.split("=", 1)
    key = key.strip()
    if not key:
        raise SystemExit(f"ERROR: Empty key in --device-entry '{spec}'")
    parts = rest.split("|")
    img_path = Path(parts[0].strip())
    asset_name = parts[1].strip() if len(parts) > 1 and parts[1].strip() else ""
    aliases: list[str] = []
    if len(parts) > 2 and parts[2].strip():
        aliases = [a.strip() for a in parts[2].split(",") if a.strip()]
    if not aliases and "/" in key:
        try:
            cfg = device_config.load_device_spec(key)
            raw_aliases = cfg.get("aliases") or []
            aliases = [str(a).strip() for a in raw_aliases if str(a).strip()]
        except Exception:
            pass
    return key, img_path, asset_name, aliases


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate update.json manifest")
    parser.add_argument("--pabl-img", default="", help="Path to primary/legacy PABL-FB v4 .img")
    parser.add_argument("--out", required=True, help="Output update.json path")
    parser.add_argument("--repo", default="WASDDestroy/tb522fu-edk2-bootloader", help="GitHub owner/repo")
    parser.add_argument("--tag", default="", help="Optional release tag (defaults to latest/download)")
    parser.add_argument("--pabl-img-name", default="", help="Asset filename for --pabl-img")
    parser.add_argument("--device-spec", default="", help="Device profile '<soc>/<device>' for --pabl-img")
    parser.add_argument(
        "--device-entry",
        action="append",
        default=[],
        help="Additional/multi-device entry: key=img_path[|asset_name[|aliases_csv]] (repeatable)",
    )
    parser.add_argument(
        "--default-device",
        default="",
        help="Device key in 'devices' used to populate backward-compatible top-level pabl_fb",
    )
    parser.add_argument("--module-zip-name", default="pabl_ota_bridge.zip", help="Asset filename for module zip")
    parser.add_argument("--version", default="", help="Override version string")
    parser.add_argument("--version-code", type=int, default=0, help="Override integer versionCode")
    args = parser.parse_args()

    if not args.pabl_img.strip() and not args.device_entry:
        raise SystemExit("ERROR: Provide --pabl-img or at least one --device-entry")

    ver_name = args.version.strip() or read_version_name(ROOT)
    if not VERSION_RE.match(ver_name):
        raise SystemExit(f"ERROR: Invalid --version '{ver_name}'")
    ver_code = args.version_code if args.version_code > 0 else read_commit_count(ROOT)

    if args.tag.strip():
        base_dl = f"https://github.com/{args.repo}/releases/download/{args.tag.strip()}"
        pabl_changelog = f"https://github.com/{args.repo}/releases/tag/{args.tag.strip()}"
    else:
        base_dl = f"https://github.com/{args.repo}/releases/latest/download"
        pabl_changelog = f"https://github.com/{args.repo}/releases"

    devices: dict[str, dict] = {}
    legacy_pabl_fb: dict | None = None

    if args.pabl_img.strip():
        pabl_img = Path(args.pabl_img.strip())
        pabl_asset = args.pabl_img_name.strip() or pabl_img.name
        aliases: list[str] = []
        spec_key = args.device_spec.strip()
        if spec_key:
            cfg = device_config.load_device_spec(spec_key)
            aliases = [str(a).strip() for a in (cfg.get("aliases") or []) if str(a).strip()]
            entry = build_pabl_entry(
                pabl_img, pabl_asset, ver_name, ver_code, base_dl, pabl_changelog, aliases
            )
            devices[spec_key] = entry
            legacy_pabl_fb = {k: v for k, v in entry.items() if k != "aliases"}
        else:
            legacy_pabl_fb = build_pabl_entry(
                pabl_img, pabl_asset, ver_name, ver_code, base_dl, pabl_changelog
            )

    for raw_ent in args.device_entry:
        key, img_path, asset_name, aliases = parse_device_entry_arg(raw_ent)
        devices[key] = build_pabl_entry(
            img_path, asset_name, ver_name, ver_code, base_dl, pabl_changelog, aliases
        )

    default_key = args.default_device.strip()
    if default_key:
        if default_key not in devices:
            raise SystemExit(
                f"ERROR: --default-device '{default_key}' not in generated devices ({sorted(devices)})"
            )
        legacy_pabl_fb = {k: v for k, v in devices[default_key].items() if k != "aliases"}
    elif legacy_pabl_fb is None and devices:
        first_key = next(iter(devices))
        legacy_pabl_fb = {k: v for k, v in devices[first_key].items() if k != "aliases"}

    manifest: dict = {
        "schemaVersion": 2,
        "version": ver_name,
        "versionCode": ver_code,
        "zipUrl": f"{base_dl}/{args.module_zip_name}",
        "changelog": f"https://raw.githubusercontent.com/{args.repo}/main/README.md",
        "pabl_fb": legacy_pabl_fb,
    }
    if devices:
        manifest["devices"] = devices

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes((json.dumps(manifest, indent=2) + "\n").encode("utf-8"))
    summary_sha = legacy_pabl_fb["sha256"] if legacy_pabl_fb else ""
    print(
        f"Generated {out_path} ({ver_name} #{ver_code}, sha256={summary_sha}, "
        f"devices={list(devices.keys()) if devices else ['legacy']})"
    )


if __name__ == "__main__":
    main()
