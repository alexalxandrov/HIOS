/*
 * Bounded read-only GPT parser.
 * SPDX-License-Identifier: MIT
 */
#include "hios_gpt.h"

#include <stdbool.h>
#include <string.h>

#define GPT_REVISION_1_0 UINT32_C(0x00010000)
#define GPT_HEADER_CRC_OFFSET 16u
#define GPT_HEADER_ENTRY_COUNT_OFFSET 80u
#define GPT_HEADER_ENTRY_SIZE_OFFSET 84u
#define GPT_HEADER_ARRAY_CRC_OFFSET 88u
#define GPT_HEADER_FIXED_SIZE 92u
#define GPT_MBR_PARTITION_TABLE_OFFSET 446u
#define GPT_MBR_PARTITION_ENTRY_SIZE 16u
#define GPT_MBR_SIGNATURE_OFFSET 510u
#define GPT_MBR_PROTECTIVE_TYPE 0xeeu

typedef struct {
    uint64_t current_lba;
    uint64_t backup_lba;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint64_t entries_lba;
    uint32_t revision;
    uint32_t header_size;
    uint32_t entry_count;
    uint32_t entry_size;
    uint32_t array_crc32;
    uint64_t array_bytes;
    uint64_t array_blocks;
    uint8_t disk_guid[16];
} gpt_header_info_t;

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t read_le64(const uint8_t *p)
{
    return (uint64_t)read_le32(p) |
           ((uint64_t)read_le32(p + 4) << 32);
}

static void write_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint32_t crc32_ieee(const uint8_t *data, size_t length)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return ~crc;
}

static bool bytes_are_zero(const uint8_t *data, size_t length)
{
    uint8_t aggregate = 0;
    for (size_t i = 0; i < length; ++i) {
        aggregate |= data[i];
    }
    return aggregate == 0u;
}

size_t hios_gpt_workspace_required(uint32_t logical_block_size)
{
    if (logical_block_size != 512u && logical_block_size != 4096u) {
        return 0u;
    }
    return (size_t)logical_block_size * 3u +
           (size_t)HIOS_GPT_MAX_ARRAY_BYTES * 2u;
}

static hios_gpt_status_t read_one_block(
    const hios_block_session_t *session, uint64_t lba, void *destination)
{
    size_t bytes_read = 0;
    const hios_block_status_t status = hios_block_read(
        session, lba, 1u, destination,
        session->device->geometry.logical_block_size, &bytes_read);
    if (status != HIOS_BLOCK_OK ||
        bytes_read != session->device->geometry.logical_block_size) {
        return HIOS_GPT_BLOCK_IO_ERROR;
    }
    return HIOS_GPT_OK;
}

static hios_gpt_status_t read_block_range(
    const hios_block_session_t *session,
    uint64_t start_lba,
    uint64_t block_count,
    uint8_t *destination,
    size_t destination_size)
{
    const uint32_t block_size =
        session->device->geometry.logical_block_size;
    if (block_count == 0u ||
        block_count > HIOS_GPT_MAX_ARRAY_BYTES / block_size ||
        block_count > SIZE_MAX / block_size ||
        destination_size != (size_t)block_count * block_size ||
        destination == NULL) {
        return HIOS_GPT_BAD_ENTRY_ARRAY_RANGE;
    }
    uint64_t completed = 0;
    while (completed < block_count) {
        uint64_t remaining = block_count - completed;
        uint32_t chunk = remaining > session->max_transfer_blocks
            ? session->max_transfer_blocks : (uint32_t)remaining;
        if (chunk == 0u || start_lba > UINT64_MAX - completed) {
            return HIOS_GPT_BAD_ENTRY_ARRAY_RANGE;
        }
        const size_t chunk_bytes = (size_t)chunk * block_size;
        size_t bytes_read = 0;
        const hios_block_status_t status = hios_block_read(
            session, start_lba + completed, chunk,
            destination + (size_t)completed * block_size,
            chunk_bytes, &bytes_read);
        if (status != HIOS_BLOCK_OK || bytes_read != chunk_bytes) {
            return HIOS_GPT_BLOCK_IO_ERROR;
        }
        completed += chunk;
    }
    return HIOS_GPT_OK;
}

