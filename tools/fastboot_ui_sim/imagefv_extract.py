#!/usr/bin/env python3
"""
Extract boot splash images from Qualcomm/UEFI `imagefv` images (ELF + LZMA FV)
or wrap direct BMP/PNG assets for the PABL-FB Fastboot UI Simulator.
"""

from __future__ import annotations

import argparse
import io
import lzma
import os
import struct
import sys
import uuid
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Dict, List, Optional, Sequence, Tuple

from PIL import Image

LZMA_GUID = "ee4e5898-3914-4259-9d6e-dc7bd79403cf"
DIRECT_IMAGE_EXTS = {".bmp", ".png", ".jpg", ".jpeg", ".webp"}


@dataclass
class ImageFvAsset:
    name: str
    guid: str
    width: int
    height: int
    mode: str
    fmt: str
    raw_size: int
    data: bytes


def _align(val: int, boundary: int) -> int:
    return (val + boundary - 1) & ~(boundary - 1)


def _decode_image_bytes(raw: bytes) -> Optional[Tuple[int, int, str, str]]:
    if raw.startswith(b"BM"):
        fmt = "BMP"
    elif raw.startswith(b"\x89PNG\r\n\x1a\n"):
        fmt = "PNG"
    else:
        return None
    try:
        with Image.open(io.BytesIO(raw)) as im:
            im.verify()
        with Image.open(io.BytesIO(raw)) as im:
            return im.width, im.height, im.mode, fmt
    except Exception:
        return None


def _parse_section_stream(
    buf: bytes,
    default_guid: str,
    assets: List[ImageFvAsset],
    ui_hint: Optional[str] = None,
) -> Optional[str]:
    """Walk sequential UEFI sections in `buf`, returning discovered UI name."""
    spos = 0
    found_ui = ui_hint
    buf_len = len(buf)
    while spos + 4 <= buf_len:
        spos = _align(spos, 4)
        if spos + 4 > buf_len:
            break
        ssize = buf[spos] | (buf[spos + 1] << 8) | (buf[spos + 2] << 16)
        stype = buf[spos + 3]
        shdr = 4
        if ssize == 0xFFFFFF:
            if spos + 8 > buf_len:
                break
            ssize = struct.unpack_from("<I", buf, spos + 4)[0]
            shdr = 8
        if ssize < shdr or spos + ssize > buf_len:
            break
        sdata = buf[spos + shdr : spos + ssize]

        if stype == 0x15:  # EFI_SECTION_USER_INTERFACE
            found_ui = sdata.decode("utf-16-le", errors="replace").rstrip("\x00")
        elif stype == 0x19:  # EFI_SECTION_RAW
            meta = _decode_image_bytes(sdata)
            if meta is not None:
                w, h, mode, fmt = meta
                name = found_ui or f"asset_{default_guid[:8]}.{fmt.lower()}"
                assets.append(
                    ImageFvAsset(
                        name=name,
                        guid=default_guid,
                        width=w,
                        height=h,
                        mode=mode,
                        fmt=fmt,
                        raw_size=len(sdata),
                        data=bytes(sdata),
                    )
                )
        elif stype == 0x17:  # EFI_SECTION_FIRMWARE_VOLUME_IMAGE
            _walk_fv_stream(sdata, assets)
        elif stype == 0x02:  # EFI_SECTION_GUID_DEFINED
            if len(sdata) >= 20:
                sec_guid = str(uuid.UUID(bytes_le=sdata[0:16]))
                data_off_total = struct.unpack_from("<H", sdata, 16)[0]
                rel_off = max(20, data_off_total - shdr)
                if rel_off < len(sdata) and sec_guid.lower() == LZMA_GUID:
                    payload = sdata[rel_off:]
                    try:
                        dec = lzma.LZMADecompressor(format=lzma.FORMAT_ALONE).decompress(payload)
                    except Exception:
                        dec = b""
                    if dec:
                        prev_count = len(assets)
                        _parse_section_stream(dec, default_guid, assets, found_ui)
                        if len(assets) == prev_count:
                            _walk_fv_stream(dec, assets)
        spos += ssize
    return found_ui


