#!/usr/bin/env python3
"""Verify the embedded child ELF backing bytes have no writable PT_LOAD mapping.

This is a metadata check for the exact linked root-task ELF. It proves that
both payload boundary symbols reside in one readable, non-writable PT_LOAD
and that no writable PT_LOAD aliases the payload's virtual or file range.
It does not prove runtime page-table correctness; that remains a separate
seL4 mapping/boot acceptance obligation.
"""
from __future__ import annotations

import argparse
import struct
from dataclasses import dataclass
from pathlib import Path

ELF_HEADER = struct.Struct("<16sHHIQQQIHHHHHH")
PROGRAM_HEADER = struct.Struct("<IIQQQQQQ")
SECTION_HEADER = struct.Struct("<IIQQQQIIQQ")
SYMBOL = struct.Struct("<IBBHQQ")

ET_EXEC = 2
EM_X86_64 = 62
PT_LOAD = 1
PF_X, PF_W, PF_R = 1, 2, 4
SHT_SYMTAB, SHT_DYNSYM = 2, 11
SHF_WRITE, SHF_ALLOC, SHF_EXECINSTR = 1, 2, 4

START_SYMBOL = "hios_child_payload_elf_start"
END_SYMBOL = "hios_child_payload_elf_end"


@dataclass(frozen=True)
class Segment:
    flags: int
    offset: int
    vaddr: int
    paddr: int
    filesz: int
    memsz: int


@dataclass(frozen=True)
class Section:
    name: int
    kind: int
    flags: int
    addr: int
    offset: int
    size: int
    link: int
    info: int
    align: int
    entsize: int


def _bounded_table(data: bytes, offset: int, count: int,
                   entry_size: int, label: str) -> None:
    if offset < ELF_HEADER.size or count <= 0 or entry_size <= 0:
        raise ValueError(f"invalid {label} table geometry")
    if count > (len(data) - offset) // entry_size:
        raise ValueError(f"{label} table exceeds the ELF file")


def _cstring(blob: bytes, offset: int) -> str:
    if offset < 0 or offset >= len(blob):
        raise ValueError("symbol name offset is outside its string table")
    end = blob.find(b"\0", offset)
    if end < 0:
        raise ValueError("unterminated symbol name")
    return blob[offset:end].decode("ascii", errors="strict")


def _symbols(data: bytes, sections: list[Section]) -> tuple[dict[str, tuple[int, int, int]], list[str]]:
    found: dict[str, tuple[int, int, int]] = {}
    errors: list[str] = []
    for section in sections:
        if section.kind not in (SHT_SYMTAB, SHT_DYNSYM):
            continue
        if section.entsize != SYMBOL.size or section.size % SYMBOL.size:
            raise ValueError("symbol table has an invalid entry size")
        if section.link >= len(sections):
            raise ValueError("symbol table links to a missing string table")
        strings_section = sections[section.link]
        if strings_section.offset > len(data) or strings_section.size > len(data) - strings_section.offset:
            raise ValueError("symbol string table exceeds the ELF file")
        strings = data[strings_section.offset:strings_section.offset + strings_section.size]
        count = section.size // SYMBOL.size
        _bounded_table(data, section.offset, count, SYMBOL.size, "symbol")
        for index in range(count):
            raw = SYMBOL.unpack_from(data, section.offset + index * SYMBOL.size)
            name_offset, _info, _other, shndx, value, size = raw
            if name_offset == 0:
                continue
            name = _cstring(strings, name_offset)
            if name in (START_SYMBOL, END_SYMBOL):
                if name in found:
                    raise ValueError(f"duplicate {name} symbol")
                found[name] = (value, size, shndx)
    return found, errors


