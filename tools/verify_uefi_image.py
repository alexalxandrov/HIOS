#!/usr/bin/env python3
"""Verify GPT/ESP/FAT32 geometry in a raw HIOS removable UEFI image.

This verifier checks that the FAT32 volume declared by its BPB is exactly
bounded by the GPT EFI System Partition. It also validates both GPT headers
and partition-entry arrays, including their CRC32 values.
"""
from __future__ import annotations

import argparse
from dataclasses import dataclass
from pathlib import Path
import struct
import uuid
import zlib

SECTOR_SIZE = 512
GPT_HEADER_SIZE = 92
GPT_SIGNATURE = b"EFI PART"
ESP_TYPE_GUID = uuid.UUID("c12a7328-f81f-11d2-ba4b-00a0c93ec93b")


class ImageValidationError(ValueError):
    """The raw image violates the HIOS GPT/UEFI/FAT32 image contract."""


@dataclass(frozen=True, slots=True)
class GPTHeader:
    current_lba: int
    backup_lba: int
    first_usable_lba: int
    last_usable_lba: int
    disk_guid: uuid.UUID
    entries_lba: int
    entry_count: int
    entry_size: int
    entries: bytes


@dataclass(frozen=True, slots=True)
class UEFIImageReport:
    image_bytes: int
    disk_sectors: int
    esp_first_lba: int
    esp_last_lba: int
    esp_sectors: int
    esp_name: str
    fat32_clusters: int
    fat32_sectors_per_cluster: int


def _read_gpt_header(image: bytes, lba: int) -> GPTHeader:
    disk_sectors = len(image) // SECTOR_SIZE
    if lba < 1 or lba >= disk_sectors:
        raise ImageValidationError(f"GPT header LBA {lba} lies outside the image")

    sector = image[lba * SECTOR_SIZE:(lba + 1) * SECTOR_SIZE]
    if len(sector) != SECTOR_SIZE or sector[:8] != GPT_SIGNATURE:
        raise ImageValidationError(f"GPT signature missing at LBA {lba}")

    (
        _signature, revision, header_size, header_crc, reserved,
        current_lba, backup_lba, first_usable, last_usable, disk_guid_bytes,
        entries_lba, entry_count, entry_size, entries_crc,
    ) = struct.unpack_from("<8sIIIIQQQQ16sQIII", sector, 0)

    if revision != 0x00010000 or header_size != GPT_HEADER_SIZE or reserved != 0:
        raise ImageValidationError(f"unsupported GPT header layout at LBA {lba}")
    if current_lba != lba or backup_lba >= disk_sectors or backup_lba == current_lba:
        raise ImageValidationError(f"invalid GPT current/backup LBA at LBA {lba}")
    if first_usable > last_usable or last_usable >= disk_sectors:
        raise ImageValidationError("invalid GPT usable-LBA interval")
    if entry_count == 0 or entry_size < 128 or entry_size % 8:
        raise ImageValidationError("invalid GPT partition-entry geometry")

    header = bytearray(sector[:header_size])
    struct.pack_into("<I", header, 16, 0)
    if zlib.crc32(header) & 0xFFFFFFFF != header_crc:
        raise ImageValidationError(f"GPT header CRC mismatch at LBA {lba}")

    entries_bytes = entry_count * entry_size
    entries_offset = entries_lba * SECTOR_SIZE
    if entries_offset > len(image) or entries_bytes > len(image) - entries_offset:
        raise ImageValidationError(f"GPT entry array at LBA {entries_lba} exceeds image")
    entries = image[entries_offset:entries_offset + entries_bytes]
    if zlib.crc32(entries) & 0xFFFFFFFF != entries_crc:
        raise ImageValidationError(f"GPT entry-array CRC mismatch at LBA {lba}")

    return GPTHeader(
        current_lba=current_lba,
        backup_lba=backup_lba,
        first_usable_lba=first_usable,
        last_usable_lba=last_usable,
        disk_guid=uuid.UUID(bytes_le=disk_guid_bytes),
        entries_lba=entries_lba,
        entry_count=entry_count,
        entry_size=entry_size,
        entries=entries,
    )


