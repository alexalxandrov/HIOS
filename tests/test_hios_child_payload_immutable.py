"""Host tests for immutable embedded-child ELF backing verification."""
from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tools.verify_hios_child_payload_immutability import verify

EHDR = struct.Struct("<16sHHIQQQIHHHHHH")
PHDR = struct.Struct("<IIQQQQQQ")
SHDR = struct.Struct("<IIQQQQIIQQ")
SYM = struct.Struct("<IBBHQQ")

START = "hios_child_payload_elf_start"
END = "hios_child_payload_elf_end"


def build_elf(*, owner_flags: int = 5, writable_alias: bool = False) -> bytes:
    """Build a minimal ELF64 with a child blob and a small symbol table."""
    payload_offset = 0x200
    payload_vaddr = 0x400200
    payload_bytes = b"CHILDIMG"
    payload_size = len(payload_bytes)
    start_value = payload_vaddr
    end_value = payload_vaddr + payload_size

    strtab = b"\0" + START.encode() + b"\0" + END.encode() + b"\0"
    start_name = 1
    end_name = 1 + len(START) + 1
    symtab = (
        b"\0" * SYM.size
        + SYM.pack(start_name, 0x10, 0, 1, start_value, payload_size)
        + SYM.pack(end_name, 0x10, 0, 1, end_value, 0)
    )
    shstrtab = b"\0.text\0.symtab\0.strtab\0.shstrtab\0"
    sh_text = shstrtab.index(b".text")
    sh_symtab = shstrtab.index(b".symtab")
    sh_strtab = shstrtab.index(b".strtab")
    sh_shstrtab = shstrtab.index(b".shstrtab")

    symtab_offset = 0x300
    strtab_offset = symtab_offset + len(symtab)
    shstrtab_offset = strtab_offset + len(strtab)
    phoff = EHDR.size
    phnum = 2 if writable_alias else 1
    shoff = 0x500
    shnum = 5
    total_size = max(shoff + shnum * SHDR.size,
                     shstrtab_offset + len(shstrtab), payload_offset + payload_size)
    data = bytearray(total_size)

    ident = b"\x7fELF" + bytes([2, 1, 1]) + b"\0" * 9
    data[:EHDR.size] = EHDR.pack(
        ident, 2, 62, 1, start_value, phoff, shoff, 0,
        EHDR.size, PHDR.size, phnum, SHDR.size, shnum, 0
    )
    PHDR.pack_into(
        data, phoff, 1, owner_flags, payload_offset, payload_vaddr,
        payload_vaddr, payload_size, payload_size, 0x1000
    )
    if writable_alias:
        # A second writable mapping aliases the same file bytes at another VA.
        PHDR.pack_into(
            data, phoff + PHDR.size, 1, 6, payload_offset,
            0x500200, payload_vaddr, payload_size, payload_size, 0x1000
        )

    data[payload_offset:payload_offset + payload_size] = payload_bytes
    data[symtab_offset:symtab_offset + len(symtab)] = symtab
    data[strtab_offset:strtab_offset + len(strtab)] = strtab
    data[shstrtab_offset:shstrtab_offset + len(shstrtab)] = shstrtab

    sections = [
        SHDR.pack(0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        SHDR.pack(sh_text, 1, 0x6, payload_vaddr, payload_offset,
                  payload_size, 0, 0, 16, 0),
        SHDR.pack(sh_symtab, 2, 0, 0, symtab_offset, len(symtab),
                  3, 1, 8, SYM.size),
        SHDR.pack(sh_strtab, 3, 0, 0, strtab_offset, len(strtab),
                  0, 0, 1, 0),
        SHDR.pack(sh_shstrtab, 3, 0, 0, shstrtab_offset, len(shstrtab),
                  0, 0, 1, 0),
    ]
    for index, section in enumerate(sections):
        data[shoff + index * SHDR.size:shoff + (index + 1) * SHDR.size] = section
    return bytes(data)


class ChildPayloadImmutableTests(unittest.TestCase):
    def test_accepts_read_execute_non_writable_payload(self) -> None:
        result = verify(build_elf())
        self.assertEqual(result["bytes"], len(b"CHILDIMG"))
        self.assertEqual(result["writable_aliases"], 0)
        self.assertTrue(result["owner_executable"])

    def test_rejects_writable_owner_mapping(self) -> None:
        with self.assertRaisesRegex(ValueError, "exactly one R/non-W PT_LOAD"):
            verify(build_elf(owner_flags=6))

    def test_rejects_writable_alias_by_file_offset(self) -> None:
        with self.assertRaisesRegex(ValueError, "writable PT_LOAD alias"):
            verify(build_elf(writable_alias=True))

    def test_rejects_truncated_elf(self) -> None:
        with self.assertRaisesRegex(ValueError, "truncated ELF header"):
            verify(b"ELF")


if __name__ == "__main__":
    unittest.main()