static hios_gpt_status_t validate_protective_mbr(
    const uint8_t *mbr, uint64_t block_count)
{
    if (mbr == NULL || block_count < 2u ||
        mbr[GPT_MBR_SIGNATURE_OFFSET] != 0x55u ||
        mbr[GPT_MBR_SIGNATURE_OFFSET + 1u] != 0xaau) {
        return HIOS_GPT_BAD_PROTECTIVE_MBR;
    }
    const uint8_t *protective =
        mbr + GPT_MBR_PARTITION_TABLE_OFFSET;
    if (protective[0] != 0u ||
        protective[4] != GPT_MBR_PROTECTIVE_TYPE ||
        read_le32(protective + 8u) != 1u) {
        return HIOS_GPT_BAD_PROTECTIVE_MBR;
    }
    const uint32_t expected_size =
        block_count - 1u > UINT32_MAX
            ? UINT32_MAX : (uint32_t)(block_count - 1u);
    if (read_le32(protective + 12u) != expected_size) {
        return HIOS_GPT_BAD_PROTECTIVE_MBR;
    }
    for (size_t i = 1u; i < 4u; ++i) {
        const uint8_t *entry = protective +
            i * GPT_MBR_PARTITION_ENTRY_SIZE;
        if (!bytes_are_zero(entry, GPT_MBR_PARTITION_ENTRY_SIZE)) {
            /* Hybrid MBR layouts are deliberately not guessed or mounted. */
            return HIOS_GPT_BAD_PROTECTIVE_MBR;
        }
    }
    return HIOS_GPT_OK;
}

static hios_gpt_status_t parse_header(
    uint8_t *sector,
    uint32_t block_size,
    uint64_t block_count,
    uint64_t expected_current,
    uint64_t expected_backup,
    gpt_header_info_t *info)
{
    if (sector == NULL || info == NULL) {
        return HIOS_GPT_BAD_ARGUMENT;
    }
    if (memcmp(sector, "EFI PART", 8u) != 0) {
        return HIOS_GPT_BAD_SIGNATURE;
    }
    memset(info, 0, sizeof(*info));
    info->revision = read_le32(sector + 8u);
    info->header_size = read_le32(sector + 12u);
    const uint32_t stored_crc = read_le32(sector + GPT_HEADER_CRC_OFFSET);
    if (info->revision != GPT_REVISION_1_0) {
        return HIOS_GPT_UNSUPPORTED_REVISION;
    }
    if (info->header_size < GPT_HEADER_FIXED_SIZE ||
        info->header_size > block_size ||
        read_le32(sector + 20u) != 0u) {
        return HIOS_GPT_BAD_HEADER;
    }
    write_le32(sector + GPT_HEADER_CRC_OFFSET, 0u);
    const uint32_t actual_crc = crc32_ieee(sector, info->header_size);
    write_le32(sector + GPT_HEADER_CRC_OFFSET, stored_crc);
    if (actual_crc != stored_crc) {
        return HIOS_GPT_BAD_HEADER_CRC;
    }

    info->current_lba = read_le64(sector + 24u);
    info->backup_lba = read_le64(sector + 32u);
    info->first_usable_lba = read_le64(sector + 40u);
    info->last_usable_lba = read_le64(sector + 48u);
    memcpy(info->disk_guid, sector + 56u, sizeof(info->disk_guid));
    info->entries_lba = read_le64(sector + 72u);
    info->entry_count = read_le32(sector + GPT_HEADER_ENTRY_COUNT_OFFSET);
    info->entry_size = read_le32(sector + GPT_HEADER_ENTRY_SIZE_OFFSET);
    info->array_crc32 = read_le32(sector + GPT_HEADER_ARRAY_CRC_OFFSET);

    if (info->current_lba != expected_current ||
        info->backup_lba != expected_backup ||
        info->current_lba >= block_count ||
        info->backup_lba >= block_count ||
        info->first_usable_lba < 2u ||
        info->first_usable_lba > info->last_usable_lba ||
        info->last_usable_lba >= block_count - 1u ||
        bytes_are_zero(info->disk_guid, sizeof(info->disk_guid))) {
        return HIOS_GPT_BAD_HEADER;
    }
    if (info->entry_count == 0u ||
        info->entry_count > HIOS_GPT_MAX_PARTITIONS ||
        info->entry_size < HIOS_GPT_MIN_ENTRY_SIZE ||
        info->entry_size > HIOS_GPT_MAX_ENTRY_SIZE ||
        (info->entry_size & 7u) != 0u) {
        return HIOS_GPT_BAD_ENTRY_GEOMETRY;
    }
    info->array_bytes = (uint64_t)info->entry_count * info->entry_size;
    if (info->array_bytes == 0u ||
        info->array_bytes > HIOS_GPT_MAX_ARRAY_BYTES ||
        info->array_bytes > UINT64_MAX - (block_size - 1u)) {
        return HIOS_GPT_BAD_ENTRY_GEOMETRY;
    }
    info->array_blocks =
        (info->array_bytes + block_size - 1u) / block_size;
    if (info->entries_lba < 2u ||
        info->entries_lba > block_count ||
        info->array_blocks > block_count - info->entries_lba) {
        return HIOS_GPT_BAD_ENTRY_ARRAY_RANGE;
    }
    return HIOS_GPT_OK;
}

