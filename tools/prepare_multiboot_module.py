#!/usr/bin/env python3
"""Create a Multiboot module whose allocation cannot fit inside kernel PT_LOAD holes.

GRUB's Multiboot2 module allocator may choose a free hole between the kernel's
physical PT_LOAD segments. seL4 reserves the complete kernel physical span and
requires the end of all boot modules to be above that span. Appending inert
zero bytes to the rootserver ELF makes its one module larger than every gap in
the kernel span, forcing GRUB to place it in a separate region. ELF program
headers and loaded segment contents are not modified.
"""
from __future__ import annotations

import argparse
import json
import math
import struct
from pathlib import Path

PT_LOAD = 1
EM_X86_64 = 62
ELFCLASS64 = 2
ELFDATA2LSB = 1
CONVENTIONAL_RAM_END = 0xA0000
ALLOCATION_SAFETY = 0x10000
MODULE_ALIGNMENT = 2 * 1024 * 1024


def parse_load_segments(blob: bytes) -> list[tuple[int, int]]:
    if len(blob) < 64 or blob[:4] != b"\x7fELF":
        raise ValueError("kernel is not an ELF image")
    if blob[4] != ELFCLASS64 or blob[5] != ELFDATA2LSB:
        raise ValueError("kernel must be ELF64 little-endian")
    machine = struct.unpack_from("<H", blob, 18)[0]
    if machine != EM_X86_64:
        raise ValueError(f"unexpected ELF machine: {machine}")
    phoff = struct.unpack_from("<Q", blob, 32)[0]
    phentsize = struct.unpack_from("<H", blob, 54)[0]
    phnum = struct.unpack_from("<H", blob, 56)[0]
    if phentsize < 56 or phnum == 0:
        raise ValueError("kernel has no valid program-header table")
    if phoff + phentsize * phnum > len(blob):
        raise ValueError("kernel program-header table exceeds file size")

    segments: list[tuple[int, int]] = []
    for i in range(phnum):
        off = phoff + i * phentsize
        p_type, _flags, p_offset, _vaddr, paddr, filesz, memsz, _align = (
            struct.unpack_from("<IIQQQQQQ", blob, off)
        )
        if p_type != PT_LOAD or memsz == 0:
            continue
        if filesz > memsz:
            raise ValueError(f"PT_LOAD #{i} has p_filesz > p_memsz")
        if paddr + memsz > (1 << 64) - 1:
            raise ValueError(f"PT_LOAD #{i} physical range overflows")
        if p_offset + filesz > len(blob):
            raise ValueError(f"PT_LOAD #{i} file range exceeds kernel ELF")
        segments.append((paddr, paddr + memsz))

    if not segments:
        raise ValueError("kernel has no non-empty PT_LOAD segments")
    return sorted(segments)


def merge_ranges(ranges: list[tuple[int, int]]) -> list[tuple[int, int]]:
    merged: list[list[int]] = []
    for start, end in sorted(ranges):
        if end <= start:
            raise ValueError("invalid PT_LOAD physical range")
        if not merged or start > merged[-1][1]:
            merged.append([start, end])
        else:
            merged[-1][1] = max(merged[-1][1], end)
    return [(start, end) for start, end in merged]


def align_up(value: int, alignment: int) -> int:
    return (value + alignment - 1) // alignment * alignment


def prepare(kernel_path: Path, source_path: Path, output_path: Path) -> dict[str, object]:
    kernel = kernel_path.read_bytes()
    source = source_path.read_bytes()
    if not source.startswith(b"\x7fELF"):
        raise ValueError("rootserver boot module is not an ELF image")
    ranges = merge_ranges(parse_load_segments(kernel))
    kernel_start, kernel_end = ranges[0][0], ranges[-1][1]
    gaps = [
        (ranges[i][1], ranges[i + 1][0])
        for i in range(len(ranges) - 1)
        if ranges[i + 1][0] > ranges[i][1]
    ]
    largest_gap = max((end - start for start, end in gaps), default=0)
    # Conventional RAM below 640 KiB is also a possible low-address allocator
    # candidate. Keep the module larger than that region as well.
    blocked_extent = max(largest_gap, CONVENTIONAL_RAM_END)
    required_size = blocked_extent + ALLOCATION_SAFETY
    target_size = align_up(max(len(source), required_size), MODULE_ALIGNMENT)
    padding = target_size - len(source)

    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("wb") as stream:
        stream.write(source)
        if padding:
            stream.write(b"\0" * padding)

    report = {
        "kernel_paddr_start": hex(kernel_start),
        "kernel_paddr_end": hex(kernel_end),
        "pt_load_ranges": [[hex(s), hex(e)] for s, e in ranges],
        "internal_holes": [
            {"start": hex(s), "end": hex(e), "size": hex(e - s)}
            for s, e in gaps
        ],
        "largest_internal_hole": largest_gap,
        "conventional_ram_extent": CONVENTIONAL_RAM_END,
        "allocation_safety_bytes": ALLOCATION_SAFETY,
        "source_module_bytes": len(source),
        "padded_module_bytes": target_size,
        "trailing_zero_padding_bytes": padding,
        "output": str(output_path),
    }
    return report


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--kernel", required=True, type=Path)
    parser.add_argument("--rootserver", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    report = prepare(args.kernel, args.rootserver, args.output)
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
