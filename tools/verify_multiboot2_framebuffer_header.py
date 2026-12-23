#!/usr/bin/env python3
"""Verify a required Multiboot2 framebuffer request in an x86 ELF kernel."""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
from typing import Final

MULTIBOOT2_HEADER_MAGIC: Final = 0xE85250D6
MULTIBOOT2_HEADER_SEARCH_BYTES: Final = 32768
MULTIBOOT2_TAG_FRAMEBUFFER: Final = 5
MULTIBOOT2_TAG_END: Final = 0
_HEADER = struct.Struct("<IIII")
_TAG = struct.Struct("<HHI")
_U32_MASK = (1 << 32) - 1


class HeaderError(ValueError):
    """The kernel does not contain the required valid Multiboot2 header."""


def verify_multiboot2_framebuffer_header(blob: bytes) -> tuple[int, int]:
    """Return (header file offset, header length) after strict validation."""
    search_end = min(len(blob), MULTIBOOT2_HEADER_SEARCH_BYTES)
    header_offset = None
    for offset in range(0, max(0, search_end - _HEADER.size + 1), 8):
        if struct.unpack_from("<I", blob, offset)[0] == MULTIBOOT2_HEADER_MAGIC:
            header_offset = offset
            break
    if header_offset is None:
        raise HeaderError("Multiboot2 header magic not found in the first 32 KiB")

    magic, architecture, header_length, checksum = _HEADER.unpack_from(blob, header_offset)
    if magic != MULTIBOOT2_HEADER_MAGIC or architecture != 0:
        raise HeaderError("Multiboot2 header magic or architecture is invalid")
    if header_length < _HEADER.size or header_offset + header_length > search_end:
        raise HeaderError("Multiboot2 header length is outside the first 32 KiB")
    if (magic + architecture + header_length + checksum) & _U32_MASK:
        raise HeaderError("Multiboot2 header checksum is invalid")

    offset = header_offset + _HEADER.size
    limit = header_offset + header_length
    framebuffer_requests = 0
    found_end = False

    while offset < limit:
        if limit - offset < _TAG.size:
            raise HeaderError("truncated Multiboot2 header tag")
        tag_type, flags, tag_size = _TAG.unpack_from(blob, offset)
        if tag_size < _TAG.size or offset + tag_size > limit:
            raise HeaderError("invalid Multiboot2 header tag size")

        if tag_type == MULTIBOOT2_TAG_END:
            if tag_size != _TAG.size or flags != 0:
                raise HeaderError("invalid Multiboot2 end tag")
            found_end = True
            offset += tag_size
            if offset != limit:
                raise HeaderError("bytes follow the Multiboot2 end tag")
            break

        if tag_type == MULTIBOOT2_TAG_FRAMEBUFFER:
            if tag_size != 20:
                raise HeaderError("framebuffer request tag must be exactly 20 bytes")
            if flags != 0:
                raise HeaderError("framebuffer request must be mandatory (flags=0)")
            width, height, depth = struct.unpack_from("<III", blob, offset + _TAG.size)
            if width != 0 or height != 0 or depth != 0:
                raise HeaderError("framebuffer request must leave mode selection to the loader")
            framebuffer_requests += 1

        offset += (tag_size + 7) & ~7

    if not found_end:
        raise HeaderError("Multiboot2 end tag is missing")
    if framebuffer_requests != 1:
        raise HeaderError(
            f"expected exactly one mandatory framebuffer request, found {framebuffer_requests}"
        )
    return header_offset, header_length


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("kernel", type=Path)
    args = parser.parse_args()
    blob = args.kernel.read_bytes()
    offset, length = verify_multiboot2_framebuffer_header(blob)
    print(
        "HIOS_MULTIBOOT2_FRAMEBUFFER_HEADER_READY "
        f"file_offset=0x{offset:x} header_length={length} "
        "tag=5 flags=0 width=0 height=0 depth=0 required=1"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
