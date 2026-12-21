#!/usr/bin/env python3
"""
Generate PABL-FB i18n string tables and a minimal 24x24 1-bit CJK glyph subset
header from src_overlay/Platforms/QcomModulePkg/Resources/pabl_i18n.json.
"""

from __future__ import annotations

import argparse
import ctypes
import json
import os
import re
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

KEY_RE = re.compile(r"^STR_[A-Z0-9_]+$")
FMT_RE = re.compile(r"%(?:0?[0-9]*)?(?:l?[udxX]|a|s|c|r)")

DEFAULT_FONT_CANDIDATES = [
    "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
]

GLYPH_DIM = 24
GLYPH_BYTES = 72
BASELINE_Y = 20
GRAY_THRESHOLD = 96


def display_cols(text: str) -> int:
    cols = 0
    for ch in text:
        if ch in ("\r", "\n"):
            continue
        cols += 1 if ord(ch) < 0x80 else 2
    return cols


def extract_fmt_specs(text: str) -> List[str]:
    stripped = text.replace("%%", "")
    return FMT_RE.findall(stripped)


def c_escape_utf8(text: str) -> str:
    raw = text.encode("utf-8")
    out: List[str] = []
    hex_chars = b"0123456789abcdefABCDEF"
    for idx, byte in enumerate(raw):
        if byte == 0x5C:
            out.append("\\\\")
        elif byte == 0x22:
            out.append('\\"')
        elif byte == 0x0A:
            out.append("\\n")
        elif byte == 0x0D:
            out.append("\\r")
        elif byte == 0x09:
            out.append("\\t")
        elif 0x20 <= byte <= 0x7E:
            out.append(chr(byte))
        else:
            out.append(f"\\x{byte:02x}")
            if (idx + 1) < len(raw) and raw[idx + 1] in hex_chars:
                out.append('" "')
    return '"' + "".join(out) + '"'


def find_font_path(explicit: Optional[str]) -> Path:
    candidates: List[str] = []
    if explicit:
        candidates.append(explicit)
    env_font = os.environ.get("PABL_CJK_FONT", "").strip()
    if env_font:
        candidates.append(env_font)
    candidates.extend(DEFAULT_FONT_CANDIDATES)

    for cand in candidates:
        p = Path(cand)
        if p.is_file():
            return p
    raise FileNotFoundError(
        "No usable CJK font found. Set PABL_CJK_FONT or pass --font. "
        f"Searched: {candidates}"
    )