static bool headers_match(
    const gpt_header_info_t *primary,
    const gpt_header_info_t *backup)
{
    return primary->revision == backup->revision &&
           primary->header_size == backup->header_size &&
           primary->current_lba == backup->backup_lba &&
           primary->backup_lba == backup->current_lba &&
           primary->first_usable_lba == backup->first_usable_lba &&
           primary->last_usable_lba == backup->last_usable_lba &&
           memcmp(primary->disk_guid, backup->disk_guid, 16u) == 0 &&
           primary->entry_count == backup->entry_count &&
           primary->entry_size == backup->entry_size &&
           primary->array_crc32 == backup->array_crc32 &&
           primary->array_bytes == backup->array_bytes &&
           primary->array_blocks == backup->array_blocks;
}

static hios_gpt_status_t validate_partition_table_layout(
    const gpt_header_info_t *primary,
    const gpt_header_info_t *backup)
{
    if (primary->entries_lba <= primary->current_lba ||
        primary->entries_lba > UINT64_MAX - primary->array_blocks ||
        primary->entries_lba + primary->array_blocks >
            primary->first_usable_lba) {
        return HIOS_GPT_BAD_ENTRY_ARRAY_RANGE;
    }
    if (backup->entries_lba <= backup->last_usable_lba ||
        backup->entries_lba > UINT64_MAX - backup->array_blocks ||
        backup->entries_lba + backup->array_blocks >
            backup->current_lba) {
        return HIOS_GPT_BAD_ENTRY_ARRAY_RANGE;
    }
    const uint64_t primary_end =
        primary->entries_lba + primary->array_blocks;
    const uint64_t backup_end =
        backup->entries_lba + backup->array_blocks;
    if (primary->entries_lba < backup_end &&
        backup->entries_lba < primary_end) {
        return HIOS_GPT_BAD_ENTRY_ARRAY_RANGE;
    }
    return HIOS_GPT_OK;
}

static const uint8_t *entry_at(
    const uint8_t *entries, uint32_t entry_size, uint32_t index)
{
    return entries + (size_t)entry_size * index;
}

