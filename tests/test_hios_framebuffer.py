#!/usr/bin/env python3
"""Tests for Multiboot2 framebuffer request and seL4 BootInfo parsing."""
from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.hios_bootinfo import (
    BOOTINFO_ID_X86_FRAMEBUFFER,
    BootInfoError,
    ExtraBootInfoChunk,
    parse_bootinfo,
    UntypedDescriptor,
)
from tools.hios_framebuffer import (
    X86FramebufferInfo,
    framebuffer_banner_mapping_bytes,
    parse_x86_framebuffer_chunk,
    plan_framebuffer_untyped_carve,
    select_framebuffer_untyped_descriptor_index,
)
from tools.verify_multiboot2_framebuffer_header import (
    HeaderError,
    verify_multiboot2_framebuffer_header,
)

PAGE_BYTES = 4096
MB2_MAGIC = 0xE85250D6


def make_framebuffer_payload(
    *, address: int = 0xE0000000, pitch: int = 7680,
    width: int = 1920, height: int = 1080, bpp: int = 32,
    pixel_type: int = 1,
) -> bytes:
    return struct.pack("<QIIIBB", address, pitch, width, height, bpp, pixel_type)


def make_bootinfo_with_extra(extra: bytes) -> tuple[bytearray, bytes]:
    frame = bytearray(PAGE_BYTES)
    struct.pack_into("<QQQQQ", frame, 0, len(extra), 0, 1, 0, 0x200000)
    regions = {
        "empty": (60, 1 << 12),
        "shared_frames": (0, 0),
        "user_image_frames": (20, 24),
        "user_image_paging": (24, 28),
        "io_space_caps": (0, 0),
        "extra_bi_pages": (16, 17),
    }
    offsets = {
        "empty": 40, "shared_frames": 56, "user_image_frames": 72,
        "user_image_paging": 88, "io_space_caps": 104, "extra_bi_pages": 120,
    }
    for name, (start, end) in regions.items():
        struct.pack_into("<QQ", frame, offsets[name], start, end)
    struct.pack_into("<Q", frame, 136, 12)
    struct.pack_into("<Q", frame, 144, 0)
    struct.pack_into("<QQ", frame, 152, 28, 28)
    return frame, extra


def make_mb2_kernel_header(*, framebuffer_flags: int = 0, corrupt_checksum: bool = False) -> bytes:
    framebuffer_tag = struct.pack("<HHI", 5, framebuffer_flags, 20) + struct.pack("<III", 0, 0, 0)
    framebuffer_tag += b"\x00" * 4  # next header tag starts on an 8-byte boundary
    end_tag = struct.pack("<HHI", 0, 0, 8)
    header_length = 16 + len(framebuffer_tag) + len(end_tag)
    checksum = (-(MB2_MAGIC + header_length)) & 0xFFFFFFFF
    if corrupt_checksum:
        checksum ^= 1
    header = struct.pack("<IIII", MB2_MAGIC, 0, header_length, checksum)
    return b"\x00" * 64 + header + framebuffer_tag + end_tag


class Multiboot2FramebufferHeaderTests(unittest.TestCase):
    def test_required_zero_mode_framebuffer_request_is_accepted(self) -> None:
        offset, length = verify_multiboot2_framebuffer_header(make_mb2_kernel_header())
        self.assertEqual(offset, 64)
        self.assertEqual(length, 48)

    def test_optional_framebuffer_request_is_rejected(self) -> None:
        with self.assertRaisesRegex(HeaderError, "mandatory"):
            verify_multiboot2_framebuffer_header(make_mb2_kernel_header(framebuffer_flags=1))

    def test_bad_multiboot2_checksum_is_rejected(self) -> None:
        with self.assertRaisesRegex(HeaderError, "checksum"):
            verify_multiboot2_framebuffer_header(make_mb2_kernel_header(corrupt_checksum=True))

    def test_missing_framebuffer_request_is_rejected(self) -> None:
        header_length = 24
        checksum = (-(MB2_MAGIC + header_length)) & 0xFFFFFFFF
        header = struct.pack("<IIII", MB2_MAGIC, 0, header_length, checksum)
        return_blob = b"\x00" * 64 + header + struct.pack("<HHI", 0, 0, 8)
        with self.assertRaisesRegex(HeaderError, "framebuffer request"):
            verify_multiboot2_framebuffer_header(return_blob)


