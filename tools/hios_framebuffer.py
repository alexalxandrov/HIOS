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
    PAGE_BYTES,
    MIN_UNTYPED_BITS,
    MAX_UNTYPED_BITS,
    BootInfoError,
    ExtraBootInfoChunk,
    UntypedDescriptor,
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



# The first-boot diagnostic paints only this bounded 5x7-pixel text window.
_BANNER_WIDTH: Final = 84
_BANNER_HEIGHT: Final = 7


def framebuffer_banner_mapping_bytes(
    framebuffer: X86FramebufferInfo,
) -> int | None:
    """Return the page-rounded physical span needed for the first banner.

    None means that the current root-task GOP writer cannot safely use the
    reported mode. This intentionally mirrors the bounded C mapping policy.
    """
    if (
        framebuffer.pixel_type != 1
        or framebuffer.bits_per_pixel != 32
        or framebuffer.width < _BANNER_WIDTH
        or framebuffer.height < _BANNER_HEIGHT
        or framebuffer.pitch_bytes < framebuffer.width * 4
        or framebuffer.pitch_bytes % 4 != 0
        or framebuffer.physical_address % PAGE_BYTES != 0
    ):
        return None

    required_bytes = (
        (_BANNER_HEIGHT - 1) * framebuffer.pitch_bytes
        + _BANNER_WIDTH * 4
    )
    mapped_bytes = (required_bytes + PAGE_BYTES - 1) & ~(PAGE_BYTES - 1)
    if (
        required_bytes <= 0
        or framebuffer.physical_address > _U64_LIMIT - mapped_bytes
    ):
        return None
    return mapped_bytes


@dataclass(frozen=True, slots=True)
class FramebufferUntypedCarvePlan:
    """A bounded sequence of prefix Untyped retypes before exact GOP frames.

    Each prefix object is created from the same initial device-Untyped cap.
    Retaining these child caps prevents the parent Untyped free index from
    resetting before the frame retype. The resulting frame objects are then
    created directly from that parent at the framebuffer's exact physical
    address; prefix caps are never delegated to a service.
    """

    descriptor_index: int
    physical_base: int
    framebuffer_address: int
    mapped_bytes: int
    prefix_size_bits: tuple[int, ...]

    @property
    def prefix_bytes(self) -> int:
        return sum(1 << bits for bits in self.prefix_size_bits)


def plan_framebuffer_untyped_carve(
    framebuffer: X86FramebufferInfo,
    descriptors: tuple[UntypedDescriptor, ...],
    *,
    max_steps: int = 128,
) -> FramebufferUntypedCarvePlan | None:
    """Plan an aligned Untyped prefix carve to the exact GOP page range.

    The pinned seL4 17.0.0 Untyped_Retype implementation starts at the
    capability base plus its free index, rounds that address up to the
    requested object's size, and advances the free index after a successful
    retype. This planner partitions [device_base, framebuffer_address) into
    power-of-two blocks that are each already aligned at the current cursor.
    Consequently, no hidden alignment gap is introduced and the next direct
    Frame retype begins at framebuffer_address.

    This is a pure metadata planner. It neither performs a retype nor proves
    that a live capability has a particular free index. It is intended for
    an initial BootInfo Untyped capability with no pre-existing children.
    """
    if isinstance(max_steps, bool) or not isinstance(max_steps, int) or max_steps < 0:
        raise ValueError("max_steps must be a non-negative integer")

    mapped_bytes = framebuffer_banner_mapping_bytes(framebuffer)
    if mapped_bytes is None:
        return None

    target = framebuffer.physical_address
    address_limit = _U64_LIMIT
    if target > address_limit - mapped_bytes:
        return None
    target_end = target + mapped_bytes

    candidates: list[FramebufferUntypedCarvePlan] = []
    for index, descriptor in enumerate(descriptors):
        if not descriptor.is_device:
            continue
        base = descriptor.physical_base
        bits = descriptor.size_bits
        if (
            isinstance(base, bool)
            or not isinstance(base, int)
            or isinstance(bits, bool)
            or not isinstance(bits, int)
            or not MIN_UNTYPED_BITS <= bits <= MAX_UNTYPED_BITS
            or base < 0
            or base >= address_limit
        ):
            continue

        region_bytes = 1 << bits
        if base % region_bytes or base > address_limit - region_bytes:
            continue
        region_end = base + region_bytes
        if target < base or target_end > region_end:
            continue

        cursor = base
        prefix: list[int] = []
        valid = True
        while cursor < target:
            remaining = target - cursor
            remaining_bits = remaining.bit_length() - 1
            alignment_bits = (
                MAX_UNTYPED_BITS
                if cursor == 0
                else (cursor & -cursor).bit_length() - 1
            )
            object_bits = min(remaining_bits, alignment_bits, bits)
            if object_bits < MIN_UNTYPED_BITS or len(prefix) >= max_steps:
                valid = False
                break

            object_bytes = 1 << object_bits
            if cursor % object_bytes or object_bytes > remaining:
                valid = False
                break
            prefix.append(object_bits)
            cursor += object_bytes

        if not valid or cursor != target:
            continue
        candidates.append(FramebufferUntypedCarvePlan(
            descriptor_index=index,
            physical_base=base,
            framebuffer_address=target,
            mapped_bytes=mapped_bytes,
            prefix_size_bits=tuple(prefix),
        ))

    if not candidates:
        return None
    # Prefer the least number of intermediate caps, then the smallest source
    # region. This is deterministic even if malformed input contains overlap.
    return min(
        candidates,
        key=lambda plan: (
            len(plan.prefix_size_bits),
            descriptors[plan.descriptor_index].size_bits,
            plan.physical_base,
            plan.descriptor_index,
        ),
    )


def select_framebuffer_untyped_descriptor_index(
    framebuffer: X86FramebufferInfo,
    descriptors: tuple[UntypedDescriptor, ...],
) -> int | None:
    """Return the selected device descriptor when a safe carve can be planned."""
    plan = plan_framebuffer_untyped_carve(framebuffer, descriptors)
    return None if plan is None else plan.descriptor_index