static hios_gpt_status_t validate_partitions(
    const uint8_t *entries,
    const gpt_header_info_t *header,
    uint32_t *partition_count_out)
{
    if (entries == NULL || header == NULL || partition_count_out == NULL) {
        return HIOS_GPT_BAD_ARGUMENT;
    }
    uint32_t partition_count = 0u;
    for (uint32_t i = 0; i < header->entry_count; ++i) {
        const uint8_t *entry = entry_at(entries, header->entry_size, i);
        const uint8_t *type_guid = entry;
        const uint8_t *unique_guid = entry + 16u;
        if (bytes_are_zero(type_guid, 16u)) {
            if (!bytes_are_zero(entry, header->entry_size)) {
                return HIOS_GPT_BAD_PARTITION;
            }
            continue;
        }
        if (bytes_are_zero(unique_guid, 16u)) {
            return HIOS_GPT_BAD_PARTITION;
        }
        const uint64_t first_lba = read_le64(entry + 32u);
        const uint64_t last_lba = read_le64(entry + 40u);
        if (first_lba > last_lba ||
            first_lba < header->first_usable_lba ||
            last_lba > header->last_usable_lba) {
            return HIOS_GPT_BAD_PARTITION;
        }
        for (uint32_t j = 0; j < i; ++j) {
            const uint8_t *previous = entry_at(entries, header->entry_size, j);
            if (bytes_are_zero(previous, 16u)) {
                continue;
            }
            if (memcmp(unique_guid, previous + 16u, 16u) == 0) {
                return HIOS_GPT_DUPLICATE_PARTITION_GUID;
            }
            const uint64_t previous_first = read_le64(previous + 32u);
            const uint64_t previous_last = read_le64(previous + 40u);
            if (first_lba <= previous_last &&
                previous_first <= last_lba) {
                return HIOS_GPT_OVERLAPPING_PARTITIONS;
            }
        }
        partition_count++;
    }
    *partition_count_out = partition_count;
    return HIOS_GPT_OK;
}

static void copy_partition(
    hios_gpt_partition_t *destination,
    const uint8_t *entry)
{
    memcpy(destination->type_guid, entry, 16u);
    memcpy(destination->unique_guid, entry + 16u, 16u);
    destination->first_lba = read_le64(entry + 32u);
    destination->last_lba = read_le64(entry + 40u);
    destination->attributes = read_le64(entry + 48u);
    memcpy(destination->name_utf16le, entry + 56u, 72u);
}

