/*
 * Bounded read-only GPT parser.
 * Host/image-backed prototype; no repair or write operation exists.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_GPT_H
#define HIOS_GPT_H

#include "hios_block.h"

#include <stddef.h>
#include <stdint.h>

#define HIOS_GPT_MAX_PARTITIONS 128u
#define HIOS_GPT_MIN_ENTRY_SIZE 128u
#define HIOS_GPT_MAX_ENTRY_SIZE 512u
#define HIOS_GPT_MAX_ARRAY_BYTES 65536u
#define HIOS_GPT_HEADER_MIN_SIZE 92u

typedef enum {
    HIOS_GPT_OK = 0,
    HIOS_GPT_BAD_ARGUMENT,
    HIOS_GPT_BAD_DEVICE,
    HIOS_GPT_BLOCK_IO_ERROR,
    HIOS_GPT_WORKSPACE_TOO_SMALL,
    HIOS_GPT_BAD_PROTECTIVE_MBR,
    HIOS_GPT_BAD_SIGNATURE,
    HIOS_GPT_UNSUPPORTED_REVISION,
    HIOS_GPT_BAD_HEADER,
    HIOS_GPT_BAD_HEADER_CRC,
    HIOS_GPT_BAD_ENTRY_GEOMETRY,
    HIOS_GPT_BAD_ENTRY_ARRAY_RANGE,
    HIOS_GPT_BAD_ENTRY_ARRAY_CRC,
    HIOS_GPT_PRIMARY_BACKUP_MISMATCH,
    HIOS_GPT_BAD_PARTITION,
    HIOS_GPT_DUPLICATE_PARTITION_GUID,
    HIOS_GPT_OVERLAPPING_PARTITIONS,
    HIOS_GPT_OUTPUT_TOO_SMALL
} hios_gpt_status_t;

typedef struct {
    uint8_t type_guid[16];
    uint8_t unique_guid[16];
    uint64_t first_lba;
    uint64_t last_lba;
    uint64_t attributes;
    uint8_t name_utf16le[72];
} hios_gpt_partition_t;

typedef struct {
    uint8_t disk_guid[16];
    uint32_t entry_count;
    uint32_t entry_size;
    uint32_t entry_array_crc32;
    uint32_t partition_count;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint64_t block_count;
    uint32_t logical_block_size;
} hios_gpt_disk_info_t;

/*
 * Returns the worst-case caller workspace for the supported entry limits.
 * Workspace holds MBR, two headers and two copies of a bounded entry array.
 */
size_t hios_gpt_workspace_required(uint32_t logical_block_size);

hios_gpt_status_t hios_gpt_scan_read_only(
    const hios_block_session_t *session,
    void *workspace,
    size_t workspace_size,
    hios_gpt_partition_t *partitions,
    size_t partition_capacity,
    hios_gpt_disk_info_t *disk_info);

const char *hios_gpt_status_string(hios_gpt_status_t status);

#endif
