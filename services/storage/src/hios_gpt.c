/* HIOS read-only GPT validator. SPDX-License-Identifier: MIT. */
#include "hios_gpt.h"
#include <string.h>

#define GPT_SIG "EFI PART"
#define GPT_REVISION 0x00010000u
#define GPT_HEADER_MIN 92u
#define GPT_MBR_OFFSET 446u
#define GPT_MBR_ENTRY_SIZE 16u
#define GPT_MBR_SIGNATURE_OFFSET 510u
#define GPT_MBR_PROTECTIVE 0xeeu

static int ranges_overlap(const void *a_ptr, size_t a_bytes, const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr, b = (uintptr_t)b_ptr;
    if (a_bytes == 0u || b_bytes == 0u) return 0;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

typedef struct {
    uint64_t current_lba, backup_lba, first_usable, last_usable, entries_lba;
    uint8_t disk_guid[16];
    uint32_t entry_count, entry_size, entries_crc, header_size;
} parsed_header_t;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t le64(const uint8_t *p)
{
    return (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32);
}
static int all_zero(const uint8_t *p, size_t n)
{
    uint8_t v = 0;
    for (size_t i = 0; i < n; ++i) v |= p[i];
    return v == 0;
}
static uint32_t crc_update(uint32_t crc, uint8_t value)
{
    crc ^= value;
    for (unsigned i = 0; i < 8u; ++i)
        crc = (crc >> 1) ^ (0xedb88320u & (uint32_t)-(int32_t)(crc & 1u));
    return crc;
}
static uint32_t crc_bytes(const uint8_t *data, size_t length)
{
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < length; ++i) crc = crc_update(crc, data[i]);
    return ~crc;
}
static uint32_t crc_header(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xffffffffu;
    for (uint32_t i = 0; i < length; ++i) {
        const uint8_t value = (i >= 16u && i < 20u) ? 0u : data[i];
        crc = crc_update(crc, value);
    }
    return ~crc;
}
static hios_gpt_status_t read_blocks(const hios_block_device_t *device,
                                     uint64_t lba, uint32_t count,
                                     void *workspace, size_t workspace_bytes)
{
    if (count == 0u || workspace == 0) return HIOS_GPT_BAD_ARGUMENT;
    if (lba >= device->block_count || (uint64_t)count > device->block_count - lba)
        return HIOS_GPT_BLOCK_ERROR;
    const uint64_t total = (uint64_t)count * device->block_size;
    if (total > SIZE_MAX || workspace_bytes < (size_t)total)
        return HIOS_GPT_WORKSPACE_TOO_SMALL;
    uint32_t done = 0;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > device->max_transfer_blocks) chunk = device->max_transfer_blocks;
        const size_t bytes = (size_t)chunk * device->block_size;
        if (hios_block_read(device, lba + done, chunk,
                            (uint8_t *)workspace + (size_t)done * device->block_size,
                            bytes) != HIOS_BLOCK_OK)
            return HIOS_GPT_BLOCK_ERROR;
        done += chunk;
    }
    return HIOS_GPT_OK;
}
static hios_gpt_status_t read_header(const hios_block_device_t *device,
                                     uint64_t lba, uint64_t expected_backup,
                                     parsed_header_t *out, uint8_t *sector)
{
    if (hios_block_read(device, lba, 1u, sector, device->block_size) != HIOS_BLOCK_OK)
        return HIOS_GPT_BLOCK_ERROR;
    if (memcmp(sector, GPT_SIG, 8u) != 0) return HIOS_GPT_BAD_HEADER;
    const uint32_t revision = le32(sector + 8u);
    const uint32_t header_size = le32(sector + 12u);
    if (revision != GPT_REVISION) return HIOS_GPT_UNSUPPORTED;
    if (header_size < GPT_HEADER_MIN || header_size > device->block_size ||
        le32(sector + 20u) != 0u) return HIOS_GPT_BAD_HEADER;
    if (crc_header(sector, header_size) != le32(sector + 16u))
        return HIOS_GPT_BAD_HEADER_CRC;

    out->header_size = header_size;
    out->current_lba = le64(sector + 24u);
    out->backup_lba = le64(sector + 32u);
    out->first_usable = le64(sector + 40u);
    out->last_usable = le64(sector + 48u);
    memcpy(out->disk_guid, sector + 56u, 16u);
    out->entries_lba = le64(sector + 72u);
    out->entry_count = le32(sector + 80u);
    out->entry_size = le32(sector + 84u);
    out->entries_crc = le32(sector + 88u);
    if (out->current_lba != lba || out->backup_lba != expected_backup ||
        out->first_usable < 2u || out->first_usable > out->last_usable ||
        out->last_usable >= device->block_count - 1u ||
        all_zero(out->disk_guid, sizeof(out->disk_guid)) ||
        out->entry_count == 0u || out->entry_count > HIOS_GPT_MAX_ENTRIES ||
        out->entry_size < HIOS_GPT_MIN_ENTRY_SIZE ||
        out->entry_size > HIOS_GPT_MAX_ENTRY_SIZE ||
        (out->entry_size & 7u) != 0u)
        return HIOS_GPT_BAD_HEADER;
    return HIOS_GPT_OK;
}
static hios_gpt_status_t validate_header_array_range(
    const hios_block_device_t *device, const parsed_header_t *header,
    int primary, uint32_t *array_sectors, size_t *array_bytes)
{
    const uint64_t bytes = (uint64_t)header->entry_count * header->entry_size;
    if (bytes == 0u || bytes > HIOS_GPT_MAX_ARRAY_BYTES)
        return HIOS_GPT_BAD_ARRAY;
    const uint64_t sectors = (bytes + device->block_size - 1u) / device->block_size;
    if (sectors == 0u || sectors > UINT32_MAX ||
        header->entries_lba >= device->block_count ||
        sectors > device->block_count - header->entries_lba)
        return HIOS_GPT_BAD_ARRAY;
    const uint64_t end = header->entries_lba + sectors;
    if (primary) {
        if (header->entries_lba <= 1u || end > header->first_usable)
            return HIOS_GPT_BAD_ARRAY;
    } else {
        if (header->entries_lba <= header->last_usable ||
            end > header->current_lba)
            return HIOS_GPT_BAD_ARRAY;
    }
    *array_sectors = (uint32_t)sectors;
    *array_bytes = (size_t)bytes;
    return HIOS_GPT_OK;
}
static hios_gpt_status_t validate_mbr(const hios_block_device_t *device,
                                      uint8_t *sector)
{
    if (hios_block_read(device, 0u, 1u, sector, device->block_size) != HIOS_BLOCK_OK)
        return HIOS_GPT_BLOCK_ERROR;
    if (sector[GPT_MBR_SIGNATURE_OFFSET] != 0x55u ||
        sector[GPT_MBR_SIGNATURE_OFFSET + 1u] != 0xaau)
        return HIOS_GPT_BAD_MBR;
    unsigned protective = 0;
    for (unsigned i = 0; i < 4u; ++i) {
        const uint8_t *entry = sector + GPT_MBR_OFFSET + i * GPT_MBR_ENTRY_SIZE;
        if (entry[4] == 0u) {
            if (!all_zero(entry, GPT_MBR_ENTRY_SIZE)) return HIOS_GPT_BAD_MBR;
            continue;
        }
        if (entry[4] != GPT_MBR_PROTECTIVE) return HIOS_GPT_UNSUPPORTED;
        ++protective;
        const uint32_t start = le32(entry + 8u);
        const uint32_t size = le32(entry + 12u);
        const uint32_t expected = device->block_count - 1u > UINT32_MAX
            ? UINT32_MAX : (uint32_t)(device->block_count - 1u);
        if (start != 1u || size != expected) return HIOS_GPT_BAD_MBR;
    }
    return protective == 1u ? HIOS_GPT_OK : HIOS_GPT_BAD_MBR;
}
static hios_gpt_status_t validate_entries(const uint8_t *array,
                                          const parsed_header_t *header,
                                          uint64_t first_usable,
                                          uint64_t last_usable,
                                          uint32_t *active_count)
{
    uint32_t active = 0;
    for (uint32_t i = 0; i < header->entry_count; ++i) {
        const uint8_t *entry = array + (size_t)i * header->entry_size;
        if (all_zero(entry, 16u)) {
            if (!all_zero(entry, header->entry_size)) return HIOS_GPT_BAD_PARTITION;
            continue;
        }
        if (all_zero(entry + 16u, 16u)) return HIOS_GPT_BAD_PARTITION;
        const uint64_t first = le64(entry + 32u);
        const uint64_t last = le64(entry + 40u);
        if (first < first_usable || last > last_usable || first > last)
            return HIOS_GPT_BAD_PARTITION;
        for (uint32_t j = 0; j < i; ++j) {
            const uint8_t *previous = array + (size_t)j * header->entry_size;
            if (all_zero(previous, 16u)) continue;
            if (memcmp(entry + 16u, previous + 16u, 16u) == 0)
                return HIOS_GPT_BAD_PARTITION;
            const uint64_t pfirst = le64(previous + 32u);
            const uint64_t plast = le64(previous + 40u);
            if (first <= plast && pfirst <= last) return HIOS_GPT_OVERLAP;
        }
        ++active;
    }
    *active_count = active;
    return HIOS_GPT_OK;
}
/*
 * The primary and backup GPT entry arrays are required to be identical.
 * CRC32 detects accidental damage but is not collision resistant, so retain
 * the primary array in workspace and compare the backup one block at a time.
 */