class FreeTypeRasterizer:
    """Minimal 24x24 1-bit rasterizer via libfreetype.so.6 (LP64 ABI)."""

    def __init__(self, font_path: Path) -> None:
        lib_names = ["libfreetype.so.6", "freetype.dll", "libfreetype-6.dll"]
        ft = None
        last_err = None
        for name in lib_names:
            try:
                ft = ctypes.CDLL(name)
                break
            except OSError as exc:
                last_err = exc
        if ft is None:
            raise RuntimeError(f"Failed to load FreeType library: {last_err}")

        self.ft = ft
        self.lib = ctypes.c_void_p()
        self.face = ctypes.c_void_p()

        if ft.FT_Init_FreeType(ctypes.byref(self.lib)) != 0:
            raise RuntimeError("FT_Init_FreeType failed")

        err = ft.FT_New_Face(
            self.lib,
            os.fsencode(str(font_path)),
            0,
            ctypes.byref(self.face),
        )
        if err != 0:
            ft.FT_Done_FreeType(self.lib)
            raise RuntimeError(f"FT_New_Face({font_path}) failed: {err}")

        if ft.FT_Set_Pixel_Sizes(self.face, 0, GLYPH_DIM) != 0:
            self.close()
            raise RuntimeError("FT_Set_Pixel_Sizes failed")

        major, minor, patch = ctypes.c_int(), ctypes.c_int(), ctypes.c_int()
        ft.FT_Library_Version(
            self.lib, ctypes.byref(major), ctypes.byref(minor), ctypes.byref(patch)
        )
        if ctypes.sizeof(ctypes.c_void_p) != 8:
            self.close()
            raise RuntimeError("FreeTypeRasterizer requires 64-bit Python")

    def close(self) -> None:
        if self.face:
            self.ft.FT_Done_Face(self.face)
            self.face = ctypes.c_void_p()
        if self.lib:
            self.ft.FT_Done_FreeType(self.lib)
            self.lib = ctypes.c_void_p()

    def rasterize_24x24_1bit(self, codepoint: int) -> bytes:
        idx = self.ft.FT_Get_Char_Index(self.face, ctypes.c_uint(codepoint))
        if idx == 0:
            raise ValueError(
                f"Font missing glyph for U+{codepoint:04X} ({chr(codepoint)!r})"
            )

        # Pass load_flags = 0 (outline load), then render via FT_Glyph_To_Bitmap.
        err = self.ft.FT_Load_Glyph(self.face, ctypes.c_uint(idx), 0)
        if err != 0:
            raise RuntimeError(f"FT_Load_Glyph(U+{codepoint:04X}) failed: {err}")

        slot = ctypes.c_void_p.from_address(self.face.value + 152)
        if not slot.value:
            raise RuntimeError(f"Null FT_GlyphSlot for U+{codepoint:04X}")

        glyph = ctypes.c_void_p()
        err = self.ft.FT_Get_Glyph(slot, ctypes.byref(glyph))
        if err != 0 or not glyph.value:
            raise RuntimeError(f"FT_Get_Glyph(U+{codepoint:04X}) failed: {err}")

        try:
            err = self.ft.FT_Glyph_To_Bitmap(
                ctypes.byref(glyph),
                0,  # FT_RENDER_MODE_NORMAL
                None,
                1,
            )
            if err != 0:
                raise RuntimeError(
                    f"FT_Glyph_To_Bitmap(U+{codepoint:04X}) failed: {err}"
                )

            left = ctypes.c_int.from_address(glyph.value + 40).value
            top = ctypes.c_int.from_address(glyph.value + 44).value
            rows = ctypes.c_uint.from_address(glyph.value + 48).value
            width = ctypes.c_uint.from_address(glyph.value + 52).value
            pitch = ctypes.c_int.from_address(glyph.value + 56).value
            buf_addr = ctypes.c_void_p.from_address(glyph.value + 64).value

            canvas = [0] * (GLYPH_DIM * GLYPH_DIM)
            if rows > 0 and width > 0 and buf_addr:
                abs_pitch = abs(pitch)
                raw = (ctypes.c_ubyte * (rows * abs_pitch)).from_address(buf_addr)

                if width <= GLYPH_DIM:
                    dst_x0 = max(0, min(GLYPH_DIM - width, left))
                    src_x0 = 0
                    copy_w = width
                else:
                    dst_x0 = 0
                    src_x0 = (width - GLYPH_DIM) // 2
                    copy_w = GLYPH_DIM

                if rows <= GLYPH_DIM:
                    dst_y0 = max(0, min(GLYPH_DIM - rows, BASELINE_Y - top))
                    src_y0 = 0
                    copy_h = rows
                else:
                    dst_y0 = 0
                    src_y0 = (rows - GLYPH_DIM) // 2
                    copy_h = GLYPH_DIM

                for dy in range(copy_h):
                    sy = src_y0 + dy
                    row_off = sy * pitch if pitch >= 0 else (rows - 1 - sy) * abs_pitch
                    for dx in range(copy_w):
                        sx = src_x0 + dx
                        if raw[row_off + sx] >= GRAY_THRESHOLD:
                            canvas[(dst_y0 + dy) * GLYPH_DIM + (dst_x0 + dx)] = 1

            packed = bytearray(GLYPH_BYTES)
            for row in range(GLYPH_DIM):
                for col in range(GLYPH_DIM):
                    if canvas[row * GLYPH_DIM + col]:
                        packed[row * 3 + (col >> 3)] |= 0x80 >> (col & 7)
            return bytes(packed)
        finally:
            self.ft.FT_Done_Glyph(glyph)


def validate_entries(data: Dict[str, dict]) -> Tuple[List[str], List[int]]:
    if not isinstance(data, dict) or not data:
        raise ValueError("pabl_i18n.json must be a non-empty JSON object")

    keys: List[str] = []
    codepoints = set()

    for key, entry in data.items():
        if not KEY_RE.match(key):
            raise ValueError(f"Invalid string key {key!r}: must match {KEY_RE.pattern}")
        if not isinstance(entry, dict):
            raise ValueError(f"{key}: entry must be an object")
        for lang in ("en", "zh"):
            if lang not in entry or not isinstance(entry[lang], str):
                raise ValueError(f"{key}: missing string field {lang!r}")
            utf8_len = len(entry[lang].encode("utf-8"))
            if utf8_len >= 480:
                raise ValueError(
                    f"{key}.{lang}: UTF-8 byte length {utf8_len} >= 480 (MAX_MSG_SIZE safety limit)"
                )

        en_specs = extract_fmt_specs(entry["en"])
        zh_specs = extract_fmt_specs(entry["zh"])
        if en_specs != zh_specs:
            raise ValueError(
                f"{key}: format specifier mismatch en={en_specs} vs zh={zh_specs}"
            )

        if "max_cols" in entry:
            max_cols = int(entry["max_cols"])
            for lang in ("en", "zh"):
                cols = display_cols(entry[lang])
                if cols > max_cols:
                    raise ValueError(
                        f"{key}.{lang}: display width {cols} cols exceeds max_cols={max_cols} ({entry[lang]!r})"
                    )

        for lang in ("en", "zh"):
            for ch in entry[lang]:
                cp = ord(ch)
                if cp >= 0x80:
                    codepoints.add(cp)

        keys.append(key)

    return keys, sorted(codepoints)


def render_ids_header(keys: List[str]) -> str:
    lines = [
        "/* Auto-generated by scripts/gen_pabl_i18n.py - DO NOT EDIT BY HAND */",
        "#ifndef __PABL_I18N_IDS_H__",
        "#define __PABL_I18N_IDS_H__",
        "",
        "typedef enum {",
    ]
    for idx, key in enumerate(keys):
        if idx == 0:
            lines.append(f"  {key} = 0,")
        else:
            lines.append(f"  {key},")
    lines.extend([
        "  PABL_STR_ID_MAX",
        "} PABL_STR_ID;",
        "",
        "#endif /* __PABL_I18N_IDS_H__ */",
        "",
    ])
    return "\n".join(lines)