hios_gpt_status_t hios_gpt_scan_read_only(
    const hios_block_session_t *session,
    void *workspace,
    size_t workspace_size,
    hios_gpt_partition_t *partitions,
    size_t partition_capacity,
    hios_gpt_disk_info_t *disk_info)
{
    if (disk_info != NULL) {
        memset(disk_info, 0, sizeof(*disk_info));
    }
    if (session == NULL || workspace == NULL || partitions == NULL ||
        disk_info == NULL || partition_capacity > HIOS_GPT_MAX_PARTITIONS) {
        return HIOS_GPT_BAD_ARGUMENT;
    }
    if (!session->active || session->device == NULL ||
        session->rights != HIOS_BLOCK_RIGHTS_READ_ONLY ||
        !session->device->initialized) {
        return HIOS_GPT_BAD_DEVICE;
    }
    const hios_block_geometry_t *geometry = &session->device->geometry;
    const uint32_t block_size = geometry->logical_block_size;
    if ((block_size != 512u && block_size != 4096u) ||
        geometry->block_count < 6u) {
        return HIOS_GPT_BAD_DEVICE;
    }
    const size_t required = hios_gpt_workspace_required(block_size);
    if (required == 0u || workspace_size < required) {
        return HIOS_GPT_WORKSPACE_TOO_SMALL;
    }

    uint8_t *base = workspace;
    uint8_t *mbr = base;
    uint8_t *primary_sector = base + block_size;
    uint8_t *backup_sector = base + (size_t)block_size * 2u;
    uint8_t *primary_entries = base + (size_t)block_size * 3u;
    uint8_t *backup_entries =
        primary_entries + HIOS_GPT_MAX_ARRAY_BYTES;

    hios_gpt_status_t gpt_status =
        read_one_block(session, 0u, mbr);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    gpt_status = validate_protective_mbr(mbr, geometry->block_count);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    const uint64_t backup_lba = geometry->block_count - 1u;
    gpt_status = read_one_block(session, 1u, primary_sector);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    gpt_status = read_one_block(session, backup_lba, backup_sector);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }

    gpt_header_info_t primary = {0};
    gpt_header_info_t backup = {0};
    gpt_status = parse_header(primary_sector, block_size,
                              geometry->block_count, 1u,
                              backup_lba, &primary);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    gpt_status = parse_header(backup_sector, block_size,
                              geometry->block_count, backup_lba,
                              1u, &backup);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    if (!headers_match(&primary, &backup)) {
        return HIOS_GPT_PRIMARY_BACKUP_MISMATCH;
    }
    gpt_status = validate_partition_table_layout(&primary, &backup);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }

    const size_t array_bytes = (size_t)primary.array_bytes;
    const size_t array_storage_bytes =
        (size_t)primary.array_blocks * block_size;
    gpt_status = read_block_range(
        session, primary.entries_lba, primary.array_blocks,
        primary_entries, array_storage_bytes);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    gpt_status = read_block_range(
        session, backup.entries_lba, backup.array_blocks,
        backup_entries, array_storage_bytes);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    if (crc32_ieee(primary_entries, array_bytes) != primary.array_crc32 ||
        crc32_ieee(backup_entries, array_bytes) != backup.array_crc32) {
        return HIOS_GPT_BAD_ENTRY_ARRAY_CRC;
    }
    if (memcmp(primary_entries, backup_entries, array_bytes) != 0) {
        return HIOS_GPT_PRIMARY_BACKUP_MISMATCH;
    }

    uint32_t partition_count = 0u;
    gpt_status = validate_partitions(
        primary_entries, &primary, &partition_count);
    if (gpt_status != HIOS_GPT_OK) {
        return gpt_status;
    }
    if (partition_count > partition_capacity) {
        return HIOS_GPT_OUTPUT_TOO_SMALL;
    }

    size_t output_index = 0u;
    for (uint32_t i = 0; i < primary.entry_count; ++i) {
        const uint8_t *entry = entry_at(primary_entries,
                                        primary.entry_size, i);
        if (bytes_are_zero(entry, 16u)) {
            continue;
        }
        copy_partition(&partitions[output_index++], entry);
    }

    memcpy(disk_info->disk_guid, primary.disk_guid, 16u);
    disk_info->entry_count = primary.entry_count;
    disk_info->entry_size = primary.entry_size;
    disk_info->entry_array_crc32 = primary.array_crc32;
    disk_info->partition_count = partition_count;
    disk_info->first_usable_lba = primary.first_usable_lba;
    disk_info->last_usable_lba = primary.last_usable_lba;
    disk_info->block_count = geometry->block_count;
    disk_info->logical_block_size = block_size;
    return HIOS_GPT_OK;
}

const char *hios_gpt_status_string(hios_gpt_status_t status)
{
    static const char *const names[] = {
        "ok", "bad_argument", "bad_device", "block_io_error",
        "workspace_too_small", "bad_protective_mbr", "bad_signature",
        "unsupported_revision", "bad_header", "bad_header_crc",
        "bad_entry_geometry", "bad_entry_array_range", "bad_entry_array_crc",
        "primary_backup_mismatch", "bad_partition",
        "duplicate_partition_guid", "overlapping_partitions",
        "output_too_small"
    };
    const size_t count = sizeof(names) / sizeof(names[0]);
    return (unsigned)status < count ? names[status] : "unknown";
}
