/* HIOS bounded ext4 profile probe. SPDX-License-Identifier: MIT. */
#include "hios_ext4.h"

#include <string.h>

#define EXT4_MAGIC UINT16_C(0xef53)
#define EXT4_REV_DYNAMIC 1u

#define EXT4_STATE_VALID UINT16_C(0x0001)
#define EXT4_STATE_ERROR UINT16_C(0x0002)

#define EXT4_FEATURE_COMPAT_ALLOWED UINT32_C(0x0000)

#define EXT4_FEATURE_INCOMPAT_FILETYPE UINT32_C(0x0002)
#define EXT4_FEATURE_INCOMPAT_RECOVER UINT32_C(0x0004)
#define EXT4_FEATURE_INCOMPAT_EXTENTS UINT32_C(0x0040)
#define EXT4_FEATURE_INCOMPAT_REQUIRED \
    (EXT4_FEATURE_INCOMPAT_FILETYPE | EXT4_FEATURE_INCOMPAT_EXTENTS)

#define EXT4_FEATURE_RO_COMPAT_SPARSE_SUPER UINT32_C(0x0001)
#define EXT4_FEATURE_RO_COMPAT_LARGE_FILE UINT32_C(0x0002)
#define EXT4_FEATURE_RO_COMPAT_ALLOWED \
    (EXT4_FEATURE_RO_COMPAT_SPARSE_SUPER | EXT4_FEATURE_RO_COMPAT_LARGE_FILE)

static uint16_t read_le16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] |
                      ((uint16_t)bytes[1] << 8));
}

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) |
           ((uint32_t)bytes[3] << 24);
}

static uint64_t ceil_div_u64(uint64_t value, uint64_t divisor)
{
    return value / divisor + ((value % divisor) != 0u ? 1u : 0u);
}

static int is_power_of_two_u32(uint32_t value)
{
    return value != 0u && (value & (value - 1u)) == 0u;
}

