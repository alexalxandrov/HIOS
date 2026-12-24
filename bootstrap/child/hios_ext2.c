/*
 * Bounded ext2 read-only parser and image-backed reader.
 * SPDX-License-Identifier: MIT
 */
#include "hios_ext2.h"

#include <string.h>

#define EXT2_SUPERBLOCK_OFFSET 1024u
#define EXT2_SUPERBLOCK_SIZE 1024u
#define EXT2_SUPER_MAGIC 0xef53u
#define EXT2_VALID_FS 1u
#define EXT2_GOOD_OLD_REV 0u
#define EXT2_DYNAMIC_REV 1u
#define EXT2_ROOT_INO 2u
#define EXT2_GOOD_OLD_INODE_SIZE 128u
#define EXT2_GROUP_DESC_SIZE 32u

#define EXT2_FEATURE_COMPAT_DIR_PREALLOC 0x0001u
#define EXT2_FEATURE_COMPAT_EXT_ATTR 0x0008u
#define EXT2_FEATURE_COMPAT_DIR_INDEX 0x0020u
#define EXT2_FEATURE_COMPAT_SUPPORTED \
    (EXT2_FEATURE_COMPAT_DIR_PREALLOC | EXT2_FEATURE_COMPAT_EXT_ATTR | \
     EXT2_FEATURE_COMPAT_DIR_INDEX)

#define EXT2_FEATURE_INCOMPAT_FILETYPE 0x0002u
#define EXT2_FEATURE_INCOMPAT_SUPPORTED EXT2_FEATURE_INCOMPAT_FILETYPE

#define EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER 0x0001u
#define EXT2_FEATURE_RO_COMPAT_LARGE_FILE 0x0002u
#define EXT2_FEATURE_RO_COMPAT_SUPPORTED \
    (EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER | EXT2_FEATURE_RO_COMPAT_LARGE_FILE)

#define EXT2_MODE_TYPE_MASK 0xf000u
#define EXT2_MODE_REGULAR 0x8000u
#define EXT2_MODE_DIRECTORY 0x4000u
#define EXT2_INDEX_FL 0x00001000u

#define EXT2_DIR_ENTRY_HEADER_SIZE 8u
#define EXT2_DIR_FT_MAX 7u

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

static bool add_u64(uint64_t a, uint64_t b, uint64_t *out)
{
    if (out == NULL || a > UINT64_MAX - b) {
        return false;
    }
    *out = a + b;
    return true;
}

static bool mul_u64(uint64_t a, uint64_t b, uint64_t *out)
{
    if (out == NULL || (b != 0u && a > UINT64_MAX / b)) {
        return false;
    }
    *out = a * b;
    return true;
}

size_t hios_ext2_workspace_required(void)
{
    return (size_t)HIOS_EXT2_WORKSPACE_SIZE;
}

static hios_ext2_status_t read_volume_bytes(
    const hios_block_session_t *session,
    uint64_t volume_bytes,
    uint64_t offset,
    void *destination,
    size_t length,
    uint8_t *sector_buffer)
{
    if (session == NULL || destination == NULL || sector_buffer == NULL) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (offset > volume_bytes || (uint64_t)length > volume_bytes - offset) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    const uint32_t sector_size =
        session->device->geometry.logical_block_size;
    uint8_t *out = destination;
    size_t remaining = length;
    uint64_t current = offset;
    while (remaining != 0u) {
        const uint64_t lba = current / sector_size;
        const size_t in_sector = (size_t)(current % sector_size);
        size_t bytes = (size_t)sector_size - in_sector;
        if (bytes > remaining) {
            bytes = remaining;
        }
        size_t bytes_read = 0u;
        const hios_block_status_t block_status = hios_block_read(
            session, lba, 1u, sector_buffer, sector_size, &bytes_read);
        if (block_status != HIOS_BLOCK_OK || bytes_read != sector_size) {
            return HIOS_EXT2_IO_ERROR;
        }
        memcpy(out, sector_buffer + in_sector, bytes);
        out += bytes;
        current += bytes;
        remaining -= bytes;
    }
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t read_fs_block(
    const hios_ext2_fs_t *filesystem,
    uint64_t block_number,
    void *destination,
    size_t destination_size)
{
    if (filesystem == NULL || !filesystem->mounted ||
        destination == NULL || block_number >= filesystem->block_count) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (destination_size < filesystem->block_size) {
        return HIOS_EXT2_BUFFER_TOO_SMALL;
    }
    const uint32_t sector_size =
        filesystem->session->device->geometry.logical_block_size;
    if (filesystem->block_size < sector_size ||
        filesystem->block_size % sector_size != 0u) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }
    uint64_t byte_offset = 0u;
    if (!mul_u64(block_number, filesystem->block_size, &byte_offset) ||
        byte_offset % sector_size != 0u) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    uint64_t lba = byte_offset / sector_size;
    uint32_t remaining_blocks = filesystem->block_size / sector_size;
    uint8_t *out = destination;
    while (remaining_blocks != 0u) {
        uint32_t chunk = remaining_blocks;
        if (chunk > filesystem->session->max_transfer_blocks) {
            chunk = filesystem->session->max_transfer_blocks;
        }
        if (chunk == 0u) {
            return HIOS_EXT2_BAD_DEVICE;
        }
        const size_t chunk_bytes = (size_t)chunk * sector_size;
        size_t bytes_read = 0u;
        if (hios_block_read(filesystem->session, lba, chunk,
                            out, chunk_bytes, &bytes_read) != HIOS_BLOCK_OK ||
            bytes_read != chunk_bytes) {
            return HIOS_EXT2_IO_ERROR;
        }
        out += chunk_bytes;
        lba += chunk;
        remaining_blocks -= chunk;
    }
    return HIOS_EXT2_OK;
}