static hios_gpt_status_t compare_backup_array(
    const hios_block_device_t *device,uint64_t backup_lba,
    const uint8_t *primary_array,size_t array_bytes,
    uint32_t expected_crc,uint8_t *sector)
{
    uint32_t crc=0xffffffffu;
    size_t offset=0u;
    while(offset<array_bytes){
        if(hios_block_read(device,backup_lba,1u,sector,
                           device->block_size)!=HIOS_BLOCK_OK)
            return HIOS_GPT_BLOCK_ERROR;
        size_t chunk=array_bytes-offset;
        if(chunk>device->block_size)chunk=device->block_size;
        if(memcmp(primary_array+offset,sector,chunk)!=0)
            return HIOS_GPT_BACKUP_MISMATCH;
        for(size_t i=0u;i<chunk;i++)
            crc=crc_update(crc,sector[i]);
        offset+=chunk;
        ++backup_lba;
    }
    return ~crc==expected_crc?HIOS_GPT_OK:HIOS_GPT_BAD_ARRAY_CRC;
}
static int headers_match(const parsed_header_t *a, const parsed_header_t *b)
{
    return memcmp(a->disk_guid, b->disk_guid, 16u) == 0 &&
        a->first_usable == b->first_usable && a->last_usable == b->last_usable &&
        a->entry_count == b->entry_count && a->entry_size == b->entry_size &&
        a->entries_crc == b->entries_crc;
}

