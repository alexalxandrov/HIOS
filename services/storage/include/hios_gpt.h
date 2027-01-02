/* HIOS read-only GPT validator. SPDX-License-Identifier: MIT. */
#ifndef HIOS_GPT_H
#define HIOS_GPT_H

#include <stddef.h>
#include <stdint.h>
#include "hios_block.h"

#define HIOS_GPT_MAX_ENTRIES 128u
#define HIOS_GPT_MIN_ENTRY_SIZE 128u
#define HIOS_GPT_MAX_ENTRY_SIZE 512u
#define HIOS_GPT_MAX_ARRAY_BYTES (HIOS_GPT_MAX_ENTRIES * HIOS_GPT_MAX_ENTRY_SIZE)

typedef enum {
    HIOS_GPT_OK = 0,
    HIOS_GPT_BAD_ARGUMENT = -1,
    HIOS_GPT_BLOCK_ERROR = -2,
    HIOS_GPT_BAD_MBR = -3,
    HIOS_GPT_BAD_HEADER = -4,
    HIOS_GPT_BAD_HEADER_CRC = -5,
    HIOS_GPT_BAD_ARRAY = -6,
    HIOS_GPT_BAD_ARRAY_CRC = -7,
    HIOS_GPT_BAD_PARTITION = -8,
    HIOS_GPT_OVERLAP = -9,
    HIOS_GPT_BACKUP_MISMATCH = -10,
    HIOS_GPT_WORKSPACE_TOO_SMALL = -11,
    HIOS_GPT_UNSUPPORTED = -12
} hios_gpt_status_t;

typedef struct {
    uint8_t type_guid[16];
    uint8_t unique_guid[16];
    uint64_t first_lba;
    uint64_t last_lba;
    uint64_t attributes;
} hios_gpt_partition_t;

typedef struct {
    uint32_t block_size;
    uint64_t block_count;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint64_t primary_entries_lba;
    uint64_t backup_entries_lba;
    uint32_t entry_count;
    uint32_t entry_size;
    uint32_t partition_count;
    uint32_t entries_crc32;
} hios_gpt_info_t;

/*
 * Validate protective MBR, primary and backup GPT headers, byte-identical
 * primary/backup partition arrays, CRCs, GUID uniqueness, usable ranges and
 * non-overlapping extents. On success, workspace retains the validated
 * primary array snapshot for hios_gpt_get_partition(); that call does not
 * reread mutable media. workspace must hold the sector-rounded entry array.
 * No writes are possible through the block contract.
 */
hios_gpt_status_t hios_gpt_validate(const hios_block_device_t *device,
                                    void *workspace,
                                    size_t workspace_bytes,
                                    hios_gpt_info_t *result);

/* Return the zero-based active partition ordinal from a freshly validated GPT. */
hios_gpt_status_t hios_gpt_get_partition(const hios_block_device_t *device,
                                         void *workspace,
                                         size_t workspace_bytes,
                                         uint32_t active_ordinal,
                                         hios_gpt_partition_t *partition);

#endif
