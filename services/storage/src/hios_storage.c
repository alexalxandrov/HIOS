/* HIOS GPT-to-ext2 read-only mount bridge. SPDX-License-Identifier: MIT. */
#include "hios_storage.h"

hios_storage_status_t hios_storage_mount_gpt_ext2(
    const hios_block_device_t *device, uint32_t partition_ordinal,
    void *workspace, size_t workspace_bytes, hios_ext2_volume_t *volume)
{
    if (device == 0 || workspace == 0 || volume == 0)
        return HIOS_STORAGE_BAD_ARGUMENT;
    if (workspace_bytes < HIOS_STORAGE_WORKSPACE_BYTES)
        return HIOS_STORAGE_WORKSPACE_TOO_SMALL;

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
