#!/usr/bin/env python3
"""Generate an assembler .incbin wrapper for a binary embedded in the root task."""
from __future__ import annotations

import hashlib
import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: embed_binary_asm.py INPUT_BINARY OUTPUT_ASM OUTPUT_IDENTITY_HEADER"
        )
    source = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2]).resolve()
    header_output = Path(sys.argv[3]).resolve()
    if not source.is_file():
        raise SystemExit(f"input binary does not exist: {source}")
    image = source.read_bytes()
    if not image:
        raise SystemExit("refusing to embed an empty binary")
    digest = hashlib.sha256(image).digest()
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
    header_output.parent.mkdir(parents=True, exist_ok=True)
    digest_values = ", ".join(f"0x{byte:02x}u" for byte in digest)
    header_output.write_text(
        "#ifndef HIOS_CHILD_PAYLOAD_IDENTITY_H\\n"
        "#define HIOS_CHILD_PAYLOAD_IDENTITY_H\\n"
        "#include <stdint.h>\\n"
        "static const uint8_t hios_child_payload_sha256[32] = { "
        + digest_values
        + " };\\n"
        "#endif\\n",
        encoding="utf-8",
    )
    print(
        "HIOS_CHILD_ELF_IDENTITY "
        f"bytes={len(image)} sha256={digest.hex()} header={header_output}"
    )
    print(f"HIOS_CHILD_ELF_BLOB_ASM source_bytes={len(image)} output={output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