def verify(data: bytes) -> dict[str, int | bool]:
    if len(data) < ELF_HEADER.size:
        raise ValueError("truncated ELF header")
    header = ELF_HEADER.unpack_from(data)
    ident, e_type, machine, version, _entry, phoff, shoff, _flags, ehsize, phentsize, phnum, shentsize, shnum, _shstrndx = header
    if ident[:4] != b"\x7fELF" or ident[4] != 2 or ident[5] != 1 or ident[6] != 1:
        raise ValueError("expected ELF64 little-endian version 1")
    if e_type != ET_EXEC or machine != EM_X86_64 or version != 1:
        raise ValueError("expected a static x86-64 ET_EXEC root-task ELF")
    if ehsize != ELF_HEADER.size or phentsize != PROGRAM_HEADER.size or shentsize != SECTION_HEADER.size:
        raise ValueError("unexpected ELF header/table entry size")
    if phnum == 0 or phnum > 256 or shnum == 0 or shnum > 4096:
        raise ValueError("unreasonable program/section header count")
    _bounded_table(data, phoff, phnum, phentsize, "program header")
    _bounded_table(data, shoff, shnum, shentsize, "section header")

    segments: list[Segment] = []
    for index in range(phnum):
        p_type, p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, _p_align = PROGRAM_HEADER.unpack_from(
            data, phoff + index * phentsize
        )
        if p_type != PT_LOAD:
            continue
        if p_filesz > p_memsz or p_offset > len(data) or p_filesz > len(data) - p_offset:
            raise ValueError(f"PT_LOAD {index} has an invalid file range")
        if p_memsz > (1 << 64) - p_vaddr or p_filesz > (1 << 64) - p_offset:
            raise ValueError(f"PT_LOAD {index} range overflows")
        segments.append(Segment(p_flags, p_offset, p_vaddr, p_paddr, p_filesz, p_memsz))
    if not segments:
        raise ValueError("root ELF contains no PT_LOAD segments")

    sections: list[Section] = []
    for index in range(shnum):
        fields = SECTION_HEADER.unpack_from(data, shoff + index * shentsize)
        section = Section(*fields)
        if section.kind != 8:  # SHT_NOBITS carries no file bytes
            if section.offset > len(data) or section.size > len(data) - section.offset:
                raise ValueError(f"section {index} exceeds the ELF file")
        sections.append(section)

    symbols, _ = _symbols(data, sections)
    if START_SYMBOL not in symbols or END_SYMBOL not in symbols:
        raise ValueError("root ELF is missing embedded-child boundary symbols")
    start, declared_size, start_section = symbols[START_SYMBOL]
    end, end_size, end_section = symbols[END_SYMBOL]
    if start == 0 or end <= start or declared_size != end - start:
        raise ValueError("embedded-child boundary symbols have inconsistent size")
    if end_size != 0:
        raise ValueError("embedded-child end symbol unexpectedly has nonzero size")
    if start_section >= len(sections) or end_section != start_section:
        raise ValueError("embedded-child symbols do not share one ELF section")

    section = sections[start_section]
    if (section.flags & SHF_ALLOC) == 0 or (section.flags & SHF_WRITE) != 0:
        raise ValueError("embedded-child input section is not allocated read-only data")
    if start < section.addr or end > section.addr + section.size:
        raise ValueError("embedded-child symbols escape their defining section")

    covering = [
        seg for seg in segments
        if (seg.flags & PF_R) != 0 and (seg.flags & PF_W) == 0
        and start >= seg.vaddr and end <= seg.vaddr + seg.filesz
    ]
    if len(covering) != 1:
        raise ValueError(
            f"embedded-child bytes must be covered by exactly one R/non-W PT_LOAD; found {len(covering)}"
        )
    owner = covering[0]
    file_start = owner.offset + (start - owner.vaddr)
    file_end = file_start + (end - start)
    physical_start = owner.paddr + (start - owner.vaddr)
    physical_end = physical_start + (end - start)

    for seg in segments:
        if (seg.flags & PF_W) == 0:
            continue
        virtual_overlap = start < seg.vaddr + seg.memsz and seg.vaddr < end
        file_overlap = file_start < seg.offset + seg.filesz and seg.offset < file_end
        segment_physical_start = seg.paddr
        segment_physical_end = seg.paddr + seg.memsz
        physical_overlap = (
            physical_start < segment_physical_end and
            segment_physical_start < physical_end
        )
        if virtual_overlap or file_overlap or physical_overlap:
            raise ValueError("embedded-child bytes have a writable PT_LOAD alias")

    return {
        "bytes": end - start,
        "start": start,
        "end": end,
        "pt_loads": len(segments),
        "owner_flags": owner.flags,
        "owner_executable": bool(owner.flags & PF_X),
        "writable_aliases": 0,
    }


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("root_elf", type=Path)
    args = parser.parse_args()
    try:
        result = verify(args.root_elf.read_bytes())
    except (OSError, ValueError, struct.error, UnicodeDecodeError) as exc:
        parser.error(str(exc))
    print(
        "HIOS_CHILD_PAYLOAD_IMMUTABLE_PASS "
        f"bytes={result['bytes']} start=0x{result['start']:x} "
        f"end=0x{result['end']:x} pt_loads={result['pt_loads']} "
        f"owner_flags={result['owner_flags']} "
        f"owner_executable={int(result['owner_executable'])} "
        f"writable_aliases={result['writable_aliases']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