hios_gpt_status_t hios_gpt_validate(const hios_block_device_t *device,
                                    void *workspace, size_t workspace_bytes,
                                    hios_gpt_info_t *result)
{
    if (device == 0 || workspace == 0 || result == 0)
        return HIOS_GPT_BAD_ARGUMENT;
    if (ranges_overlap(device, sizeof(*device), workspace, workspace_bytes) ||
        ranges_overlap(device, sizeof(*device), result, sizeof(*result)) ||
        ranges_overlap(workspace, workspace_bytes, result, sizeof(*result)))
        return HIOS_GPT_BAD_ARGUMENT;
    if (hios_block_device_validate(device) != HIOS_BLOCK_OK ||
        device->block_count < 6u || device->block_size > HIOS_BLOCK_MAX_SIZE)
        return HIOS_GPT_BAD_ARGUMENT;

    uint8_t sector[HIOS_BLOCK_MAX_SIZE];
    hios_gpt_status_t status = validate_mbr(device, sector);
    if (status != HIOS_GPT_OK) return status;

    parsed_header_t primary, backup;
    const uint64_t last_lba = device->block_count - 1u;
    status = read_header(device, 1u, last_lba, &primary, sector);
    if (status != HIOS_GPT_OK) return status;

    uint32_t primary_sectors = 0;
    size_t primary_bytes = 0;
    status = validate_header_array_range(device, &primary, 1,
                                         &primary_sectors, &primary_bytes);
    if (status != HIOS_GPT_OK) return status;
    const uint64_t primary_workspace = (uint64_t)primary_sectors * device->block_size;
    if (primary_workspace > workspace_bytes) return HIOS_GPT_WORKSPACE_TOO_SMALL;
    status = read_blocks(device, primary.entries_lba, primary_sectors,
                         workspace, workspace_bytes);
    if (status != HIOS_GPT_OK) return status;
    if (crc_bytes((const uint8_t *)workspace, primary_bytes) != primary.entries_crc)
        return HIOS_GPT_BAD_ARRAY_CRC;
    uint32_t active_count = 0;
    status = validate_entries((const uint8_t *)workspace, &primary,
                              primary.first_usable, primary.last_usable, &active_count);
    if (status != HIOS_GPT_OK) return status;

    status = read_header(device, last_lba, 1u, &backup, sector);
    if (status != HIOS_GPT_OK) return status;
    if (!headers_match(&primary, &backup)) return HIOS_GPT_BACKUP_MISMATCH;
    uint32_t backup_sectors = 0;
    size_t backup_bytes = 0;
    status = validate_header_array_range(device, &backup, 0,
                                         &backup_sectors, &backup_bytes);
    if (status != HIOS_GPT_OK) return status;
    if (backup_bytes != primary_bytes || backup_sectors != primary_sectors)
        return HIOS_GPT_BACKUP_MISMATCH;
    const uint64_t backup_workspace = (uint64_t)backup_sectors * device->block_size;
    if (backup_workspace > workspace_bytes) return HIOS_GPT_WORKSPACE_TOO_SMALL;
    status = compare_backup_array(device,backup.entries_lba,
        (const uint8_t *)workspace,backup_bytes,backup.entries_crc,sector);
    if (status != HIOS_GPT_OK) return status;

    result->block_size = device->block_size;
    result->block_count = device->block_count;
    result->first_usable_lba = primary.first_usable;
    result->last_usable_lba = primary.last_usable;
    result->primary_entries_lba = primary.entries_lba;
    result->backup_entries_lba = backup.entries_lba;
    result->entry_count = primary.entry_count;
    result->entry_size = primary.entry_size;
    result->partition_count = active_count;
    result->entries_crc32 = primary.entries_crc;
    return HIOS_GPT_OK;
}

