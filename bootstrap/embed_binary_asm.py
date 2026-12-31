#!/usr/bin/env python3
"""Generate an immutable ELF snapshot, its SHA-256 identity, and an assembler wrapper."""
from __future__ import annotations

import hashlib
import os
import sys
import tempfile
from pathlib import Path


def _write_snapshot_atomic(path: Path, image: bytes) -> None:
    """Publish exactly the byte sequence that was hashed, without a partial file."""
    path.parent.mkdir(parents=True, exist_ok=True)
    descriptor, temporary_name = tempfile.mkstemp(
        prefix=f".{path.name}.", suffix=".tmp", dir=path.parent
    )
    temporary_path = Path(temporary_name)
    try:
        with os.fdopen(descriptor, "wb") as output_file:
            output_file.write(image)
            output_file.flush()
            os.fsync(output_file.fileno())
        os.replace(temporary_path, path)
    finally:
        try:
            temporary_path.unlink()
        except FileNotFoundError:
            pass


def main() -> int:
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: embed_binary_asm.py INPUT_BINARY OUTPUT_ASM OUTPUT_IDENTITY_HEADER"
        )
    source = Path(sys.argv[1]).resolve()
    output = Path(sys.argv[2]).resolve()
    header_output = Path(sys.argv[3]).resolve()
    snapshot = output.with_suffix(".bin")

    if not source.is_file():
        raise SystemExit(f"input binary does not exist: {source}")
    if len({source, output, header_output, snapshot}) != 4:
        raise SystemExit("input, assembly, snapshot and identity header paths must be distinct")

    image = source.read_bytes()
    if not image:
        raise SystemExit("refusing to embed an empty binary")

    # Hash the in-memory bytes and atomically publish those exact same bytes.
    # The assembler includes only this immutable build output, never the source
    # ELF path, eliminating the digest-vs-.incbin time-of-check/time-of-use gap.
    digest = hashlib.sha256(image).digest()
    output.parent.mkdir(parents=True, exist_ok=True)
    header_output.parent.mkdir(parents=True, exist_ok=True)
    _write_snapshot_atomic(snapshot, image)

    escaped = str(snapshot).replace("\\", "\\\\").replace('"', '\\"')
    output.write_text(
        '.section .rodata.hios_child_payload,"a",@progbits\\n'
        '.balign 16\\n'
        '.global hios_child_payload_elf_start\\n'
        '.type hios_child_payload_elf_start,@object\\n'
        'hios_child_payload_elf_start:\\n'
        f'.incbin "{escaped}"\\n'
        '.global hios_child_payload_elf_end\\n'
        'hios_child_payload_elf_end:\\n'
        '.size hios_child_payload_elf_start, hios_child_payload_elf_end - hios_child_payload_elf_start\\n'
        '.section .note.GNU-stack,"",@progbits\\n',
        encoding="utf-8",
    )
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
        f"bytes={len(image)} sha256={digest.hex()} snapshot={snapshot} "
        f"header={header_output}"
    )
    print(f"HIOS_CHILD_ELF_BLOB_ASM source_bytes={len(image)} output={output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