static uint64_t group_start_block(
    const hios_ext2_fs_t *filesystem, uint32_t group)
{
    return (uint64_t)filesystem->first_data_block +
           (uint64_t)group * filesystem->blocks_per_group;
}

static bool group_has_backup_super(
    const hios_ext2_fs_t *filesystem, uint32_t group)
{
    if (group == 0u) {
        return true;
    }
    if ((filesystem->feature_ro_compat &
         EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER) == 0u) {
        return true;
    }
    if (group == 1u) {
        return true;
    }
    const uint32_t factors[] = {3u, 5u, 7u};
    for (size_t i = 0; i < sizeof(factors) / sizeof(factors[0]); ++i) {
        uint32_t value = group;
        while (value > 1u && value % factors[i] == 0u) {
            value /= factors[i];
        }
        if (value == 1u) {
            return true;
        }
    }
    return false;
}

static hios_ext2_status_t load_group_descriptor(
    const hios_ext2_fs_t *filesystem,
    uint32_t group,
    uint8_t *block_buffer,
    size_t block_buffer_size,
    uint32_t *block_bitmap_out,
    uint32_t *inode_bitmap_out,
    uint32_t *inode_table_out)
{
    if (filesystem == NULL || !filesystem->mounted ||
        group >= filesystem->group_count ||
        block_buffer == NULL || block_bitmap_out == NULL ||
        inode_bitmap_out == NULL || inode_table_out == NULL) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    const uint64_t descriptor_offset =
        (uint64_t)group * EXT2_GROUP_DESC_SIZE;
    const uint64_t gdt_block =
        filesystem->group_descriptor_start +
        descriptor_offset / filesystem->block_size;
    const size_t within_block =
        (size_t)(descriptor_offset % filesystem->block_size);
    if (within_block + EXT2_GROUP_DESC_SIZE > filesystem->block_size) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }
    hios_ext2_status_t status = read_fs_block(
        filesystem, gdt_block, block_buffer, block_buffer_size);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    const uint8_t *descriptor = block_buffer + within_block;
    *block_bitmap_out = read_le32(descriptor);
    *inode_bitmap_out = read_le32(descriptor + 4u);
    *inode_table_out = read_le32(descriptor + 8u);
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t validate_group_descriptor(
    const hios_ext2_fs_t *filesystem,
    uint32_t group,
    uint8_t *block_buffer,
    size_t block_buffer_size)
{
    uint32_t block_bitmap = 0u;
    uint32_t inode_bitmap = 0u;
    uint32_t inode_table = 0u;
    const hios_ext2_status_t status = load_group_descriptor(
        filesystem, group, block_buffer, block_buffer_size,
        &block_bitmap, &inode_bitmap, &inode_table);
    if (status != HIOS_EXT2_OK) {
        return status;
    }

    const uint64_t group_start = group_start_block(filesystem, group);
    uint64_t group_end = 0u;
    if (!add_u64(group_start, filesystem->blocks_per_group, &group_end) ||
        group_end > filesystem->block_count) {
        group_end = filesystem->block_count;
    }
    const uint64_t inode_table_bytes =
        (uint64_t)filesystem->inodes_per_group * filesystem->inode_size;
    const uint64_t inode_table_blocks =
        (inode_table_bytes + filesystem->block_size - 1u) /
        filesystem->block_size;
    uint64_t inode_table_end = 0u;
    if (group_start >= group_end ||
        block_bitmap < group_start || block_bitmap >= group_end ||
        inode_bitmap < group_start || inode_bitmap >= group_end ||
        block_bitmap == inode_bitmap ||
        inode_table < group_start ||
        !add_u64(inode_table, inode_table_blocks, &inode_table_end) ||
        inode_table_end > group_end ||
        (block_bitmap >= inode_table && block_bitmap < inode_table_end) ||
        (inode_bitmap >= inode_table && inode_bitmap < inode_table_end)) {
        return HIOS_EXT2_BAD_GROUP_DESCRIPTOR;
    }
    const uint64_t gdt_blocks =
        ((uint64_t)filesystem->group_count * EXT2_GROUP_DESC_SIZE +
         filesystem->block_size - 1u) / filesystem->block_size;
    if (group_has_backup_super(filesystem, group)) {
        uint64_t reserved_end = 0u;
        if (!add_u64(group_start, 1u + gdt_blocks, &reserved_end) ||
            block_bitmap < reserved_end || inode_bitmap < reserved_end ||
            inode_table < reserved_end || inode_table_end > group_end) {
            return HIOS_EXT2_BAD_GROUP_DESCRIPTOR;
        }
    }
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t validate_allocated_block(
    const hios_ext2_fs_t *filesystem,
    uint64_t block_number,
    uint8_t *scratch,
    size_t scratch_size)
{
    if (filesystem == NULL || !filesystem->mounted || scratch == NULL ||
        scratch_size < filesystem->block_size ||
        block_number < filesystem->first_data_block ||
        block_number >= filesystem->block_count) {
        return HIOS_EXT2_BAD_BLOCK_POINTER;
    }
    const uint64_t relative = block_number - filesystem->first_data_block;
    const uint64_t group64 = relative / filesystem->blocks_per_group;
    if (group64 >= filesystem->group_count) {
        return HIOS_EXT2_BAD_BLOCK_POINTER;
    }
    const uint32_t group = (uint32_t)group64;
    const uint64_t group_start = group_start_block(filesystem, group);
    const uint64_t bit_index = block_number - group_start;
    if (bit_index >= (uint64_t)filesystem->block_size * 8u) {
        return HIOS_EXT2_BAD_BLOCK_POINTER;
    }

    uint32_t block_bitmap = 0u;
    uint32_t inode_bitmap = 0u;
    uint32_t inode_table = 0u;
    hios_ext2_status_t status = load_group_descriptor(
        filesystem, group, scratch, scratch_size,
        &block_bitmap, &inode_bitmap, &inode_table);
    if (status != HIOS_EXT2_OK) {
        return status;
    }

    const uint64_t inode_table_bytes =
        (uint64_t)filesystem->inodes_per_group * filesystem->inode_size;
    const uint64_t inode_table_blocks =
        (inode_table_bytes + filesystem->block_size - 1u) /
        filesystem->block_size;
    uint64_t inode_table_end = 0u;
    if (!add_u64(inode_table, inode_table_blocks, &inode_table_end)) {
        return HIOS_EXT2_BAD_GROUP_DESCRIPTOR;
    }
    const uint64_t gdt_blocks =
        ((uint64_t)filesystem->group_count * EXT2_GROUP_DESC_SIZE +
         filesystem->block_size - 1u) / filesystem->block_size;
    uint64_t reserved_end = group_start;
    if (group_has_backup_super(filesystem, group) &&
        !add_u64(group_start, 1u + gdt_blocks, &reserved_end)) {
        return HIOS_EXT2_BAD_GROUP_DESCRIPTOR;
    }
    if (block_number < reserved_end ||
        block_number == block_bitmap ||
        block_number == inode_bitmap ||
        (block_number >= inode_table && block_number < inode_table_end)) {
        return HIOS_EXT2_BAD_BLOCK_POINTER;
    }

    status = read_fs_block(
        filesystem, block_bitmap, scratch, scratch_size);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    const uint8_t mask = (uint8_t)(1u << (bit_index & 7u));
    if ((scratch[(size_t)(bit_index >> 3)] & mask) == 0u) {
        return HIOS_EXT2_BAD_BLOCK_POINTER;
    }
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_mount_read_only(
    const hios_block_session_t *session,
    void *workspace,
    size_t workspace_size,
    hios_ext2_fs_t *filesystem)
{
    if (filesystem != NULL) {
        memset(filesystem, 0, sizeof(*filesystem));
    }
    if (session == NULL || workspace == NULL || filesystem == NULL) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (workspace_size < hios_ext2_workspace_required()) {
        return HIOS_EXT2_WORKSPACE_TOO_SMALL;
    }
    if (!session->active || session->device == NULL ||
        !session->device->initialized ||
        session->rights != HIOS_BLOCK_RIGHTS_READ_ONLY) {
        return HIOS_EXT2_BAD_DEVICE;
    }
    const uint32_t sector_size =
        session->device->geometry.logical_block_size;
    if (sector_size != 512u && sector_size != 4096u) {
        return HIOS_EXT2_BAD_DEVICE;
    }

    uint64_t volume_bytes = 0u;
    if (!mul_u64(session->device->geometry.block_count,
                 sector_size, &volume_bytes) ||
        volume_bytes < EXT2_SUPERBLOCK_OFFSET + EXT2_SUPERBLOCK_SIZE) {
        return HIOS_EXT2_BAD_DEVICE;
    }

    uint8_t superblock[EXT2_SUPERBLOCK_SIZE];
    uint8_t *sector_buffer = workspace;
    uint8_t *block_buffer = (uint8_t *)workspace +
                            HIOS_EXT2_MAX_BLOCK_SIZE;
    hios_ext2_status_t status = read_volume_bytes(
        session, volume_bytes, EXT2_SUPERBLOCK_OFFSET,
        superblock, sizeof(superblock), sector_buffer);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    if (read_le16(superblock + 56u) != EXT2_SUPER_MAGIC) {
        return HIOS_EXT2_BAD_SUPERBLOCK;
    }

    const uint32_t inode_count = read_le32(superblock);
    const uint32_t block_count = read_le32(superblock + 4u);
    const uint32_t first_data_block = read_le32(superblock + 20u);
    const uint32_t log_block_size = read_le32(superblock + 24u);
    const int32_t log_frag_size = (int32_t)read_le32(superblock + 28u);
    const uint32_t blocks_per_group = read_le32(superblock + 32u);
    const uint32_t fragments_per_group = read_le32(superblock + 36u);
    const uint32_t inodes_per_group = read_le32(superblock + 40u);
    const uint16_t state = read_le16(superblock + 58u);
    const uint32_t creator_os = read_le32(superblock + 72u);
    const uint32_t revision = read_le32(superblock + 76u);
    if (inode_count < EXT2_ROOT_INO || block_count <= first_data_block ||
        log_block_size > 2u || log_frag_size < 0 ||
        (uint32_t)log_frag_size != log_block_size ||
        blocks_per_group == 0u || inodes_per_group == 0u ||
        fragments_per_group != blocks_per_group ||
        read_le32(superblock + 8u) > block_count ||
        read_le32(superblock + 12u) > block_count ||
        read_le32(superblock + 16u) > inode_count ||
        state != EXT2_VALID_FS ||
        (revision != EXT2_GOOD_OLD_REV && revision != EXT2_DYNAMIC_REV) ||
        creator_os != 0u ||
        read_le16(superblock + 90u) != 0u ||
        read_le32(superblock + 232u) != 0u) {
        return HIOS_EXT2_BAD_SUPERBLOCK;
    }

    const uint32_t block_size = 1024u << log_block_size;
    if (block_size < HIOS_EXT2_MIN_BLOCK_SIZE ||
        block_size > HIOS_EXT2_MAX_BLOCK_SIZE ||
        block_size < sector_size || block_size % sector_size != 0u ||
        first_data_block != (block_size == 1024u ? 1u : 0u) ||
        blocks_per_group > block_size * 8u ||
        inodes_per_group > block_size * 8u) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }

    uint64_t filesystem_bytes = 0u;
    if (!mul_u64(block_count, block_size, &filesystem_bytes) ||
        filesystem_bytes > volume_bytes) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }
    const uint64_t block_groups =
        ((uint64_t)block_count - first_data_block +
         blocks_per_group - 1u) / blocks_per_group;
    const uint64_t inode_groups =
        ((uint64_t)inode_count + inodes_per_group - 1u) /
        inodes_per_group;
    if (block_groups == 0u || block_groups > HIOS_EXT2_MAX_GROUPS ||
        block_groups != inode_groups) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }

    const uint32_t inode_size = revision == EXT2_GOOD_OLD_REV
        ? EXT2_GOOD_OLD_INODE_SIZE : read_le16(superblock + 88u);
    if ((inode_size != 128u && inode_size != 256u) ||
        inode_size > block_size || block_size % inode_size != 0u) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }

    const uint32_t feature_compat = revision == EXT2_DYNAMIC_REV
        ? read_le32(superblock + 92u) : 0u;
    const uint32_t feature_incompat = revision == EXT2_DYNAMIC_REV
        ? read_le32(superblock + 96u) : 0u;
    const uint32_t feature_ro_compat = revision == EXT2_DYNAMIC_REV
        ? read_le32(superblock + 100u) : 0u;
    if ((feature_compat & ~EXT2_FEATURE_COMPAT_SUPPORTED) != 0u ||
        (feature_incompat & ~EXT2_FEATURE_INCOMPAT_SUPPORTED) != 0u ||
        (feature_ro_compat & ~EXT2_FEATURE_RO_COMPAT_SUPPORTED) != 0u ||
        read_le16(superblock + 206u) != 0u) {
        /* resize_inode / reserved GDT blocks and unknown feature bits are
         * outside this parser's deliberately small read-only subset. */
        return HIOS_EXT2_UNSUPPORTED_FEATURE;
    }
    const uint32_t first_inode = revision == EXT2_GOOD_OLD_REV
        ? 11u : read_le32(superblock + 84u);
    if (first_inode < 11u || first_inode > inode_count) {
        return HIOS_EXT2_BAD_SUPERBLOCK;
    }

    hios_ext2_fs_t candidate = {0};
    candidate.session = session;
    candidate.block_count = block_count;
    candidate.inode_count = inode_count;
    candidate.first_data_block = first_data_block;
    candidate.blocks_per_group = blocks_per_group;
    candidate.inodes_per_group = inodes_per_group;
    candidate.group_count = (uint32_t)block_groups;
    candidate.block_size = block_size;
    candidate.inode_size = inode_size;
    candidate.first_inode = first_inode;
    candidate.feature_compat = feature_compat;
    candidate.feature_incompat = feature_incompat;
    candidate.feature_ro_compat = feature_ro_compat;
    candidate.group_descriptor_start = (uint64_t)first_data_block + 1u;
    candidate.mounted = true;

    const uint64_t gdt_blocks =
        ((uint64_t)candidate.group_count * EXT2_GROUP_DESC_SIZE +
         block_size - 1u) / block_size;
    uint64_t gdt_end = 0u;
    if (!add_u64(candidate.group_descriptor_start, gdt_blocks, &gdt_end) ||
        gdt_end > candidate.block_count) {
        return HIOS_EXT2_BAD_GEOMETRY;
    }

    for (uint32_t group = 0; group < candidate.group_count; ++group) {
        status = validate_group_descriptor(
            &candidate, group, block_buffer, block_size);
        if (status != HIOS_EXT2_OK) {
            return status;
        }
    }

    hios_ext2_inode_t root_inode = {0};
    status = hios_ext2_read_inode(
        &candidate, EXT2_ROOT_INO, workspace, workspace_size, &root_inode);
    if (status != HIOS_EXT2_OK ||
        (root_inode.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return status == HIOS_EXT2_OK
            ? HIOS_EXT2_BAD_INODE : status;
    }

    *filesystem = candidate;
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_read_inode(
    const hios_ext2_fs_t *filesystem,
    uint32_t inode_number,
    void *workspace,
    size_t workspace_size,
    hios_ext2_inode_t *inode_out)
{
    if (inode_out != NULL) {
        memset(inode_out, 0, sizeof(*inode_out));
    }
    if (filesystem == NULL || !filesystem->mounted ||
        workspace == NULL || inode_out == NULL || inode_number == 0u) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (workspace_size < hios_ext2_workspace_required()) {
        return HIOS_EXT2_WORKSPACE_TOO_SMALL;
    }
    if (inode_number > filesystem->inode_count) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    if (inode_number != EXT2_ROOT_INO &&
        inode_number < filesystem->first_inode) {
        return HIOS_EXT2_BAD_INODE;
    }

    const uint32_t group = (inode_number - 1u) /
                           filesystem->inodes_per_group;
    const uint32_t index = (inode_number - 1u) %
                           filesystem->inodes_per_group;
    uint8_t *block_buffer = (uint8_t *)workspace +
                            HIOS_EXT2_MAX_BLOCK_SIZE;
    uint32_t block_bitmap = 0u;
    uint32_t inode_bitmap = 0u;
    uint32_t inode_table = 0u;
    hios_ext2_status_t status = load_group_descriptor(
        filesystem, group, block_buffer, filesystem->block_size,
        &block_bitmap, &inode_bitmap, &inode_table);
    (void)block_bitmap;
    (void)inode_bitmap;
    if (status != HIOS_EXT2_OK) {
        return status;
    }

    status = read_fs_block(
        filesystem, inode_bitmap, block_buffer, filesystem->block_size);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    const uint32_t inode_bit = index;
    if ((block_buffer[inode_bit >> 3] &
         (uint8_t)(1u << (inode_bit & 7u))) == 0u) {
        return HIOS_EXT2_BAD_INODE;
    }

    const uint64_t inode_byte_offset =
        (uint64_t)index * filesystem->inode_size;
    const uint64_t table_block_offset =
        inode_byte_offset / filesystem->block_size;
    const size_t within_block =
        (size_t)(inode_byte_offset % filesystem->block_size);
    uint64_t inode_block = 0u;
    if (!add_u64(inode_table, table_block_offset, &inode_block)) {
        return HIOS_EXT2_BAD_INODE;
    }
    status = read_fs_block(filesystem, inode_block,
                           block_buffer, filesystem->block_size);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    uint8_t raw[256];
    memcpy(raw, block_buffer + within_block, sizeof(raw) < filesystem->inode_size
        ? sizeof(raw) : filesystem->inode_size);

    const uint16_t mode = read_le16(raw);
    const uint16_t links_count = read_le16(raw + 26u);
    const uint32_t flags = read_le32(raw + 32u);
    const uint32_t size_low = read_le32(raw + 4u);
    const uint32_t size_high = read_le32(raw + 108u);
    const uint32_t file_acl = read_le32(raw + 104u);
    const uint32_t deletion_time = read_le32(raw + 20u);
    const uint32_t file_type = mode & EXT2_MODE_TYPE_MASK;
    if ((file_type != EXT2_MODE_REGULAR &&
         file_type != EXT2_MODE_DIRECTORY) ||
        links_count == 0u || deletion_time != 0u ||
        (flags & EXT2_INDEX_FL) != 0u ||
        (flags & ~EXT2_INDEX_FL) != 0u ||
        file_acl >= filesystem->block_count ||
        read_le32(raw + 112u) != 0u) {
        return (flags & EXT2_INDEX_FL) != 0u
            ? HIOS_EXT2_UNSUPPORTED_INODE : HIOS_EXT2_BAD_INODE;
    }
    /* ACL blocks affect access decisions; until ACL semantics are implemented,
     * reject them instead of silently ignoring permission metadata. */
    if (file_acl != 0u) {
        return HIOS_EXT2_UNSUPPORTED_INODE;
    }
    if (size_high != 0u &&
        (file_type != EXT2_MODE_REGULAR ||
         (filesystem->feature_ro_compat &
          EXT2_FEATURE_RO_COMPAT_LARGE_FILE) == 0u)) {
        return HIOS_EXT2_BAD_INODE;
    }
    const uint64_t size = (uint64_t)size_low |
                          ((uint64_t)size_high << 32);
    const uint64_t pointers_per_block = filesystem->block_size / 4u;
    const uint64_t max_blocks = 12u + pointers_per_block +
        pointers_per_block * pointers_per_block +
        pointers_per_block * pointers_per_block * pointers_per_block;
    uint64_t max_bytes = 0u;
    if (!mul_u64(max_blocks, filesystem->block_size, &max_bytes) ||
        size > max_bytes ||
        (file_type == EXT2_MODE_DIRECTORY &&
         size % filesystem->block_size != 0u)) {
        return HIOS_EXT2_BAD_INODE;
    }
    const uint64_t max_sectors =
        (filesystem->block_count * filesystem->block_size) / 512u;
    const uint32_t blocks_512 = read_le32(raw + 28u);
    if ((uint64_t)blocks_512 > max_sectors) {
        return HIOS_EXT2_BAD_INODE;
    }

    inode_out->inode_number = inode_number;
    inode_out->mode = mode;
    inode_out->links_count = links_count;
    inode_out->flags = flags;
    inode_out->blocks_512 = blocks_512;
    inode_out->size = size;
    for (size_t i = 0; i < HIOS_EXT2_INODE_POINTERS; ++i) {
        inode_out->block[i] = read_le32(raw + 40u + i * 4u);
    }
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t indirect_entry(
    const hios_ext2_fs_t *filesystem,
    uint32_t indirect_block,
    uint64_t index,
    uint8_t *block_buffer,
    uint32_t *value_out)
{
    if (value_out == NULL || block_buffer == NULL ||
        indirect_block == 0u || indirect_block >= filesystem->block_count) {
        return HIOS_EXT2_BAD_BLOCK_POINTER;
    }
    const uint64_t pointers_per_block = filesystem->block_size / 4u;
    if (index >= pointers_per_block) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    hios_ext2_status_t status = validate_allocated_block(
        filesystem, indirect_block, block_buffer, filesystem->block_size);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    status = read_fs_block(
        filesystem, indirect_block, block_buffer, filesystem->block_size);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    *value_out = read_le32(block_buffer + (size_t)index * 4u);
    if (*value_out != 0u) {
        status = validate_allocated_block(
            filesystem, *value_out, block_buffer, filesystem->block_size);
        if (status != HIOS_EXT2_OK) {
            return HIOS_EXT2_BAD_BLOCK_POINTER;
        }
    }
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_resolve_file_block(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *inode,
    uint64_t logical_block,
    void *workspace,
    size_t workspace_size,
    uint32_t *physical_block_out)
{
    if (physical_block_out != NULL) {
        *physical_block_out = 0u;
    }
    if (filesystem == NULL || inode == NULL || !filesystem->mounted ||
        workspace == NULL || physical_block_out == NULL) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (workspace_size < hios_ext2_workspace_required()) {
        return HIOS_EXT2_WORKSPACE_TOO_SMALL;
    }
    if ((inode->mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_REGULAR &&
        (inode->mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return HIOS_EXT2_UNSUPPORTED_INODE;
    }
    const uint64_t file_block_count =
        inode->size / filesystem->block_size +
        (inode->size % filesystem->block_size != 0u ? 1u : 0u);
    if (logical_block >= file_block_count) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    if (logical_block < 12u) {
        const uint32_t direct = inode->block[logical_block];
        if (direct != 0u) {
            const hios_ext2_status_t status = validate_allocated_block(
                filesystem, direct,
                (uint8_t *)workspace + HIOS_EXT2_MAX_BLOCK_SIZE,
                workspace_size - HIOS_EXT2_MAX_BLOCK_SIZE);
            if (status != HIOS_EXT2_OK) {
                return status;
            }
        }
        *physical_block_out = direct;
        return HIOS_EXT2_OK;
    }

    const uint64_t pointers_per_block = filesystem->block_size / 4u;
    uint64_t index = logical_block - 12u;
    uint8_t *block_buffer = (uint8_t *)workspace +
                            HIOS_EXT2_MAX_BLOCK_SIZE;
    uint32_t first = 0u;
    uint32_t second = 0u;
    uint32_t third = 0u;
    hios_ext2_status_t status;

    if (index < pointers_per_block) {
        status = indirect_entry(filesystem, inode->block[12], index,
                                block_buffer, &first);
        if (status != HIOS_EXT2_OK) {
            if (inode->block[12] == 0u) {
                *physical_block_out = 0u;
                return HIOS_EXT2_OK;
            }
            return status;
        }
        *physical_block_out = first;
        return HIOS_EXT2_OK;
    }
    index -= pointers_per_block;

    const uint64_t double_capacity =
        pointers_per_block * pointers_per_block;
    if (index < double_capacity) {
        if (inode->block[13] == 0u) {
            return HIOS_EXT2_OK;
        }
        status = indirect_entry(filesystem, inode->block[13],
                                index / pointers_per_block,
                                block_buffer, &first);
        if (status != HIOS_EXT2_OK || first == 0u) {
            return status == HIOS_EXT2_OK ? HIOS_EXT2_OK : status;
        }
        status = indirect_entry(filesystem, first,
                                index % pointers_per_block,
                                block_buffer, &second);
        if (status != HIOS_EXT2_OK) {
            return status;
        }
        *physical_block_out = second;
        return HIOS_EXT2_OK;
    }
    index -= double_capacity;

    const uint64_t triple_capacity =
        double_capacity * pointers_per_block;
    if (index >= triple_capacity) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    if (inode->block[14] == 0u) {
        return HIOS_EXT2_OK;
    }
    status = indirect_entry(filesystem, inode->block[14],
                            index / double_capacity,
                            block_buffer, &first);
    if (status != HIOS_EXT2_OK || first == 0u) {
        return status == HIOS_EXT2_OK ? HIOS_EXT2_OK : status;
    }
    const uint64_t remainder = index % double_capacity;
    status = indirect_entry(filesystem, first,
                            remainder / pointers_per_block,
                            block_buffer, &second);
    if (status != HIOS_EXT2_OK || second == 0u) {
        return status == HIOS_EXT2_OK ? HIOS_EXT2_OK : status;
    }
    status = indirect_entry(filesystem, second,
                            remainder % pointers_per_block,
                            block_buffer, &third);
    if (status != HIOS_EXT2_OK) {
        return status;
    }
    *physical_block_out = third;
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_read_file(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *inode,
    uint64_t offset,
    void *destination,
    size_t length,
    void *workspace,
    size_t workspace_size,
    size_t *bytes_read_out)
{
    if (bytes_read_out != NULL) {
        *bytes_read_out = 0u;
    }
    if (filesystem == NULL || inode == NULL || workspace == NULL ||
        bytes_read_out == NULL || (length != 0u && destination == NULL)) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (workspace_size < hios_ext2_workspace_required()) {
        return HIOS_EXT2_WORKSPACE_TOO_SMALL;
    }
    if ((inode->mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_REGULAR) {
        return HIOS_EXT2_UNSUPPORTED_INODE;
    }
    if (offset > inode->size) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }
    uint64_t available = inode->size - offset;
    size_t requested = length;
    if ((uint64_t)requested > available) {
        requested = (size_t)available;
    }
    uint8_t *out = destination;
    uint8_t *block_buffer = (uint8_t *)workspace +
                            HIOS_EXT2_MAX_BLOCK_SIZE;
    size_t completed = 0u;
    while (completed < requested) {
        const uint64_t current = offset + completed;
        const uint64_t logical = current / filesystem->block_size;
        const size_t within_block =
            (size_t)(current % filesystem->block_size);
        size_t chunk = filesystem->block_size - within_block;
        if (chunk > requested - completed) {
            chunk = requested - completed;
        }
        uint32_t physical = 0u;
        hios_ext2_status_t status = hios_ext2_resolve_file_block(
            filesystem, inode, logical, workspace, workspace_size, &physical);
        if (status != HIOS_EXT2_OK) {
            return status;
        }
        if (physical == 0u) {
            memset(out + completed, 0, chunk);
        } else {
            status = read_fs_block(filesystem, physical,
                                   block_buffer, filesystem->block_size);
            if (status != HIOS_EXT2_OK) {
                return status;
            }
            memcpy(out + completed, block_buffer + within_block, chunk);
        }
        completed += chunk;
    }
    *bytes_read_out = completed;
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_directory_next(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *directory,
    uint64_t *cursor_offset,
    void *workspace,
    size_t workspace_size,
    hios_ext2_dirent_t *entry_out)
{
    if (entry_out != NULL) {
        memset(entry_out, 0, sizeof(*entry_out));
    }
    if (filesystem == NULL || directory == NULL || cursor_offset == NULL ||
        workspace == NULL || entry_out == NULL) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if (workspace_size < hios_ext2_workspace_required()) {
        return HIOS_EXT2_WORKSPACE_TOO_SMALL;
    }
    if ((directory->mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY ||
        directory->size % filesystem->block_size != 0u) {
        return HIOS_EXT2_BAD_DIRECTORY;
    }
    if (*cursor_offset > directory->size) {
        return HIOS_EXT2_OUT_OF_RANGE;
    }

    uint8_t *block_buffer = (uint8_t *)workspace +
                            HIOS_EXT2_MAX_BLOCK_SIZE;
    while (*cursor_offset < directory->size) {
        const uint64_t logical =
            *cursor_offset / filesystem->block_size;
        const size_t within_block =
            (size_t)(*cursor_offset % filesystem->block_size);
        uint32_t physical = 0u;
        hios_ext2_status_t status = hios_ext2_resolve_file_block(
            filesystem, directory, logical, workspace,
            workspace_size, &physical);
        if (status != HIOS_EXT2_OK) {
            return status;
        }
        if (physical == 0u) {
            return HIOS_EXT2_BAD_DIRECTORY;
        }
        status = read_fs_block(filesystem, physical,
                               block_buffer, filesystem->block_size);
        if (status != HIOS_EXT2_OK) {
            return status;
        }

        const uint8_t *record = block_buffer + within_block;
        const uint32_t inode_number = read_le32(record);
        const uint16_t record_length = read_le16(record + 4u);

        if (record_length < EXT2_DIR_ENTRY_HEADER_SIZE ||
            (record_length & 3u) != 0u ||
            record_length > filesystem->block_size - within_block ||
            (uint64_t)record_length > directory->size - *cursor_offset ||
            (inode_number != 0u && inode_number > filesystem->inode_count)) {
            return HIOS_EXT2_BAD_DIRECTORY;
        }
        const uint64_t next_offset = *cursor_offset + record_length;
        if (inode_number == 0u) {
            /* Deleted entries are free records; their stale name/type bytes
             * are not interpreted. Only rec_len controls safe traversal. */
            *cursor_offset = next_offset;
            continue;
        }
        const uint8_t name_length =
            (filesystem->feature_incompat & EXT2_FEATURE_INCOMPAT_FILETYPE) != 0u
                ? record[6] : 0u;
        const uint16_t legacy_name_length =
            (filesystem->feature_incompat & EXT2_FEATURE_INCOMPAT_FILETYPE) == 0u
                ? read_le16(record + 6u) : name_length;
        const uint8_t file_type =
            (filesystem->feature_incompat & EXT2_FEATURE_INCOMPAT_FILETYPE) != 0u
                ? record[7] : 0u;
        if (legacy_name_length == 0u ||
            legacy_name_length > HIOS_EXT2_NAME_MAX ||
            legacy_name_length > record_length - EXT2_DIR_ENTRY_HEADER_SIZE ||
            file_type > EXT2_DIR_FT_MAX) {
            return HIOS_EXT2_BAD_DIRECTORY;
        }
        if (legacy_name_length == 0u) {
            return HIOS_EXT2_BAD_DIRECTORY;
        }
        const uint8_t *name = record + EXT2_DIR_ENTRY_HEADER_SIZE;
        for (uint16_t i = 0; i < legacy_name_length; ++i) {
            if (name[i] == 0u || name[i] == (uint8_t)'/') {
                return HIOS_EXT2_BAD_DIRECTORY;
            }
        }
        entry_out->inode_number = inode_number;
        entry_out->name_length = (uint8_t)legacy_name_length;
        entry_out->file_type = file_type;
        memcpy(entry_out->name, name, legacy_name_length);
        entry_out->name[legacy_name_length] = '\0';
        *cursor_offset = next_offset;
        return HIOS_EXT2_OK;
    }
    return HIOS_EXT2_END_OF_DIRECTORY;
}

hios_ext2_status_t hios_ext2_lookup_name(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *directory,
    const char *name,
    size_t name_length,
    void *workspace,
    size_t workspace_size,
    hios_ext2_inode_t *inode_out)
{
    if (inode_out != NULL) {
        memset(inode_out, 0, sizeof(*inode_out));
    }
    if (filesystem == NULL || directory == NULL || name == NULL ||
        workspace == NULL || inode_out == NULL ||
        name_length == 0u || name_length > HIOS_EXT2_NAME_MAX ||
        workspace_size < hios_ext2_workspace_required()) {
        return HIOS_EXT2_BAD_ARGUMENT;
    }
    if ((directory->mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return HIOS_EXT2_BAD_DIRECTORY;
    }
    for (size_t i = 0; i < name_length; ++i) {
        if (name[i] == '\\0' || name[i] == '/') {
            return HIOS_EXT2_BAD_ARGUMENT;
        }
    }

    uint64_t cursor = 0u;
    while (cursor < directory->size) {
        hios_ext2_dirent_t entry = {0};
        const hios_ext2_status_t status = hios_ext2_directory_next(
            filesystem, directory, &cursor, workspace,
            workspace_size, &entry);
        if (status == HIOS_EXT2_END_OF_DIRECTORY) {
            break;
        }
        if (status != HIOS_EXT2_OK) {
            return status;
        }
        if (entry.name_length != name_length ||
            memcmp(entry.name, name, name_length) != 0) {
            continue;
        }

        hios_ext2_inode_t candidate = {0};
        const hios_ext2_status_t inode_status = hios_ext2_read_inode(
            filesystem, entry.inode_number, workspace,
            workspace_size, &candidate);
        if (inode_status != HIOS_EXT2_OK) {
            return inode_status;
        }
        const uint16_t mode_type = candidate.mode & EXT2_MODE_TYPE_MASK;
        if (entry.file_type == 1u && mode_type != EXT2_MODE_REGULAR) {
            return HIOS_EXT2_BAD_DIRECTORY;
        }
        if (entry.file_type == 2u && mode_type != EXT2_MODE_DIRECTORY) {
            return HIOS_EXT2_BAD_DIRECTORY;
        }
        if (entry.file_type != 0u && entry.file_type > 2u) {
            return HIOS_EXT2_UNSUPPORTED_INODE;
        }
        *inode_out = candidate;
        return HIOS_EXT2_OK;
    }
    return HIOS_EXT2_NOT_FOUND;
}

const char *hios_ext2_status_string(hios_ext2_status_t status)
{
    static const char *const names[] = {
        "ok", "end_of_directory", "bad_argument", "bad_device",
        "workspace_too_small", "io_error", "bad_superblock",
        "unsupported_feature", "bad_geometry", "bad_group_descriptor",
        "bad_inode", "unsupported_inode", "bad_block_pointer",
        "bad_directory", "out_of_range", "buffer_too_small", "not_found"
    };
    const size_t count = sizeof(names) / sizeof(names[0]);
    return (unsigned)status < count ? names[status] : "unknown";
}
