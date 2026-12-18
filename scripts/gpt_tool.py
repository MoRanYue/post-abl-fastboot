#!/usr/bin/env python3
"""Parse, verify, diff, repair, and patch Qualcomm UFS/eMMC GPT images (GPT4).

Designed primarily for Lenovo Legion Tab Y900 (TB522FU / SM8750) LUN4 GPT
inspection, CRC32 repair, and unified 3-hole NO_AVB patching (removing
vbmeta_a, pvmfw_a, and pvmfw_b while preserving vbmeta_b and A/B slot
consistency).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import uuid
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Any

GPT_SIGNATURE = b"EFI PART"
GPT_HEADER_FMT = "<8sIIIIQQQQ16sQIII"
GPT_HEADER_SIZE = 92
GPT_ENTRY_FMT = "<16s16sQQQ72s"
GPT_ENTRY_MIN_SIZE = 128

# Qualcomm PartitionTableUpdate.h A/B attribute bit positions
PART_ATT_PRIORITY_BIT = 48
PART_ATT_ACTIVE_BIT = 50
PART_ATT_MAX_RETRY_CNT_BIT = 51
PART_ATT_SUCCESS_BIT = 54
PART_ATT_UNBOOTABLE_BIT = 55
PART_ATT_READONLY_BIT = 60

PART_ATT_PRIORITY_MASK = 0x3 << PART_ATT_PRIORITY_BIT
PART_ATT_ACTIVE_MASK = 0x1 << PART_ATT_ACTIVE_BIT
PART_ATT_RETRY_MASK = 0x7 << PART_ATT_MAX_RETRY_CNT_BIT
PART_ATT_SUCCESS_MASK = 0x1 << PART_ATT_SUCCESS_BIT
PART_ATT_UNBOOTABLE_MASK = 0x1 << PART_ATT_UNBOOTABLE_BIT
PART_ATT_AB_ALL_MASK = 0xFF << PART_ATT_PRIORITY_BIT

# Known Qualcomm LUN4 raw (little-endian on-disk) TypeGUIDs
INACTIVE_TYPE_GUID = bytes.fromhex("d46c0377d503bb428ed137e5a88baa34")
VBMETA_ACTIVE_TYPE_GUID = bytes.fromhex("d6157a4b2c32ac42811088b7da0c5d77")

UNIFIED_3HOLE_REMOVE = ("vbmeta_a", "pvmfw_a", "pvmfw_b")


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def format_guid_le(raw: bytes) -> str:
    return str(uuid.UUID(bytes_le=raw))


def decode_ab_attrs(attrs: int) -> dict[str, Any]:
    return {
        "raw_hex": f"0x{attrs:016x}",
        "priority": (attrs >> PART_ATT_PRIORITY_BIT) & 0x3,
        "active": bool((attrs >> PART_ATT_ACTIVE_BIT) & 0x1),
        "retry_count": (attrs >> PART_ATT_MAX_RETRY_CNT_BIT) & 0x7,
        "successful": bool((attrs >> PART_ATT_SUCCESS_BIT) & 0x1),
        "unbootable": bool((attrs >> PART_ATT_UNBOOTABLE_BIT) & 0x1),
        "readonly": bool((attrs >> PART_ATT_READONLY_BIT) & 0x1),
        "required": bool(attrs & 0x1),
    }


@dataclass
class GptEntry:
    index: int
    type_guid: bytes
    unique_guid: bytes
    first_lba: int
    last_lba: int
    attrs: int
    name_raw: bytes
    extra: bytes

    @property
    def is_empty(self) -> bool:
        return self.type_guid == b"\x00" * 16 and self.name == ""

    @property
    def name(self) -> str:
        return self.name_raw.decode("utf-16le", errors="replace").split("\x00", 1)[0]

    @property
    def sectors(self) -> int:
        if self.last_lba < self.first_lba:
            return 0
        return self.last_lba - self.first_lba + 1

    def to_bytes(self, entry_size: int) -> bytes:
        base = struct.pack(
            GPT_ENTRY_FMT,
            self.type_guid,
            self.unique_guid,
            self.first_lba,
            self.last_lba,
            self.attrs,
            self.name_raw,
        )
        if entry_size > GPT_ENTRY_MIN_SIZE:
            pad = self.extra[: entry_size - GPT_ENTRY_MIN_SIZE]
            if len(pad) < entry_size - GPT_ENTRY_MIN_SIZE:
                pad += b"\x00" * (entry_size - GPT_ENTRY_MIN_SIZE - len(pad))
            return base + pad
        return base[:entry_size]

    def clear(self) -> None:
        self.type_guid = b"\x00" * 16
        self.unique_guid = b"\x00" * 16
        self.first_lba = 0
        self.last_lba = 0
        self.attrs = 0
        self.name_raw = b"\x00" * 72
        self.extra = b"\x00" * len(self.extra)

    def copy(self) -> "GptEntry":
        return GptEntry(
            index=self.index,
            type_guid=self.type_guid,
            unique_guid=self.unique_guid,
            first_lba=self.first_lba,
            last_lba=self.last_lba,
            attrs=self.attrs,
            name_raw=self.name_raw,
            extra=self.extra,
        )


@dataclass
class GptImage:
    kind: str  # "main" or "backup"
    sector_size: int
    pmbr_sector: bytes  # empty for backup
    signature: bytes
    revision: int
    header_size: int
    header_crc32: int
    reserved: int
    current_lba: int
    backup_lba: int
    first_usable_lba: int
    last_usable_lba: int
    disk_guid: bytes
    part_entry_lba: int
    num_part_entries: int
    part_entry_size: int
    part_array_crc32: int
    header_tail: bytes
    entries: list[GptEntry]
    array_trailing_padding: bytes
    raw_size: int

    def clone(self) -> "GptImage":
        return GptImage(
            kind=self.kind,
            sector_size=self.sector_size,
            pmbr_sector=self.pmbr_sector,
            signature=self.signature,
            revision=self.revision,
            header_size=self.header_size,
            header_crc32=self.header_crc32,
            reserved=self.reserved,
            current_lba=self.current_lba,
            backup_lba=self.backup_lba,
            first_usable_lba=self.first_usable_lba,
            last_usable_lba=self.last_usable_lba,
            disk_guid=self.disk_guid,
            part_entry_lba=self.part_entry_lba,
            num_part_entries=self.num_part_entries,
            part_entry_size=self.part_entry_size,
            part_array_crc32=self.part_array_crc32,
            header_tail=self.header_tail,
            entries=[e.copy() for e in self.entries],
            array_trailing_padding=self.array_trailing_padding,
            raw_size=self.raw_size,
        )

    def pack_entries(self) -> bytes:
        return b"".join(e.to_bytes(self.part_entry_size) for e in self.entries)

    def calc_part_array_crc32(self) -> int:
        return zlib.crc32(self.pack_entries()) & 0xFFFFFFFF

    def pack_header(self, crc_override: int | None = None) -> bytes:
        crc_val = self.header_crc32 if crc_override is None else crc_override
        hdr = struct.pack(
            GPT_HEADER_FMT,
            self.signature,
            self.revision,
            self.header_size,
            crc_val,
            self.reserved,
            self.current_lba,
            self.backup_lba,
            self.first_usable_lba,
            self.last_usable_lba,
            self.disk_guid,
            self.part_entry_lba,
            self.num_part_entries,
            self.part_entry_size,
            self.part_array_crc32,
        )
        full = hdr + self.header_tail
        if len(full) < self.header_size:
            full += b"\x00" * (self.header_size - len(full))
        return full[: self.header_size]

    def calc_header_crc32(self) -> int:
        return zlib.crc32(self.pack_header(crc_override=0)) & 0xFFFFFFFF

    def recompute_crcs(self) -> None:
        self.part_array_crc32 = self.calc_part_array_crc32()
        self.header_crc32 = self.calc_header_crc32()

    def serialize(self) -> bytes:
        hdr_sector = self.pack_header()
        if len(hdr_sector) < self.sector_size:
            hdr_sector += b"\x00" * (self.sector_size - len(hdr_sector))
        arr_bytes = self.pack_entries() + self.array_trailing_padding
        if self.kind == "main":
            pmbr = self.pmbr_sector
            if len(pmbr) < self.sector_size:
                pmbr += b"\x00" * (self.sector_size - len(pmbr))
            return pmbr[: self.sector_size] + hdr_sector[: self.sector_size] + arr_bytes
        return arr_bytes + hdr_sector[: self.sector_size]

    def build_backup_image(self) -> "GptImage":
        if self.kind == "backup":
            b = self.clone()
            b.recompute_crcs()
            return b
        arr_bytes_len = self.num_part_entries * self.part_entry_size
        if self.backup_lba > self.last_usable_lba + 1:
            arr_sectors = self.backup_lba - self.last_usable_lba - 1
        else:
            arr_sectors = (arr_bytes_len + self.sector_size - 1) // self.sector_size
        total_arr_bytes = arr_sectors * self.sector_size
        trailing_len = max(0, total_arr_bytes - arr_bytes_len)
        backup = self.clone()
        backup.kind = "backup"
        backup.pmbr_sector = b""
        backup.current_lba = self.backup_lba
        backup.backup_lba = self.current_lba
        backup.part_entry_lba = self.backup_lba - arr_sectors
        backup.array_trailing_padding = b"\x00" * trailing_len
        backup.raw_size = total_arr_bytes + self.sector_size
        backup.recompute_crcs()
        return backup

    def find_entry(self, name: str) -> GptEntry | None:
        for e in self.entries:
            if not e.is_empty and e.name == name:
                return e
        return None


def parse_gpt_bytes(data: bytes) -> GptImage:
    kind: str | None = None
    sector_size = 0
    for sec in (4096, 512):
        if len(data) >= sec * 3 and data[sec : sec + 8] == GPT_SIGNATURE:
            kind = "main"
            sector_size = sec
            break
    if kind is None:
        for sec in (4096, 512):
            if len(data) >= sec * 2 and data[-sec : -sec + 8] == GPT_SIGNATURE:
                kind = "backup"
                sector_size = sec
                break
    if kind is None:
        raise ValueError("Unable to locate 'EFI PART' signature for 4096-byte or 512-byte sectors.")

    if kind == "main":
        pmbr = data[:sector_size]
        hdr_off = sector_size
        arr_off = sector_size * 2
        arr_region_end = len(data)
    else:
        pmbr = b""
        hdr_off = len(data) - sector_size
        arr_off = 0
        arr_region_end = hdr_off

    hdr_raw = data[hdr_off : hdr_off + GPT_HEADER_SIZE]
    if len(hdr_raw) < GPT_HEADER_SIZE:
        raise ValueError("Truncated GPT header.")
    (
        signature,
        revision,
        header_size,
        header_crc32,
        reserved,
        current_lba,
        backup_lba,
        first_usable_lba,
        last_usable_lba,
        disk_guid,
        part_entry_lba,
        num_part_entries,
        part_entry_size,
        part_array_crc32,
    ) = struct.unpack(GPT_HEADER_FMT, hdr_raw)

    if header_size < GPT_HEADER_SIZE or header_size > sector_size:
        raise ValueError(f"Invalid GPT header_size={header_size} for sector_size={sector_size}.")
    if part_entry_size < GPT_ENTRY_MIN_SIZE or part_entry_size > 4096:
        raise ValueError(f"Invalid part_entry_size={part_entry_size}.")
    arr_len = num_part_entries * part_entry_size
    if arr_off + arr_len > arr_region_end:
        raise ValueError(
            f"Truncated partition array: need {arr_len} bytes at offset {arr_off}, have {arr_region_end - arr_off}."
        )

    header_tail = data[hdr_off + GPT_HEADER_SIZE : hdr_off + header_size]
    arr_raw = data[arr_off : arr_off + arr_len]
    trailing_pad = data[arr_off + arr_len : arr_region_end]

    entries: list[GptEntry] = []
    for idx in range(num_part_entries):
        raw_ent = arr_raw[idx * part_entry_size : (idx + 1) * part_entry_size]
        tguid, uguid, flba, llba, attrs, name_raw = struct.unpack(
            GPT_ENTRY_FMT, raw_ent[:GPT_ENTRY_MIN_SIZE]
        )
        entries.append(
            GptEntry(
                index=idx,
                type_guid=tguid,
                unique_guid=uguid,
                first_lba=flba,
                last_lba=llba,
                attrs=attrs,
                name_raw=name_raw,
                extra=raw_ent[GPT_ENTRY_MIN_SIZE:],
            )
        )

    return GptImage(
        kind=kind,
        sector_size=sector_size,
        pmbr_sector=pmbr,
        signature=signature,
        revision=revision,
        header_size=header_size,
        header_crc32=header_crc32,
        reserved=reserved,
        current_lba=current_lba,
        backup_lba=backup_lba,
        first_usable_lba=first_usable_lba,
        last_usable_lba=last_usable_lba,
        disk_guid=disk_guid,
        part_entry_lba=part_entry_lba,
        num_part_entries=num_part_entries,
        part_entry_size=part_entry_size,
        part_array_crc32=part_array_crc32,
        header_tail=header_tail,
        entries=entries,
        array_trailing_padding=trailing_pad,
        raw_size=len(data),
    )


def detect_active_slot(gpt: GptImage) -> tuple[str, str]:
    """Return (slot, source), where slot is 'a', 'b', 'both', or 'none'."""
    boot_a = gpt.find_entry("boot_a")
    boot_b = gpt.find_entry("boot_b")
    a_act = bool(boot_a and (boot_a.attrs & PART_ATT_ACTIVE_MASK))
    b_act = bool(boot_b and (boot_b.attrs & PART_ATT_ACTIVE_MASK))
    if a_act and b_act:
        return "both", "attributes"
    if a_act:
        return "a", "attributes"
    if b_act:
        return "b", "attributes"

    a_guid_active = bool(boot_a and boot_a.type_guid != INACTIVE_TYPE_GUID)
    b_guid_active = bool(boot_b and boot_b.type_guid != INACTIVE_TYPE_GUID)
    if a_guid_active and not b_guid_active:
        return "a", "type_guid"
    if b_guid_active and not a_guid_active:
        return "b", "type_guid"
    if a_guid_active and b_guid_active:
        return "both", "type_guid"
    return "none", "none"


def classify_layout(gpt: GptImage) -> str:
    present = {e.name for e in gpt.entries if not e.is_empty}
    has_vb_a = "vbmeta_a" in present
    has_vb_b = "vbmeta_b" in present
    has_pv_a = "pvmfw_a" in present
    has_pv_b = "pvmfw_b" in present
    if has_vb_a and has_vb_b and has_pv_a and has_pv_b:
        return "stock"
    if not has_vb_a and has_vb_b and not has_pv_a and not has_pv_b:
        return "unified-3hole"
    if not has_vb_a or not has_pv_a or not has_pv_b:
        return "partial-no-avb"
    return "other"


def is_unexpanded_last_parti(entry: GptEntry, gpt: GptImage) -> bool:
    return (
        entry.name == "last_parti"
        and entry.type_guid == b"\x00" * 16
        and entry.first_lba == gpt.last_usable_lba + 1
        and entry.last_lba == gpt.last_usable_lba
    )


def verify_gpt(
    gpt: GptImage,
    expect_layout: str = "any",
    expect_slot: str = "any",
) -> dict[str, Any]:
    errors: list[str] = []
    warnings: list[str] = []

    if gpt.kind == "main":
        if len(gpt.pmbr_sector) < 512 or gpt.pmbr_sector[510:512] != b"\x55\xAA":
            errors.append("Protective MBR signature 0x55AA missing at offset 510.")
        if gpt.current_lba != 1:
            errors.append(f"Main GPT current_lba={gpt.current_lba} (expected 1).")
        if gpt.part_entry_lba != 2:
            errors.append(f"Main GPT part_entry_lba={gpt.part_entry_lba} (expected 2).")
    else:
        if gpt.backup_lba != 1:
            errors.append(f"Backup GPT backup_lba={gpt.backup_lba} (expected 1).")

    calc_pcrc = gpt.calc_part_array_crc32()
    if gpt.part_array_crc32 != calc_pcrc:
        errors.append(
            f"Partition array CRC32 mismatch: stored=0x{gpt.part_array_crc32:08x}, calc=0x{calc_pcrc:08x}."
        )

    calc_hcrc = gpt.calc_header_crc32()
    if gpt.header_crc32 != calc_hcrc:
        errors.append(
            f"Header CRC32 mismatch: stored=0x{gpt.header_crc32:08x}, calc=0x{calc_hcrc:08x}."
        )

    if gpt.first_usable_lba > gpt.last_usable_lba:
        errors.append(
            f"Invalid usable LBA range: first={gpt.first_usable_lba} > last={gpt.last_usable_lba}."
        )

    non_empty = [e for e in gpt.entries if not e.is_empty]
    seen_names: dict[str, int] = {}
    ranges: list[tuple[int, int, str, int]] = []
    for e in non_empty:
        if not e.name:
            errors.append(f"Entry {e.index} has non-zero TypeGUID but empty name.")
        elif e.name in seen_names:
            errors.append(f"Duplicate partition name '{e.name}' at indices {seen_names[e.name]} and {e.index}.")
        else:
            seen_names[e.name] = e.index

        if is_unexpanded_last_parti(e, gpt):
            warnings.append(
                f"Entry {e.index} ('last_parti') is an unexpanded Qualcomm factory placeholder "
                f"(LBA {e.first_lba}..{e.last_lba}); pass --disk-sectors <N> to expand it if flashing raw without patch4.xml."
            )
            continue

        if e.first_lba > e.last_lba:
            errors.append(f"Entry {e.index} ('{e.name}') has first_lba={e.first_lba} > last_lba={e.last_lba}.")
        if e.first_lba < gpt.first_usable_lba or e.last_lba > gpt.last_usable_lba:
            errors.append(
                f"Entry {e.index} ('{e.name}') LBA [{e.first_lba}, {e.last_lba}] outside usable [{gpt.first_usable_lba}, {gpt.last_usable_lba}]."
            )
        ranges.append((e.first_lba, e.last_lba, e.name, e.index))

    ranges.sort()
    for i in range(1, len(ranges)):
        prev_start, prev_end, prev_name, prev_idx = ranges[i - 1]
        cur_start, cur_end, cur_name, cur_idx = ranges[i]
        if cur_start <= prev_end:
            errors.append(
                f"Overlapping LBA range: [{prev_idx}:{prev_name} {prev_start}..{prev_end}] vs [{cur_idx}:{cur_name} {cur_start}..{cur_end}]."
            )

    active_slot, active_src = detect_active_slot(gpt)
    boot_a = gpt.find_entry("boot_a")
    boot_b = gpt.find_entry("boot_b")
    if boot_a and boot_b:
        if active_slot == "a":
            if boot_a.type_guid == INACTIVE_TYPE_GUID:
                errors.append("Active slot is 'a', but boot_a has INACTIVE TypeGUID.")
            if boot_b.type_guid != INACTIVE_TYPE_GUID:
                errors.append("Active slot is 'a', but boot_b does not have INACTIVE TypeGUID.")
        elif active_slot == "b":
            if boot_b.type_guid == INACTIVE_TYPE_GUID:
                errors.append("Active slot is 'b', but boot_b has INACTIVE TypeGUID.")
            if boot_a.type_guid != INACTIVE_TYPE_GUID:
                errors.append("Active slot is 'b', but boot_a does not have INACTIVE TypeGUID.")
        elif active_slot == "both":
            errors.append("Both boot_a and boot_b are marked ACTIVE simultaneously.")
        else:
            warnings.append("Neither boot_a nor boot_b is marked active.")

    if active_src == "type_guid":
        warnings.append("boot_a/boot_b have zeroed A/B attribute bits; active slot inferred from TypeGUID.")

    layout = classify_layout(gpt)
    vb_b = gpt.find_entry("vbmeta_b")
    if layout == "unified-3hole" and vb_b is not None:
        if active_slot == "a" and vb_b.type_guid != INACTIVE_TYPE_GUID:
            errors.append("Unified-3hole layout with active slot 'a', but vbmeta_b does not have INACTIVE TypeGUID.")
        elif active_slot == "b" and vb_b.type_guid == INACTIVE_TYPE_GUID:
            errors.append("Unified-3hole layout with active slot 'b', but vbmeta_b has INACTIVE TypeGUID.")

    if expect_layout != "any" and layout != expect_layout:
        errors.append(f"Layout mismatch: got '{layout}', expected '{expect_layout}'.")
    if expect_slot != "any" and active_slot != expect_slot:
        errors.append(f"Active slot mismatch: got '{active_slot}', expected '{expect_slot}'.")

    return {
        "ok": len(errors) == 0,
        "kind": gpt.kind,
        "sector_size": gpt.sector_size,
        "layout": layout,
        "active_slot": active_slot,
        "active_slot_source": active_src,
        "part_count": len(non_empty),
        "header_crc_ok": gpt.header_crc32 == calc_hcrc,
        "part_array_crc_ok": gpt.part_array_crc32 == calc_pcrc,
        "errors": errors,
        "warnings": warnings,
    }


def switch_active_slot(
    gpt: GptImage,
    target_slot: str,
    mark_inactive_unbootable: bool = False,
) -> None:
    if target_slot not in ("a", "b"):
        raise ValueError(f"Unsupported target_slot '{target_slot}' (expected 'a' or 'b').")

    current_slot, _ = detect_active_slot(gpt)
    if current_slot not in ("a", "b"):
        raise ValueError(
            f"Cannot switch slot when current active slot is '{current_slot}'."
        )

    other_slot = "b" if target_slot == "a" else "a"

    if target_slot != current_slot:
        by_name = {e.name: e for e in gpt.entries if not e.is_empty}
        bases: list[str] = []
        seen_bases: set[str] = set()
        for name in by_name:
            if name.endswith("_a") or name.endswith("_b"):
                base = name[:-2]
                if base not in seen_bases:
                    seen_bases.add(base)
                    bases.append(base)
        for base in bases:
            ea = by_name.get(f"{base}_a")
            eb = by_name.get(f"{base}_b")
            if ea is not None and eb is not None:
                ea.type_guid, eb.type_guid = eb.type_guid, ea.type_guid

    # Special case: unified-3hole GPT has vbmeta_b without vbmeta_a.
    vb_a = gpt.find_entry("vbmeta_a")
    vb_b = gpt.find_entry("vbmeta_b")
    if vb_a is None and vb_b is not None:
        if target_slot == "b":
            vb_b.type_guid = VBMETA_ACTIVE_TYPE_GUID
        else:
            vb_b.type_guid = INACTIVE_TYPE_GUID

    # Set Qualcomm A/B attribute bits while preserving non-A/B flags (bits 0, 60, etc.)
    active_boot_bits = (
        (3 << PART_ATT_PRIORITY_BIT)
        | PART_ATT_ACTIVE_MASK
        | (6 << PART_ATT_MAX_RETRY_CNT_BIT)
        | PART_ATT_SUCCESS_MASK
    )
    if mark_inactive_unbootable:
        inactive_boot_bits = (
            (3 << PART_ATT_PRIORITY_BIT)
            | (6 << PART_ATT_MAX_RETRY_CNT_BIT)
            | PART_ATT_SUCCESS_MASK
            | PART_ATT_UNBOOTABLE_MASK
        )
    else:
        inactive_boot_bits = (
            (2 << PART_ATT_PRIORITY_BIT)
            | (6 << PART_ATT_MAX_RETRY_CNT_BIT)
            | PART_ATT_SUCCESS_MASK
        )

    active_other_bits = (
        (3 << PART_ATT_PRIORITY_BIT)
        | PART_ATT_ACTIVE_MASK
        | (7 << PART_ATT_MAX_RETRY_CNT_BIT)
        | PART_ATT_SUCCESS_MASK
    )
    inactive_other_bits = 0 if mark_inactive_unbootable else (
        (2 << PART_ATT_PRIORITY_BIT)
        | (7 << PART_ATT_MAX_RETRY_CNT_BIT)
        | PART_ATT_SUCCESS_MASK
    )

    for e in gpt.entries:
        if e.is_empty:
            continue
        name = e.name
        if name == f"boot_{target_slot}":
            e.attrs = (e.attrs & ~PART_ATT_AB_ALL_MASK) | active_boot_bits
        elif name == f"boot_{other_slot}":
            e.attrs = (e.attrs & ~PART_ATT_AB_ALL_MASK) | inactive_boot_bits
        elif name.endswith(f"_{target_slot}"):
            e.attrs = (e.attrs & ~PART_ATT_AB_ALL_MASK) | active_other_bits
        elif name.endswith(f"_{other_slot}"):
            e.attrs = (e.attrs & ~PART_ATT_AB_ALL_MASK) | inactive_other_bits


def remove_partitions(gpt: GptImage, names: list[str]) -> tuple[list[str], list[str]]:
    targets = set(names)
    removed: list[str] = []
    for e in gpt.entries:
        if not e.is_empty and e.name in targets:
            removed.append(e.name)
            e.clear()
    missing = [n for n in names if n not in removed]
    return removed, missing


def inspect_dict(gpt: GptImage, raw_bytes: bytes, show_all: bool = False) -> dict[str, Any]:
    ver = verify_gpt(gpt)
    key_names = {
        "uefi_a", "uefi_b", "abl_a", "abl_b", "boot_a", "boot_b",
        "init_boot_a", "init_boot_b", "vendor_boot_a", "vendor_boot_b",
        "vbmeta_a", "vbmeta_b", "pvmfw_a", "pvmfw_b", "recovery_a", "recovery_b",
    }
    entries_out = []
    for e in gpt.entries:
        if e.is_empty:
            continue
        if show_all or e.name in key_names:
            entries_out.append(
                {
                    "index": e.index,
                    "name": e.name,
                    "first_lba": e.first_lba,
                    "last_lba": e.last_lba,
                    "sectors": e.sectors,
                    "size_kib": (e.sectors * gpt.sector_size) // 1024,
                    "type_guid": format_guid_le(e.type_guid),
                    "type_guid_inactive": e.type_guid == INACTIVE_TYPE_GUID,
                    "unique_guid": format_guid_le(e.unique_guid),
                    "attrs": decode_ab_attrs(e.attrs),
                }
            )
    return {
        "sha256": sha256_bytes(raw_bytes),
        "raw_size": gpt.raw_size,
        "kind": gpt.kind,
        "sector_size": gpt.sector_size,
        "disk_guid": format_guid_le(gpt.disk_guid),
        "current_lba": gpt.current_lba,
        "backup_lba": gpt.backup_lba,
        "first_usable_lba": gpt.first_usable_lba,
        "last_usable_lba": gpt.last_usable_lba,
        "part_entry_lba": gpt.part_entry_lba,
        "num_part_entries": gpt.num_part_entries,
        "part_entry_size": gpt.part_entry_size,
        "header_crc32": f"0x{gpt.header_crc32:08x}",
        "part_array_crc32": f"0x{gpt.part_array_crc32:08x}",
        "verification": ver,
        "entries": entries_out,
    }


def cmd_inspect(args: argparse.Namespace) -> int:
    path = Path(args.file)
    raw = path.read_bytes()
    gpt = parse_gpt_bytes(raw)
    info = inspect_dict(gpt, raw, show_all=args.all)
    if args.json:
        print(json.dumps(info, indent=2))
        return 0

    ver = info["verification"]
    print(f"File: {path} ({info['raw_size']} bytes, sha256={info['sha256'][:16]}...)")
    print(
        f"Type: GPT {info['kind']} | sector={info['sector_size']}B | "
        f"layout={ver['layout']} | active_slot={ver['active_slot']} ({ver['active_slot_source']})"
    )
    print(
        f"Disk GUID: {info['disk_guid']} | parts={ver['part_count']}/{info['num_part_entries']} "
        f"(entry_sz={info['part_entry_size']})"
    )
    print(
        f"LBAs: current={info['current_lba']} backup={info['backup_lba']} "
        f"usable=[{info['first_usable_lba']}..{info['last_usable_lba']}]"
    )
    print(
        f"CRCs: header={info['header_crc32']} (ok={ver['header_crc_ok']}) | "
        f"array={info['part_array_crc32']} (ok={ver['part_array_crc_ok']})"
    )
    if ver["warnings"]:
        for w in ver["warnings"]:
            print(f"WARN: {w}")
    if ver["errors"]:
        for err in ver["errors"]:
            print(f"ERROR: {err}")

    label = "All partitions" if args.all else "Key A/B & AVB partitions"
    print(f"\n{label}:")
    print(f"  {'Idx':>3s}  {'Name':<16s}  {'LBA Range':<19s}  {'Size':>8s}  {'Attrs':<18s}  {'Flags'}")
    for e in info["entries"]:
        a = e["attrs"]
        flags = (
            f"prio={a['priority']} act={int(a['active'])} "
            f"ret={a['retry_count']} ok={int(a['successful'])} "
            f"unboot={int(a['unbootable'])}"
        )
        if e["type_guid_inactive"]:
            flags += " [INACTIVE_GUID]"
        lba_str = f"{e['first_lba']}..{e['last_lba']}"
        print(
            f"  {e['index']:3d}  {e['name']:<16s}  {lba_str:<19s}  {e['size_kib']:>6d}K  "
            f"{a['raw_hex']:<18s}  {flags}"
        )
    return 0


def cmd_verify(args: argparse.Namespace) -> int:
    path = Path(args.file)
    raw = path.read_bytes()
    gpt = parse_gpt_bytes(raw)
    ver = verify_gpt(gpt, expect_layout=args.expect_layout, expect_slot=args.expect_slot)
    if args.json:
        print(json.dumps(ver, indent=2))
    else:
        status = "PASS" if ver["ok"] else "FAIL"
        print(
            f"[{status}] {path}: kind={ver['kind']} layout={ver['layout']} "
            f"active_slot={ver['active_slot']} parts={ver['part_count']} "
            f"hcrc={ver['header_crc_ok']} pcrc={ver['part_array_crc_ok']}"
        )
        for w in ver["warnings"]:
            print(f"  WARN: {w}")
        for err in ver["errors"]:
            print(f"  ERROR: {err}")
    return 0 if ver["ok"] else 1


def cmd_diff(args: argparse.Namespace) -> int:
    ga = parse_gpt_bytes(Path(args.file_a).read_bytes())
    gb = parse_gpt_bytes(Path(args.file_b).read_bytes())
    print(f"Comparing {args.file_a} vs {args.file_b}:")
    for field in (
        "kind", "sector_size", "current_lba", "backup_lba",
        "first_usable_lba", "last_usable_lba", "num_part_entries", "part_entry_size",
    ):
        va, vb = getattr(ga, field), getattr(gb, field)
        if va != vb:
            print(f"  HEADER {field}: {va} -> {vb}")
    if ga.disk_guid != gb.disk_guid:
        print(f"  HEADER disk_guid: {format_guid_le(ga.disk_guid)} -> {format_guid_le(gb.disk_guid)}")
    if ga.header_crc32 != gb.header_crc32:
        print(f"  HEADER header_crc32: 0x{ga.header_crc32:08x} -> 0x{gb.header_crc32:08x}")
    if ga.part_array_crc32 != gb.part_array_crc32:
        print(f"  HEADER part_array_crc32: 0x{ga.part_array_crc32:08x} -> 0x{gb.part_array_crc32:08x}")

    ma = {e.index: e for e in ga.entries if not e.is_empty}
    mb = {e.index: e for e in gb.entries if not e.is_empty}
    changes = 0
    for idx in sorted(set(ma) | set(mb)):
        ea, eb = ma.get(idx), mb.get(idx)
        if ea is None and eb is not None:
            print(f"  + [{idx:2d}] {eb.name} ({eb.first_lba}..{eb.last_lba})")
            changes += 1
        elif eb is None and ea is not None:
            print(f"  - [{idx:2d}] {ea.name} ({ea.first_lba}..{ea.last_lba})")
            changes += 1
        elif ea is not None and eb is not None:
            diffs = []
            if ea.name != eb.name:
                diffs.append(f"name {ea.name}->{eb.name}")
            if (ea.first_lba, ea.last_lba) != (eb.first_lba, eb.last_lba):
                diffs.append(f"LBA {ea.first_lba}..{ea.last_lba}->{eb.first_lba}..{eb.last_lba}")
            if ea.type_guid != eb.type_guid:
                diffs.append(f"type {format_guid_le(ea.type_guid)}->{format_guid_le(eb.type_guid)}")
            if ea.unique_guid != eb.unique_guid:
                diffs.append("unique_guid changed")
            if ea.attrs != eb.attrs:
                diffs.append(f"attrs 0x{ea.attrs:016x}->0x{eb.attrs:016x}")
            if diffs:
                print(f"  ~ [{idx:2d}] {ea.name}: {', '.join(diffs)}")
                changes += 1
    if changes == 0:
        print("  No partition entry differences.")
    return 0


def _write_checked(path: Path, data: bytes, force: bool, input_path: Path) -> None:
    if path.resolve() == input_path.resolve() and not force:
        raise SystemExit(f"ERROR: Refusing to overwrite input file {path} without --force.")
    if path.exists() and not force:
        raise SystemExit(f"ERROR: Output file already exists: {path} (pass --force to overwrite).")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def _derive_backup_path(main_out: Path) -> Path:
    name = main_out.name
    if "main" in name:
        return main_out.with_name(name.replace("main", "backup", 1))
    return main_out.with_name(f"{main_out.stem}_backup{main_out.suffix}")


def cmd_patch(args: argparse.Namespace) -> int:
    input_path = Path(args.input)
    raw = input_path.read_bytes()
    base_gpt = parse_gpt_bytes(raw)

    if args.mode == "unified-3hole" and base_gpt.kind != "main":
        raise SystemExit("ERROR: --mode unified-3hole requires a gpt_main image input (pass --with-backup to emit gpt_backup).")

    if args.disk_sectors is not None:
        if args.disk_sectors <= base_gpt.first_usable_lba + 16:
            raise SystemExit(f"ERROR: --disk-sectors {args.disk_sectors} is too small.")
        old_last_usable = base_gpt.last_usable_lba
        if base_gpt.backup_lba > base_gpt.last_usable_lba + 1:
            arr_sectors = base_gpt.backup_lba - base_gpt.last_usable_lba - 1
        else:
            arr_bytes = base_gpt.num_part_entries * base_gpt.part_entry_size
            arr_sectors = (arr_bytes + base_gpt.sector_size - 1) // base_gpt.sector_size
        base_gpt.backup_lba = args.disk_sectors - 1
        base_gpt.last_usable_lba = base_gpt.backup_lba - arr_sectors - 1
        lp = base_gpt.find_entry("last_parti")
        if lp is not None and (lp.first_lba > lp.last_lba or lp.last_lba == old_last_usable):
            lp.last_lba = base_gpt.last_usable_lba

    if args.both and args.slot is not None and args.slot != "both":
        raise SystemExit(f"ERROR: --both cannot be combined with --slot {args.slot}.")
    effective_slot = "both" if args.both else (args.slot or "keep")

    slots_to_emit: list[str]
    if effective_slot == "keep":
        slots_to_emit = ["keep"]
    elif effective_slot in ("a", "b"):
        slots_to_emit = [effective_slot]
    else:
        slots_to_emit = ["a", "b"]

    if len(slots_to_emit) > 1 and args.output:
        raise SystemExit("ERROR: -o/--output cannot be used with --both / --slot both; use --out-dir instead.")

    out_dir = Path(args.out_dir) if args.out_dir else input_path.parent
    generated: list[Path] = []
    switched_any = False

    for slot_opt in slots_to_emit:
        work = base_gpt.clone()

        if slot_opt in ("a", "b"):
            cur_slot, _ = detect_active_slot(work)
            if cur_slot != slot_opt:
                switched_any = True
            switch_active_slot(
                work,
                slot_opt,
                mark_inactive_unbootable=args.mark_inactive_unbootable,
            )

        if args.mode == "unified-3hole":
            removed, _missing = remove_partitions(work, list(UNIFIED_3HOLE_REMOVE))
            if "vbmeta_b" not in {e.name for e in work.entries if not e.is_empty}:
                raise SystemExit("ERROR: vbmeta_b is missing after unified-3hole patch; aborting.")
            expect_layout = "unified-3hole"
        elif args.mode == "custom":
            if not args.remove:
                raise SystemExit("ERROR: --mode custom requires --remove <p1,p2,...>.")
            targets = [x.strip() for x in args.remove.split(",") if x.strip()]
            removed, missing = remove_partitions(work, targets)
            if missing:
                print(f"WARN: requested partitions not present: {', '.join(missing)}")
            expect_layout = "any"
        else:
            removed = []
            expect_layout = "any"

        work.recompute_crcs()
        out_bytes = work.serialize()
        check_gpt = parse_gpt_bytes(out_bytes)
        expect_slot = slot_opt if slot_opt in ("a", "b") else "any"
        ver = verify_gpt(check_gpt, expect_layout=expect_layout, expect_slot=expect_slot)
        if not ver["ok"]:
            raise SystemExit(f"ERROR: Post-patch verification failed: {ver['errors']}")

        if args.output:
            out_path = Path(args.output)
        elif slot_opt == "keep":
            suffix = ".3hole.bin" if args.mode == "unified-3hole" else ".fixed.bin"
            out_path = out_dir / f"{input_path.stem}{suffix}"
        else:
            tag = slot_opt.upper()
            if args.mode == "unified-3hole":
                out_path = out_dir / f"Both_GPT_main4_{tag}.bin"
            else:
                out_path = out_dir / f"{input_path.stem}_{tag}{input_path.suffix}"

        _write_checked(out_path, out_bytes, force=args.force, input_path=input_path)
        generated.append(out_path)
        print(
            f"Wrote {out_path} (layout={ver['layout']}, active_slot={ver['active_slot']}, "
            f"removed={removed or 'none'}, sha256={sha256_bytes(out_bytes)[:16]}...)"
        )
        for w in ver["warnings"]:
            print(f"  WARN: {w}")

        if args.with_backup:
            bak_gpt = check_gpt.build_backup_image()
            bak_bytes = bak_gpt.serialize()
            bak_ver = verify_gpt(parse_gpt_bytes(bak_bytes), expect_layout=expect_layout, expect_slot=expect_slot)
            if not bak_ver["ok"]:
                raise SystemExit(f"ERROR: Backup GPT verification failed: {bak_ver['errors']}")
            bak_path = _derive_backup_path(out_path)
            _write_checked(bak_path, bak_bytes, force=args.force, input_path=input_path)
            generated.append(bak_path)
            print(
                f"Wrote {bak_path} (kind=backup, current_lba={bak_gpt.current_lba}, "
                f"part_entry_lba={bak_gpt.part_entry_lba}, sha256={sha256_bytes(bak_bytes)[:16]}...)"
            )

    if switched_any or effective_slot in ("a", "b", "both"):
        print(
            "NOTE: On UFS devices, switching active slot via LUN4 GPT must match UFS Boot LUN "
            "(Slot A -> LUN 1 / xbl_a, Slot B -> LUN 2 / xbl_b) if changing boot slot in EDL."
        )
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Inspect, verify, diff, repair, and patch Qualcomm LUN4 GPT images."
    )
    sub = parser.add_subparsers(dest="command", required=True)

    p_ins = sub.add_parser("inspect", help="Inspect GPT header, CRCs, and partitions")
    p_ins.add_argument("file", help="Path to gpt_main*.bin or gpt_backup*.bin")
    p_ins.add_argument("--all", action="store_true", help="List all non-empty partitions")
    p_ins.add_argument("--json", action="store_true", help="Emit JSON output")
    p_ins.set_defaults(func=cmd_inspect)

    p_ver = sub.add_parser("verify", help="Verify GPT signatures, CRCs, LBA bounds, and A/B consistency")
    p_ver.add_argument("file", help="Path to gpt_main*.bin or gpt_backup*.bin")
    p_ver.add_argument(
        "--expect-layout",
        choices=("any", "stock", "unified-3hole", "partial-no-avb", "other"),
        default="any",
    )
    p_ver.add_argument("--expect-slot", choices=("any", "a", "b"), default="any")
    p_ver.add_argument("--json", action="store_true", help="Emit JSON output")
    p_ver.set_defaults(func=cmd_verify)

    p_diff = sub.add_parser("diff", help="Compare two GPT images")
    p_diff.add_argument("file_a", help="First GPT image")
    p_diff.add_argument("file_b", help="Second GPT image")
    p_diff.set_defaults(func=cmd_diff)

    p_pat = sub.add_parser("patch", help="Patch or repair a GPT image and recompute CRC32")
    p_pat.add_argument("input", help="Input stock or existing GPT image")
    p_pat.add_argument(
        "--mode",
        choices=("unified-3hole", "fix-crc", "custom"),
        default="unified-3hole",
        help="Patch mode (default: unified-3hole)",
    )
    p_pat.add_argument(
        "--remove",
        default="",
        help="Comma-separated partition names to remove in --mode custom",
    )
    p_pat.add_argument(
        "--slot",
        choices=("keep", "a", "b", "both"),
        default=None,
        help="Target active slot (default: keep existing; --both is shorthand for --slot both)",
    )
    p_pat.add_argument(
        "--both",
        action="store_true",
        help="Shorthand for --slot both: emit both Slot A and Slot B patched GPT images",
    )
    p_pat.add_argument("-o", "--output", default="", help="Output file path (single-slot modes only)")
    p_pat.add_argument("--out-dir", default="", help="Output directory (default: input parent)")
    p_pat.add_argument(
        "--with-backup",
        action="store_true",
        help="Also emit matching gpt_backup*.bin",
    )
    p_pat.add_argument(
        "--mark-inactive-unbootable",
        action="store_true",
        help="Set UNBOOTABLE bit on inactive slot entries when switching slots",
    )
    p_pat.add_argument(
        "--disk-sectors",
        type=int,
        default=None,
        help="Optional total LUN sector count to update backup_lba and last_usable_lba",
    )
    p_pat.add_argument("--force", action="store_true", help="Allow overwriting existing files")
    p_pat.set_defaults(func=cmd_patch)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    return int(args.func(args))


if __name__ == "__main__":
    sys.exit(main())