def render_data_header(
    data: Dict[str, dict],
    keys: List[str],
    glyphs: List[Tuple[int, bytes]],
    font_name: str,
) -> str:
    font_notice = []
    if "DroidSansFallback" in font_name:
        font_notice = [
            "/* Upstream font attribution: DroidSansFallbackFull.ttf",
            " * Copyright (c) 2006, 2007, 2008, 2009, 2010 Google Corp.",
            " * Licensed under the Apache License, Version 2.0 (see THIRD_PARTY_NOTICES.md).",
            " * Modified/derived: subsetted and rasterized to 24x24 1-bit bitmaps by scripts/gen_pabl_i18n.py.",
            " */",
        ]
    elif "NotoSansCJK" in font_name:
        font_notice = [
            "/* Upstream font attribution: NotoSansCJK (SIL Open Font License 1.1).",
            " * Modified/derived: subsetted and rasterized to 24x24 1-bit bitmaps by scripts/gen_pabl_i18n.py.",
            " */",
        ]
    lines = [
        "/* Auto-generated by scripts/gen_pabl_i18n.py - DO NOT EDIT BY HAND */",
        f"/* Font source: {font_name} | Glyphs: {len(glyphs)} x 24x24 1-bit ({len(glyphs) * GLYPH_BYTES} bytes) */",
        *font_notice,
        "#ifndef __PABL_I18N_DATA_H__",
        "#define __PABL_I18N_DATA_H__",
        "",
        "#include <Library/PablI18nIds.h>",
        "",
        "typedef struct {",
        "  UINT32 CodePoint;",
        f"  UINT8  Bitmap[{GLYPH_BYTES}];",
        "} PABL_FONT24_GLYPH;",
        "",
        "STATIC CONST CHAR8 * CONST mPablStringsEn[PABL_STR_ID_MAX] = {",
    ]
    for key in keys:
        lines.append(f"  [{key}] = {c_escape_utf8(data[key]['en'])},")
    lines.extend([
        "};",
        "",
        "STATIC CONST CHAR8 * CONST mPablStringsZh[PABL_STR_ID_MAX] = {",
    ])
    for key in keys:
        lines.append(f"  [{key}] = {c_escape_utf8(data[key]['zh'])},")
    lines.extend([
        "};",
        "",
        f"#define PABL_FONT24_GLYPH_COUNT {len(glyphs)}U",
        "",
        f"STATIC CONST PABL_FONT24_GLYPH mPablFont24Glyphs[{len(glyphs)}] = {{",
    ])

    for cp, bitmap in glyphs:
        lines.append(f"  {{0x{cp:04X}U, {{")
        for row_off in range(0, GLYPH_BYTES, 12):
            chunk = ", ".join(f"0x{b:02X}" for b in bitmap[row_off : row_off + 12])
            comma = "," if (row_off + 12) < GLYPH_BYTES else ""
            lines.append(f"    {chunk}{comma}")
        lines.append("  }},")

    lines.extend([
        "};",
        "",
        "#endif /* __PABL_I18N_DATA_H__ */",
        "",
    ])
    return "\n".join(lines)


def write_if_changed(path: Path, content: str) -> bool:
    encoded = content.encode("utf-8")
    if path.is_file() and path.read_bytes() == encoded:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(encoded)
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", required=True, type=Path)
    parser.add_argument("--ids-out", type=Path)
    parser.add_argument("--data-out", type=Path)
    parser.add_argument("--font", default=None)
    parser.add_argument("--check", action="store_true", help="Validate JSON only")
    args = parser.parse_args()

    raw = json.loads(args.input.read_text(encoding="utf-8"))
    keys, codepoints = validate_entries(raw)

    if args.check:
        print(
            f"i18n check OK: {len(keys)} strings, {len(codepoints)} unique non-ASCII codepoints."
        )
        return 0

    if not args.ids_out or not args.data_out:
        parser.error("--ids-out and --data-out are required unless --check is set")

    font_path = find_font_path(args.font)
    rast = FreeTypeRasterizer(font_path)
    try:
        glyphs = [(cp, rast.rasterize_24x24_1bit(cp)) for cp in codepoints]
    finally:
        rast.close()

    ids_text = render_ids_header(keys)
    data_text = render_data_header(raw, keys, glyphs, font_path.name)

    ids_changed = write_if_changed(args.ids_out, ids_text)
    data_changed = write_if_changed(args.data_out, data_text)

    print(
        f"PABL i18n generated: {len(keys)} strings, {len(glyphs)} glyphs "
        f"({len(glyphs) * GLYPH_BYTES} bytes raw, font={font_path.name}, "
        f"ids={'updated' if ids_changed else 'unchanged'}, "
        f"data={'updated' if data_changed else 'unchanged'})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