def _walk_fv_bytes(fv: bytes, assets: List[ImageFvAsset]) -> None:
    if len(fv) < 0x48 or fv[0x28:0x2C] != b"_FVH":
        return
    fv_len = struct.unpack_from("<Q", fv, 0x20)[0]
    hdr_len = struct.unpack_from("<H", fv, 0x30)[0]
    ext_off = struct.unpack_from("<H", fv, 0x34)[0]
    end = min(len(fv), fv_len)

    pos = hdr_len
    if ext_off != 0 and ext_off + 20 <= end:
        ext_sz = struct.unpack_from("<I", fv, ext_off + 16)[0]
        if ext_off + ext_sz <= end:
            pos = _align(ext_off + ext_sz, 8)

    while pos + 24 <= end:
        pos = _align(pos, 8)
        if pos + 24 > end:
            break
        guid_bytes = fv[pos : pos + 16]
        if guid_bytes in (b"\xff" * 16, b"\x00" * 16):
            break
        ftype = fv[pos + 18]
        fattr = fv[pos + 19]
        fsize = fv[pos + 20] | (fv[pos + 21] << 8) | (fv[pos + 22] << 16)
        fhdr = 24
        if (fattr & 0x01) != 0 and fsize == 0:
            if pos + 32 > end:
                break
            fsize = struct.unpack_from("<Q", fv, pos + 24)[0]
            fhdr = 32
        if fsize < fhdr or pos + fsize > end:
            break

        gstr = str(uuid.UUID(bytes_le=guid_bytes))
        body = fv[pos + fhdr : pos + fsize]
        if ftype == 0x01:  # EFI_FV_FILETYPE_RAW
            meta = _decode_image_bytes(body)
            if meta is not None:
                w, h, mode, fmt = meta
                assets.append(
                    ImageFvAsset(
                        name=f"raw_{gstr[:8]}.{fmt.lower()}",
                        guid=gstr,
                        width=w,
                        height=h,
                        mode=mode,
                        fmt=fmt,
                        raw_size=len(body),
                        data=bytes(body),
                    )
                )
        elif ftype != 0xF0:  # ignore FFS pad files
            _parse_section_stream(body, gstr, assets)

        pos += fsize


def _walk_fv_stream(buf: bytes, assets: List[ImageFvAsset]) -> None:
    sig_off = buf.find(b"_FVH")
    if sig_off < 0x28:
        return
    _walk_fv_bytes(buf[sig_off - 0x28 :], assets)


def list_imagefv_assets(path: Path) -> List[ImageFvAsset]:
    """Load assets from either a direct BMP/PNG file or an `imagefv` binary."""
    raw = path.read_bytes()
    if path.suffix.lower() in DIRECT_IMAGE_EXTS:
        with Image.open(io.BytesIO(raw)) as im:
            fmt = (im.format or path.suffix.lstrip(".") or "IMG").upper()
            return [
                ImageFvAsset(
                    name=path.name,
                    guid="direct-image",
                    width=im.width,
                    height=im.height,
                    mode=im.mode,
                    fmt=fmt,
                    raw_size=len(raw),
                    data=raw,
                )
            ]

    meta = _decode_image_bytes(raw)
    if meta is not None:
        w, h, mode, fmt = meta
        return [
            ImageFvAsset(
                name=path.name,
                guid="direct-image",
                width=w,
                height=h,
                mode=mode,
                fmt=fmt,
                raw_size=len(raw),
                data=raw,
            )
        ]

    assets: List[ImageFvAsset] = []
    # Scan for all top-level _FVH headers inside ELF/blob.
    search_pos = 0
    visited_starts: set[int] = set()
    while True:
        hit = raw.find(b"_FVH", search_pos)
        if hit < 0:
            break
        if hit >= 0x28:
            fv_start = hit - 0x28
            if fv_start not in visited_starts and fv_start + 0x48 <= len(raw):
                visited_starts.add(fv_start)
                _walk_fv_bytes(raw[fv_start:], assets)
        search_pos = hit + 4

    # De-duplicate identically named assets if an outer scan re-hits an uncompressed inner FV
    deduped: List[ImageFvAsset] = []
    seen_keys: set[tuple[str, str, int]] = set()
    for a in assets:
        key = (a.guid, a.name, a.raw_size)
        if key not in seen_keys:
            seen_keys.add(key)
            deduped.append(a)
    return deduped


