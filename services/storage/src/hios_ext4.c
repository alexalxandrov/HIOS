/* HIOS bounded ext4 read-only backend. SPDX-License-Identifier: MIT. */
#include "hios_ext4.h"

#include <string.h>

#define EXT4_MAGIC UINT16_C(0xef53)
#define EXT4_FEATURE_COMPAT_HAS_JOURNAL UINT32_C(0x0004)
#define EXT4_JOURNAL_UUID_OFFSET 0x0d0u
#define EXT4_JOURNAL_INUM_OFFSET 0x0e0u
#define EXT4_JOURNAL_DEV_OFFSET 0x0e4u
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

#define EXT4_GROUP_DESC_BYTES 32u
#define EXT4_EXTENT_MAGIC UINT16_C(0xf30a)
#define EXT4_INODE_FLAG_EXTENTS UINT32_C(0x00080000)
#define EXT4_INODE_MODE_TYPE UINT16_C(0xf000)
#define EXT4_INODE_MODE_DIRECTORY UINT16_C(0x4000)
#define EXT4_INODE_MODE_REGULAR UINT16_C(0x8000)
#define EXT4_EXTENT_UNWRITTEN_THRESHOLD UINT32_C(32768)

static uint16_t read_le16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static uint64_t ceil_div_u64(uint64_t value, uint64_t divisor)
{
    return value / divisor + ((value % divisor) != 0u ? 1u : 0u);
}

static int is_power_of_two_u32(uint32_t value)
{
    return value != 0u && (value & (value - 1u)) == 0u;
}

static hios_ext4_status_t read_fs_block(
    const hios_ext4_volume_t *volume,
    uint32_t fs_block,
    void *destination,
    size_t destination_bytes)
{
    if (fs_block >= volume->filesystem_block_count)
        return HIOS_EXT4_CORRUPT_METADATA;
    if (destination == NULL || destination_bytes < volume->block_size)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    const uint64_t sectors_per_fs_block =
        volume->block_size / volume->device->block_size;
    const uint64_t lba_offset = (uint64_t)fs_block * sectors_per_fs_block;
    if (lba_offset >= volume->partition_block_count ||
        sectors_per_fs_block > volume->partition_block_count - lba_offset)
        return HIOS_EXT4_CORRUPT_METADATA;

    uint32_t completed = 0u;
    while ((uint64_t)completed < sectors_per_fs_block) {
        uint32_t count = (uint32_t)(sectors_per_fs_block - completed);
        if (count > volume->device->max_transfer_blocks)
            count = volume->device->max_transfer_blocks;
        const size_t bytes = (size_t)count * volume->device->block_size;
        const hios_block_status_t status = hios_block_read(
            volume->device,
            volume->partition_start_lba + lba_offset + completed,
            count,
            (uint8_t *)destination +
                (size_t)completed * volume->device->block_size,
            bytes);
        if (status != HIOS_BLOCK_OK) return HIOS_EXT4_BLOCK_ERROR;
        completed += count;
    }
    return HIOS_EXT4_OK;
}

