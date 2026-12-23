#!/usr/bin/env python3
"""Strict decoder for the framebuffer metadata copied into seL4 17.0.0 X64 BootInfo.

The pinned kernel copies the 22-byte common Multiboot2 framebuffer prefix
(address, pitch, width, height, bpp, type). It does not preserve the optional
RGB channel-mask fields. This module validates metadata only; it does not map
or write physical memory and is not a display driver.
"""
from __future__ import annotations

from dataclasses import dataclass
import struct
from typing import Final

from tools.hios_bootinfo import (
    BOOTINFO_ID_X86_FRAMEBUFFER,
    BootInfoError,
    ExtraBootInfoChunk,
)

_FRAMEBUFFER_INFO: Final = struct.Struct("<QIIIBB")
_U64_LIMIT: Final = 1 << 64
_SUPPORTED_BPP: Final = frozenset({8, 15, 16, 24, 32})
_SUPPORTED_TYPES: Final = frozenset({0, 1, 2})


@dataclass(frozen=True, slots=True)
class X86FramebufferInfo:
    """Validated Multiboot2 framebuffer metadata; address is physical."""

    physical_address: int
    pitch_bytes: int
    width: int
    height: int
    bits_per_pixel: int
    pixel_type: int

    @property
    def byte_length(self) -> int:
        return self.pitch_bytes * self.height

    @property
    def physical_end(self) -> int:
        return self.physical_address + self.byte_length


def parse_x86_framebuffer_chunk(chunk: ExtraBootInfoChunk) -> X86FramebufferInfo:
    """Decode the exact framebuffer payload emitted by the pinned seL4 kernel."""
    if chunk.chunk_id != BOOTINFO_ID_X86_FRAMEBUFFER:
        raise BootInfoError("framebuffer parser received a non-framebuffer chunk")

    payload = memoryview(chunk.payload).cast("B")
    if len(payload) != _FRAMEBUFFER_INFO.size:
        raise BootInfoError(
            f"x86 framebuffer payload must be exactly {_FRAMEBUFFER_INFO.size} bytes"
        )

    address, pitch, width, height, bpp, pixel_type = _FRAMEBUFFER_INFO.unpack(payload)
    if address == 0:
        raise BootInfoError("x86 framebuffer physical address is null")
    if width == 0 or height == 0:
        raise BootInfoError("x86 framebuffer dimensions must be non-zero")
    if bpp not in _SUPPORTED_BPP:
        raise BootInfoError("x86 framebuffer bits-per-pixel is unsupported")
    if pixel_type not in _SUPPORTED_TYPES:
        raise BootInfoError("x86 framebuffer pixel type is unsupported")
    if pitch == 0:
        raise BootInfoError("x86 framebuffer pitch is zero")

    minimum_pitch = (width * bpp + 7) // 8
    if pitch < minimum_pitch:
        raise BootInfoError("x86 framebuffer pitch is smaller than one pixel row")

    byte_length = pitch * height
    if byte_length == 0 or byte_length >= _U64_LIMIT:
        raise BootInfoError("x86 framebuffer byte length overflows 64-bit bounds")
    if address > _U64_LIMIT - byte_length:
        raise BootInfoError("x86 framebuffer physical range wraps the 64-bit address space")

    return X86FramebufferInfo(
        physical_address=address,
        pitch_bytes=pitch,
        width=width,
        height=height,
        bits_per_pixel=bpp,
        pixel_type=pixel_type,
    )
