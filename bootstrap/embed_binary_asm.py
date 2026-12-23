#!/usr/bin/env python3
"""Generate an assembler .incbin wrapper for a binary embedded in the root task."""
from __future__ import annotations

import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 3:
        raise SystemExit("usage: embed_binary_asm.py INPUT_BINARY OUTPUT_ASM")
    source = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2]).resolve()
    if not source.is_file():
        raise SystemExit(f"input binary does not exist: {source}")
    if source.stat().st_size == 0:
        raise SystemExit("refusing to embed an empty binary")
    escaped = str(source).replace("\\", "\\\\").replace('"', '\\"')
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(
        '.section .rodata.hios_child_payload,"a",@progbits\n'
        '.balign 16\n'
        '.global hios_child_payload_elf_start\n'
        '.type hios_child_payload_elf_start,@object\n'
        'hios_child_payload_elf_start:\n'
        f'.incbin "{escaped}"\n'
        '.global hios_child_payload_elf_end\n'
        'hios_child_payload_elf_end:\n'
        '.size hios_child_payload_elf_start, hios_child_payload_elf_end - hios_child_payload_elf_start\n'
        '.section .note.GNU-stack,"",@progbits\n',
        encoding="utf-8",
    )
    print(f"HIOS_CHILD_ELF_BLOB_ASM source_bytes={source.stat().st_size} output={output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