def verify_uefi_image(image: bytes) -> UEFIImageReport:
    """Validate protective MBR, reciprocal GPT structures, and exact FAT32 bounds."""
    if not isinstance(image, bytes):
        image = bytes(image)
    if len(image) < 64 * 1024 * 1024 or len(image) % SECTOR_SIZE:
        raise ImageValidationError("image must be at least 64 MiB and sector-aligned")

    disk_sectors = len(image) // SECTOR_SIZE
    mbr = image[:SECTOR_SIZE]
    if mbr[510:512] != b"\x55\xaa":
        raise ImageValidationError("protective MBR signature is invalid")
    protective_entries = [
        mbr[offset:offset + 16] for offset in range(446, 510, 16)
    ]
    protective = [
        entry for entry in protective_entries
        if entry[4] == 0xEE and struct.unpack_from("<I", entry, 8)[0] == 1
    ]
    if len(protective) != 1:
        raise ImageValidationError("protective MBR must contain exactly one GPT 0xEE entry")

    primary = _read_gpt_header(image, 1)
    backup = _read_gpt_header(image, disk_sectors - 1)
    if primary.backup_lba != backup.current_lba or backup.backup_lba != primary.current_lba:
        raise ImageValidationError("primary and backup GPT headers are not reciprocal")
    if (primary.entry_count != backup.entry_count or
            primary.entry_size != backup.entry_size):
        raise ImageValidationError(
            "primary and backup GPT partition-entry geometry differs"
        )
    if primary.disk_guid != backup.disk_guid:
        raise ImageValidationError("primary and backup GPT disk GUIDs differ")
    if primary.entries != backup.entries:
        raise ImageValidationError("primary and backup GPT partition arrays differ")
    if primary.first_usable_lba != backup.first_usable_lba or primary.last_usable_lba != backup.last_usable_lba:
        raise ImageValidationError("primary and backup GPT usable-LBA ranges differ")

    primary_array_sectors = (
        primary.entry_count * primary.entry_size + SECTOR_SIZE - 1
    ) // SECTOR_SIZE
    backup_array_sectors = (
        backup.entry_count * backup.entry_size + SECTOR_SIZE - 1
    ) // SECTOR_SIZE
    if primary.entries_lba < 2 or primary.entries_lba + primary_array_sectors > primary.first_usable_lba:
        raise ImageValidationError("primary GPT array overlaps header or usable area")
    if backup.entries_lba <= backup.last_usable_lba or backup.entries_lba + backup_array_sectors != backup.current_lba:
        raise ImageValidationError("backup GPT array is not immediately before backup header")

    nonempty: list[tuple[uuid.UUID, int, int, str]] = []
    for index in range(primary.entry_count):
        offset = index * primary.entry_size
        entry = primary.entries[offset:offset + primary.entry_size]
        type_guid = uuid.UUID(bytes_le=entry[:16])
        if type_guid.int == 0:
            continue
        first_lba, last_lba = struct.unpack_from("<QQ", entry, 32)
        name_bytes = entry[56:min(128, primary.entry_size)]
        name = name_bytes.decode("utf-16le", errors="strict").rstrip("\x00")
        if first_lba > last_lba or first_lba < primary.first_usable_lba or last_lba > primary.last_usable_lba:
            raise ImageValidationError(f"partition {index + 1} lies outside GPT usable range")
        nonempty.append((type_guid, first_lba, last_lba, name))

    if len(nonempty) != 1:
        raise ImageValidationError(f"expected exactly one non-empty partition, found {len(nonempty)}")
    type_guid, first_lba, last_lba, name = nonempty[0]
    if type_guid != ESP_TYPE_GUID or name != "HIOSBOOT":
        raise ImageValidationError("the sole partition must be the HIOSBOOT EFI System Partition")

    partition_sectors = last_lba - first_lba + 1
    boot_offset = first_lba * SECTOR_SIZE
    boot = image[boot_offset:boot_offset + SECTOR_SIZE]
    if len(boot) != SECTOR_SIZE or boot[510:512] != b"\x55\xaa":
        raise ImageValidationError("ESP FAT boot-sector signature is invalid")

    bytes_per_sector = struct.unpack_from("<H", boot, 11)[0]
    sectors_per_cluster = boot[13]
    reserved_sectors = struct.unpack_from("<H", boot, 14)[0]
    fat_count = boot[16]
    root_entry_count = struct.unpack_from("<H", boot, 17)[0]
    total_sectors_16 = struct.unpack_from("<H", boot, 19)[0]
    fat_size_16 = struct.unpack_from("<H", boot, 22)[0]
    hidden_sectors = struct.unpack_from("<I", boot, 28)[0]
    total_sectors_32 = struct.unpack_from("<I", boot, 32)[0]
    fat_size_32 = struct.unpack_from("<I", boot, 36)[0]
    root_cluster = struct.unpack_from("<I", boot, 44)[0]
    fsinfo_sector = struct.unpack_from("<H", boot, 48)[0]
    backup_boot_sector = struct.unpack_from("<H", boot, 50)[0]

    if bytes_per_sector != SECTOR_SIZE:
        raise ImageValidationError("FAT bytes-per-sector must be 512")
    if sectors_per_cluster == 0 or sectors_per_cluster & (sectors_per_cluster - 1):
        raise ImageValidationError("FAT sectors-per-cluster must be a non-zero power of two")
    if reserved_sectors == 0 or fat_count != 2:
        raise ImageValidationError("FAT reserved-sector or FAT-copy count is invalid")
    if root_entry_count != 0 or total_sectors_16 != 0 or fat_size_16 != 0 or fat_size_32 == 0:
        raise ImageValidationError("ESP boot sector does not describe FAT32")
    if hidden_sectors != first_lba:
        raise ImageValidationError("FAT BPB hidden-sector count does not match the ESP start LBA")
    if total_sectors_32 != partition_sectors:
        raise ImageValidationError(
            f"FAT volume declares {total_sectors_32} sectors but GPT ESP contains {partition_sectors}"
        )
    if root_cluster < 2 or fsinfo_sector >= reserved_sectors or backup_boot_sector >= reserved_sectors:
        raise ImageValidationError("FAT32 root-cluster/FSInfo/backup-boot metadata is invalid")

    data_sectors = total_sectors_32 - reserved_sectors - fat_count * fat_size_32
    if data_sectors <= 0:
        raise ImageValidationError("FAT32 metadata consumes the entire ESP")
    cluster_count = data_sectors // sectors_per_cluster
    if cluster_count < 65525:
        raise ImageValidationError("ESP does not meet FAT32's minimum data-cluster count")
    if reserved_sectors + fat_count * fat_size_32 >= total_sectors_32:
        raise ImageValidationError("FAT32 FAT areas extend beyond the ESP")

    return UEFIImageReport(
        image_bytes=len(image),
        disk_sectors=disk_sectors,
        esp_first_lba=first_lba,
        esp_last_lba=last_lba,
        esp_sectors=partition_sectors,
        esp_name=name,
        fat32_clusters=cluster_count,
        fat32_sectors_per_cluster=sectors_per_cluster,
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    try:
        report = verify_uefi_image(args.image.read_bytes())
    except (OSError, ImageValidationError) as exc:
        parser.exit(1, f"UEFI image validation failed: {exc}\n")
    print(
        "HIOS_UEFI_IMAGE_VALID "
        f"bytes={report.image_bytes} disk_sectors={report.disk_sectors} "
        f"esp={report.esp_first_lba}-{report.esp_last_lba} "
        f"esp_sectors={report.esp_sectors} fat32_clusters={report.fat32_clusters} "
        f"sectors_per_cluster={report.fat32_sectors_per_cluster}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
