/* HIOS GPT-to-ext2 read-only mount bridge. SPDX-License-Identifier: MIT. */
#include "hios_storage.h"
#include <stdint.h>

static int ranges_overlap(const void *a_ptr, size_t a_bytes, const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr, b = (uintptr_t)b_ptr;
    if (a_bytes == 0u || b_bytes == 0u) return 0;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

hios_storage_status_t hios_storage_mount_gpt_ext2(
    const hios_block_device_t *device, uint32_t partition_ordinal,
    void *workspace, size_t workspace_bytes, hios_ext2_volume_t *volume)
{
    if (device == 0 || workspace == 0 || volume == 0)
        return HIOS_STORAGE_BAD_ARGUMENT;
    if (workspace_bytes < HIOS_STORAGE_WORKSPACE_BYTES)
        return HIOS_STORAGE_WORKSPACE_TOO_SMALL;
    if (ranges_overlap(device, sizeof(*device), volume, sizeof(*volume)) ||
        ranges_overlap(workspace, workspace_bytes, volume, sizeof(*volume)) ||
        ranges_overlap(workspace, workspace_bytes, device, sizeof(*device)))
        return HIOS_STORAGE_BAD_ARGUMENT;

    hios_gpt_info_t info;
    if (hios_gpt_validate(device, workspace, workspace_bytes, &info) != HIOS_GPT_OK)
        return HIOS_STORAGE_GPT_ERROR;

    hios_gpt_partition_t partition;
    if (hios_gpt_get_partition(device, workspace, workspace_bytes,
                               partition_ordinal, &partition) != HIOS_GPT_OK)
        return HIOS_STORAGE_GPT_ERROR;
    if (partition.first_lba > partition.last_lba ||
        partition.last_lba >= device->block_count)
        return HIOS_STORAGE_GPT_ERROR;

    const uint64_t partition_blocks = partition.last_lba - partition.first_lba + 1u;
    if (hios_ext2_mount(device, partition.first_lba, partition_blocks,
                        workspace, workspace_bytes, volume) != HIOS_EXT2_OK)
        return HIOS_STORAGE_EXT2_ERROR;
    return HIOS_STORAGE_OK;
}
