#!/usr/bin/env python3
"""Synthetic GPT/ESP/FAT32 geometry tests for the UEFI image verifier."""
from __future__ import annotations

import struct
import sys
import unittest
import uuid
from pathlib import Path
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tools.verify_uefi_image import (
    ImageValidationError,
    verify_uefi_image,
)

SECTOR = 512
DISK_SECTORS = 140_000
ESP_START = 2048
ESP_SECTORS = 67_000
ESP_END = ESP_START + ESP_SECTORS - 1
GPT_ENTRIES_COUNT = 128
GPT_ENTRY_SIZE = 128
GPT_ARRAY_BYTES = GPT_ENTRIES_COUNT * GPT_ENTRY_SIZE
GPT_ARRAY_SECTORS = GPT_ARRAY_BYTES // SECTOR
ESP_GUID = uuid.UUID("c12a7328-f81f-11d2-ba4b-00a0c93ec93b")


def _write_gpt_header(
    image: bytearray,
    *,
    current_lba: int,
    backup_lba: int,
    entries_lba: int,
    disk_guid: uuid.UUID,
    entries_crc: int,
) -> None:
    header = bytearray(SECTOR)
    struct.pack_into(
        "<8sIIIIQQQQ16sQIII",
        header,
        0,
        b"EFI PART",
        0x00010000,
        92,
        0,
        0,
        current_lba,
        backup_lba,
        34,
        DISK_SECTORS - 34,
        disk_guid.bytes_le,
        entries_lba,
        GPT_ENTRIES_COUNT,
        GPT_ENTRY_SIZE,
        entries_crc,
    )
    crc = zlib.crc32(header[:92]) & 0xFFFFFFFF
    struct.pack_into("<I", header, 16, crc)
    start = current_lba * SECTOR
    image[start:start + SECTOR] = header


def make_valid_image() -> bytearray:
    image = bytearray(DISK_SECTORS * SECTOR)
    mbr = memoryview(image)[:SECTOR]
    mbr[446 + 4] = 0xEE
    struct.pack_into("<II", mbr, 446 + 8, 1, min(DISK_SECTORS - 1, 0xFFFFFFFF))
    mbr[510:512] = b"\x55\xaa"

    entries = bytearray(GPT_ARRAY_BYTES)
    entry = memoryview(entries)[:GPT_ENTRY_SIZE]
    entry[:16] = ESP_GUID.bytes_le
    entry[16:32] = uuid.uuid4().bytes_le
    struct.pack_into("<QQQ", entry, 32, ESP_START, ESP_END, 0)
    name = "HIOSBOOT".encode("utf-16le")
    entry[56:56 + len(name)] = name
    entries_crc = zlib.crc32(entries) & 0xFFFFFFFF
    image[2 * SECTOR:2 * SECTOR + len(entries)] = entries
    backup_entries_lba = DISK_SECTORS - 1 - GPT_ARRAY_SECTORS
    image[backup_entries_lba * SECTOR:backup_entries_lba * SECTOR + len(entries)] = entries

    disk_guid = uuid.uuid4()
    _write_gpt_header(
        image, current_lba=1, backup_lba=DISK_SECTORS - 1,
        entries_lba=2, disk_guid=disk_guid, entries_crc=entries_crc,
    )
    _write_gpt_header(
        image, current_lba=DISK_SECTORS - 1, backup_lba=1,
        entries_lba=backup_entries_lba, disk_guid=disk_guid, entries_crc=entries_crc,
    )

    boot_offset = ESP_START * SECTOR
    boot = memoryview(image)[boot_offset:boot_offset + SECTOR]
    boot[0:3] = b"\xeb\x58\x90"
    struct.pack_into("<H", boot, 11, SECTOR)
    boot[13] = 1  # one sector per cluster
    struct.pack_into("<H", boot, 14, 32)
    boot[16] = 2
    struct.pack_into("<H", boot, 17, 0)
    struct.pack_into("<H", boot, 19, 0)
    boot[21] = 0xF8
    struct.pack_into("<H", boot, 22, 0)
    struct.pack_into("<HH", boot, 24, 63, 255)
    struct.pack_into("<I", boot, 28, ESP_START)
    struct.pack_into("<I", boot, 32, ESP_SECTORS)
    struct.pack_into("<I", boot, 36, 600)
    struct.pack_into("<I", boot, 44, 2)
    struct.pack_into("<H", boot, 48, 1)
    struct.pack_into("<H", boot, 50, 6)
    boot[82:90] = b"FAT32   "
    boot[510:512] = b"\x55\xaa"
    return image


class UEFIImageVerifierTests(unittest.TestCase):
    def test_valid_gpt_esp_fat32_geometry_is_accepted(self) -> None:
        report = verify_uefi_image(make_valid_image())
        self.assertEqual(report.esp_first_lba, ESP_START)
        self.assertEqual(report.esp_last_lba, ESP_END)
        self.assertEqual(report.esp_sectors, ESP_SECTORS)
        self.assertEqual(report.esp_name, "HIOSBOOT")
        self.assertEqual(report.fat32_sectors_per_cluster, 1)
        self.assertGreaterEqual(report.fat32_clusters, 65525)

    def test_fat_volume_may_not_extend_beyond_gpt_partition(self) -> None:
        image = make_valid_image()
        boot_offset = ESP_START * SECTOR
        struct.pack_into("<I", image, boot_offset + 32, ESP_SECTORS + 2048)
        with self.assertRaisesRegex(ImageValidationError, "GPT ESP contains"):
            verify_uefi_image(image)

    def test_fat_hidden_sectors_must_match_partition_start(self) -> None:
        image = make_valid_image()
        boot_offset = ESP_START * SECTOR
        struct.pack_into("<I", image, boot_offset + 28, 0)
        with self.assertRaisesRegex(ImageValidationError, "hidden-sector"):
            verify_uefi_image(image)

    def test_corrupt_primary_gpt_header_crc_is_rejected(self) -> None:
        image = make_valid_image()
        image[SECTOR + 56] ^= 0x01  # disk GUID byte: structurally valid field, bad header CRC
        with self.assertRaisesRegex(ImageValidationError, "header CRC"):
            verify_uefi_image(image)

    def test_primary_and_backup_entry_geometry_must_match(self) -> None:
        image = make_valid_image()
        backup_header_offset = (DISK_SECTORS - 1) * SECTOR
        # Preserve the same 16 KiB entry-array byte span while changing the
        # header geometry: 128 x 128-byte entries versus 64 x 256-byte entries.
        struct.pack_into("<II", image, backup_header_offset + 80, 64, 256)
        header = bytearray(image[backup_header_offset:backup_header_offset + 92])
        struct.pack_into("<I", header, 16, 0)
        checksum = zlib.crc32(header) & 0xFFFFFFFF
        struct.pack_into("<I", image, backup_header_offset + 16, checksum)

        with self.assertRaisesRegex(
            ImageValidationError, "partition-entry geometry differs"
        ):
            verify_uefi_image(image)

    def test_corrupt_backup_partition_array_is_rejected(self) -> None:
        image = make_valid_image()
        backup_array_lba = DISK_SECTORS - 1 - GPT_ARRAY_SECTORS
        image[backup_array_lba * SECTOR + 70] ^= 0x80
        with self.assertRaisesRegex(ImageValidationError, "entry-array CRC"):
            verify_uefi_image(image)


if __name__ == "__main__":
    unittest.main()