def select_boot_splash_asset(
    assets: Sequence[ImageFvAsset],
    preferred_name: str = "",
) -> Optional[ImageFvAsset]:
    if not assets:
        return None
    if preferred_name:
        target = preferred_name.strip().lower()
        for a in assets:
            if a.name.lower() == target:
                return a
        raise FileNotFoundError(
            f"Asset {preferred_name!r} not found in imagefv. Available: {[a.name for a in assets]}"
        )

    for a in assets:
        if a.name.lower() == "main_logo1.bmp":
            return a

    excluded = ("lower_voltage", "battery", "tsens", "thermal")
    for a in assets:
        nm = a.name.lower()
        if any(bad in nm for bad in excluded):
            continue
        if any(good in nm for good in ("main_logo", "logo1", "splash")):
            return a

    return max(assets, key=lambda a: a.width * a.height)


def find_workspace_lenovo_imagefv(repo_root: Path) -> Optional[Path]:
    tb522_dir = repo_root / "TB522_Readback_+2"
    if not tb522_dir.is_dir():
        return None
    for pattern in ("imagefv_a.img", "imagefv_b.img", "imagefv*.img"):
        hits = sorted(p for p in tb522_dir.rglob(pattern) if p.is_file())
        if hits:
            return hits[0]
    return None


def extract_boot_splash_png(
    source_path: Path,
    cache_png: Path,
    preferred_name: str = "",
) -> Dict[str, Any]:
    assets = list_imagefv_assets(source_path)
    chosen = select_boot_splash_asset(assets, preferred_name=preferred_name)
    if chosen is None:
        raise ValueError(f"No readable BMP/PNG assets found in {source_path}")

    cache_png.parent.mkdir(parents=True, exist_ok=True)
    tmp_path = cache_png.with_suffix(cache_png.suffix + ".tmp")
    with Image.open(io.BytesIO(chosen.data)) as im:
        rgb = im.convert("RGB")
        rgb.save(tmp_path, format="PNG", optimize=True)
    os.replace(tmp_path, cache_png)

    return {
        "source_path": str(source_path),
        "asset_name": chosen.name,
        "guid": chosen.guid,
        "native_width": chosen.width,
        "native_height": chosen.height,
        "cache_png": str(cache_png),
        "available_assets": [
            {
                "name": a.name,
                "width": a.width,
                "height": a.height,
                "fmt": a.fmt,
                "guid": a.guid,
            }
            for a in assets
        ],
    }


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Inspect or extract boot splash assets from Qualcomm imagefv binary."
    )
    parser.add_argument("imagefv", type=Path, help="Path to imagefv_a.img or BMP/PNG")
    parser.add_argument("--list", action="store_true", help="List discovered image assets")
    parser.add_argument("--asset", default="", help="Preferred asset name (e.g. main_logo1.bmp)")
    parser.add_argument("-o", "--out", type=Path, default=None, help="Output PNG path")
    args = parser.parse_args(argv)

    assets = list_imagefv_assets(args.imagefv)
    if args.list or args.out is None:
        print(f"Found {len(assets)} image asset(s) in {args.imagefv}:")
        for idx, a in enumerate(assets):
            print(
                f"  [{idx:2d}] {a.name:40s} {a.width:4d}x{a.height:<4d} "
                f"{a.fmt:4s} mode={a.mode:4s} size={a.raw_size:8d} guid={a.guid}"
            )
        if args.out is None:
            return 0

    meta = extract_boot_splash_png(args.imagefv, args.out, preferred_name=args.asset)
    print(
        f"Extracted {meta['asset_name']} ({meta['native_width']}x{meta['native_height']}) -> {args.out}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
