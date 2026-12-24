/* HIOS GPT-to-ext2 read-only mount bridge. SPDX-License-Identifier: MIT. */
#ifndef HIOS_STORAGE_H
#define HIOS_STORAGE_H
#include <stddef.h>
#include <stdint.h>
#include "hios_ext2.h"
#include "hios_gpt.h"

#define HIOS_STORAGE_WORKSPACE_BYTES (HIOS_GPT_MAX_ARRAY_BYTES + HIOS_BLOCK_MAX_SIZE)

typedef enum {
    HIOS_STORAGE_OK = 0,
    HIOS_STORAGE_BAD_ARGUMENT = -1,
    HIOS_STORAGE_WORKSPACE_TOO_SMALL = -2,
    HIOS_STORAGE_GPT_ERROR = -3,
    HIOS_STORAGE_EXT2_ERROR = -4
} hios_storage_status_t;

/*
 * Validate the whole GPT, select a zero-based non-empty partition ordinal,
 * and mount it as read-only ext2. workspace must be at least
 * HIOS_STORAGE_WORKSPACE_BYTES. No writes or fallback partition guesses.
 */
hios_storage_status_t hios_storage_mount_gpt_ext2(
    const hios_block_device_t *device, uint32_t partition_ordinal,
    void *workspace, size_t workspace_bytes, hios_ext2_volume_t *volume);

#endif
