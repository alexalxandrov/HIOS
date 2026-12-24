#!/usr/bin/env python3
"""Host-side negative and boundary tests for the HIOS seL4 BootInfo decoder."""
from __future__ import annotations

import random
import struct
from dataclasses import replace
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.hios_bootinfo import (
    BOOTINFO_ID_X86_TSC_FREQ,
    BOOTINFO_UNTYPED_LIST_OFFSET,
    DEFAULT_MAX_UNTYPED_CAPS,
    SEL4_MULTIBOOT_MAX_MMAP_ENTRIES,
    X86_MMAP_ENTRY_BYTES,
    X86_MMAP_ENTRY_SIZE_FIELD,
    X86_MMAP_ARRAY_BYTES,
    BootInfoError,
    BootInfoProfile,
    ExtraBootInfoChunk,
    SlotRegion,
    UntypedDescriptor,
    parse_bootinfo,
    parse_x86_memory_map_chunk,
)

from tools.hios_untyped_inventory import (
    UntypedRecord,
    build_untyped_inventory,
    rank_ram_candidates,
)

PAGE_BYTES = 4096


def make_fixture(*, extra_chunks: bytes = b"", extra_len: int | None = None,
                 untyped_descs: list[tuple[int, int, int]] | None = None,
                 cnode_bits: int = 12) -> tuple[bytearray, bytes]:
    descriptors = untyped_descs if untyped_descs is not None else [(0x01000000, 20, 0)]
    frame = bytearray(PAGE_BYTES)
    if extra_len is None:
        extra_len = len(extra_chunks)
    struct.pack_into("<QQQQQ", frame, 0, extra_len, 0, 1, (1 << 64) - 1, 0x200000)
    regions = {
        "empty": (60, 1 << cnode_bits),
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
    struct.pack_into("<Q", frame, 136, cnode_bits)
    struct.pack_into("<Q", frame, 144, 0)
    struct.pack_into("<QQ", frame, 152, 28, 28 + len(descriptors))
    offset = BOOTINFO_UNTYPED_LIST_OFFSET
    for paddr, size_bits, is_device in descriptors:
        struct.pack_into("<QBB6s", frame, offset, paddr, size_bits, is_device, b"\x00" * 6)
        offset += 16
    return frame, extra_chunks


def make_mmap_chunk(entries: list[tuple[int, int, int, int]]) -> bytes:
    records = b"".join(struct.pack("<IQQI", size, base, length, kind)
                       for size, base, length, kind in entries)
    payload = struct.pack("<I", len(records)) + records
    payload += b"\x00" * (X86_MMAP_ARRAY_BYTES - len(records))
    # seL4 embeds the fixed mmap struct in a naturally aligned x86_64 struct;
    # allow its tail padding after the fixed 50-entry array.
    payload += b"\x00" * 4
    chunk_length = 16 + len(payload)
    return struct.pack("<QQ", 2, chunk_length) + payload


class BootInfoParserTests(unittest.TestCase):
    def test_valid_frame_and_tsc_chunk(self) -> None:
        chunk = struct.pack("<QQI", BOOTINFO_ID_X86_TSC_FREQ, 20, 2400)
        frame, extra = make_fixture(extra_chunks=chunk)
        info = parse_bootinfo(frame, extra)
        self.assertEqual(info.node_id, 0)
        self.assertEqual(info.num_nodes, 1)
        self.assertEqual(info.init_thread_cnode_size_bits, 12)
        self.assertEqual(info.region("untyped").count, 1)
        self.assertFalse(info.untyped_descriptors[0].is_device)
        self.assertEqual(info.extra_chunks[0].payload, struct.pack("<I", 2400))

    def test_padding_after_extra_len_is_ignored(self) -> None:
        chunk = struct.pack("<QQI", BOOTINFO_ID_X86_TSC_FREQ, 20, 1000)
        frame, _ = make_fixture(extra_chunks=chunk)
        info = parse_bootinfo(frame, chunk + b"\xAA" * (PAGE_BYTES - len(chunk)))
        self.assertEqual(len(info.extra_chunks), 1)

    def test_wrong_frame_size_is_rejected(self) -> None:
        frame, extra = make_fixture()
        with self.assertRaisesRegex(BootInfoError, "exactly 4096"):
            parse_bootinfo(frame[:-1], extra)

    def test_node_id_and_count_are_checked(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<Q", frame, 8, 1)
        with self.assertRaisesRegex(BootInfoError, "nodeID/numNodes"):
            parse_bootinfo(frame, extra)

    def test_ipc_buffer_alignment_is_checked(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<Q", frame, 32, 0x200001)
        with self.assertRaisesRegex(BootInfoError, "IPC buffer"):
            parse_bootinfo(frame, extra)

    def test_cnode_radix_limits_are_checked(self) -> None:
        frame, extra = make_fixture(cnode_bits=6)
        with self.assertRaisesRegex(BootInfoError, "CNode size bits"):
            parse_bootinfo(frame, extra)

    def test_expected_cnode_radix_can_be_pinned(self) -> None:
        frame, extra = make_fixture(cnode_bits=12)
        with self.assertRaisesRegex(BootInfoError, "expected build value"):
            parse_bootinfo(frame, extra, expected_cnode_size_bits=11)

    def test_slot_region_out_of_bounds_is_rejected(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<QQ", frame, 120, 16, 5000)
        with self.assertRaisesRegex(BootInfoError, "extra_bi_pages.*exceeds"):
            parse_bootinfo(frame, extra)

    def test_overlapping_slot_regions_are_rejected(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<QQ", frame, 88, 23, 29)
        with self.assertRaisesRegex(BootInfoError, "slot regions overlap"):
            parse_bootinfo(frame, extra)

    def test_variable_region_cannot_overlap_fixed_initial_slots(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<QQ", frame, 120, 10, 11)
        with self.assertRaisesRegex(BootInfoError, "fixed initial"):
            parse_bootinfo(frame, extra)

    def test_empty_region_must_reach_cnode_end(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<QQ", frame, 40, 60, 4000)
        with self.assertRaisesRegex(BootInfoError, "empty slot region"):
            parse_bootinfo(frame, extra)

    def test_untyped_count_cannot_exceed_capacity(self) -> None:
        frame, extra = make_fixture()
        struct.pack_into("<QQ", frame, 152, 28, 28 + DEFAULT_MAX_UNTYPED_CAPS + 1)
        with self.assertRaisesRegex(BootInfoError, "descriptor capacity"):
            parse_bootinfo(frame, extra)

    def test_untyped_alignment_is_checked(self) -> None:
        frame, extra = make_fixture(untyped_descs=[(0x01000001, 20, 0)])
        with self.assertRaisesRegex(BootInfoError, "not size-aligned"):
            parse_bootinfo(frame, extra)

    def test_untyped_size_bits_are_checked(self) -> None:
        frame, extra = make_fixture(untyped_descs=[(0x1000, 3, 0)])
        with self.assertRaisesRegex(BootInfoError, "sizeBits"):
            parse_bootinfo(frame, extra)

    def test_untyped_is_device_must_be_boolean(self) -> None:
        frame, extra = make_fixture(untyped_descs=[(0x01000000, 20, 2)])
        with self.assertRaisesRegex(BootInfoError, "isDevice"):
            parse_bootinfo(frame, extra)

    def test_device_untyped_is_reported(self) -> None:
        frame, extra = make_fixture(untyped_descs=[(0x01000000, 20, 1)])
        info = parse_bootinfo(frame, extra)
        self.assertTrue(info.untyped_descriptors[0].is_device)

    def test_untyped_padding_must_be_zero(self) -> None:
        frame, extra = make_fixture()
        frame[BOOTINFO_UNTYPED_LIST_OFFSET + 10] = 1
        with self.assertRaisesRegex(BootInfoError, "padding"):
            parse_bootinfo(frame, extra)

    def test_untyped_physical_ranges_cannot_overlap(self) -> None:
        frame, extra = make_fixture(untyped_descs=[
            (0x01000000, 20, 0), (0x01000000, 20, 1),
        ])
        with self.assertRaisesRegex(BootInfoError, "overlap physically"):
            parse_bootinfo(frame, extra)

    def test_extra_len_must_fit_mapped_pages(self) -> None:
        frame, extra = make_fixture(extra_len=5000)
        with self.assertRaisesRegex(BootInfoError, "mapped extra BootInfo capacity"):
            parse_bootinfo(frame, extra)

    def test_extra_len_must_fit_supplied_bytes(self) -> None:
        frame, extra = make_fixture(extra_len=16)
        with self.assertRaisesRegex(BootInfoError, "supplied extra BootInfo bytes"):
            parse_bootinfo(frame, extra)

    def test_extra_chunk_header_must_be_complete(self) -> None:
        frame, extra = make_fixture(extra_chunks=b"12345678")
        with self.assertRaisesRegex(BootInfoError, "truncated chunk header"):
            parse_bootinfo(frame, extra)

    def test_extra_chunk_length_must_include_header(self) -> None:
        chunk = struct.pack("<QQ", BOOTINFO_ID_X86_TSC_FREQ, 8)
        frame, extra = make_fixture(extra_chunks=chunk)
        with self.assertRaisesRegex(BootInfoError, "smaller than its header"):
            parse_bootinfo(frame, extra)

    def test_extra_chunk_cannot_run_past_extra_len(self) -> None:
        chunk = struct.pack("<QQ", BOOTINFO_ID_X86_TSC_FREQ, 24) + b"1234"
        frame, extra = make_fixture(extra_chunks=chunk, extra_len=20)
        with self.assertRaisesRegex(BootInfoError, "exceeds extraLen"):
            parse_bootinfo(frame, extra)

    def test_x86_memory_map_chunk_decodes_byte_length_and_entries(self) -> None:
        chunk = make_mmap_chunk([
            (20, 0x100000, 0x3F00000, 1),
            (20, 0x4000000, 0x100000, 2),
        ])
        frame, extra = make_fixture(extra_chunks=chunk)
        info = parse_bootinfo(frame, extra)
        self.assertEqual(len(info.memory_map_entries), 2)
        self.assertTrue(info.memory_map_entries[0].is_ram)
        self.assertFalse(info.memory_map_entries[1].is_ram)
        self.assertEqual(info.memory_map_entries[1].memory_type, 2)

    def test_x86_memory_map_length_is_bytes_and_bounded(self) -> None:
        chunk = bytearray(make_mmap_chunk([(20, 0x100000, 0x100000, 1)]))
        struct.pack_into("<I", chunk, 16, X86_MMAP_ARRAY_BYTES + X86_MMAP_ENTRY_BYTES)
        frame, extra = make_fixture(extra_chunks=bytes(chunk))
        with self.assertRaisesRegex(BootInfoError, "exceeds the pinned 50-entry"):
            parse_bootinfo(frame, extra)

    def test_x86_memory_map_length_must_be_whole_records(self) -> None:
        chunk = bytearray(make_mmap_chunk([(20, 0x100000, 0x100000, 1)]))
        struct.pack_into("<I", chunk, 16, X86_MMAP_ENTRY_BYTES - 1)
        frame, extra = make_fixture(extra_chunks=bytes(chunk))
        with self.assertRaisesRegex(BootInfoError, "whole number"):
            parse_bootinfo(frame, extra)

    def test_x86_memory_map_payload_must_contain_declared_bytes(self) -> None:
        payload = struct.pack("<I", X86_MMAP_ENTRY_BYTES)
        chunk_length = 16 + len(payload)
        chunk = struct.pack("<QQ", 2, chunk_length) + payload
        frame, extra = make_fixture(extra_chunks=chunk)
        with self.assertRaisesRegex(BootInfoError, "exceeds the supplied chunk payload"):
            parse_bootinfo(frame, extra)

    def test_x86_memory_map_entry_size_is_checked(self) -> None:
        chunk = make_mmap_chunk([(19, 0x100000, 0x100000, 1)])
        frame, extra = make_fixture(extra_chunks=chunk)
        with self.assertRaisesRegex(BootInfoError, "20-byte payload"):
            parse_bootinfo(frame, extra)

    def test_x86_memory_map_physical_range_overflow_is_rejected(self) -> None:
        chunk = make_mmap_chunk([(20, (1 << 64) - 0x1000, 0x2000, 1)])
        frame, extra = make_fixture(extra_chunks=chunk)
        with self.assertRaisesRegex(BootInfoError, "wraps the 64-bit"):
            parse_bootinfo(frame, extra)

    def test_unknown_extra_chunk_is_preserved(self) -> None:
        chunk = struct.pack("<QQ", 0xFFFF, 16)
        frame, extra = make_fixture(extra_chunks=chunk)
        info = parse_bootinfo(frame, extra)
        self.assertEqual(info.extra_chunks[0].chunk_id, 0xFFFF)

    def test_profile_rejects_mcs_and_oversized_struct(self) -> None:
        with self.assertRaisesRegex(ValueError, "MCS"):
            BootInfoProfile(mcs=True)
        frame, extra = make_fixture()
        with self.assertRaisesRegex(BootInfoError, "does not fit"):
            parse_bootinfo(frame, extra, profile=BootInfoProfile(max_untyped_caps=250))

    def test_duplicate_known_chunk_is_rejected(self) -> None:
        one = struct.pack("<QQI", BOOTINFO_ID_X86_TSC_FREQ, 20, 2400)
        frame, extra = make_fixture(extra_chunks=one + one)
        struct.pack_into("<QQ", frame, 120, 16, 18)
        with self.assertRaisesRegex(BootInfoError, "duplicate singleton"):
            parse_bootinfo(frame, extra + b"\x00" * (PAGE_BYTES - len(extra)))


    def test_deterministic_random_valid_untyped_tables_round_trip(self) -> None:
        rng = random.Random(0x48494F53)
        for _ in range(128):
            descriptors: list[tuple[int, int, int]] = []
            cursor = 0x10000000
            for _ in range(rng.randrange(0, 25)):
                size_bits = rng.randrange(4, 21)
                size_bytes = 1 << size_bits
                cursor = (cursor + size_bytes - 1) & ~(size_bytes - 1)
                descriptors.append((cursor, size_bits, rng.randrange(0, 2)))
                cursor += size_bytes + PAGE_BYTES

            frame, extra = make_fixture(untyped_descs=descriptors)
            info = parse_bootinfo(frame, extra)
            self.assertEqual(info.region("untyped").count, len(descriptors))
            self.assertEqual(
                [(item.physical_base, item.size_bits, int(item.is_device))
                 for item in info.untyped_descriptors],
                descriptors,
            )

    def test_deterministic_byte_mutations_never_escape_as_unexpected_exceptions(self) -> None:
        rng = random.Random(0xB0071F0)
        chunk = struct.pack("<QQI", BOOTINFO_ID_X86_TSC_FREQ, 20, 2400)
        base_frame, base_extra = make_fixture(extra_chunks=chunk)

        for _ in range(512):
            frame = bytearray(base_frame)
            extra = bytearray(base_extra)
            target = rng.randrange(2)
            buffer = frame if target == 0 else extra
            if buffer:
                for _ in range(rng.randrange(1, 5)):
                    index = rng.randrange(len(buffer))
                    buffer[index] = rng.randrange(256)
            try:
                parse_bootinfo(frame, extra)
            except BootInfoError:
                pass
            except Exception as exc:  # parser must fail closed with its public error type
                self.fail(f"mutation escaped as {type(exc).__name__}: {exc}")

    def test_random_valid_memory_map_chunks_round_trip(self) -> None:
        rng = random.Random(0x4D4D4150)
        for _ in range(128):
            expected: list[tuple[int, int, int, int]] = []
            records = bytearray()
            for _ in range(rng.randrange(0, SEL4_MULTIBOOT_MAX_MMAP_ENTRIES + 1)):
                base = rng.randrange(0, 1 << 52)
                length = rng.randrange(0, min(1 << 32, (1 << 64) - base))
                memory_type = rng.randrange(1, 6)
                expected.append((X86_MMAP_ENTRY_SIZE_FIELD, base, length, memory_type))
                records.extend(struct.pack(
                    "<IQQI", X86_MMAP_ENTRY_SIZE_FIELD, base, length, memory_type
                ))
            payload = struct.pack("<I", len(records)) + bytes(records)
            chunk = ExtraBootInfoChunk(
                chunk_id=2, length=16 + len(payload), payload=payload
            )
            parsed = parse_x86_memory_map_chunk(chunk)
            self.assertEqual(
                [(item.entry_size, item.physical_base, item.length_bytes, item.memory_type)
                 for item in parsed],
                expected,
            )

    def test_random_malformed_memory_map_payloads_only_raise_bootinfo_error(self) -> None:
        rng = random.Random(0xBAD0C0DE)
        for _ in range(512):
            payload = bytes(rng.randrange(256) for _ in range(rng.randrange(0, 96)))
            chunk = ExtraBootInfoChunk(
                chunk_id=2, length=16 + len(payload), payload=payload
            )
            try:
                parse_x86_memory_map_chunk(chunk)
            except BootInfoError:
                pass
            except Exception as exc:
                self.fail(f"malformed mmap escaped as {type(exc).__name__}: {exc}")



    def test_untyped_inventory_pairs_descriptors_with_initial_slots(self) -> None:
        descriptors = [
            (0x10000000, 20, 0),
            (0x40000000, 30, 1),
            (0x20000000, 24, 0),
        ]
        frame, extra = make_fixture(untyped_descs=descriptors)
        info = parse_bootinfo(frame, extra)
        inventory = build_untyped_inventory(info)

        self.assertEqual([item.slot for item in inventory], [28, 29, 30])
        self.assertEqual([item.kind for item in inventory], ["ram", "device", "ram"])
        self.assertEqual([item.size_bytes for item in inventory], [1 << 20, 1 << 30, 1 << 24])
        self.assertEqual([item.eligible_for_ram_allocation for item in inventory],
                         [True, False, True])

    def test_untyped_candidate_ranking_is_smallest_sufficient_ram_first(self) -> None:
        descriptors = [
            (0x10000000, 20, 0),
            (0x40000000, 30, 1),
            (0x20000000, 24, 0),
        ]
        frame, extra = make_fixture(untyped_descs=descriptors)
        inventory = build_untyped_inventory(parse_bootinfo(frame, extra))

        candidates = rank_ram_candidates(inventory, 20)
        self.assertEqual([item.slot for item in candidates], [28, 30])
        self.assertEqual([item.size_bits for item in candidates], [20, 24])

    def test_device_untyped_is_never_a_ram_candidate(self) -> None:
        frame, extra = make_fixture(untyped_descs=[(0x40000000, 30, 1)])
        inventory = build_untyped_inventory(parse_bootinfo(frame, extra))
        self.assertEqual(rank_ram_candidates(inventory, 20), ())

    def test_untyped_candidate_request_rejects_invalid_size_bits(self) -> None:
        frame, extra = make_fixture()
        inventory = build_untyped_inventory(parse_bootinfo(frame, extra))
        for invalid in (True, False, 3, 48, 20.0, "20"):
            with self.subTest(invalid=invalid):
                with self.assertRaises(ValueError):
                    rank_ram_candidates(inventory, invalid)  # type: ignore[arg-type]

    def test_untyped_inventory_rejects_descriptor_count_mismatch(self) -> None:
        frame, extra = make_fixture()
        info = parse_bootinfo(frame, extra)
        inconsistent = replace(info, untyped_descriptors=())
        with self.assertRaisesRegex(ValueError, "does not match"):
            build_untyped_inventory(inconsistent)



    def test_untyped_inventory_rejects_region_beyond_root_cnode(self) -> None:
        frame, extra = make_fixture()
        info = parse_bootinfo(frame, extra)
        regions = tuple(
            (name, SlotRegion(1 << 12, (1 << 12) + 1) if name == "untyped" else region)
            for name, region in info.slot_regions
        )
        malformed = replace(info, slot_regions=regions)
        with self.assertRaisesRegex(ValueError, "exceeds root CNode capacity"):
            build_untyped_inventory(malformed)

    def test_untyped_inventory_rejects_fixed_initial_cap_slots(self) -> None:
        frame, extra = make_fixture()
        info = parse_bootinfo(frame, extra)
        regions = tuple(
            (name, SlotRegion(4, 5) if name == "untyped" else region)
            for name, region in info.slot_regions
        )
        malformed = replace(info, slot_regions=regions)
        with self.assertRaisesRegex(ValueError, "overlaps fixed initial"):
            build_untyped_inventory(malformed)

    def test_untyped_inventory_rejects_invalid_manual_cnode_size_bits(self) -> None:
        frame, extra = make_fixture()
        info = parse_bootinfo(frame, extra)
        for invalid in (True, 0, 64, 12.0):
            with self.subTest(invalid=invalid):
                malformed = replace(info, init_thread_cnode_size_bits=invalid)
                with self.assertRaisesRegex(ValueError, "root CNode size bits"):
                    build_untyped_inventory(malformed)

    def test_untyped_inventory_rejects_misaligned_manual_descriptor(self) -> None:
        frame, extra = make_fixture()
        info = parse_bootinfo(frame, extra)
        malformed = replace(
            info,
            untyped_descriptors=(UntypedDescriptor(0x10000001, 20, False),),
        )
        with self.assertRaisesRegex(ValueError, "misaligned"):
            build_untyped_inventory(malformed)

    def test_untyped_inventory_rejects_overlapping_manual_descriptors(self) -> None:
        frame, extra = make_fixture(untyped_descs=[
            (0x10000000, 20, 0),
            (0x20000000, 20, 1),
        ])
        info = parse_bootinfo(frame, extra)
        malformed = replace(
            info,
            untyped_descriptors=(
                UntypedDescriptor(0x10000000, 20, False),
                UntypedDescriptor(0x10000000, 20, True),
            ),
        )
        with self.assertRaisesRegex(ValueError, "overlap physically"):
            build_untyped_inventory(malformed)

    def test_candidate_ranking_rejects_duplicate_slots(self) -> None:
        record = UntypedRecord(28, 0x10000000, 20, False)
        with self.assertRaisesRegex(ValueError, "duplicate CNode slot"):
            rank_ram_candidates((record, record), 20)

    def test_candidate_ranking_rejects_overlapping_inventory_ranges(self) -> None:
        records = (
            UntypedRecord(28, 0x10000000, 20, False),
            UntypedRecord(29, 0x10000000, 20, True),
        )
        with self.assertRaisesRegex(ValueError, "overlap physically"):
            rank_ram_candidates(records, 20)



if __name__ == "__main__":
    unittest.main()