hios_gpt_status_t hios_gpt_get_partition(const hios_block_device_t *device,
                                         void *workspace, size_t workspace_bytes,
                                         uint32_t active_ordinal,
                                         hios_gpt_partition_t *partition)
{
    if (partition == 0 || device == 0 || workspace == 0)
        return HIOS_GPT_BAD_ARGUMENT;
    if (ranges_overlap(device, sizeof(*device), workspace, workspace_bytes) ||
        ranges_overlap(device, sizeof(*device), partition, sizeof(*partition)) ||
        ranges_overlap(workspace, workspace_bytes, partition, sizeof(*partition)))
        return HIOS_GPT_BAD_ARGUMENT;
    hios_gpt_info_t info;
    hios_gpt_status_t status = hios_gpt_validate(device, workspace, workspace_bytes, &info);
    if (status != HIOS_GPT_OK) return status;
    if (active_ordinal >= info.partition_count) return HIOS_GPT_BAD_PARTITION;
    const uint64_t bytes = (uint64_t)info.entry_count * info.entry_size;
    const uint32_t sectors = (uint32_t)((bytes + device->block_size - 1u) / device->block_size);
    status = read_blocks(device, info.primary_entries_lba, sectors, workspace, workspace_bytes);
    if (status != HIOS_GPT_OK) return status;
    const uint8_t *array = (const uint8_t *)workspace;
    uint32_t ordinal = 0;
    for (uint32_t i = 0; i < info.entry_count; ++i) {
        const uint8_t *entry = array + (size_t)i * info.entry_size;
        if (all_zero(entry, 16u)) continue;
        if (ordinal++ != active_ordinal) continue;
        memcpy(partition->type_guid, entry, 16u);
        memcpy(partition->unique_guid, entry + 16u, 16u);
        partition->first_lba = le64(entry + 32u);
        partition->last_lba = le64(entry + 40u);
        partition->attributes = le64(entry + 48u);
        return HIOS_GPT_OK;
    }
    return HIOS_GPT_BAD_PARTITION;
}