hios_ext4_status_t hios_ext4_probe(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_probe_result_t *result)
{
    if (result == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(result, 0, sizeof(*result));

    if (device == NULL || workspace == NULL || partition_block_count == 0u)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (hios_block_device_validate(device) != HIOS_BLOCK_OK)
        return HIOS_EXT4_BAD_GEOMETRY;
    if (partition_start_lba >= device->block_count ||
        partition_block_count > device->block_count - partition_start_lba)
        return HIOS_EXT4_BAD_ARGUMENT;

    const size_t required_workspace =
        device->block_size == 512u ? HIOS_EXT4_SUPERBLOCK_BYTES : 4096u;
    if (workspace_bytes < required_workspace)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    const uint8_t *superblock = NULL;
    hios_block_status_t block_status;
    if (device->block_size == 512u) {
        if (partition_block_count < 4u)
            return HIOS_EXT4_BAD_ARGUMENT;
        block_status = hios_block_read(
            device, partition_start_lba + 2u, 2u,
            workspace, HIOS_EXT4_SUPERBLOCK_BYTES);
        superblock = (const uint8_t *)workspace;
    } else {
        if (partition_block_count < 1u)
            return HIOS_EXT4_BAD_ARGUMENT;
        block_status = hios_block_read(
            device, partition_start_lba, 1u, workspace, 4096u);
        superblock = (const uint8_t *)workspace + HIOS_EXT4_SUPERBLOCK_OFFSET;
    }
    if (block_status != HIOS_BLOCK_OK) return HIOS_EXT4_BLOCK_ERROR;

    if (read_le16(superblock + 0x38u) != EXT4_MAGIC)
        return HIOS_EXT4_BAD_SUPERBLOCK;

    const uint32_t inode_count = read_le32(superblock + 0x00u);
    const uint32_t block_count = read_le32(superblock + 0x04u);
    const uint32_t reserved_block_count = read_le32(superblock + 0x08u);
    const uint32_t free_block_count = read_le32(superblock + 0x0cu);
    const uint32_t free_inode_count = read_le32(superblock + 0x10u);
    const uint32_t first_data_block = read_le32(superblock + 0x14u);
    const uint32_t log_block_size = read_le32(superblock + 0x18u);
    const uint32_t log_cluster_size = read_le32(superblock + 0x1cu);
    const uint32_t blocks_per_group = read_le32(superblock + 0x20u);
    const uint32_t inodes_per_group = read_le32(superblock + 0x28u);
    const uint16_t state = read_le16(superblock + 0x3au);
    const uint32_t revision = read_le32(superblock + 0x4cu);
    const uint16_t inode_size = read_le16(superblock + 0x58u);
    const uint16_t block_group_number = read_le16(superblock + 0x5au);
    const uint32_t feature_compat = read_le32(superblock + 0x5cu);
    const uint32_t feature_incompat = read_le32(superblock + 0x60u);
    const uint32_t feature_ro_compat = read_le32(superblock + 0x64u);
    const uint32_t block_count_high = read_le32(superblock + 0x150u);

    if ((feature_incompat & EXT4_FEATURE_INCOMPAT_RECOVER) != 0u)
        return HIOS_EXT4_NEEDS_RECOVERY;
    if (feature_compat != EXT4_FEATURE_COMPAT_ALLOWED ||
        (feature_incompat & ~EXT4_FEATURE_INCOMPAT_REQUIRED) != 0u ||
        (feature_ro_compat & ~EXT4_FEATURE_RO_COMPAT_ALLOWED) != 0u ||
        (feature_incompat & EXT4_FEATURE_INCOMPAT_REQUIRED) !=
            EXT4_FEATURE_INCOMPAT_REQUIRED)
        return HIOS_EXT4_UNSUPPORTED;

    if (block_count_high != 0u || revision != EXT4_REV_DYNAMIC ||
        block_group_number != 0u ||
        (state & EXT4_STATE_VALID) == 0u ||
        (state & EXT4_STATE_ERROR) != 0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    if (log_block_size > 2u || log_cluster_size != log_block_size)
        return HIOS_EXT4_BAD_GEOMETRY;

    const uint32_t block_size = UINT32_C(1024) << log_block_size;
    if (block_size < device->block_size ||
        block_size % device->block_size != 0u)
        return HIOS_EXT4_BAD_GEOMETRY;

    const uint32_t expected_first_data = block_size == 1024u ? 1u : 0u;
    if (first_data_block != expected_first_data ||
        block_count <= first_data_block || inode_count == 0u ||
        free_block_count > block_count ||
        reserved_block_count > block_count ||
        free_inode_count > inode_count ||
        blocks_per_group == 0u || inodes_per_group == 0u ||
        (uint64_t)blocks_per_group > (uint64_t)block_size * 8u ||
        (uint64_t)inodes_per_group > (uint64_t)block_size * 8u)
        return HIOS_EXT4_CORRUPT_METADATA;

    if (inode_size < 128u || inode_size > block_size ||
        (inode_size % 4u) != 0u || !is_power_of_two_u32(inode_size))
        return HIOS_EXT4_BAD_GEOMETRY;

    const uint64_t sectors_per_fs_block = block_size / device->block_size;
    if (sectors_per_fs_block == 0u ||
        (uint64_t)block_count > partition_block_count / sectors_per_fs_block)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t data_blocks = (uint64_t)block_count - first_data_block;
    const uint64_t group_count64 =
        ceil_div_u64(data_blocks, blocks_per_group);
    const uint64_t inode_capacity =
        group_count64 * (uint64_t)inodes_per_group;
    if (group_count64 == 0u || group_count64 > UINT32_MAX ||
        inode_capacity < inode_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    result->partition_start_lba = partition_start_lba;
    result->partition_block_count = partition_block_count;
    result->filesystem_block_count = block_count;
    result->block_size = block_size;
    result->inode_count = inode_count;
    result->free_inode_count = free_inode_count;
    result->first_data_block = first_data_block;
    result->blocks_per_group = blocks_per_group;
    result->inodes_per_group = inodes_per_group;
    result->inode_size = inode_size;
    result->group_count = (uint32_t)group_count64;
    result->feature_compat = feature_compat;
    result->feature_incompat = feature_incompat;
    result->feature_ro_compat = feature_ro_compat;
    memcpy(result->uuid, superblock + 0x68u, sizeof(result->uuid));

    return HIOS_EXT4_OK;
}