static hios_ext4_status_t volume_validate(const hios_ext4_volume_t *volume)
{
    if (volume == NULL || volume->magic != UINT32_C(0x48344556) ||
        volume->device == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (hios_block_device_validate(volume->device) != HIOS_BLOCK_OK ||
        (volume->device->block_size != 512u &&
         volume->device->block_size != 4096u) ||
        volume->block_size < volume->device->block_size ||
        volume->block_size > HIOS_EXT4_MAX_BLOCK_SIZE ||
        volume->block_size % volume->device->block_size != 0u ||
        volume->filesystem_block_count == 0u ||
        volume->filesystem_block_count > UINT32_MAX ||
        volume->partition_start_lba >= volume->device->block_count ||
        volume->partition_block_count == 0u ||
        volume->partition_block_count >
            volume->device->block_count - volume->partition_start_lba ||
        volume->inode_count < 2u ||
        volume->free_block_count > volume->filesystem_block_count ||
        volume->free_inode_count > volume->inode_count ||
        volume->blocks_per_group == 0u ||
        volume->inodes_per_group == 0u ||
        volume->inode_size < 128u ||
        volume->inode_size > volume->block_size ||
        volume->group_count == 0u ||
        volume->group_count > HIOS_EXT4_MAX_GROUPS ||
        volume->gdt_start_block >= volume->filesystem_block_count)
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint64_t descriptor_bytes =
        (uint64_t)volume->group_count * EXT4_GROUP_DESC_BYTES;
    const uint64_t descriptor_blocks =
        ceil_div_u64(descriptor_bytes, volume->block_size);
    if (descriptor_blocks == 0u ||
        descriptor_blocks >
            volume->filesystem_block_count - volume->gdt_start_block)
        return HIOS_EXT4_CORRUPT_METADATA;
    const uint64_t inode_group_count =
        ceil_div_u64(volume->inode_count, volume->inodes_per_group);
    if (inode_group_count != volume->group_count)
        return HIOS_EXT4_CORRUPT_METADATA;
    if ((volume->feature_compat != EXT4_FEATURE_COMPAT_ALLOWED &&
         volume->feature_compat != EXT4_FEATURE_COMPAT_HAS_JOURNAL) ||
        volume->feature_incompat != EXT4_FEATURE_INCOMPAT_REQUIRED ||
        (volume->feature_ro_compat & ~EXT4_FEATURE_RO_COMPAT_ALLOWED) != 0u)
        return HIOS_EXT4_UNSUPPORTED;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_journal_binding_parse(
    const void *superblock,
    size_t bytes_available,
    hios_ext4_journal_binding_t *binding)
{
    if (binding == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(binding, 0, sizeof(*binding));
    if (superblock == NULL ||
        bytes_available < HIOS_EXT4_SUPERBLOCK_BYTES)
        return HIOS_EXT4_BAD_ARGUMENT;

    const uint8_t *raw = superblock;
    if (read_le16(raw + 0x38u) != EXT4_MAGIC)
        return HIOS_EXT4_BAD_SUPERBLOCK;

    const uint32_t inode_count = read_le32(raw + 0x00u);
    const uint32_t feature_compat = read_le32(raw + 0x5cu);
    const uint32_t journal_inode = read_le32(raw + EXT4_JOURNAL_INUM_OFFSET);
    const uint32_t journal_device = read_le32(raw + EXT4_JOURNAL_DEV_OFFSET);
    const uint8_t *journal_uuid = raw + EXT4_JOURNAL_UUID_OFFSET;
    uint8_t uuid_is_zero = 1u;
    for (size_t i = 0u; i < 16u; ++i)
        uuid_is_zero &= (uint8_t)(journal_uuid[i] == 0u);

    const int has_journal =
        (feature_compat & EXT4_FEATURE_COMPAT_HAS_JOURNAL) != 0u;
    if (!has_journal) {
        if (journal_inode != 0u || journal_device != 0u)
            return HIOS_EXT4_CORRUPT_METADATA;
        binding->kind = HIOS_EXT4_JOURNAL_NONE;
        memcpy(binding->external_journal_uuid, journal_uuid,
               sizeof(binding->external_journal_uuid));
        return HIOS_EXT4_OK;
    }

    if (journal_inode != 0u && journal_device == 0u) {
        if (journal_inode > inode_count)
            return HIOS_EXT4_CORRUPT_METADATA;
        binding->kind = HIOS_EXT4_JOURNAL_INTERNAL_INODE;
        binding->inode_number = journal_inode;
    } else if (journal_inode == 0u && journal_device != 0u) {
        if (uuid_is_zero != 0u)
            return HIOS_EXT4_CORRUPT_METADATA;
        binding->kind = HIOS_EXT4_JOURNAL_EXTERNAL_DEVICE;
        binding->device_number = journal_device;
    } else {
        /* Both zero or both non-zero is inconsistent with HAS_JOURNAL. */
        return HIOS_EXT4_CORRUPT_METADATA;
    }

    memcpy(binding->external_journal_uuid, journal_uuid,
           sizeof(binding->external_journal_uuid));
    return HIOS_EXT4_OK;
}

static hios_ext4_status_t ext4_probe_impl(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    int allow_internal_journal,
    int allow_recovery,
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

    const uint8_t *superblock;
    if (device->block_size == 512u) {
        if (partition_block_count < 4u)
            return HIOS_EXT4_BAD_ARGUMENT;
        uint32_t completed = 0u;
        while (completed < 2u) {
            uint32_t count = 2u - completed;
            if (count > device->max_transfer_blocks)
                count = device->max_transfer_blocks;
            const size_t bytes = (size_t)count * device->block_size;
            const hios_block_status_t block_status = hios_block_read(
                device, partition_start_lba + 2u + completed,
                count,
                (uint8_t *)workspace +
                    (size_t)completed * device->block_size,
                bytes);
            if (block_status != HIOS_BLOCK_OK)
                return HIOS_EXT4_BLOCK_ERROR;
            completed += count;
        }
        superblock = (const uint8_t *)workspace;
    } else {
        const hios_block_status_t block_status = hios_block_read(
            device, partition_start_lba, 1u, workspace, 4096u);
        if (block_status != HIOS_BLOCK_OK)
            return HIOS_EXT4_BLOCK_ERROR;
        superblock = (const uint8_t *)workspace + HIOS_EXT4_SUPERBLOCK_OFFSET;
    }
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
    const uint16_t reserved_gdt_blocks = read_le16(superblock + 0xceu);
    const uint32_t feature_compat = read_le32(superblock + 0x5cu);
    const uint32_t on_disk_feature_incompat = read_le32(superblock + 0x60u);
    const uint32_t feature_incompat =
        on_disk_feature_incompat & ~EXT4_FEATURE_INCOMPAT_RECOVER;
    const uint8_t recovery_required =
        (on_disk_feature_incompat & EXT4_FEATURE_INCOMPAT_RECOVER) != 0u;
    const uint32_t feature_ro_compat = read_le32(superblock + 0x64u);
    const uint32_t block_count_high = read_le32(superblock + 0x150u);

    if (recovery_required != 0u && allow_recovery == 0)
        return HIOS_EXT4_NEEDS_RECOVERY;
    if ((feature_compat != EXT4_FEATURE_COMPAT_ALLOWED &&
         (!allow_internal_journal ||
          feature_compat != EXT4_FEATURE_COMPAT_HAS_JOURNAL)) ||
        (feature_incompat & ~EXT4_FEATURE_INCOMPAT_REQUIRED) != 0u ||
        (feature_ro_compat & ~EXT4_FEATURE_RO_COMPAT_ALLOWED) != 0u ||
        (feature_incompat & EXT4_FEATURE_INCOMPAT_REQUIRED) !=
            EXT4_FEATURE_INCOMPAT_REQUIRED)
        return HIOS_EXT4_UNSUPPORTED;

    if (reserved_gdt_blocks != 0u)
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
    if (group_count64 > HIOS_EXT4_MAX_GROUPS)
        return HIOS_EXT4_BAD_GEOMETRY;

    result->partition_start_lba = partition_start_lba;
    result->partition_block_count = partition_block_count;
    result->filesystem_block_count = block_count;
    result->block_size = block_size;
    result->inode_count = inode_count;
    result->free_block_count = free_block_count;
    result->free_inode_count = free_inode_count;
    result->first_data_block = first_data_block;
    result->blocks_per_group = blocks_per_group;
    result->inodes_per_group = inodes_per_group;
    result->inode_size = inode_size;
    result->group_count = (uint32_t)group_count64;
    result->feature_compat = feature_compat;
    result->feature_incompat = feature_incompat;
    result->recovery_required = recovery_required;
    result->feature_ro_compat = feature_ro_compat;
    memcpy(result->uuid, superblock + 0x68u, sizeof(result->uuid));
    const hios_ext4_status_t binding_status =
        hios_ext4_journal_binding_parse(
            superblock, HIOS_EXT4_SUPERBLOCK_BYTES,
            &result->journal_binding);
    if (binding_status != HIOS_EXT4_OK) {
        memset(result, 0, sizeof(*result));
        return binding_status;
    }
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_probe(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_probe_result_t *result)
{
    return ext4_probe_impl(device, partition_start_lba, partition_block_count,
                           workspace, workspace_bytes, 0, 0, result);
}

hios_ext4_status_t hios_ext4_mount(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_volume_t *volume)
{
    if (volume == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(volume, 0, sizeof(*volume));
    if (device == NULL || workspace == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;

    hios_ext4_probe_result_t probe;
    hios_ext4_status_t status = hios_ext4_probe(
        device, partition_start_lba, partition_block_count,
        workspace, workspace_bytes, &probe);
    if (status != HIOS_EXT4_OK) return status;
    if (probe.feature_compat != EXT4_FEATURE_COMPAT_ALLOWED)
        return HIOS_EXT4_UNSUPPORTED;

    if (workspace_bytes < (size_t)probe.block_size * 2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_volume_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = UINT32_C(0x48344556);
    candidate.device = device;
    candidate.partition_start_lba = probe.partition_start_lba;
    candidate.partition_block_count = probe.partition_block_count;
    candidate.filesystem_block_count = probe.filesystem_block_count;
    candidate.block_size = probe.block_size;
    candidate.inode_count = probe.inode_count;
    candidate.free_block_count = probe.free_block_count;
    candidate.free_inode_count = probe.free_inode_count;
    candidate.first_data_block = probe.first_data_block;
    candidate.blocks_per_group = probe.blocks_per_group;
    candidate.inodes_per_group = probe.inodes_per_group;
    candidate.inode_size = probe.inode_size;
    candidate.group_count = probe.group_count;
    candidate.gdt_start_block = probe.block_size == 1024u ? 2u : 1u;
    candidate.feature_compat = probe.feature_compat;
    candidate.feature_incompat = probe.feature_incompat;
    candidate.recovery_required = probe.recovery_required;
    candidate.feature_ro_compat = probe.feature_ro_compat;
    memcpy(candidate.uuid, probe.uuid, sizeof(candidate.uuid));

    status = volume_validate(&candidate);
    if (status != HIOS_EXT4_OK) return status;

    hios_ext4_audit_result_t audit_result;
    status = hios_ext4_audit(&candidate, workspace, workspace_bytes,
                             &audit_result);
    if (status != HIOS_EXT4_OK) return status;

    hios_ext4_inode_t root;
    status = hios_ext4_inode_read(&candidate, HIOS_EXT4_ROOT_INODE,
                                  workspace, workspace_bytes, &root);
    if (status != HIOS_EXT4_OK) return status;
    if ((root.mode & EXT4_INODE_MODE_TYPE) != EXT4_INODE_MODE_DIRECTORY)
        return HIOS_EXT4_BAD_SUPERBLOCK;

    *volume = candidate;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_mount_clean_journal(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    void *journal_superblock_bytes,
    size_t journal_superblock_bytes_available,
    hios_ext4_journal_reader_t *journal_reader,
    hios_ext4_volume_t *volume)
{
    if (volume == NULL || journal_reader == NULL ||
        device == NULL || workspace == NULL || journal_superblock_bytes == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(volume, 0, sizeof(*volume));
    memset(journal_reader, 0, sizeof(*journal_reader));
    if (journal_superblock_bytes_available < HIOS_EXT4_SUPERBLOCK_BYTES)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_probe_result_t probe;
    hios_ext4_status_t status = ext4_probe_impl(
        device, partition_start_lba, partition_block_count,
        workspace, workspace_bytes, 1, 0, &probe);
    if (status != HIOS_EXT4_OK) return status;
    if (probe.recovery_required != 0u)
        return HIOS_EXT4_NEEDS_RECOVERY;
    if (probe.feature_compat != EXT4_FEATURE_COMPAT_HAS_JOURNAL ||
        probe.journal_binding.kind != HIOS_EXT4_JOURNAL_INTERNAL_INODE)
        return HIOS_EXT4_UNSUPPORTED;

    const size_t two_blocks = (size_t)probe.block_size * 2u;
    if (probe.block_size == 0u || workspace_bytes < two_blocks * 2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_volume_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.magic = UINT32_C(0x48344556);
    candidate.device = device;
    candidate.partition_start_lba = probe.partition_start_lba;
    candidate.partition_block_count = probe.partition_block_count;
    candidate.filesystem_block_count = probe.filesystem_block_count;
    candidate.block_size = probe.block_size;
    candidate.inode_count = probe.inode_count;
    candidate.free_block_count = probe.free_block_count;
    candidate.free_inode_count = probe.free_inode_count;
    candidate.first_data_block = probe.first_data_block;
    candidate.blocks_per_group = probe.blocks_per_group;
    candidate.inodes_per_group = probe.inodes_per_group;
    candidate.inode_size = probe.inode_size;
    candidate.group_count = probe.group_count;
    candidate.gdt_start_block = probe.block_size == 1024u ? 2u : 1u;
    candidate.feature_compat = probe.feature_compat;
    candidate.feature_incompat = probe.feature_incompat;
    candidate.feature_ro_compat = probe.feature_ro_compat;
    candidate.recovery_required = 0u;
    memcpy(candidate.uuid, probe.uuid, sizeof(candidate.uuid));

    status = volume_validate(&candidate);
    if (status != HIOS_EXT4_OK) return status;

    /*
     * The journal reader owns the first two filesystem blocks of workspace.
     * The scanner receives the next two; it never aliases the reader's I/O
     * scratch or the caller-owned superblock output.
     */
    status = hios_ext4_journal_reader_open(
        device, partition_start_lba, partition_block_count,
        journal_superblock_bytes, journal_superblock_bytes_available,
        workspace, two_blocks, journal_reader);
    if (status != HIOS_EXT4_OK) return status;
    if (journal_reader->volume.recovery_required != 0u)
        return HIOS_EXT4_NEEDS_RECOVERY;

    hios_jbd2_superblock_info_t jbd2;
    status = hios_jbd2_parse_superblock(
        journal_superblock_bytes, journal_superblock_bytes_available,
        candidate.block_size, journal_reader->info.file_bytes,
        candidate.uuid, &jbd2) == HIOS_JBD2_OK
            ? HIOS_EXT4_OK : HIOS_EXT4_CORRUPT_METADATA;
    if (status != HIOS_EXT4_OK || jbd2.error_code != 0u ||
        jbd2.checksum_verified == 0u)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint32_t ring_capacity =
        jbd2.max_length_blocks - jbd2.first_log_block;
    if (ring_capacity == 0u || ring_capacity > HIOS_JBD2_MAX_SCAN_BLOCKS)
        return HIOS_EXT4_UNSUPPORTED;
    hios_jbd2_scan_request_t scan_request;
    memset(&scan_request, 0, sizeof(scan_request));
    scan_request.superblock = &jbd2;
    if (candidate.filesystem_block_count > UINT32_MAX)
        return HIOS_EXT4_UNSUPPORTED;
    scan_request.filesystem_block_count =
        (uint32_t)candidate.filesystem_block_count;
    scan_request.max_scan_blocks = ring_capacity;
    scan_request.context = journal_reader;
    scan_request.read_block = hios_ext4_journal_reader_read_block;
    scan_request.workspace = (uint8_t *)workspace + two_blocks;
    scan_request.workspace_bytes = two_blocks;

    hios_jbd2_scan_result_t scan_result;
    const hios_jbd2_status_t scan_status =
        hios_jbd2_scan_log(&scan_request, &scan_result);
    if (scan_status != HIOS_JBD2_OK)
        return scan_status == HIOS_JBD2_IO_ERROR
            ? HIOS_EXT4_BLOCK_ERROR : HIOS_EXT4_CORRUPT_METADATA;
    if (scan_result.empty == 0u ||
        scan_result.reached_end == 0u ||
        scan_result.incomplete_tail != 0u ||
        scan_result.scan_limit_reached != 0u ||
        scan_result.transactions_committed != 0u)
        return HIOS_EXT4_NEEDS_RECOVERY;

    hios_ext4_audit_result_t audit;
    status = hios_ext4_audit(
        &candidate, workspace, workspace_bytes, &audit);
    if (status != HIOS_EXT4_OK) return status;
    hios_ext4_inode_t root;
    status = hios_ext4_inode_read(
        &candidate, HIOS_EXT4_ROOT_INODE,
        workspace, workspace_bytes, &root);
    if (status != HIOS_EXT4_OK) return status;
    if ((root.mode & EXT4_INODE_MODE_TYPE) != EXT4_INODE_MODE_DIRECTORY)
        return HIOS_EXT4_BAD_SUPERBLOCK;

    *volume = candidate;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_check_clean(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    void *journal_superblock_bytes,
    size_t journal_superblock_bytes_available,
    hios_ext4_journal_reader_t *journal_reader,
    hios_ext4_volume_t *volume,
    hios_ext4_audit_result_t *audit_result)
{
    if (device == NULL || workspace == NULL || volume == NULL ||
        audit_result == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(volume, 0, sizeof(*volume));
    memset(audit_result, 0, sizeof(*audit_result));
    hios_ext4_probe_result_t probe;
    hios_ext4_status_t status = ext4_probe_impl(
        device, partition_start_lba, partition_block_count,
        workspace, workspace_bytes, 1, 0, &probe);
    if (status != HIOS_EXT4_OK) return status;
    if (probe.recovery_required != 0u)
        return HIOS_EXT4_NEEDS_RECOVERY;
    if (probe.feature_compat == EXT4_FEATURE_COMPAT_HAS_JOURNAL) {
        if (journal_superblock_bytes == NULL || journal_reader == NULL)
            return HIOS_EXT4_BAD_ARGUMENT;
        status = hios_ext4_mount_clean_journal(
            device, partition_start_lba, partition_block_count,
            workspace, workspace_bytes,
            journal_superblock_bytes, journal_superblock_bytes_available,
            journal_reader, volume);
    } else if (probe.feature_compat == 0u) {
        status = hios_ext4_mount(
            device, partition_start_lba, partition_block_count,
            workspace, workspace_bytes, volume);
    } else {
        return HIOS_EXT4_UNSUPPORTED;
    }
    if (status != HIOS_EXT4_OK) return status;
    return hios_ext4_audit(
        volume, workspace, workspace_bytes, audit_result);
}


static int bitmap_bit_is_set(const uint8_t *bitmap, uint32_t bit)
{
    return (bitmap[bit / 8u] & (uint8_t)(1u << (bit % 8u))) != 0u;
}

static uint32_t popcount8(uint8_t value)
{
    value = (uint8_t)(value - ((value >> 1u) & UINT8_C(0x55)));
    value = (uint8_t)((value & UINT8_C(0x33)) +
                      ((value >> 2u) & UINT8_C(0x33)));
    return (uint32_t)((value + (value >> 4u)) & UINT8_C(0x0f));
}

static hios_ext4_status_t bitmap_count_free(
    const uint8_t *bitmap,
    uint32_t valid_bits,
    uint32_t bitmap_capacity_bits,
    uint32_t *free_bits)
{
    if (bitmap == NULL || free_bits == NULL ||
        valid_bits == 0u || valid_bits > bitmap_capacity_bits ||
        (bitmap_capacity_bits & 7u) != 0u)
        return HIOS_EXT4_BAD_ARGUMENT;

    const uint32_t full_bytes = valid_bits / 8u;
    const uint32_t remainder_bits = valid_bits % 8u;
    const uint32_t capacity_bytes = bitmap_capacity_bits / 8u;
    uint32_t free_count = 0u;

    for (uint32_t byte = 0u; byte < full_bytes; ++byte)
        free_count += 8u - popcount8(bitmap[byte]);

    uint32_t padding_start_byte = full_bytes;
    if (remainder_bits != 0u) {
        const uint8_t valid_mask =
            (uint8_t)((UINT16_C(1) << remainder_bits) - 1u);
        const uint8_t padding_mask = (uint8_t)~valid_mask;
        if ((bitmap[full_bytes] & padding_mask) != padding_mask)
            return HIOS_EXT4_CORRUPT_METADATA;
        free_count += remainder_bits -
            popcount8((uint8_t)(bitmap[full_bytes] & valid_mask));
        padding_start_byte = full_bytes + 1u;
    }

    /* Every bit beyond the final valid block/inode must be allocated. */
    for (uint32_t byte = padding_start_byte;
         byte < capacity_bytes; ++byte) {
        if (bitmap[byte] != UINT8_MAX)
            return HIOS_EXT4_CORRUPT_METADATA;
    }

    *free_bits = free_count;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_group_audit(
    const hios_ext4_volume_t *volume,
    uint32_t group_number,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_group_info_t *group_info)
{
    if (group_info == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(group_info, 0, sizeof(*group_info));

    hios_ext4_status_t status = volume_validate(volume);
    if (status != HIOS_EXT4_OK) return status;
    if (workspace == NULL || workspace_bytes < volume->block_size)
        return HIOS_EXT4_BUFFER_TOO_SMALL;
    if (group_number >= volume->group_count)
        return HIOS_EXT4_OUT_OF_RANGE;

    const uint64_t descriptor_byte_offset =
        (uint64_t)group_number * EXT4_GROUP_DESC_BYTES;
    const uint64_t descriptor_block_offset =
        descriptor_byte_offset / volume->block_size;
    const size_t descriptor_offset =
        (size_t)(descriptor_byte_offset % volume->block_size);
    if (descriptor_offset + EXT4_GROUP_DESC_BYTES > volume->block_size ||
        descriptor_block_offset > UINT32_MAX - volume->gdt_start_block)
        return HIOS_EXT4_CORRUPT_METADATA;

    status = read_fs_block(volume,
        volume->gdt_start_block + (uint32_t)descriptor_block_offset,
        workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;
    const uint8_t *descriptor =
        (const uint8_t *)workspace + descriptor_offset;

    const uint32_t block_bitmap = read_le32(descriptor + 0u);
    const uint32_t inode_bitmap = read_le32(descriptor + 4u);
    const uint32_t inode_table = read_le32(descriptor + 8u);
    const uint32_t free_blocks = read_le16(descriptor + 12u);
    const uint32_t free_inodes = read_le16(descriptor + 14u);
    const uint32_t used_dirs = read_le16(descriptor + 16u);
    const uint16_t flags = read_le16(descriptor + 18u);
    const uint32_t exclude_bitmap = read_le32(descriptor + 20u);
    const uint16_t block_bitmap_checksum = read_le16(descriptor + 24u);
    const uint16_t inode_bitmap_checksum = read_le16(descriptor + 26u);
    const uint16_t descriptor_checksum = read_le16(descriptor + 30u);

    if (flags != 0u) return HIOS_EXT4_UNSUPPORTED;
    if (exclude_bitmap != 0u || block_bitmap_checksum != 0u ||
        inode_bitmap_checksum != 0u || descriptor_checksum != 0u)
        return HIOS_EXT4_UNSUPPORTED;

    const uint64_t group_first_block =
        (uint64_t)volume->first_data_block +
        (uint64_t)group_number * volume->blocks_per_group;
    if (group_first_block >= volume->filesystem_block_count)
        return HIOS_EXT4_CORRUPT_METADATA;
    uint64_t group_block_count =
        volume->filesystem_block_count - group_first_block;
    if (group_block_count > volume->blocks_per_group)
        group_block_count = volume->blocks_per_group;

    const uint64_t group_first_inode =
        (uint64_t)group_number * volume->inodes_per_group;
    if (group_first_inode >= volume->inode_count)
        return HIOS_EXT4_CORRUPT_METADATA;
    uint64_t group_inode_count =
        volume->inode_count - group_first_inode;
    if (group_inode_count > volume->inodes_per_group)
        group_inode_count = volume->inodes_per_group;

    const uint64_t inode_table_bytes =
        (uint64_t)volume->inodes_per_group * volume->inode_size;
    const uint64_t inode_table_blocks =
        ceil_div_u64(inode_table_bytes, volume->block_size);
    const uint64_t group_end_block = group_first_block + group_block_count;
    if (block_bitmap == 0u || inode_bitmap == 0u || inode_table == 0u ||
        block_bitmap < group_first_block || block_bitmap >= group_end_block ||
        inode_bitmap < group_first_block || inode_bitmap >= group_end_block ||
        inode_table < group_first_block || inode_table >= group_end_block ||
        block_bitmap == inode_bitmap ||
        block_bitmap == inode_table || inode_bitmap == inode_table ||
        inode_table_blocks == 0u ||
        inode_table_blocks > group_end_block - inode_table ||
        (block_bitmap >= inode_table &&
         block_bitmap < (uint64_t)inode_table + inode_table_blocks) ||
        (inode_bitmap >= inode_table &&
         inode_bitmap < (uint64_t)inode_table + inode_table_blocks) ||
        free_blocks > group_block_count ||
        free_inodes > group_inode_count ||
        used_dirs > group_inode_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    /* Without flex_bg, every group's metadata must stay within that group. */
    hios_ext4_group_info_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.group_number = group_number;
    candidate.block_bitmap_block = block_bitmap;
    candidate.inode_bitmap_block = inode_bitmap;
    candidate.inode_table_block = inode_table;
    candidate.blocks_in_group = (uint32_t)group_block_count;
    candidate.inodes_in_group = (uint32_t)group_inode_count;
    candidate.free_blocks_count = free_blocks;
    candidate.free_inodes_count = free_inodes;
    candidate.used_dirs_count = used_dirs;

    status = read_fs_block(volume, block_bitmap, workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;
    const uint8_t *block_bits = workspace;
    uint32_t actual_free_blocks = 0u;
    status = bitmap_count_free(
        block_bits, candidate.blocks_in_group,
        volume->block_size * 8u, &actual_free_blocks);
    if (status != HIOS_EXT4_OK) return status;
    if (actual_free_blocks != free_blocks)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t group_gdt_start = volume->gdt_start_block;
    const uint64_t group_gdt_end =
        group_gdt_start +
        ceil_div_u64((uint64_t)volume->group_count * EXT4_GROUP_DESC_BYTES,
                     volume->block_size);
    if (group_gdt_start >= group_first_block &&
        group_gdt_start < group_end_block) {
        const uint64_t first_gdt_block =
            group_gdt_start > group_first_block
                ? group_gdt_start : group_first_block;
        const uint64_t last_gdt_block =
            group_gdt_end < group_end_block ? group_gdt_end : group_end_block;
        for (uint64_t block = first_gdt_block; block < last_gdt_block; ++block) {
            const uint32_t bit = (uint32_t)(block - group_first_block);
            if (!bitmap_bit_is_set(block_bits, bit))
                return HIOS_EXT4_CORRUPT_METADATA;
        }
    }
    if (!bitmap_bit_is_set(block_bits,
            (uint32_t)(block_bitmap - group_first_block)) ||
        !bitmap_bit_is_set(block_bits,
            (uint32_t)(inode_bitmap - group_first_block)))
        return HIOS_EXT4_CORRUPT_METADATA;
    for (uint64_t block = inode_table;
         block < (uint64_t)inode_table + inode_table_blocks; ++block) {
        if (!bitmap_bit_is_set(block_bits,
                (uint32_t)(block - group_first_block)))
            return HIOS_EXT4_CORRUPT_METADATA;
    }

    status = read_fs_block(volume, inode_bitmap, workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;
    uint32_t actual_free_inodes = 0u;
    status = bitmap_count_free(
        (const uint8_t *)workspace, candidate.inodes_in_group,
        volume->block_size * 8u, &actual_free_inodes);
    if (status != HIOS_EXT4_OK) return status;
    if (actual_free_inodes != free_inodes)
        return HIOS_EXT4_CORRUPT_METADATA;

    *group_info = candidate;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_audit(
    const hios_ext4_volume_t *volume,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_audit_result_t *audit_result)
{
    if (audit_result == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(audit_result, 0, sizeof(*audit_result));
    hios_ext4_status_t status = volume_validate(volume);
    if (status != HIOS_EXT4_OK) return status;
    if (workspace == NULL || workspace_bytes < volume->block_size)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_audit_result_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    for (uint32_t group = 0u; group < volume->group_count; ++group) {
        hios_ext4_group_info_t info;
        status = hios_ext4_group_audit(
            volume, group, workspace, workspace_bytes, &info);
        if (status != HIOS_EXT4_OK) return status;
        candidate.free_blocks_count += info.free_blocks_count;
        candidate.free_inodes_count += info.free_inodes_count;
        ++candidate.groups_audited;
    }

    if (candidate.free_blocks_count != volume->free_block_count ||
        candidate.free_inodes_count != volume->free_inode_count)
        return HIOS_EXT4_CORRUPT_METADATA;
    *audit_result = candidate;
    return HIOS_EXT4_OK;
}

static hios_ext4_status_t inode_bitmap_is_set(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    void *workspace,
    size_t workspace_bytes,
    int *is_set);

hios_ext4_status_t hios_ext4_inode_read(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_inode_t *inode)
{
    if (inode == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(inode, 0, sizeof(*inode));
    hios_ext4_status_t status = volume_validate(volume);
    if (status != HIOS_EXT4_OK) return status;
    if (workspace == NULL || workspace_bytes < volume->block_size)
        return HIOS_EXT4_BUFFER_TOO_SMALL;
    if (inode_number == 0u || inode_number > volume->inode_count)
        return HIOS_EXT4_OUT_OF_RANGE;

    int inode_allocated = 0;
    status = inode_bitmap_is_set(volume, inode_number,
                                 workspace, workspace_bytes,
                                 &inode_allocated);
    if (status != HIOS_EXT4_OK) return status;
    if (!inode_allocated) return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t zero_based = (uint64_t)inode_number - 1u;
    const uint32_t group = (uint32_t)(zero_based / volume->inodes_per_group);
    const uint32_t index = (uint32_t)(zero_based % volume->inodes_per_group);
    if (group >= volume->group_count) return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t descriptor_byte_offset =
        (uint64_t)group * EXT4_GROUP_DESC_BYTES;
    const uint64_t descriptor_block_offset =
        descriptor_byte_offset / volume->block_size;
    const size_t descriptor_offset =
        (size_t)(descriptor_byte_offset % volume->block_size);
    if (descriptor_offset + EXT4_GROUP_DESC_BYTES > volume->block_size ||
        descriptor_block_offset > UINT32_MAX - volume->gdt_start_block)
        return HIOS_EXT4_CORRUPT_METADATA;

    status = read_fs_block(volume,
        volume->gdt_start_block + (uint32_t)descriptor_block_offset,
        workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;

    const uint8_t *descriptor = (const uint8_t *)workspace + descriptor_offset;
    const uint16_t descriptor_flags = read_le16(descriptor + 18u);
    if (descriptor_flags != 0u) return HIOS_EXT4_UNSUPPORTED;
    const uint32_t inode_table_start = read_le32(descriptor + 8u);
    const uint64_t inode_table_bytes =
        (uint64_t)volume->inodes_per_group * volume->inode_size;
    const uint64_t inode_table_blocks =
        ceil_div_u64(inode_table_bytes, volume->block_size);
    if (inode_table_start == 0u ||
        inode_table_blocks == 0u ||
        inode_table_start >= volume->filesystem_block_count ||
        inode_table_blocks >
            volume->filesystem_block_count - inode_table_start)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t inode_byte_offset = (uint64_t)index * volume->inode_size;
    const uint64_t inode_block_offset = inode_byte_offset / volume->block_size;
    const size_t inode_offset =
        (size_t)(inode_byte_offset % volume->block_size);
    if (inode_offset + volume->inode_size > volume->block_size ||
        inode_block_offset >= inode_table_blocks ||
        inode_block_offset > UINT32_MAX - inode_table_start)
        return HIOS_EXT4_CORRUPT_METADATA;

    status = read_fs_block(volume,
        inode_table_start + (uint32_t)inode_block_offset,
        workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;

    const uint8_t *raw = (const uint8_t *)workspace + inode_offset;
    hios_ext4_inode_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.mode = read_le16(raw);
    candidate.links_count = read_le16(raw + 26u);
    candidate.blocks_512 = read_le32(raw + 28u);
    candidate.size = (uint64_t)read_le32(raw + 4u);
    const uint32_t size_high = read_le32(raw + 108u);
    if (size_high != 0u &&
        (volume->feature_ro_compat & EXT4_FEATURE_RO_COMPAT_LARGE_FILE) == 0u)
        return HIOS_EXT4_CORRUPT_METADATA;
    candidate.size |= (uint64_t)size_high << 32;
    candidate.generation = read_le32(raw + 100u);
    candidate.flags = read_le32(raw + 32u);
    if ((candidate.flags & EXT4_INODE_FLAG_EXTENTS) == 0u ||
        (candidate.flags & ~EXT4_INODE_FLAG_EXTENTS) != 0u)
        return HIOS_EXT4_UNSUPPORTED;
    memcpy(candidate.extent_root, raw + 40u, sizeof(candidate.extent_root));
    *inode = candidate;
    return HIOS_EXT4_OK;
}

/*
 * Resolve one logical file block. The depth field strictly decreases on each
 * descent; this bounds traversal and prevents cycles from causing recursion.
 */
typedef struct {
    uint32_t group_number;
    uint8_t valid;
    hios_ext4_group_info_t group_info;
    const hios_jbd2_plan_entry_t *target_entries;
    uint32_t target_count;
} hios_ext4_journal_block_validator_t;


static int journal_plan_contains_target(
    const hios_ext4_journal_block_validator_t *validator,
    uint32_t target_block)
{
    uint32_t low = 0u;
    uint32_t high = validator->target_count;
    while (low < high) {
        const uint32_t middle = low + (high - low) / 2u;
        const uint32_t candidate =
            validator->target_entries[middle].target_block;
        if (candidate < target_block)
            low = middle + 1u;
        else
            high = middle;
    }
    return low < validator->target_count &&
           validator->target_entries[low].target_block == target_block;
}

static int ext4_power_of_u32(uint32_t value, uint32_t base)
{
    if (value < base) return 0;
    while ((value % base) == 0u) value /= base;
    return value == 1u;
}

static int ext4_group_has_backup_super(const hios_ext4_volume_t *volume,
                                       uint32_t group_number)
{
    if ((volume->feature_ro_compat &
         EXT4_FEATURE_RO_COMPAT_SPARSE_SUPER) == 0u)
        return 1;
    if (group_number == 0u || group_number == 1u) return 1;
    return ext4_power_of_u32(group_number, 3u) ||
           ext4_power_of_u32(group_number, 5u) ||
           ext4_power_of_u32(group_number, 7u);
}

static hios_ext4_status_t journal_validate_physical_block(
    const hios_ext4_volume_t *volume,
    uint32_t physical_block,
    void *scratch,
    size_t scratch_bytes,
    hios_ext4_journal_block_validator_t *validator)
{
    if (validator == NULL || scratch == NULL ||
        scratch_bytes < volume->block_size)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (physical_block < volume->first_data_block ||
        physical_block >= volume->filesystem_block_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t relative =
        (uint64_t)physical_block - volume->first_data_block;
    const uint32_t group_number =
        (uint32_t)(relative / volume->blocks_per_group);
    if (group_number >= volume->group_count)
        return HIOS_EXT4_CORRUPT_METADATA;

    if (validator->valid == 0u ||
        validator->group_number != group_number) {
        hios_ext4_status_t status = hios_ext4_group_audit(
            volume, group_number, scratch, scratch_bytes,
            &validator->group_info);
        if (status != HIOS_EXT4_OK) return status;
        status = read_fs_block(volume,
            validator->group_info.block_bitmap_block,
            scratch, scratch_bytes);
        if (status != HIOS_EXT4_OK) return status;
        validator->group_number = group_number;
        validator->valid = 1u;
    }

    const hios_ext4_group_info_t *group = &validator->group_info;
    const uint64_t group_first =
        (uint64_t)volume->first_data_block +
        (uint64_t)group_number * volume->blocks_per_group;
    const uint64_t group_end = group_first + group->blocks_in_group;
    const uint64_t inode_table_bytes =
        (uint64_t)volume->inodes_per_group * volume->inode_size;
    const uint64_t inode_table_blocks =
        ceil_div_u64(inode_table_bytes, volume->block_size);
    const uint64_t gdt_blocks =
        ceil_div_u64((uint64_t)volume->group_count * EXT4_GROUP_DESC_BYTES,
                     volume->block_size);
    const uint64_t primary_super_block =
        volume->block_size == 1024u ? 1u : 0u;
    const uint64_t primary_gdt_end =
        (uint64_t)volume->gdt_start_block + gdt_blocks;

    if (physical_block == primary_super_block ||
        ((uint64_t)physical_block >= volume->gdt_start_block &&
         (uint64_t)physical_block < primary_gdt_end) ||
        physical_block == group->block_bitmap_block ||
        physical_block == group->inode_bitmap_block ||
        ((uint64_t)physical_block >= group->inode_table_block &&
         (uint64_t)physical_block <
             (uint64_t)group->inode_table_block + inode_table_blocks))
        return HIOS_EXT4_CORRUPT_METADATA;

    if (ext4_group_has_backup_super(volume, group_number)) {
        const uint64_t backup_metadata_end = group_first + 1u + gdt_blocks;
        if ((uint64_t)physical_block >= group_first &&
            (uint64_t)physical_block < backup_metadata_end &&
            backup_metadata_end <= group_end)
            return HIOS_EXT4_CORRUPT_METADATA;
        if (backup_metadata_end > group_end)
            return HIOS_EXT4_UNSUPPORTED;
    }

    const uint32_t bitmap_index = (uint32_t)(physical_block - group_first);
    if (!bitmap_bit_is_set((const uint8_t *)scratch, bitmap_index))
        return HIOS_EXT4_CORRUPT_METADATA;
    if (validator->target_entries != NULL &&
        journal_plan_contains_target(validator, physical_block))
        return HIOS_EXT4_CORRUPT_METADATA;
    return HIOS_EXT4_OK;
}

static hios_ext4_status_t extent_map_block(
    const hios_ext4_volume_t *volume,
    const uint8_t root[60],
    uint32_t logical_block,
    void *workspace,
    size_t workspace_bytes,
    void *allocation_workspace,
    size_t allocation_workspace_bytes,
    uint64_t logical_block_limit,
    hios_ext4_journal_block_validator_t *validator,
    uint32_t *physical_block,
    int *is_hole)
{
    if (physical_block == NULL || is_hole == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    *physical_block = 0u;
    *is_hole = 1;

    const uint8_t *node = root;
    size_t node_bytes = 60u;
    uint8_t depth_expected = UINT8_MAX;

    for (uint32_t level = 0u; level <= HIOS_EXT4_MAX_EXTENT_DEPTH; ++level) {
        if (node_bytes < 12u) return HIOS_EXT4_CORRUPT_METADATA;
        if (read_le16(node) != EXT4_EXTENT_MAGIC)
            return HIOS_EXT4_CORRUPT_METADATA;

        const uint16_t entries = read_le16(node + 2u);
        const uint16_t maximum = read_le16(node + 4u);
        const uint16_t depth = read_le16(node + 6u);
        const uint16_t capacity = (uint16_t)((node_bytes - 12u) / 12u);
        if (maximum == 0u || maximum > capacity || entries > maximum ||
            depth > HIOS_EXT4_MAX_EXTENT_DEPTH ||
            (depth_expected != UINT8_MAX && depth != depth_expected) ||
            (depth != 0u && entries == 0u))
            return HIOS_EXT4_CORRUPT_METADATA;

        if (depth == 0u) {
            uint64_t previous_end = 0u;
            for (uint16_t i = 0u; i < entries; ++i) {
                const uint8_t *extent = node + 12u + (size_t)i * 12u;
                const uint32_t logical_start = read_le32(extent);
                const uint16_t encoded_length = read_le16(extent + 4u);
                const uint16_t physical_high = read_le16(extent + 6u);
                const uint32_t physical_start = read_le32(extent + 8u);
                if ((uint32_t)encoded_length > EXT4_EXTENT_UNWRITTEN_THRESHOLD ||
                    physical_high != 0u)
                    return HIOS_EXT4_UNSUPPORTED;
                const uint32_t length = encoded_length == 0u
                    ? EXT4_EXTENT_UNWRITTEN_THRESHOLD
                    : (uint32_t)encoded_length;
                const uint64_t logical_end = (uint64_t)logical_start + length;
                if (length == 0u || logical_start < previous_end ||
                    logical_end > (uint64_t)UINT32_MAX + 1u ||
                    (logical_block_limit != 0u &&
                     logical_end > logical_block_limit) ||
                    physical_start == 0u ||
                    physical_start >= volume->filesystem_block_count ||
                    length > volume->filesystem_block_count - physical_start)
                    return HIOS_EXT4_CORRUPT_METADATA;
                previous_end = logical_end;
                if (logical_block >= logical_start &&
                    (uint64_t)logical_block < logical_end) {
                    *physical_block =
                        physical_start + (logical_block - logical_start);
                    *is_hole = 0;
                }
            }
            return HIOS_EXT4_OK;
        }

        if (depth_expected == UINT8_MAX)
            depth_expected = (uint8_t)(depth - 1u);
        else
            depth_expected = (uint8_t)(depth - 1u);

        uint32_t selected_child = 0u;
        uint32_t selected_start = 0u;
        int have_child = 0;
        uint32_t previous_start = 0u;
        for (uint16_t i = 0u; i < entries; ++i) {
            const uint8_t *index = node + 12u + (size_t)i * 12u;
            const uint32_t logical_start = read_le32(index);
            const uint32_t child_low = read_le32(index + 4u);
            const uint16_t child_high = read_le16(index + 8u);
            if ((i != 0u && logical_start <= previous_start) ||
                child_high != 0u || child_low == 0u ||
                child_low >= volume->filesystem_block_count ||
                (logical_block_limit != 0u &&
                 logical_start >= logical_block_limit))
                return HIOS_EXT4_CORRUPT_METADATA;
            previous_start = logical_start;
            if (logical_start <= logical_block) {
                selected_child = child_low;
                selected_start = logical_start;
                have_child = 1;
            }
        }
        if (!have_child || logical_block < selected_start)
            return HIOS_EXT4_OK;

        if (logical_block_limit != 0u) {
            hios_ext4_status_t validation_status =
                journal_validate_physical_block(
                    volume, selected_child, allocation_workspace,
                    allocation_workspace_bytes, validator);
            if (validation_status != HIOS_EXT4_OK)
                return validation_status;
        }
        hios_ext4_status_t status = read_fs_block(
            volume, selected_child, workspace, workspace_bytes);
        if (status != HIOS_EXT4_OK) return status;
        node = workspace;
        node_bytes = volume->block_size;
    }
    return HIOS_EXT4_CORRUPT_METADATA;
}

static hios_ext4_status_t read_inode_bytes_with_policy(
    const hios_ext4_volume_t *volume,
    const hios_ext4_inode_t *inode,
    uint64_t offset,
    void *destination,
    size_t length,
    size_t *bytes_read,
    void *workspace,
    size_t workspace_bytes,
    int validate_data_allocation)
{
    if (bytes_read == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    *bytes_read = 0u;
    hios_ext4_status_t status = volume_validate(volume);
    if (status != HIOS_EXT4_OK) return status;
    if (inode == NULL || (destination == NULL && length != 0u) ||
        workspace == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (workspace_bytes < (size_t)volume->block_size * 2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;
    if (offset > inode->size || (uint64_t)length > inode->size - offset)
        return HIOS_EXT4_OUT_OF_RANGE;
    if (length == 0u) return HIOS_EXT4_OK;

    uint8_t *scratch = (uint8_t *)workspace + volume->block_size;
    uint8_t *output = destination;
    const uint64_t logical_limit =
        ceil_div_u64(inode->size, volume->block_size);
    size_t completed = 0u;
    while (completed < length) {
        const uint64_t position = offset + completed;
        const uint64_t logical64 = position / volume->block_size;
        if (logical64 > UINT32_MAX || logical64 >= logical_limit)
            return HIOS_EXT4_OUT_OF_RANGE;
        const uint32_t logical = (uint32_t)logical64;
        const size_t within = (size_t)(position % volume->block_size);
        size_t chunk = volume->block_size - within;
        if (chunk > length - completed) chunk = length - completed;

        /*
         * The second workspace block is used first as the extent validator's
         * bitmap scratch and then as the data-read buffer. Reset the validator
         * for each logical block because the data read overwrites that bitmap.
         */
        hios_ext4_journal_block_validator_t validator;
        memset(&validator, 0, sizeof(validator));
        uint32_t physical = 0u;
        int is_hole = 1;
        if (validate_data_allocation != 0) {
            status = extent_map_block(
                volume, inode->extent_root, logical,
                workspace, volume->block_size,
                scratch, volume->block_size,
                logical_limit, &validator, &physical, &is_hole);
        } else {
            /*
             * The journal reader's extent map was fully validated when the
             * reader opened. During a write transaction the bitmap and group
             * descriptor are deliberately checkpointed in separate writes;
             * consulting those live summaries between checkpoint records
             * would reject the transaction's own intermediate state.
             */
            status = extent_map_block(
                volume, inode->extent_root, logical,
                workspace, volume->block_size,
                NULL, 0u, 0u, NULL, &physical, &is_hole);
        }
        if (status != HIOS_EXT4_OK) return status;
        if (is_hole) {
            memset(output + completed, 0, chunk);
        } else {
            if (validate_data_allocation != 0) {
                status = journal_validate_physical_block(
                    volume, physical, scratch, volume->block_size, &validator);
                if (status != HIOS_EXT4_OK) return status;
            }
            status = read_fs_block(volume, physical, scratch, volume->block_size);
            if (status != HIOS_EXT4_OK) return status;
            memcpy(output + completed, scratch + within, chunk);
        }
        completed += chunk;
        *bytes_read = completed;
    }
    return HIOS_EXT4_OK;
}

static hios_ext4_status_t read_inode_bytes(
    const hios_ext4_volume_t *volume,
    const hios_ext4_inode_t *inode,
    uint64_t offset,
    void *destination,
    size_t length,
    size_t *bytes_read,
    void *workspace,
    size_t workspace_bytes)
{
    return read_inode_bytes_with_policy(
        volume, inode, offset, destination, length, bytes_read,
        workspace, workspace_bytes, 1);
}

static hios_ext4_status_t inode_bitmap_is_set(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    void *workspace,
    size_t workspace_bytes,
    int *is_set)
{
    if (is_set == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    *is_set = 0;
    if (inode_number == 0u || inode_number > volume->inode_count)
        return HIOS_EXT4_OUT_OF_RANGE;

    const uint64_t zero_based = (uint64_t)inode_number - 1u;
    const uint32_t group = (uint32_t)(zero_based / volume->inodes_per_group);
    const uint32_t index = (uint32_t)(zero_based % volume->inodes_per_group);
    hios_ext4_group_info_t group_info;
    hios_ext4_status_t status = hios_ext4_group_audit(
        volume, group, workspace, workspace_bytes, &group_info);
    if (status != HIOS_EXT4_OK) return status;
    status = read_fs_block(volume, group_info.inode_bitmap_block,
                           workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;
    *is_set = bitmap_bit_is_set((const uint8_t *)workspace, index);
    return HIOS_EXT4_OK;
}

static int ext4_ranges_overlap(
    const void *a, size_t a_bytes, const void *b, size_t b_bytes)
{
    const uintptr_t left = (uintptr_t)a;
    const uintptr_t right = (uintptr_t)b;
    if (a_bytes > UINTPTR_MAX - left || b_bytes > UINTPTR_MAX - right)
        return 1;
    return left < right + b_bytes && right < left + a_bytes;
}


static int ext4_sequence_after(uint32_t left, uint32_t right)
{
    const uint32_t difference = left - right;
    return difference != 0u && difference < UINT32_C(0x80000000);
}

static uint32_t ext4_plan_ring_distance(
    const hios_jbd2_superblock_info_t *jbd2,
    uint32_t journal_block)
{
    const uint32_t capacity =
        jbd2->max_length_blocks - jbd2->first_log_block;
    if (journal_block >= jbd2->start_block)
        return journal_block - jbd2->start_block;
    return capacity - (jbd2->start_block - journal_block);
}

/* mode 0 sorts by target for the journal-self-alias merge scan;
 * mode 1 restores committed log order after validation. */
static int ext4_plan_entry_less(
    const hios_jbd2_plan_entry_t *left,
    const hios_jbd2_plan_entry_t *right,
    const hios_jbd2_superblock_info_t *jbd2,
    int mode)
{
    if (mode == 0) {
        if (left->target_block != right->target_block)
            return left->target_block < right->target_block;
        if (left->sequence != right->sequence)
            return ext4_sequence_after(right->sequence, left->sequence);
        if (left->kind != right->kind)
            return left->kind < right->kind;
        return left->journal_block < right->journal_block;
    }

    if (left->sequence != right->sequence)
        return ext4_sequence_after(right->sequence, left->sequence);
    return ext4_plan_ring_distance(jbd2, left->journal_block) <
           ext4_plan_ring_distance(jbd2, right->journal_block);
}

static void ext4_plan_swap(
    hios_jbd2_plan_entry_t *left,
    hios_jbd2_plan_entry_t *right)
{
    const hios_jbd2_plan_entry_t temporary = *left;
    *left = *right;
    *right = temporary;
}

static void ext4_plan_sift_down(
    hios_jbd2_plan_entry_t *entries,
    size_t root,
    size_t count,
    const hios_jbd2_superblock_info_t *jbd2,
    int mode)
{
    for (;;) {
        const size_t left_child = root * 2u + 1u;
        if (left_child >= count) return;
        size_t larger = left_child;
        const size_t right_child = left_child + 1u;
        if (right_child < count &&
            ext4_plan_entry_less(&entries[larger], &entries[right_child],
                                 jbd2, mode))
            larger = right_child;
        if (!ext4_plan_entry_less(&entries[root], &entries[larger],
                                  jbd2, mode))
            return;
        ext4_plan_swap(&entries[root], &entries[larger]);
        root = larger;
    }
}

static void ext4_plan_heapsort(
    hios_jbd2_plan_entry_t *entries,
    uint32_t count,
    const hios_jbd2_superblock_info_t *jbd2,
    int mode)
{
    if (count < 2u) return;
    for (size_t start = (size_t)count / 2u; start > 0u; --start)
        ext4_plan_sift_down(entries, start - 1u, count, jbd2, mode);
    for (size_t end = count; end > 1u; --end) {
        ext4_plan_swap(&entries[0], &entries[end - 1u]);
        ext4_plan_sift_down(entries, 0u, end - 1u, jbd2, mode);
    }
}

hios_ext4_status_t hios_ext4_journal_reader_open(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *superblock_bytes,
    size_t superblock_bytes_available,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_journal_reader_t *reader)
{
    if (reader == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    if (superblock_bytes == NULL || workspace == NULL ||
        superblock_bytes_available < HIOS_EXT4_SUPERBLOCK_BYTES)
        return HIOS_EXT4_BAD_ARGUMENT;
    if ((device != NULL &&
         ext4_ranges_overlap(reader, sizeof(*reader), device, sizeof(*device))) ||
        ext4_ranges_overlap(reader, sizeof(*reader),
                            superblock_bytes, HIOS_EXT4_SUPERBLOCK_BYTES) ||
        ext4_ranges_overlap(reader, sizeof(*reader), workspace, workspace_bytes) ||
        ext4_ranges_overlap(superblock_bytes, HIOS_EXT4_SUPERBLOCK_BYTES,
                            workspace, workspace_bytes))
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(reader, 0, sizeof(*reader));
    hios_ext4_probe_result_t probe;
    hios_ext4_status_t status = ext4_probe_impl(
        device, partition_start_lba, partition_block_count,
        workspace, workspace_bytes, 1, 1, &probe);
    if (status != HIOS_EXT4_OK) return status;
    if (probe.journal_binding.kind != HIOS_EXT4_JOURNAL_INTERNAL_INODE)
        return HIOS_EXT4_UNSUPPORTED;
    if (workspace_bytes < (size_t)probe.block_size * 2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_volume_t inspection;
    memset(&inspection, 0, sizeof(inspection));
    inspection.magic = UINT32_C(0x48344556);
    inspection.device = device;
    inspection.partition_start_lba = probe.partition_start_lba;
    inspection.partition_block_count = probe.partition_block_count;
    inspection.filesystem_block_count = probe.filesystem_block_count;
    inspection.block_size = probe.block_size;
    inspection.inode_count = probe.inode_count;
    inspection.free_block_count = probe.free_block_count;
    inspection.free_inode_count = probe.free_inode_count;
    inspection.first_data_block = probe.first_data_block;
    inspection.blocks_per_group = probe.blocks_per_group;
    inspection.inodes_per_group = probe.inodes_per_group;
    inspection.inode_size = probe.inode_size;
    inspection.group_count = probe.group_count;
    inspection.gdt_start_block = probe.block_size == 1024u ? 2u : 1u;
    inspection.feature_compat = probe.feature_compat;
    inspection.feature_incompat = probe.feature_incompat;
    inspection.recovery_required = probe.recovery_required;
    inspection.feature_ro_compat = probe.feature_ro_compat;
    memcpy(inspection.uuid, probe.uuid, sizeof(inspection.uuid));

    /* Private context: never returned to the VFS or general-purpose mount API. */
    status = volume_validate(&inspection);
    if (status != HIOS_EXT4_OK) return status;
    hios_ext4_audit_result_t audit;
    status = hios_ext4_audit(&inspection, workspace, workspace_bytes, &audit);
    if (status != HIOS_EXT4_OK) return status;

    const uint32_t inode_number = probe.journal_binding.inode_number;
    int inode_allocated = 0;
    status = inode_bitmap_is_set(&inspection, inode_number, workspace,
                                 workspace_bytes, &inode_allocated);
    if (status != HIOS_EXT4_OK) return status;
    if (!inode_allocated) return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_inode_t journal_inode;
    status = hios_ext4_inode_read(&inspection, inode_number, workspace,
                                  workspace_bytes, &journal_inode);
    if (status != HIOS_EXT4_OK) return status;
    if ((journal_inode.mode & EXT4_INODE_MODE_TYPE) != EXT4_INODE_MODE_REGULAR)
        return HIOS_EXT4_NOT_REGULAR;
    if (journal_inode.links_count != 1u ||
        journal_inode.size < HIOS_EXT4_SUPERBLOCK_BYTES ||
        journal_inode.size % probe.block_size != 0u ||
        journal_inode.blocks_512 < ceil_div_u64(journal_inode.size, 512u))
        return HIOS_EXT4_CORRUPT_METADATA;

    const uint64_t journal_blocks64 =
        journal_inode.size / probe.block_size;
    if (journal_blocks64 == 0u)
        return HIOS_EXT4_CORRUPT_METADATA;
    if (journal_blocks64 > HIOS_EXT4_MAX_JOURNAL_BLOCKS)
        return HIOS_EXT4_UNSUPPORTED;
    const uint32_t journal_blocks = (uint32_t)journal_blocks64;
    uint32_t first_physical_block = 0u;
    uint8_t *allocation_workspace =
        (uint8_t *)workspace + probe.block_size;
    hios_ext4_journal_block_validator_t block_validator;
    memset(&block_validator, 0, sizeof(block_validator));

    for (uint32_t logical = 0u; logical < journal_blocks; ++logical) {
        uint32_t physical = 0u;
        int is_hole = 1;
        status = extent_map_block(
            &inspection, journal_inode.extent_root, logical,
            workspace, probe.block_size,
            allocation_workspace, probe.block_size,
            journal_blocks, &block_validator, &physical, &is_hole);
        if (status != HIOS_EXT4_OK) return status;
        if (is_hole || physical == 0u)
            return HIOS_EXT4_CORRUPT_METADATA;
        status = journal_validate_physical_block(
            &inspection, physical, allocation_workspace,
            probe.block_size, &block_validator);
        if (status != HIOS_EXT4_OK) return status;
        if (logical == 0u) first_physical_block = physical;
    }

    size_t bytes_read = 0u;
    status = read_inode_bytes(&inspection, &journal_inode, 0u,
                              superblock_bytes, HIOS_EXT4_SUPERBLOCK_BYTES,
                              &bytes_read, workspace, workspace_bytes);
    if (status != HIOS_EXT4_OK) return status;
    if (bytes_read != HIOS_EXT4_SUPERBLOCK_BYTES)
        return HIOS_EXT4_CORRUPT_METADATA;

    hios_ext4_journal_inode_info_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.inode_number = inode_number;
    candidate.links_count = journal_inode.links_count;
    candidate.blocks_512 = journal_inode.blocks_512;
    candidate.first_physical_block = first_physical_block;
    candidate.filesystem_block_size = probe.block_size;
    candidate.file_bytes = journal_inode.size;
    memcpy(candidate.filesystem_uuid, probe.uuid,
           sizeof(candidate.filesystem_uuid));
    hios_ext4_journal_reader_t candidate_reader;
    memset(&candidate_reader, 0, sizeof(candidate_reader));
    candidate_reader.magic = UINT32_C(0x484a5231);
    candidate_reader.volume = inspection;
    candidate_reader.inode = journal_inode;
    candidate_reader.info = candidate;
    candidate_reader.workspace = workspace;
    candidate_reader.workspace_bytes = workspace_bytes;
    *reader = candidate_reader;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_journal_read_superblock(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *superblock_bytes,
    size_t superblock_bytes_available,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_journal_inode_info_t *journal_info)
{
    if (journal_info == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    memset(journal_info, 0, sizeof(*journal_info));
    hios_ext4_journal_reader_t reader;
    hios_ext4_status_t status = hios_ext4_journal_reader_open(
        device, partition_start_lba, partition_block_count,
        superblock_bytes, superblock_bytes_available,
        workspace, workspace_bytes, &reader);
    if (status != HIOS_EXT4_OK) return status;
    *journal_info = reader.info;
    return HIOS_EXT4_OK;
}

int hios_ext4_journal_reader_validate_data_target(
    void *context,
    uint32_t target_block)
{
    hios_ext4_journal_reader_t *reader = context;
    if (reader == NULL || reader->magic != UINT32_C(0x484a5231) ||
        reader->workspace == NULL ||
        reader->workspace_bytes < reader->volume.block_size)
        return -1;

    const hios_ext4_volume_t *volume = &reader->volume;
    if (target_block < volume->first_data_block ||
        target_block >= volume->filesystem_block_count ||
        volume->blocks_per_group == 0u)
        return -1;

    const uint64_t relative =
        (uint64_t)target_block - volume->first_data_block;
    const uint32_t group_number =
        (uint32_t)(relative / volume->blocks_per_group);
    if (group_number >= volume->group_count)
        return -1;

    /*
     * Keep the reader small enough for a protected service stack. Re-read
     * the one group bitmap into caller-owned workspace rather than embedding
     * a 4 KiB bitmap cache in every journal-reader object.
     */
    hios_ext4_group_info_t group_info;
    if (hios_ext4_group_audit(
            volume, group_number, reader->workspace,
            reader->workspace_bytes, &group_info) != HIOS_EXT4_OK)
        return -1;
    if (read_fs_block(
            volume, group_info.block_bitmap_block, reader->workspace,
            reader->workspace_bytes) != HIOS_EXT4_OK)
        return -1;

    const uint32_t group_bit =
        (uint32_t)(relative % volume->blocks_per_group);
    return bitmap_bit_is_set((const uint8_t *)reader->workspace, group_bit)
        ? 0 : -1;
}

int hios_ext4_journal_reader_read_block(
    void *context,
    uint32_t journal_block,
    void *destination,
    size_t destination_bytes)
{
    hios_ext4_journal_reader_t *reader = context;
    if (reader == NULL || reader->magic != UINT32_C(0x484a5231) ||
        destination == NULL || reader->workspace == NULL)
        return -1;
    const uint32_t block_size = reader->volume.block_size;
    if (block_size == 0u ||
        reader->info.file_bytes % block_size != 0u ||
        destination_bytes != block_size ||
        journal_block >= reader->info.file_bytes / block_size ||
        ext4_ranges_overlap(destination, destination_bytes,
                            reader, sizeof(*reader)) ||
        ext4_ranges_overlap(destination, destination_bytes,
                            reader->workspace, reader->workspace_bytes))
        return -1;

    const uint64_t offset = (uint64_t)journal_block * block_size;
    size_t bytes_read = 0u;
    /*
     * The journal inode's complete extent map was validated at reader-open.
     * The writer may mutate ordinary filesystem allocation metadata while
     * checkpointing this journal; do not revalidate that changing bitmap for
     * every journal payload read.
     */
    const hios_ext4_status_t status = read_inode_bytes_with_policy(
        &reader->volume, &reader->inode, offset,
        destination, destination_bytes, &bytes_read,
        reader->workspace, reader->workspace_bytes, 0);
    return status == HIOS_EXT4_OK && bytes_read == block_size ? 0 : -1;
}

hios_ext4_status_t hios_ext4_journal_reader_read_filesystem_block(
    hios_ext4_journal_reader_t *reader,
    uint32_t filesystem_block,
    void *destination,
    size_t destination_bytes)
{
    if (reader == NULL || reader->magic != UINT32_C(0x484a5231) ||
        reader->workspace == NULL || destination == NULL ||
        ext4_ranges_overlap(reader, sizeof(*reader), destination, destination_bytes) ||
        ext4_ranges_overlap(reader->workspace, reader->workspace_bytes,
                            destination, destination_bytes))
        return HIOS_EXT4_BAD_ARGUMENT;
    const hios_ext4_status_t valid = volume_validate(&reader->volume);
    if (valid != HIOS_EXT4_OK) return valid;
    return read_fs_block(&reader->volume, filesystem_block,
                         destination, destination_bytes);
}

hios_ext4_status_t hios_ext4_journal_reader_map_journal_block(
    hios_ext4_journal_reader_t *reader,
    uint32_t journal_block,
    uint32_t *filesystem_block_out)
{
    if (reader == NULL || filesystem_block_out == NULL ||
        reader->magic != UINT32_C(0x484a5231) ||
        reader->workspace == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    *filesystem_block_out = 0u;
    const uint32_t block_size = reader->volume.block_size;
    if (block_size == 0u ||
        reader->workspace_bytes < (size_t)block_size * 2u ||
        reader->info.file_bytes % block_size != 0u ||
        journal_block >= reader->info.file_bytes / block_size)
        return HIOS_EXT4_BAD_ARGUMENT;

    hios_ext4_journal_block_validator_t validator;
    memset(&validator, 0, sizeof(validator));
    uint8_t *scratch = (uint8_t *)reader->workspace;
    uint8_t *allocation = scratch + block_size;
    uint32_t physical = 0u;
    int is_hole = 1;
    hios_ext4_status_t status = extent_map_block(
        &reader->volume, reader->inode.extent_root, journal_block,
        scratch, block_size, allocation, block_size,
        reader->info.file_bytes / block_size,
        &validator, &physical, &is_hole);
    if (status != HIOS_EXT4_OK) return status;
    if (is_hole != 0 || physical == 0u)
        return HIOS_EXT4_CORRUPT_METADATA;
    status = journal_validate_physical_block(
        &reader->volume, physical, allocation, block_size, &validator);
    if (status != HIOS_EXT4_OK) return status;
    *filesystem_block_out = physical;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_journal_reader_validate_manifest_targets(
    hios_ext4_journal_reader_t *reader,
    const hios_jbd2_superblock_info_t *jbd2,
    hios_jbd2_plan_entry_t *entries,
    uint32_t entry_count)
{
    if (reader == NULL || jbd2 == NULL ||
        (entry_count != 0u && entries == NULL))
        return HIOS_EXT4_BAD_ARGUMENT;
    if (reader->magic != UINT32_C(0x484a5231) ||
        reader->workspace == NULL ||
        reader->volume.magic != UINT32_C(0x48344556))
        return HIOS_EXT4_BAD_ARGUMENT;
    if (entry_count > HIOS_JBD2_MAX_PLAN_ENTRIES)
        return HIOS_EXT4_UNSUPPORTED;
    if (entry_count == 0u) return HIOS_EXT4_OK;

    const uint32_t block_size = reader->volume.block_size;
    if (block_size == 0u ||
        reader->workspace_bytes < (size_t)block_size * 2u ||
        jbd2->block_size != block_size ||
        (jbd2->start_block != 0u &&
         (jbd2->start_block < jbd2->first_log_block ||
          jbd2->start_block >= jbd2->max_length_blocks)) ||
        jbd2->max_length_blocks <= jbd2->first_log_block ||
        (uint64_t)jbd2->max_length_blocks * block_size >
            reader->info.file_bytes)
        return HIOS_EXT4_BAD_ARGUMENT;

    const size_t entries_bytes =
        (size_t)entry_count * sizeof(entries[0]);
    if (ext4_ranges_overlap(entries, entries_bytes, reader, sizeof(*reader)) ||
        ext4_ranges_overlap(entries, entries_bytes,
                            reader->workspace, reader->workspace_bytes) ||
        ext4_ranges_overlap(entries, entries_bytes,
                            reader->volume.device,
                            sizeof(*reader->volume.device)))
        return HIOS_EXT4_BAD_ARGUMENT;

    for (uint32_t index = 0u; index < entry_count; ++index) {
        if (entries[index].target_block < reader->volume.first_data_block ||
            entries[index].target_block >=
                reader->volume.filesystem_block_count ||
            entries[index].journal_block < jbd2->first_log_block ||
            entries[index].journal_block >= jbd2->max_length_blocks ||
            (entries[index].kind != HIOS_JBD2_PLAN_DATA &&
             entries[index].kind != HIOS_JBD2_PLAN_REVOKE) ||
            (entries[index].disposition !=
                 HIOS_JBD2_PLAN_DISPOSITION_ACTIVE &&
             entries[index].disposition !=
                 HIOS_JBD2_PLAN_DISPOSITION_REVOKED) ||
            (entries[index].kind == HIOS_JBD2_PLAN_REVOKE &&
             entries[index].disposition !=
                 HIOS_JBD2_PLAN_DISPOSITION_ACTIVE))
            return HIOS_EXT4_CORRUPT_METADATA;

        /*
         * Recheck caller-owned DATA targets here: the candidate manifest may
         * have been modified after the scanner's initial bitmap callback.
         * REVOKE targets are intentionally not required to be allocated.
         */
        if (entries[index].kind == HIOS_JBD2_PLAN_DATA &&
            hios_ext4_journal_reader_validate_data_target(
                reader, entries[index].target_block) != 0)
            return HIOS_EXT4_CORRUPT_METADATA;
    }

    hios_ext4_status_t status = HIOS_EXT4_OK;
    ext4_plan_heapsort(entries, entry_count, jbd2, 0);

    /*
     * A single committed transaction must not describe the same destination
     * twice with the same operation kind. Repeated writes to one block across
     * distinct TIDs are valid; a DATA plus REVOKE at the same TID is also
     * retained because JBD2 revoke semantics explicitly resolve that pair.
     */
    for (uint32_t index = 1u; index < entry_count; ++index) {
        const hios_jbd2_plan_entry_t *previous = &entries[index - 1u];
        const hios_jbd2_plan_entry_t *current = &entries[index];
        if (previous->target_block == current->target_block &&
            previous->sequence == current->sequence &&
            previous->kind == current->kind) {
            status = HIOS_EXT4_CORRUPT_METADATA;
            goto restore_order;
        }
    }
    const uint64_t journal_blocks64 =
        reader->inode.size / reader->volume.block_size;
    if (journal_blocks64 == 0u ||
        journal_blocks64 > HIOS_EXT4_MAX_JOURNAL_BLOCKS) {
        status = HIOS_EXT4_UNSUPPORTED;
        goto restore_order;
    }

    hios_ext4_journal_block_validator_t validator;
    memset(&validator, 0, sizeof(validator));
    validator.target_entries = entries;
    validator.target_count = entry_count;

    uint8_t *allocation_workspace =
        (uint8_t *)reader->workspace + block_size;
    for (uint32_t logical = 0u;
         logical < (uint32_t)journal_blocks64; ++logical) {
        uint32_t physical_block = 0u;
        int is_hole = 1;
        status = extent_map_block(
            &reader->volume, reader->inode.extent_root, logical,
            reader->workspace, block_size,
            allocation_workspace, block_size,
            journal_blocks64, &validator, &physical_block, &is_hole);
        if (status != HIOS_EXT4_OK) goto restore_order;
        if (is_hole || physical_block == 0u) {
            status = HIOS_EXT4_CORRUPT_METADATA;
            goto restore_order;
        }
        status = journal_validate_physical_block(
            &reader->volume, physical_block, allocation_workspace,
            block_size, &validator);
        if (status != HIOS_EXT4_OK) goto restore_order;
    }

restore_order:
    ext4_plan_heapsort(entries, entry_count, jbd2, 1);
    return status;
}

static int ext4_plan_entry_equal(
    const hios_jbd2_plan_entry_t *left,
    const hios_jbd2_plan_entry_t *right)
{
    return left->sequence == right->sequence &&
           left->target_block == right->target_block &&
           left->journal_block == right->journal_block &&
           left->tag_flags == right->tag_flags &&
           left->kind == right->kind &&
           left->disposition == right->disposition &&
           left->reserved[0] == right->reserved[0] &&
           left->reserved[1] == right->reserved[1];
}

hios_ext4_status_t hios_ext4_journal_reader_build_recovery_snapshot(
    hios_ext4_journal_reader_t *reader,
    uint32_t max_scan_blocks,
    void *scan_workspace,
    size_t scan_workspace_bytes,
    const hios_jbd2_plan_entry_t *candidate_entries,
    uint32_t candidate_entry_count,
    hios_jbd2_plan_entry_t *snapshot_entries,
    uint32_t snapshot_capacity,
    hios_ext4_recovery_snapshot_t *snapshot)
{
    if (reader == NULL || scan_workspace == NULL ||
        snapshot_entries == NULL || snapshot == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (reader->magic != UINT32_C(0x484a5231) ||
        reader->workspace == NULL || reader->volume.device == NULL ||
        reader->volume.magic != UINT32_C(0x48344556) ||
        reader->volume.filesystem_block_count == 0u ||
        reader->volume.filesystem_block_count > UINT32_MAX)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (snapshot_capacity == 0u ||
        snapshot_capacity > HIOS_JBD2_MAX_PLAN_ENTRIES ||
        candidate_entry_count > snapshot_capacity ||
        candidate_entry_count > HIOS_JBD2_MAX_PLAN_ENTRIES ||
        (candidate_entry_count != 0u && candidate_entries == NULL) ||
        max_scan_blocks == 0u ||
        max_scan_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS)
        return HIOS_EXT4_BAD_ARGUMENT;

    const size_t snapshot_bytes =
        (size_t)snapshot_capacity * sizeof(snapshot_entries[0]);
    const size_t candidate_bytes =
        (size_t)candidate_entry_count * sizeof(candidate_entries[0]);
    const size_t scan_bytes = scan_workspace_bytes;
    const uint32_t block_size = reader->volume.block_size;
    if (block_size == 0u ||
        scan_workspace_bytes < (size_t)block_size * 2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    /*
     * Keep the scanner's scratch, the candidate, the verified output and all
     * reader/device state disjoint. In particular, journal_read_block() uses
     * reader->workspace internally while the scanner owns scan_workspace.
     */
    if (ext4_ranges_overlap(snapshot, sizeof(*snapshot), reader, sizeof(*reader)) ||
        ext4_ranges_overlap(snapshot, sizeof(*snapshot),
                            reader->workspace, reader->workspace_bytes) ||
        ext4_ranges_overlap(snapshot, sizeof(*snapshot),
                            scan_workspace, scan_bytes) ||
        ext4_ranges_overlap(snapshot, sizeof(*snapshot),
                            snapshot_entries, snapshot_bytes) ||
        ext4_ranges_overlap(snapshot, sizeof(*snapshot),
                            candidate_entries, candidate_bytes) ||
        ext4_ranges_overlap(snapshot, sizeof(*snapshot),
                            reader->volume.device,
                            sizeof(*reader->volume.device)) ||
        ext4_ranges_overlap(snapshot_entries, snapshot_bytes,
                            reader, sizeof(*reader)) ||
        ext4_ranges_overlap(snapshot_entries, snapshot_bytes,
                            reader->workspace, reader->workspace_bytes) ||
        ext4_ranges_overlap(snapshot_entries, snapshot_bytes,
                            scan_workspace, scan_bytes) ||
        ext4_ranges_overlap(snapshot_entries, snapshot_bytes,
                            candidate_entries, candidate_bytes) ||
        ext4_ranges_overlap(snapshot_entries, snapshot_bytes,
                            reader->volume.device,
                            sizeof(*reader->volume.device)) ||
        ext4_ranges_overlap(candidate_entries, candidate_bytes,
                            reader, sizeof(*reader)) ||
        ext4_ranges_overlap(candidate_entries, candidate_bytes,
                            reader->workspace, reader->workspace_bytes) ||
        ext4_ranges_overlap(candidate_entries, candidate_bytes,
                            scan_workspace, scan_bytes) ||
        ext4_ranges_overlap(candidate_entries, candidate_bytes,
                            reader->volume.device,
                            sizeof(*reader->volume.device)) ||
        ext4_ranges_overlap(scan_workspace, scan_bytes,
                            reader, sizeof(*reader)) ||
        ext4_ranges_overlap(scan_workspace, scan_bytes,
                            reader->workspace, reader->workspace_bytes) ||
        ext4_ranges_overlap(scan_workspace, scan_bytes,
                            reader->volume.device,
                            sizeof(*reader->volume.device)))
        return HIOS_EXT4_BAD_ARGUMENT;

    memset(snapshot, 0, sizeof(*snapshot));
    memset(snapshot_entries, 0, snapshot_bytes);

    /*
     * Do not trust a caller-owned parsed JBD2 structure. Re-read logical
     * journal block zero through the validated internal inode map, re-check
     * ext4 UUID binding, geometry, feature masks and the JBD2 superblock CRC,
     * then use this local parse result for the authoritative scan.
     */
    if (hios_ext4_journal_reader_read_block(
            reader, 0u, scan_workspace, block_size) != 0) {
        memset(snapshot, 0, sizeof(*snapshot));
        memset(snapshot_entries, 0, snapshot_bytes);
        return HIOS_EXT4_BLOCK_ERROR;
    }
    hios_jbd2_superblock_info_t fresh_jbd2;
    hios_jbd2_status_t parse_status = hios_jbd2_parse_superblock(
        scan_workspace, block_size, block_size, reader->info.file_bytes,
        reader->info.filesystem_uuid, &fresh_jbd2);
    if (parse_status != HIOS_JBD2_OK) {
        memset(snapshot, 0, sizeof(*snapshot));
        memset(snapshot_entries, 0, snapshot_bytes);
        if (parse_status == HIOS_JBD2_UNSUPPORTED_FEATURE ||
            parse_status == HIOS_JBD2_UNSUPPORTED_VERSION ||
            parse_status == HIOS_JBD2_BAD_CHECKSUM_PROFILE)
            return HIOS_EXT4_UNSUPPORTED;
        return HIOS_EXT4_CORRUPT_METADATA;
    }

    hios_jbd2_scan_request_t request;
    memset(&request, 0, sizeof(request));
    request.superblock = &fresh_jbd2;
    request.filesystem_block_count =
        (uint32_t)reader->volume.filesystem_block_count;
    request.max_scan_blocks = max_scan_blocks;
    request.context = reader;
    request.read_block = hios_ext4_journal_reader_read_block;
    request.validate_data_target =
        hios_ext4_journal_reader_validate_data_target;
    request.workspace = scan_workspace;
    request.workspace_bytes = scan_workspace_bytes;
    request.plan_entries = snapshot_entries;
    request.plan_capacity = snapshot_capacity;

    hios_jbd2_scan_result_t scan_result;
    hios_jbd2_status_t scan_status =
        hios_jbd2_scan_log(&request, &scan_result);
    if (scan_status != HIOS_JBD2_OK) {
        memset(snapshot_entries, 0, snapshot_bytes);
        if (scan_status == HIOS_JBD2_PLAN_TOO_SMALL)
            return HIOS_EXT4_BUFFER_TOO_SMALL;
        if (scan_status == HIOS_JBD2_IO_ERROR)
            return HIOS_EXT4_BLOCK_ERROR;
        if (scan_status == HIOS_JBD2_UNSUPPORTED_FEATURE ||
            scan_status == HIOS_JBD2_UNSUPPORTED_VERSION ||
            scan_status == HIOS_JBD2_BAD_CHECKSUM_PROFILE)
            return HIOS_EXT4_UNSUPPORTED;
        return HIOS_EXT4_CORRUPT_METADATA;
    }

    if (scan_result.plan_available == 0u ||
        scan_result.plan_complete == 0u ||
        scan_result.reached_end == 0u ||
        scan_result.incomplete_tail != 0u ||
        scan_result.scan_limit_reached != 0u) {
        memset(snapshot_entries, 0, snapshot_bytes);
        return HIOS_EXT4_NEEDS_RECOVERY;
    }

    if (candidate_entry_count != scan_result.plan_entry_count) {
        memset(snapshot_entries, 0, snapshot_bytes);
        return HIOS_EXT4_CORRUPT_METADATA;
    }
    for (uint32_t index = 0u; index < candidate_entry_count; ++index) {
        if (!ext4_plan_entry_equal(&candidate_entries[index],
                                   &snapshot_entries[index])) {
            memset(snapshot_entries, 0, snapshot_bytes);
            return HIOS_EXT4_CORRUPT_METADATA;
        }
    }

    hios_ext4_status_t status =
        hios_ext4_journal_reader_validate_manifest_targets(
            reader, &fresh_jbd2, snapshot_entries, scan_result.plan_entry_count);
    if (status != HIOS_EXT4_OK) {
        memset(snapshot_entries, 0, snapshot_bytes);
        return status;
    }

    /* The validated output must still match the freshly scanned candidate. */
    for (uint32_t index = 0u; index < candidate_entry_count; ++index) {
        if (!ext4_plan_entry_equal(&candidate_entries[index],
                                   &snapshot_entries[index])) {
            memset(snapshot_entries, 0, snapshot_bytes);
            return HIOS_EXT4_CORRUPT_METADATA;
        }
    }

    snapshot->magic = HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC;
    snapshot->version = HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION;
    snapshot->entry_count = scan_result.plan_entry_count;
    snapshot->transactions_committed = scan_result.transactions_committed;
    snapshot->journal_blocks_scanned = scan_result.journal_blocks_scanned;
    snapshot->last_committed_sequence = scan_result.last_committed_sequence;
    snapshot->empty = scan_result.empty;
    memcpy(snapshot->filesystem_uuid, reader->info.filesystem_uuid,
           sizeof(snapshot->filesystem_uuid));
    memcpy(snapshot->journal_uuid, fresh_jbd2.uuid,
           sizeof(snapshot->journal_uuid));
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_read(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    uint64_t offset,
    void *destination,
    size_t length,
    size_t *bytes_read,
    void *workspace,
    size_t workspace_bytes)
{
    if (bytes_read == NULL) return HIOS_EXT4_BAD_ARGUMENT;
    *bytes_read = 0u;
    hios_ext4_inode_t inode;
    hios_ext4_status_t status = hios_ext4_inode_read(
        volume, inode_number, workspace, workspace_bytes, &inode);
    if (status != HIOS_EXT4_OK) return status;
    if ((inode.mode & EXT4_INODE_MODE_TYPE) != EXT4_INODE_MODE_REGULAR)
        return HIOS_EXT4_NOT_REGULAR;
    return read_inode_bytes(volume, &inode, offset, destination, length,
                            bytes_read, workspace, workspace_bytes);
}

hios_ext4_status_t hios_ext4_readdir(
    const hios_ext4_volume_t *volume,
    uint32_t directory_inode,
    uint64_t cursor,
    hios_ext4_dirent_t *entry,
    uint64_t *next_cursor,
    void *workspace,
    size_t workspace_bytes)
{
    if (entry == NULL || next_cursor == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    memset(entry, 0, sizeof(*entry));
    *next_cursor = cursor;

    hios_ext4_inode_t directory;
    hios_ext4_status_t status = hios_ext4_inode_read(
        volume, directory_inode, workspace, workspace_bytes, &directory);
    if (status != HIOS_EXT4_OK) return status;
    if ((directory.mode & EXT4_INODE_MODE_TYPE) != EXT4_INODE_MODE_DIRECTORY)
        return HIOS_EXT4_NOT_DIRECTORY;
    if ((cursor & UINT64_C(3)) != 0u)
        return HIOS_EXT4_BAD_ARGUMENT;
    if (cursor > directory.size) return HIOS_EXT4_OUT_OF_RANGE;
    if (cursor == directory.size) return HIOS_EXT4_END_OF_DIRECTORY;

    while (cursor < directory.size) {
        const uint64_t block_start =
            (cursor / volume->block_size) * volume->block_size;
        const size_t within = (size_t)(cursor - block_start);
        const uint64_t remaining_directory = directory.size - block_start;
        const size_t valid_block_bytes =
            remaining_directory < volume->block_size
                ? (size_t)remaining_directory : volume->block_size;
        if (within + 8u > volume->block_size ||
            within + 8u > valid_block_bytes ||
            directory.size - cursor < 8u)
            return HIOS_EXT4_CORRUPT_METADATA;

        uint8_t raw[8];
        size_t bytes_read = 0u;
        status = read_inode_bytes(volume, &directory, cursor,
                                  raw, sizeof(raw), &bytes_read,
                                  workspace, workspace_bytes);
        if (status != HIOS_EXT4_OK) return status;
        if (bytes_read != sizeof(raw)) return HIOS_EXT4_CORRUPT_METADATA;

        const uint32_t child_inode = read_le32(raw);
        const uint16_t record_length = read_le16(raw + 4u);
        const uint8_t name_length = raw[6];
        const uint8_t file_type = raw[7];
        if (record_length < 8u || (record_length & 3u) != 0u ||
            record_length > volume->block_size - within ||
            record_length > valid_block_bytes - within ||
            record_length > directory.size - cursor ||
            name_length > record_length - 8u || file_type > 7u)
            return HIOS_EXT4_CORRUPT_METADATA;

        const uint64_t candidate_next = cursor + record_length;
        if (child_inode == 0u) {
            cursor = candidate_next;
            continue;
        }
        if (child_inode > volume->inode_count || name_length == 0u)
            return HIOS_EXT4_CORRUPT_METADATA;

        hios_ext4_dirent_t candidate;
        memset(&candidate, 0, sizeof(candidate));
        candidate.inode = child_inode;
        candidate.file_type = file_type;
        candidate.name_length = name_length;
        bytes_read = 0u;
        status = read_inode_bytes(volume, &directory, cursor + 8u,
                                  candidate.name, name_length, &bytes_read,
                                  workspace, workspace_bytes);
        if (status != HIOS_EXT4_OK) return status;
        if (bytes_read != name_length) return HIOS_EXT4_CORRUPT_METADATA;
        for (uint16_t i = 0u; i < candidate.name_length; ++i) {
            if (candidate.name[i] == '\0' || candidate.name[i] == '/')
                return HIOS_EXT4_CORRUPT_METADATA;
        }
        candidate.name[candidate.name_length] = '\0';
        *entry = candidate;
        *next_cursor = candidate_next;
        return HIOS_EXT4_OK;
    }

    *next_cursor = directory.size;
    return HIOS_EXT4_END_OF_DIRECTORY;
}

hios_ext4_status_t hios_ext4_inode_map_block(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    uint32_t logical_block,
    void *workspace,
    size_t workspace_bytes,
    uint32_t *physical_block_out,
    int *is_hole_out)
{
    if (physical_block_out == NULL || is_hole_out == NULL ||
        workspace == NULL)
        return HIOS_EXT4_BAD_ARGUMENT;
    *physical_block_out = 0u;
    *is_hole_out = 1;
    hios_ext4_status_t status = volume_validate(volume);
    if (status != HIOS_EXT4_OK) return status;
    if (workspace_bytes < (size_t)volume->block_size * 2u)
        return HIOS_EXT4_BUFFER_TOO_SMALL;

    hios_ext4_inode_t inode;
    status = hios_ext4_inode_read(
        volume, inode_number, workspace, workspace_bytes, &inode);
    if (status != HIOS_EXT4_OK) return status;
    if (inode.size == 0u) return HIOS_EXT4_OK;
    const uint64_t logical_limit =
        ceil_div_u64(inode.size, volume->block_size);
    if ((uint64_t)logical_block >= logical_limit)
        return HIOS_EXT4_OUT_OF_RANGE;

    hios_ext4_journal_block_validator_t validator;
    memset(&validator, 0, sizeof(validator));
    uint8_t *allocation_workspace =
        (uint8_t *)workspace + volume->block_size;
    uint32_t physical = 0u;
    int is_hole = 1;
    status = extent_map_block(
        volume, inode.extent_root, logical_block,
        workspace, volume->block_size,
        allocation_workspace, volume->block_size,
        logical_limit, &validator, &physical, &is_hole);
    if (status != HIOS_EXT4_OK) return status;
    if (!is_hole) {
        status = journal_validate_physical_block(
            volume, physical, allocation_workspace,
            volume->block_size, &validator);
        if (status != HIOS_EXT4_OK) return status;
    }
    *physical_block_out = physical;
    *is_hole_out = is_hole;
    return HIOS_EXT4_OK;
}

hios_ext4_status_t hios_ext4_lookup(
    const hios_ext4_volume_t *volume,
    uint32_t directory_inode,
    const char *name,
    size_t name_length,
    uint32_t *inode_number,
    void *workspace,
    size_t workspace_bytes)
{
    if (name == NULL || inode_number == NULL || name_length == 0u ||
        name_length > 255u)
        return HIOS_EXT4_BAD_ARGUMENT;
    for (size_t i = 0u; i < name_length; ++i) {
        if (name[i] == '\0' || name[i] == '/')
            return HIOS_EXT4_BAD_ARGUMENT;
    }

    hios_ext4_inode_t directory;
    hios_ext4_status_t status = hios_ext4_inode_read(
        volume, directory_inode, workspace, workspace_bytes, &directory);
    if (status != HIOS_EXT4_OK) return status;
    if ((directory.mode & EXT4_INODE_MODE_TYPE) != EXT4_INODE_MODE_DIRECTORY)
        return HIOS_EXT4_NOT_DIRECTORY;

    uint64_t cursor = 0u;
    for (;;) {
        hios_ext4_dirent_t entry;
        uint64_t next_cursor = cursor;
        status = hios_ext4_readdir(volume, directory_inode, cursor,
                                   &entry, &next_cursor,
                                   workspace, workspace_bytes);
        if (status == HIOS_EXT4_END_OF_DIRECTORY)
            return HIOS_EXT4_NOT_FOUND;
        if (status != HIOS_EXT4_OK) return status;
        if ((size_t)entry.name_length == name_length &&
            memcmp(entry.name, name, name_length) == 0) {
            *inode_number = entry.inode;
            return HIOS_EXT4_OK;
        }
        if (next_cursor <= cursor) return HIOS_EXT4_CORRUPT_METADATA;
        cursor = next_cursor;
    }
}