class X86FramebufferBootInfoTests(unittest.TestCase):
    def test_bootinfo_extra_chunk_decodes_1920x1080x32(self) -> None:
        payload = make_framebuffer_payload()
        extra = struct.pack("<QQ", BOOTINFO_ID_X86_FRAMEBUFFER, 16 + len(payload)) + payload
        frame, supplied_extra = make_bootinfo_with_extra(extra)
        info = parse_bootinfo(frame, supplied_extra)
        framebuffer = parse_x86_framebuffer_chunk(info.extra_chunks[0])
        self.assertEqual(framebuffer.width, 1920)
        self.assertEqual(framebuffer.height, 1080)
        self.assertEqual(framebuffer.bits_per_pixel, 32)
        self.assertEqual(framebuffer.pitch_bytes, 7680)
        self.assertEqual(framebuffer.byte_length, 8_294_400)
        self.assertEqual(framebuffer.physical_address, 0xE0000000)
        self.assertEqual(framebuffer.physical_end, 0xE07E9000)

    def test_wrong_chunk_id_is_rejected(self) -> None:
        chunk = ExtraBootInfoChunk(2, 16 + 22, make_framebuffer_payload())
        with self.assertRaisesRegex(BootInfoError, "non-framebuffer"):
            parse_x86_framebuffer_chunk(chunk)

    def test_payload_size_must_match_pinned_kernel_structure(self) -> None:
        chunk = ExtraBootInfoChunk(BOOTINFO_ID_X86_FRAMEBUFFER, 16 + 21, b"\x00" * 21)
        with self.assertRaisesRegex(BootInfoError, "exactly 22"):
            parse_x86_framebuffer_chunk(chunk)

    def test_zero_address_and_dimensions_are_rejected(self) -> None:
        for payload in (
            make_framebuffer_payload(address=0),
            make_framebuffer_payload(width=0),
            make_framebuffer_payload(height=0),
        ):
            chunk = ExtraBootInfoChunk(BOOTINFO_ID_X86_FRAMEBUFFER, 38, payload)
            with self.assertRaises(BootInfoError):
                parse_x86_framebuffer_chunk(chunk)

    def test_pitch_must_cover_a_complete_pixel_row(self) -> None:
        chunk = ExtraBootInfoChunk(
            BOOTINFO_ID_X86_FRAMEBUFFER, 38,
            make_framebuffer_payload(pitch=7679),
        )
        with self.assertRaisesRegex(BootInfoError, "smaller than one pixel row"):
            parse_x86_framebuffer_chunk(chunk)

    def test_physical_range_overflow_is_rejected(self) -> None:
        chunk = ExtraBootInfoChunk(
            BOOTINFO_ID_X86_FRAMEBUFFER, 38,
            make_framebuffer_payload(address=(1 << 64) - 4096, pitch=7680),
        )
        with self.assertRaisesRegex(BootInfoError, "wraps"):
            parse_x86_framebuffer_chunk(chunk)

    def test_unknown_pixel_layout_is_rejected(self) -> None:
        chunk = ExtraBootInfoChunk(
            BOOTINFO_ID_X86_FRAMEBUFFER, 38,
            make_framebuffer_payload(pixel_type=3),
        )
        with self.assertRaisesRegex(BootInfoError, "pixel type"):
            parse_x86_framebuffer_chunk(chunk)



