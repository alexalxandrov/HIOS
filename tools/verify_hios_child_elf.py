#!/usr/bin/env python3
"""Fail-closed validator for the HIOS freestanding child ELF image.

The validator checks ELF metadata only. It does not prove that seL4 enforces
ELF PF_* permissions; the pinned X64 mapping implementation must be audited
separately.
"""
from __future__ import annotations

import argparse
import hashlib
import struct
from dataclasses import dataclass
from pathlib import Path

ELF_HEADER = struct.Struct("<16sHHIQQQIHHHHHH")
PROGRAM_HEADER = struct.Struct("<IIQQQQQQ")
SECTION_HEADER = struct.Struct("<IIQQQQIIQQ")

PT_LOAD = 1
PT_DYNAMIC = 2
PT_INTERP = 3
PT_TLS = 7
PT_GNU_STACK = 0x6474E551
PF_X, PF_W, PF_R = 1, 2, 4
SHT_RELA, SHT_REL = 4, 9

@dataclass(frozen=True)
class Segment:
    flags: int
    offset: int
    vaddr: int
    filesz: int
    memsz: int
    align: int

def validate(data: bytes) -> dict[str, object]:
    if len(data) < ELF_HEADER.size:
        raise ValueError("truncated ELF header")
    (ident, e_type, machine, version, entry, phoff, shoff, _flags,
     ehsize, phentsize, phnum, shentsize, shnum, _shstrndx) = ELF_HEADER.unpack_from(data)
    if ident[:4] != b"\x7fELF" or ident[4] != 2 or ident[5] != 1 or ident[6] != 1:
        raise ValueError("expected ELF64 little-endian version 1")
    if e_type != 2 or machine != 62 or version != 1:
        raise ValueError("expected static ET_EXEC for x86-64")
    if ehsize != ELF_HEADER.size or phentsize != PROGRAM_HEADER.size:
        raise ValueError("unexpected ELF header/program-header size")
    if phnum == 0 or phnum > 16 or phoff + phnum * phentsize > len(data):
        raise ValueError("invalid program-header table bounds")
    if shnum == 0 or shnum > 128 or shentsize != SECTION_HEADER.size:
        raise ValueError("missing or invalid section-header table")
    if shoff + shnum * shentsize > len(data):
        raise ValueError("section-header table out of bounds")
    ph_table_end = phoff + phnum * phentsize
    sh_table_end = shoff + shnum * shentsize
    if (phoff < ELF_HEADER.size or shoff < ELF_HEADER.size or
            (phoff < sh_table_end and shoff < ph_table_end)):
        raise ValueError("ELF header tables overlap or precede the ELF header")

    segments: list[Segment] = []
    stack_flags: int | None = None
    for i in range(phnum):
        p_type, p_flags, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, p_align = (
            PROGRAM_HEADER.unpack_from(data, phoff + i * phentsize)
        )
        if p_type in (PT_DYNAMIC, PT_INTERP, PT_TLS):
            raise ValueError(f"forbidden program header type {p_type}")
        if p_type == PT_GNU_STACK:
            if stack_flags is not None or p_flags & PF_X:
                raise ValueError("duplicate or executable GNU_STACK header")
            stack_flags = p_flags
        if p_type != PT_LOAD:
            continue
        if (p_filesz > p_memsz or p_offset > len(data) or
                p_filesz > len(data) - p_offset):
            raise ValueError("PT_LOAD file range invalid")
        if (p_memsz == 0 or p_vaddr < 0x00600000 or
                p_vaddr >= 0x00610000 or p_vaddr % 0x1000 != 0 or
                p_vaddr + p_memsz > 0x00610000):
            raise ValueError(
                "PT_LOAD outside bounded ten-page child image window: "
                f"index={i} vaddr=0x{p_vaddr:x} memsz=0x{p_memsz:x} "
                f"filesz=0x{p_filesz:x} offset=0x{p_offset:x} "
                f"flags=0x{p_flags:x} image_end=0x00610000"
            )
        if p_align != 0x1000 or p_offset % 0x1000 != 0:
            raise ValueError("PT_LOAD requires 4 KiB aligned file and virtual pages")
        if not (p_flags & PF_R):
            raise ValueError("PT_LOAD must be readable")
        if (p_flags & (PF_W | PF_X)) == (PF_W | PF_X):
            raise ValueError("ELF PT_LOAD violates W^X metadata policy")
        segments.append(Segment(p_flags, p_offset, p_vaddr, p_filesz, p_memsz, p_align))

    if len(segments) != 3:
        raise ValueError("expected exactly three PT_LOAD segments")
    rx_segments = [s for s in segments if s.flags == (PF_R | PF_X)]
    ro_segments = [s for s in segments if s.flags == PF_R]
    rw_segments = [s for s in segments if s.flags == (PF_R | PF_W)]
    if len(rx_segments) != 1 or len(ro_segments) != 1 or len(rw_segments) != 1:
        raise ValueError("expected one RX, one R/NX and one RW/NX PT_LOAD")
    rx = rx_segments[0]
    rx_pages = (rx.memsz + 0xFFF) // 0x1000
    if rx.vaddr != 0x00600000 or not 1 <= rx_pages <= 13:
        raise ValueError("RX PT_LOAD must occupy 1-13 pages at 0x00600000")
    if ro_segments[0].vaddr != 0x0060d000 or ro_segments[0].memsz > 0x1000:
        raise ValueError("RO PT_LOAD must be a single page at 0x00608000")
    if rw_segments[0].vaddr != 0x0060e000 or rw_segments[0].memsz > 0x1000:
        raise ValueError("RW PT_LOAD must be a single page at 0x00609000")
    if stack_flags is None or stack_flags & PF_X:
        raise ValueError("missing non-executable GNU_STACK metadata")

    # Page tables enforce permissions at 4 KiB granularity. Check page-rounded
    # ranges, not only byte ranges, so separate PT_LOAD segments cannot combine
    # into a page-level W+X mapping.
    ordered = sorted(segments, key=lambda s: s.vaddr)
    for left, right in zip(ordered, ordered[1:]):
        left_end = (left.vaddr + left.memsz + 0xFFF) & ~0xFFF
        if left_end > (right.vaddr & ~0xFFF):
            raise ValueError("PT_LOAD pages overlap; page-level W^X cannot be guaranteed")

    for i in range(shnum):
        sh_type = SECTION_HEADER.unpack_from(data, shoff + i * shentsize)[1]
        if sh_type in (SHT_RELA, SHT_REL):
            raise ValueError("relocation section present")

    if entry != 0x00600000 or not any(
            s.flags == (PF_R | PF_X) and s.vaddr <= entry < s.vaddr + s.memsz
            for s in segments):
        raise ValueError("entry point is not the bounded executable entry")

    return {
        "entry": entry,
        "segments": len(segments),
        "rx_pages": rx_pages,
        "sha256": hashlib.sha256(data).hexdigest(),
        "stack_flags": stack_flags,
    }

def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("elf", type=Path)
    args = parser.parse_args()
    try:
        result = validate(args.elf.read_bytes())
    except (OSError, ValueError, struct.error) as exc:
        parser.error(str(exc))
    print("HIOS_CHILD_ELF_VALID "
          f"entry=0x{result['entry']:x} segments={result['segments']} "
          f"rx_pages={result['rx_pages']} stack_flags={result['stack_flags']} "
          f"sha256={result['sha256']}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