class FramebufferUntypedSelectionTests(unittest.TestCase):
    def setUp(self) -> None:
        self.framebuffer = X86FramebufferInfo(
            physical_address=0xE0000000,
            pitch_bytes=7680,
            width=1920,
            height=1080,
            bits_per_pixel=32,
            pixel_type=1,
        )

    def test_exact_device_untyped_base_needs_no_prefix_carve(self) -> None:
        descriptors = (
            UntypedDescriptor(0x01000000, 20, False),
            UntypedDescriptor(0xE0000000, 16, True),
        )
        plan = plan_framebuffer_untyped_carve(self.framebuffer, descriptors)
        self.assertIsNotNone(plan)
        assert plan is not None
        self.assertEqual(plan.descriptor_index, 1)
        self.assertEqual(plan.prefix_size_bits, ())
        self.assertEqual(plan.prefix_bytes, 0)
        self.assertEqual(
            framebuffer_banner_mapping_bytes(self.framebuffer),
            12 * PAGE_BYTES,
        )

    def test_containing_device_untyped_gets_exact_aligned_prefix_carve(self) -> None:
        # [0xC0000000, 0x100000000) contains the framebuffer. The first
        # child Untyped consumes [0xC0000000, 0xE0000000), then the parent
        # can create frame caps beginning exactly at 0xE0000000.
        descriptors = (UntypedDescriptor(0xC0000000, 30, True),)
        plan = plan_framebuffer_untyped_carve(self.framebuffer, descriptors)
        self.assertIsNotNone(plan)
        assert plan is not None
        self.assertEqual(plan.descriptor_index, 0)
        self.assertEqual(plan.prefix_size_bits, (29,))
        self.assertEqual(plan.prefix_bytes, 0x20000000)
        self.assertEqual(
            select_framebuffer_untyped_descriptor_index(self.framebuffer, descriptors),
            0,
        )

    def test_prefix_carve_can_advance_by_one_page_inside_a_small_device_region(self) -> None:
        # A 64-KiB device Untyped begins at 0xDFFF0000; the framebuffer
        # starts one 4-KiB page into it and the complete banner still fits.
        framebuffer = X86FramebufferInfo(
            physical_address=0xDFFF1000,
            pitch_bytes=7680,
            width=1920,
            height=1080,
            bits_per_pixel=32,
            pixel_type=1,
        )
        descriptors = (UntypedDescriptor(0xDFFF0000, 16, True),)
        plan = plan_framebuffer_untyped_carve(framebuffer, descriptors)
        self.assertIsNotNone(plan)
        assert plan is not None
        self.assertEqual(plan.prefix_size_bits, (12,))
        self.assertEqual(plan.prefix_bytes, PAGE_BYTES)

    def test_prefix_carve_can_require_multiple_aligned_blocks(self) -> None:
        framebuffer = X86FramebufferInfo(
            physical_address=0xE1000000,
            pitch_bytes=7680,
            width=1920,
            height=1080,
            bits_per_pixel=32,
            pixel_type=1,
        )
        descriptors = (UntypedDescriptor(0xC0000000, 30, True),)
        plan = plan_framebuffer_untyped_carve(framebuffer, descriptors)
        self.assertIsNotNone(plan)
        assert plan is not None
        self.assertEqual(plan.prefix_size_bits, (29, 24))
        self.assertEqual(plan.prefix_bytes, framebuffer.physical_address - 0xC0000000)

    def test_prefix_retypes_have_no_alignment_gaps_and_end_at_framebuffer(self) -> None:
        source_base = 0xC0000000
        descriptor = UntypedDescriptor(source_base, 30, True)
        offsets = (
            0,
            0x20000000,
            0x21000000,
            0x30000000,
            0x3FFF0000,
        )
        for offset in offsets:
            with self.subTest(offset=hex(offset)):
                framebuffer = X86FramebufferInfo(
                    physical_address=source_base + offset,
                    pitch_bytes=7680,
                    width=1920,
                    height=1080,
                    bits_per_pixel=32,
                    pixel_type=1,
                )
                plan = plan_framebuffer_untyped_carve(framebuffer, (descriptor,))
                self.assertIsNotNone(plan)
                assert plan is not None
                cursor = source_base
                for size_bits in plan.prefix_size_bits:
                    block_bytes = 1 << size_bits
                    # This mirrors the pinned kernel alignUp(freeRef, objectSize).
                    aligned_cursor = (cursor + block_bytes - 1) & ~(block_bytes - 1)
                    self.assertEqual(aligned_cursor, cursor)
                    cursor = aligned_cursor + block_bytes
                self.assertEqual(cursor, framebuffer.physical_address)
                page_aligned_frame_start = (
                    cursor + PAGE_BYTES - 1
                ) & ~(PAGE_BYTES - 1)
                self.assertEqual(page_aligned_frame_start, framebuffer.physical_address)
                self.assertEqual(plan.prefix_bytes, offset)

    def test_prefix_carve_respects_step_limit(self) -> None:
        framebuffer = X86FramebufferInfo(
            physical_address=0xE1000000,
            pitch_bytes=7680,
            width=1920,
            height=1080,
            bits_per_pixel=32,
            pixel_type=1,
        )
        descriptors = (UntypedDescriptor(0xC0000000, 30, True),)
        self.assertIsNone(
            plan_framebuffer_untyped_carve(framebuffer, descriptors, max_steps=1)
        )
        with self.assertRaises(ValueError):
            plan_framebuffer_untyped_carve(framebuffer, descriptors, max_steps=-1)

    def test_device_untyped_must_cover_the_entire_mapping(self) -> None:
        # The descriptor ends exactly at the framebuffer base, so it cannot
        # back even the first page of the banner mapping.
        descriptors = (UntypedDescriptor(0xC0000000, 29, True),)
        self.assertIsNone(plan_framebuffer_untyped_carve(self.framebuffer, descriptors))

    def test_unaligned_device_descriptor_is_rejected(self) -> None:
        descriptors = (UntypedDescriptor(0xC0001000, 30, True),)
        self.assertIsNone(plan_framebuffer_untyped_carve(self.framebuffer, descriptors))

    def test_non_device_untyped_is_rejected(self) -> None:
        descriptors = (UntypedDescriptor(0xE0000000, 16, False),)
        self.assertIsNone(
            select_framebuffer_untyped_descriptor_index(
                self.framebuffer, descriptors
            )
        )

    def test_exact_base_but_insufficient_region_is_rejected(self) -> None:
        descriptors = (UntypedDescriptor(0xE0000000, 15, True),)
        self.assertIsNone(
            select_framebuffer_untyped_descriptor_index(
                self.framebuffer, descriptors
            )
        )

    def test_unaligned_framebuffer_base_is_rejected(self) -> None:
        framebuffer = X86FramebufferInfo(
            physical_address=0xE0000100,
            pitch_bytes=7680,
            width=1920,
            height=1080,
            bits_per_pixel=32,
            pixel_type=1,
        )
        self.assertIsNone(framebuffer_banner_mapping_bytes(framebuffer))
        self.assertIsNone(
            select_framebuffer_untyped_descriptor_index(
                framebuffer, (UntypedDescriptor(0xE0000000, 16, True),)
            )
        )

    def test_unsupported_mode_is_not_mapped(self) -> None:
        framebuffer = X86FramebufferInfo(
            physical_address=0xE0000000,
            pitch_bytes=7680,
            width=1920,
            height=1080,
            bits_per_pixel=24,
            pixel_type=1,
        )
        self.assertIsNone(framebuffer_banner_mapping_bytes(framebuffer))


if __name__ == "__main__":
    unittest.main()
