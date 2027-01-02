/* HIOS bounded read-only ext2 implementation. SPDX-License-Identifier: MIT. */
#include "hios_ext2.h"
#include <string.h>

#define EXT2_SUPER_OFFSET 1024u
#define EXT2_SUPER_BYTES 1024u
#define EXT2_MAGIC 0xef53u
#define EXT2_FEATURE_COMPAT_EXT_ATTR 0x0008u
#define EXT2_FEATURE_COMPAT_RESIZE_INODE 0x0010u
#define EXT2_FEATURE_INCOMPAT_FILETYPE 0x0002u
#define EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER 0x0001u
#define EXT2_FEATURE_RO_COMPAT_LARGE_FILE 0x0002u
/* Online resize reserves additional GDT blocks that this read-only profile
 * does not model. Reject it rather than risk exposing reserved GDT metadata. */
#define EXT2_ALLOWED_COMPAT EXT2_FEATURE_COMPAT_EXT_ATTR
#define EXT2_ALLOWED_INCOMPAT EXT2_FEATURE_INCOMPAT_FILETYPE
#define EXT2_ALLOWED_RO_COMPAT (EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER | EXT2_FEATURE_RO_COMPAT_LARGE_FILE)
#define EXT2_MODE_TYPE 0xf000u
#define EXT2_MODE_DIRECTORY 0x4000u
#define EXT2_MODE_REGULAR 0x8000u
#define EXT2_DIRECT_BLOCKS 12u
#define EXT2_GD_SIZE 32u

static int ranges_overlap(const void *a_ptr, size_t a_bytes, const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr, b = (uintptr_t)b_ptr;
    if (a_bytes == 0u || b_bytes == 0u) return 0;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t ceil_div_u64(uint64_t value, uint64_t divisor)
{
    return value / divisor + ((value % divisor) != 0u ? 1u : 0u);
}

static hios_ext2_status_t map_block_status(hios_block_status_t status)
{
    return status == HIOS_BLOCK_OK ? HIOS_EXT2_OK : HIOS_EXT2_BLOCK_ERROR;
}

static hios_ext2_status_t read_fs_block(const hios_ext2_volume_t *volume,
                                        uint32_t fs_block, void *destination,
                                        size_t destination_bytes)
{
    if (fs_block >= volume->filesystem_block_count)
        return HIOS_EXT2_CORRUPT_METADATA;
    if (destination == 0 || destination_bytes < volume->block_size)
        return HIOS_EXT2_BUFFER_TOO_SMALL;

    const uint64_t ratio = volume->block_size / volume->device->block_size;
    const uint64_t lba_offset = (uint64_t)fs_block * ratio;
    if (lba_offset >= volume->partition_block_count ||
        ratio > volume->partition_block_count - lba_offset)
        return HIOS_EXT2_CORRUPT_METADATA;

    const uint64_t lba = volume->partition_start_lba + lba_offset;
    uint32_t completed = 0;
    while (completed < ratio) {
        uint32_t count = (uint32_t)(ratio - completed);
        if (count > volume->device->max_transfer_blocks)
            count = volume->device->max_transfer_blocks;
        const size_t bytes = (size_t)count * volume->device->block_size;
        hios_block_status_t block_status = hios_block_read(
            volume->device, lba + completed, count,
            (uint8_t *)destination + (size_t)completed * volume->device->block_size,
            bytes);
        if (block_status != HIOS_BLOCK_OK) return map_block_status(block_status);
        completed += count;
    }
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t volume_validate(const hios_ext2_volume_t *volume)
{
    if (volume == 0 || volume->device == 0) return HIOS_EXT2_BAD_ARGUMENT;
    const hios_block_device_t *device = volume->device;
    if (hios_block_device_validate(device) != HIOS_BLOCK_OK ||
        (device->block_size != 512u && device->block_size != 4096u) ||
        volume->partition_start_lba >= device->block_count ||
        volume->partition_block_count == 0u ||
        volume->partition_block_count > device->block_count - volume->partition_start_lba)
        return HIOS_EXT2_BAD_ARGUMENT;

    if (volume->block_size < 1024u ||
        volume->block_size > HIOS_EXT2_MAX_BLOCK_SIZE ||
        (volume->block_size & (volume->block_size - 1u)) != 0u ||
        volume->block_size < device->block_size ||
        volume->block_size % device->block_size != 0u)
        return HIOS_EXT2_UNSUPPORTED;

    const uint64_t ratio = volume->block_size / device->block_size;
    if (volume->filesystem_block_count == 0u ||
        volume->filesystem_block_count > volume->partition_block_count / ratio ||
        volume->inode_count < HIOS_EXT2_ROOT_INODE ||
        volume->blocks_per_group == 0u || volume->inodes_per_group == 0u ||
        volume->blocks_per_group > volume->block_size * 8u ||
        volume->inodes_per_group > volume->block_size * 8u ||
        volume->inode_size < 128u || volume->inode_size > volume->block_size ||
        volume->block_size % volume->inode_size != 0u ||
        volume->root_inode != HIOS_EXT2_ROOT_INODE)
        return HIOS_EXT2_BAD_ARGUMENT;

    if ((volume->block_size == 1024u && volume->first_data_block != 1u) ||
        (volume->block_size > 1024u && volume->first_data_block != 0u))
        return HIOS_EXT2_BAD_ARGUMENT;
    if ((volume->feature_compat & ~EXT2_ALLOWED_COMPAT) != 0u ||
        (volume->feature_incompat & ~EXT2_ALLOWED_INCOMPAT) != 0u ||
        (volume->feature_ro_compat & ~EXT2_ALLOWED_RO_COMPAT) != 0u)
        return HIOS_EXT2_UNSUPPORTED;

    const uint64_t expected_groups = ceil_div_u64(
        volume->filesystem_block_count - volume->first_data_block,
        volume->blocks_per_group);
    const uint64_t inode_groups = ceil_div_u64(
        volume->inode_count, volume->inodes_per_group);
    if (expected_groups == 0u || expected_groups > UINT32_MAX ||
        volume->group_count != expected_groups || inode_groups > expected_groups)
        return HIOS_EXT2_BAD_ARGUMENT;

    const uint64_t gdt_blocks = ceil_div_u64(
        expected_groups * EXT2_GD_SIZE, volume->block_size);
    if (volume->gdt_start_block != volume->first_data_block + 1u ||
        volume->gdt_start_block >= volume->filesystem_block_count ||
        gdt_blocks > volume->filesystem_block_count - volume->gdt_start_block)
        return HIOS_EXT2_BAD_ARGUMENT;
    return HIOS_EXT2_OK;
}

typedef struct {
    uint64_t first_block;
    uint64_t end_block;
    uint32_t block_bitmap;
    uint32_t inode_bitmap;
    uint32_t inode_table;
    uint64_t inode_table_blocks;
    uint64_t backup_start;
    uint64_t backup_end;
} ext2_group_layout_t;

static int bitmap_bit_is_set(const uint8_t *bitmap, uint64_t bit)
{
    return bitmap != NULL && bit < (uint64_t)HIOS_EXT2_MAX_BLOCK_SIZE * 8u &&
        (bitmap[bit / 8u] & (uint8_t)(1u << (bit % 8u))) != 0u;
}

static int group_is_power_of(uint32_t group, uint32_t base)
{
    if (group == 0u) return 0;
    while (group > 1u && (group % base) == 0u)
        group /= base;
    return group == 1u;
}

static int group_has_backup_super(const hios_ext2_volume_t *volume,
                                  uint32_t group)
{
    if (group == 0u ||
        (volume->feature_ro_compat & EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER) == 0u ||
        group == 1u)
        return 1;
    return group_is_power_of(group, 3u) ||
           group_is_power_of(group, 5u) ||
           group_is_power_of(group, 7u);
}

static int ranges_overlap_u64(uint64_t a_start, uint64_t a_end,
                              uint64_t b_start, uint64_t b_end)
{
    return a_start < b_end && b_start < a_end;
}

/*
 * Validate the group descriptor before trusting any metadata pointer.
 * scratch is left containing the block bitmap for this group.
 */
static hios_ext2_status_t read_group_layout(
    const hios_ext2_volume_t *volume, uint32_t group,
    uint8_t *scratch, ext2_group_layout_t *layout)
{
    if (volume == NULL || scratch == NULL || layout == NULL ||
        group >= volume->group_count)
        return HIOS_EXT2_BAD_ARGUMENT;

    const uint64_t descriptor_offset = (uint64_t)group * EXT2_GD_SIZE;
    const uint64_t descriptor_block = (uint64_t)volume->gdt_start_block +
        descriptor_offset / volume->block_size;
    const uint32_t descriptor_in_block =
        (uint32_t)(descriptor_offset % volume->block_size);
    if (descriptor_block >= volume->filesystem_block_count ||
        descriptor_in_block + EXT2_GD_SIZE > volume->block_size)
        return HIOS_EXT2_CORRUPT_METADATA;

    hios_ext2_status_t status = read_fs_block(
        volume, (uint32_t)descriptor_block, scratch, volume->block_size);
    if (status != HIOS_EXT2_OK) return status;

    const uint8_t *descriptor = scratch + descriptor_in_block;
    const uint32_t block_bitmap = le32(descriptor);
    const uint32_t inode_bitmap = le32(descriptor + 4u);
    const uint32_t inode_table = le32(descriptor + 8u);
    const uint64_t first_block = (uint64_t)volume->first_data_block +
        (uint64_t)group * volume->blocks_per_group;
    uint64_t end_block = first_block + volume->blocks_per_group;
    if (end_block > volume->filesystem_block_count)
        end_block = volume->filesystem_block_count;

    const uint64_t table_bytes =
        (uint64_t)volume->inodes_per_group * volume->inode_size;
    const uint64_t table_blocks =
        ceil_div_u64(table_bytes, volume->block_size);
    const uint64_t gdt_blocks =
        ceil_div_u64((uint64_t)volume->group_count * EXT2_GD_SIZE,
                     volume->block_size);
    uint64_t backup_start = 0u;
    uint64_t backup_end = 0u;

    if (first_block >= end_block || table_blocks == 0u ||
        table_blocks > end_block - first_block ||
        block_bitmap < first_block || block_bitmap >= end_block ||
        inode_bitmap < first_block || inode_bitmap >= end_block ||
        inode_table < first_block || inode_table >= end_block ||
        table_blocks > end_block - inode_table ||
        block_bitmap == inode_bitmap ||
        ranges_overlap_u64(inode_table, (uint64_t)inode_table + table_blocks,
                          block_bitmap, (uint64_t)block_bitmap + 1u) ||
        ranges_overlap_u64(inode_table, (uint64_t)inode_table + table_blocks,
                          inode_bitmap, (uint64_t)inode_bitmap + 1u))
        return HIOS_EXT2_CORRUPT_METADATA;

    if (group_has_backup_super(volume, group)) {
        backup_start = first_block;
        backup_end = first_block + 1u + gdt_blocks;
        if (backup_end > end_block ||
            (block_bitmap >= backup_start && block_bitmap < backup_end) ||
            (inode_bitmap >= backup_start && inode_bitmap < backup_end) ||
            ranges_overlap_u64(inode_table,
                               (uint64_t)inode_table + table_blocks,
                               backup_start, backup_end))
            return HIOS_EXT2_CORRUPT_METADATA;
    }

    status = read_fs_block(volume, block_bitmap, scratch, volume->block_size);
    if (status != HIOS_EXT2_OK) return status;
    if (!bitmap_bit_is_set(scratch, (uint64_t)block_bitmap - first_block) ||
        !bitmap_bit_is_set(scratch, (uint64_t)inode_bitmap - first_block))
        return HIOS_EXT2_CORRUPT_METADATA;
    for (uint64_t i = 0u; i < table_blocks; ++i) {
        if (!bitmap_bit_is_set(scratch,
                               (uint64_t)inode_table - first_block + i))
            return HIOS_EXT2_CORRUPT_METADATA;
    }

    layout->first_block = first_block;
    layout->end_block = end_block;
    layout->block_bitmap = block_bitmap;
    layout->inode_bitmap = inode_bitmap;
    layout->inode_table = inode_table;
    layout->inode_table_blocks = table_blocks;
    layout->backup_start = backup_start;
    layout->backup_end = backup_end;
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t validate_allocated_block(
    const hios_ext2_volume_t *volume, uint32_t block,
    uint8_t *scratch)
{
    if (block < volume->first_data_block ||
        block >= volume->filesystem_block_count)
        return HIOS_EXT2_CORRUPT_METADATA;

    const uint64_t group64 =
        ((uint64_t)block - volume->first_data_block) / volume->blocks_per_group;
    if (group64 >= volume->group_count)
        return HIOS_EXT2_CORRUPT_METADATA;

    ext2_group_layout_t layout;
    hios_ext2_status_t status = read_group_layout(
        volume, (uint32_t)group64, scratch, &layout);
    if (status != HIOS_EXT2_OK) return status;

    if ((layout.backup_end > layout.backup_start &&
         block >= layout.backup_start && block < layout.backup_end) ||
        block == layout.block_bitmap || block == layout.inode_bitmap ||
        ((uint64_t)block >= layout.inode_table &&
         (uint64_t)block < (uint64_t)layout.inode_table +
                            layout.inode_table_blocks))
        return HIOS_EXT2_CORRUPT_METADATA;

    const uint64_t bit = (uint64_t)block - layout.first_block;
    if (bit >= volume->blocks_per_group ||
        !bitmap_bit_is_set(scratch, bit))
        return HIOS_EXT2_CORRUPT_METADATA;
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t validate_inode_allocated(
    const hios_ext2_volume_t *volume, uint32_t inode_number,
    uint8_t *scratch, ext2_group_layout_t *layout)
{
    const uint32_t group = (inode_number - 1u) / volume->inodes_per_group;
    const uint32_t index = (inode_number - 1u) % volume->inodes_per_group;
    hios_ext2_status_t status = read_group_layout(
        volume, group, scratch, layout);
    if (status != HIOS_EXT2_OK) return status;
    status = read_fs_block(volume, layout->inode_bitmap, scratch,
                           volume->block_size);
    if (status != HIOS_EXT2_OK) return status;
    if (!bitmap_bit_is_set(scratch, index))
        return HIOS_EXT2_CORRUPT_METADATA;
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t read_inode_internal(const hios_ext2_volume_t *volume,
                                               uint32_t inode_number,
                                               uint8_t *scratch_a,
                                               uint8_t *scratch_b,
                                               hios_ext2_inode_t *inode)
{
    if (inode_number == 0u || inode_number > volume->inode_count)
        return HIOS_EXT2_OUT_OF_RANGE;

    ext2_group_layout_t layout;
    hios_ext2_status_t status = validate_inode_allocated(
        volume, inode_number, scratch_a, &layout);
    if (status != HIOS_EXT2_OK) return status;

    const uint32_t index = (inode_number - 1u) % volume->inodes_per_group;
    const uint64_t inode_byte_offset =
        (uint64_t)index * volume->inode_size;
    const uint64_t table_block = (uint64_t)layout.inode_table +
        inode_byte_offset / volume->block_size;
    const uint32_t inode_in_block =
        (uint32_t)(inode_byte_offset % volume->block_size);
    if (table_block >= (uint64_t)layout.inode_table +
                       layout.inode_table_blocks ||
        inode_in_block + volume->inode_size > volume->block_size)
        return HIOS_EXT2_CORRUPT_METADATA;

    status = read_fs_block(volume, (uint32_t)table_block,
                           scratch_b, volume->block_size);
    if (status != HIOS_EXT2_OK) return status;

    const uint8_t *raw = scratch_b + inode_in_block;
    inode->mode = le16(raw);
    inode->size = le32(raw + 4u);
    inode->flags = le32(raw + 32u);
    for (unsigned i = 0; i < 15u; ++i)
        inode->block[i] = le32(raw + 40u + i * 4u);

    if ((inode->mode & EXT2_MODE_TYPE) == EXT2_MODE_REGULAR) {
        if ((volume->feature_ro_compat & EXT2_FEATURE_RO_COMPAT_LARGE_FILE) != 0u) {
            inode->size |= (uint64_t)le32(raw + 108u) << 32;
        } else if (inode->size > UINT32_MAX) {
            return HIOS_EXT2_UNSUPPORTED;
        }
    }
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t indirect_pointer(const hios_ext2_volume_t *volume,
                                           uint32_t indirect_block,
                                           uint32_t index, uint8_t *scratch,
                                           uint32_t *result)
{
    const uint32_t pointers_per_block = volume->block_size / 4u;
    if (index >= pointers_per_block || indirect_block == 0u ||
        indirect_block >= volume->filesystem_block_count)
        return HIOS_EXT2_CORRUPT_METADATA;
    hios_ext2_status_t status = validate_allocated_block(
        volume, indirect_block, scratch);
    if (status != HIOS_EXT2_OK) return status;
    status = read_fs_block(volume, indirect_block,
                           scratch, volume->block_size);
    if (status != HIOS_EXT2_OK) return status;
    *result = le32(scratch + (size_t)index * 4u);
    if (*result != 0u && *result >= volume->filesystem_block_count)
        return HIOS_EXT2_CORRUPT_METADATA;
    return HIOS_EXT2_OK;
}

static hios_ext2_status_t map_file_block(const hios_ext2_volume_t *volume,
                                         const hios_ext2_inode_t *inode,
                                         uint64_t logical_block,
                                         uint8_t *scratch,
                                         uint32_t *physical_block)
{
    if (logical_block < EXT2_DIRECT_BLOCKS) {
        *physical_block = inode->block[(uint32_t)logical_block];
        if (*physical_block == 0u) return HIOS_EXT2_OK;
        return validate_allocated_block(volume, *physical_block, scratch);
    }

    const uint64_t fanout = volume->block_size / 4u;
    uint64_t index = logical_block - EXT2_DIRECT_BLOCKS;
    unsigned depth;
    if (index < fanout) {
        depth = 1u;
    } else if ((index -= fanout) < fanout * fanout) {
        depth = 2u;
    } else {
        index -= fanout * fanout;
        if (index >= fanout * fanout * fanout)
            return HIOS_EXT2_OUT_OF_RANGE;
        depth = 3u;
    }

    uint32_t pointer = inode->block[EXT2_DIRECT_BLOCKS + depth - 1u];
    if (pointer == 0u) {
        *physical_block = 0u;
        return HIOS_EXT2_OK;
    }

    for (unsigned level = depth; level > 0u; --level) {
        uint64_t divisor = 1u;
        for (unsigned power = 1u; power < level; ++power)
            divisor *= fanout;
        const uint32_t pointer_index = (uint32_t)(index / divisor);
        index %= divisor;
        hios_ext2_status_t status =
            indirect_pointer(volume, pointer, pointer_index, scratch, &pointer);
        if (status != HIOS_EXT2_OK) return status;
        if (pointer == 0u) {
            *physical_block = 0u;
            return HIOS_EXT2_OK;
        }
    }
    *physical_block = pointer;
    return pointer == 0u ? HIOS_EXT2_OK
        : validate_allocated_block(volume, pointer, scratch);
}

hios_ext2_status_t hios_ext2_inode_read(const hios_ext2_volume_t *volume,
                                        uint32_t inode_number,
                                        void *workspace, size_t workspace_bytes,
                                        hios_ext2_inode_t *inode)
{
    hios_ext2_status_t volume_status = volume_validate(volume);
    if (volume_status != HIOS_EXT2_OK) return volume_status;
    if (workspace == 0 || inode == 0) return HIOS_EXT2_BAD_ARGUMENT;
    const size_t required_workspace = (size_t)volume->block_size * 2u;
    if (workspace_bytes < required_workspace)
        return HIOS_EXT2_BUFFER_TOO_SMALL;
    if (ranges_overlap(workspace, required_workspace, inode, sizeof(*inode)) ||
        ranges_overlap(workspace, required_workspace, volume, sizeof(*volume)) ||
        ranges_overlap(inode, sizeof(*inode), volume, sizeof(*volume)) ||
        ranges_overlap(workspace, required_workspace, volume->device, sizeof(*volume->device)) ||
        ranges_overlap(inode, sizeof(*inode), volume->device, sizeof(*volume->device)))
        return HIOS_EXT2_BAD_ARGUMENT;
    return read_inode_internal(volume, inode_number, (uint8_t *)workspace,
                               (uint8_t *)workspace + volume->block_size, inode);
}

hios_ext2_status_t hios_ext2_mount(const hios_block_device_t *device,
                                   uint64_t partition_start_lba,
                                   uint64_t partition_block_count,
                                   void *workspace, size_t workspace_bytes,
                                   hios_ext2_volume_t *volume)
{
    if (device == 0 || workspace == 0 || volume == 0 ||
        partition_block_count == 0u || hios_block_device_validate(device) != HIOS_BLOCK_OK)
        return HIOS_EXT2_BAD_ARGUMENT;
    if (ranges_overlap(device, sizeof(*device), volume, sizeof(*volume)) ||
        ranges_overlap(workspace, workspace_bytes, volume, sizeof(*volume)) ||
        ranges_overlap(workspace, workspace_bytes, device, sizeof(*device)))
        return HIOS_EXT2_BAD_ARGUMENT;
    if (device->block_size != 512u && device->block_size != 4096u)
        return HIOS_EXT2_UNSUPPORTED;
    if (partition_start_lba >= device->block_count ||
        partition_block_count > device->block_count - partition_start_lba)
        return HIOS_EXT2_BAD_ARGUMENT;

    uint8_t *scratch = (uint8_t *)workspace;
    const uint64_t super_offset_blocks = EXT2_SUPER_OFFSET / device->block_size;
    const uint32_t super_offset_bytes = EXT2_SUPER_OFFSET % device->block_size;
    const uint32_t super_read_blocks = (uint32_t)ceil_div_u64(
        (uint64_t)super_offset_bytes + EXT2_SUPER_BYTES, device->block_size);
    const size_t super_read_bytes =
        (size_t)super_read_blocks * device->block_size;
    if (workspace_bytes < (size_t)HIOS_EXT2_MAX_BLOCK_SIZE * 2u ||
        super_read_bytes > (size_t)HIOS_EXT2_MAX_BLOCK_SIZE)
        return HIOS_EXT2_BUFFER_TOO_SMALL;
    if (super_offset_blocks >= partition_block_count ||
        super_read_blocks > partition_block_count - super_offset_blocks)
        return HIOS_EXT2_BAD_SUPERBLOCK;

    uint32_t completed = 0;
    while (completed < super_read_blocks) {
        uint32_t count = super_read_blocks - completed;
        if (count > device->max_transfer_blocks) count = device->max_transfer_blocks;
        const size_t bytes = (size_t)count * device->block_size;
        if (hios_block_read(device, partition_start_lba + super_offset_blocks + completed,
                            count, scratch + (size_t)completed * device->block_size,
                            bytes) != HIOS_BLOCK_OK)
            return HIOS_EXT2_BLOCK_ERROR;
        completed += count;
    }

    const uint8_t *sb = scratch + super_offset_bytes;
    if (le16(sb + 56u) != EXT2_MAGIC) return HIOS_EXT2_BAD_SUPERBLOCK;
    const uint32_t revision = le32(sb + 76u);
    if (revision > 1u) return HIOS_EXT2_UNSUPPORTED;
    const uint32_t log_block_size = le32(sb + 24u);
    if (log_block_size > 2u) return HIOS_EXT2_UNSUPPORTED;
    const uint32_t block_size = 1024u << log_block_size;
    if (block_size < device->block_size ||
        block_size % device->block_size != 0u)
        return HIOS_EXT2_UNSUPPORTED;

    const uint32_t inode_count = le32(sb);
    const uint32_t blocks_count = le32(sb + 4u);
    const uint32_t first_data_block = le32(sb + 20u);
    const uint32_t blocks_per_group = le32(sb + 32u);
    const uint32_t inodes_per_group = le32(sb + 40u);
    const uint32_t inode_size = revision == 0u ? 128u : le16(sb + 88u);
    const uint32_t feature_compat = revision == 0u ? 0u : le32(sb + 92u);
    const uint32_t feature_incompat = revision == 0u ? 0u : le32(sb + 96u);
    const uint32_t feature_ro_compat = revision == 0u ? 0u : le32(sb + 100u);

    if (inode_count < HIOS_EXT2_ROOT_INODE || blocks_count <= first_data_block ||
        blocks_per_group == 0u || inodes_per_group == 0u ||
        blocks_per_group > block_size * 8u || inodes_per_group > block_size * 8u ||
        inode_size < 128u || inode_size > block_size ||
        block_size % inode_size != 0u ||
        (block_size == 1024u && first_data_block != 1u) ||
        (block_size > 1024u && first_data_block != 0u))
        return HIOS_EXT2_BAD_SUPERBLOCK;

    if ((feature_compat & ~EXT2_ALLOWED_COMPAT) != 0u ||
        (feature_incompat & ~EXT2_ALLOWED_INCOMPAT) != 0u ||
        (feature_ro_compat & ~EXT2_ALLOWED_RO_COMPAT) != 0u)
        return HIOS_EXT2_UNSUPPORTED;

    const uint64_t device_blocks_per_fs_block = block_size / device->block_size;
    if ((uint64_t)blocks_count > partition_block_count / device_blocks_per_fs_block)
        return HIOS_EXT2_BAD_SUPERBLOCK;

    const uint64_t block_groups = ceil_div_u64(
        blocks_count - first_data_block, blocks_per_group);
    const uint64_t inode_groups = ceil_div_u64(inode_count, inodes_per_group);
    if (block_groups == 0u || block_groups > UINT32_MAX ||
        inode_groups == 0u || inode_groups > block_groups)
        return HIOS_EXT2_BAD_SUPERBLOCK;

    hios_ext2_volume_t candidate;
    candidate.device = device;
    candidate.partition_start_lba = partition_start_lba;
    candidate.partition_block_count = partition_block_count;
    candidate.filesystem_block_count = blocks_count;
    candidate.block_size = block_size;
    candidate.inode_count = inode_count;
    candidate.first_data_block = first_data_block;
    candidate.blocks_per_group = blocks_per_group;
    candidate.inodes_per_group = inodes_per_group;
    candidate.inode_size = inode_size;
    candidate.group_count = (uint32_t)block_groups;
    candidate.feature_compat = feature_compat;
    candidate.feature_incompat = feature_incompat;
    candidate.feature_ro_compat = feature_ro_compat;
    candidate.gdt_start_block = first_data_block + 1u;
    candidate.root_inode = HIOS_EXT2_ROOT_INODE;

    const uint64_t gdt_bytes = block_groups * EXT2_GD_SIZE;
    const uint64_t gdt_blocks = ceil_div_u64(gdt_bytes, block_size);
    if (candidate.gdt_start_block >= blocks_count ||
        gdt_blocks > blocks_count - candidate.gdt_start_block)
        return HIOS_EXT2_BAD_SUPERBLOCK;

    hios_ext2_inode_t root;
    hios_ext2_status_t status = read_inode_internal(
        &candidate, HIOS_EXT2_ROOT_INODE, scratch,
        scratch + block_size, &root);
    if (status != HIOS_EXT2_OK) return status;
    if ((root.mode & EXT2_MODE_TYPE) != EXT2_MODE_DIRECTORY)
        return HIOS_EXT2_BAD_SUPERBLOCK;

    *volume = candidate;
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_read(const hios_ext2_volume_t *volume,
                                  uint32_t inode_number, uint64_t offset,
                                  void *destination, size_t length,
                                  void *workspace, size_t workspace_bytes)
{
    hios_ext2_status_t volume_status = volume_validate(volume);
    if (volume_status != HIOS_EXT2_OK) return volume_status;
    if (workspace == 0 || (destination == 0 && length != 0u))
        return HIOS_EXT2_BAD_ARGUMENT;
    const size_t required_workspace = (size_t)volume->block_size * 2u;
    if (workspace_bytes < required_workspace)
        return HIOS_EXT2_BUFFER_TOO_SMALL;
    if (ranges_overlap(workspace, required_workspace, volume, sizeof(*volume)) ||
        ranges_overlap(workspace, required_workspace, volume->device, sizeof(*volume->device)) ||
        ranges_overlap(destination, length, workspace, required_workspace) ||
        ranges_overlap(destination, length, volume, sizeof(*volume)) ||
        ranges_overlap(destination, length, volume->device, sizeof(*volume->device)))
        return HIOS_EXT2_BAD_ARGUMENT;

    uint8_t *scratch = (uint8_t *)workspace;
    hios_ext2_inode_t inode;
    hios_ext2_status_t status = read_inode_internal(
        volume, inode_number, scratch, scratch + volume->block_size, &inode);
    if (status != HIOS_EXT2_OK) return status;
    if ((inode.mode & EXT2_MODE_TYPE) != EXT2_MODE_REGULAR)
        return HIOS_EXT2_NOT_REGULAR;
    if (offset > inode.size || (uint64_t)length > inode.size - offset)
        return HIOS_EXT2_OUT_OF_RANGE;
    if (length == 0u) return HIOS_EXT2_OK;

    uint8_t *block_buffer = scratch;
    uint8_t *output = (uint8_t *)destination;
    uint64_t current = offset;
    size_t remaining = length;
    while (remaining != 0u) {
        const uint64_t logical_block = current / volume->block_size;
        const uint32_t block_offset = (uint32_t)(current % volume->block_size);
        size_t chunk = volume->block_size - block_offset;
        if (chunk > remaining) chunk = remaining;
        uint32_t physical_block = 0;
        status = map_file_block(volume, &inode, logical_block,
                                block_buffer, &physical_block);
        if (status != HIOS_EXT2_OK) return status;
        if (physical_block == 0u) {
            memset(output, 0, chunk);
        } else {
            status = read_fs_block(volume, physical_block, block_buffer,
                                   volume->block_size);
            if (status != HIOS_EXT2_OK) return status;
            memcpy(output, block_buffer + block_offset, chunk);
        }
        current += chunk;
        output += chunk;
        remaining -= chunk;
    }
    return HIOS_EXT2_OK;
}

hios_ext2_status_t hios_ext2_lookup(const hios_ext2_volume_t *volume,
                                    uint32_t directory_inode,
                                    const char *name, size_t name_length,
                                    void *workspace, size_t workspace_bytes,
                                    uint32_t *result_inode)
{
    hios_ext2_status_t volume_status = volume_validate(volume);
    if (volume_status != HIOS_EXT2_OK) return volume_status;
    if (name == 0 || result_inode == 0 || workspace == 0 ||
        name_length == 0u || name_length > HIOS_EXT2_MAX_NAME)
        return HIOS_EXT2_BAD_ARGUMENT;
    const size_t required_workspace = (size_t)volume->block_size * 2u;
    if (workspace_bytes < required_workspace)
        return HIOS_EXT2_BUFFER_TOO_SMALL;
    if (ranges_overlap(workspace, required_workspace, volume, sizeof(*volume)) ||
        ranges_overlap(workspace, required_workspace, volume->device, sizeof(*volume->device)) ||
        ranges_overlap(name, name_length, workspace, required_workspace) ||
        ranges_overlap(result_inode, sizeof(*result_inode), workspace, required_workspace) ||
        ranges_overlap(result_inode, sizeof(*result_inode), volume, sizeof(*volume)) ||
        ranges_overlap(result_inode, sizeof(*result_inode), volume->device, sizeof(*volume->device)) ||
        ranges_overlap(result_inode, sizeof(*result_inode), name, name_length))
        return HIOS_EXT2_BAD_ARGUMENT;

    uint8_t *scratch = (uint8_t *)workspace;
    hios_ext2_inode_t directory;
    hios_ext2_status_t status = read_inode_internal(
        volume, directory_inode, scratch,
        scratch + volume->block_size, &directory);
    if (status != HIOS_EXT2_OK) return status;
    if ((directory.mode & EXT2_MODE_TYPE) != EXT2_MODE_DIRECTORY)
        return HIOS_EXT2_NOT_DIRECTORY;
    if (directory.size == 0u) return HIOS_EXT2_NOT_FOUND;

    const uint64_t total_blocks = ceil_div_u64(directory.size, volume->block_size);
    for (uint64_t logical = 0; logical < total_blocks; ++logical) {
        uint32_t physical = 0;
        status = map_file_block(volume, &directory, logical, scratch, &physical);
        if (status != HIOS_EXT2_OK) return status;
        if (physical == 0u) return HIOS_EXT2_CORRUPT_METADATA;
        status = read_fs_block(volume, physical, scratch, volume->block_size);
        if (status != HIOS_EXT2_OK) return status;

        const uint64_t file_offset = logical * volume->block_size;
        const uint32_t valid_bytes = (uint32_t)(
            directory.size - file_offset > volume->block_size
                ? volume->block_size : directory.size - file_offset);
        uint32_t offset = 0;
        while (offset < valid_bytes) {
            const uint8_t *entry = scratch + offset;
            if (valid_bytes - offset < 8u) return HIOS_EXT2_CORRUPT_METADATA;
            const uint32_t inode = le32(entry);
            const uint16_t record_length = le16(entry + 4u);
            const uint16_t name_length_on_disk =
                (volume->feature_incompat & EXT2_FEATURE_INCOMPAT_FILETYPE) != 0u
                    ? entry[6] : le16(entry + 6u);
            if (record_length < 8u || (record_length & 3u) != 0u ||
                record_length > valid_bytes - offset ||
                name_length_on_disk > HIOS_EXT2_MAX_NAME ||
                name_length_on_disk > record_length - 8u ||
                name_length_on_disk > HIOS_EXT2_MAX_NAME ||
                (inode != 0u && inode > volume->inode_count))
                return HIOS_EXT2_CORRUPT_METADATA;

            if (inode != 0u && name_length_on_disk == name_length &&
                memcmp(entry + 8u, name, name_length) == 0) {
                *result_inode = inode;
                return HIOS_EXT2_OK;
            }
            offset += record_length;
        }
    }
    return HIOS_EXT2_NOT_FOUND;
}


hios_ext2_status_t hios_ext2_readdir(
    const hios_ext2_volume_t *volume, uint32_t directory_inode,
    uint64_t cursor, void *workspace, size_t workspace_bytes,
    hios_ext2_dirent_t *result, uint64_t *next_cursor)
{
    const hios_ext2_status_t volume_status = volume_validate(volume);
    if (volume_status != HIOS_EXT2_OK) return volume_status;
    if (workspace == NULL || result == NULL || next_cursor == NULL)
        return HIOS_EXT2_BAD_ARGUMENT;
    if (workspace_bytes < (size_t)volume->block_size * 2u)
        return HIOS_EXT2_BUFFER_TOO_SMALL;

    const uintptr_t work_start = (uintptr_t)workspace;
    const uintptr_t result_start = (uintptr_t)result;
    const uintptr_t cursor_start = (uintptr_t)next_cursor;
    const size_t result_bytes = sizeof(*result);
    if (workspace_bytes > UINTPTR_MAX - work_start ||
        result_bytes > UINTPTR_MAX - result_start ||
        sizeof(*next_cursor) > UINTPTR_MAX - cursor_start ||
        (work_start < result_start + result_bytes &&
         result_start < work_start + workspace_bytes) ||
        (work_start < cursor_start + sizeof(*next_cursor) &&
         cursor_start < work_start + workspace_bytes) ||
        (result_start < cursor_start + sizeof(*next_cursor) &&
         cursor_start < result_start + result_bytes) ||
        ranges_overlap(workspace, workspace_bytes, volume, sizeof(*volume)) ||
        ranges_overlap(result, sizeof(*result), volume, sizeof(*volume)) ||
        ranges_overlap(next_cursor, sizeof(*next_cursor), volume, sizeof(*volume)) ||
        ranges_overlap(workspace, workspace_bytes, volume->device, sizeof(*volume->device)) ||
        ranges_overlap(result, sizeof(*result), volume->device, sizeof(*volume->device)) ||
        ranges_overlap(next_cursor, sizeof(*next_cursor), volume->device, sizeof(*volume->device)))
        return HIOS_EXT2_BAD_ARGUMENT;

    uint8_t *scratch = (uint8_t *)workspace;
    hios_ext2_inode_t directory;
    hios_ext2_status_t status = read_inode_internal(
        volume, directory_inode, scratch, scratch + volume->block_size,
        &directory);
    if (status != HIOS_EXT2_OK) return status;
    if ((directory.mode & EXT2_MODE_TYPE) != EXT2_MODE_DIRECTORY)
        return HIOS_EXT2_NOT_DIRECTORY;
    if (cursor > directory.size) return HIOS_EXT2_OUT_OF_RANGE;
    if (cursor == directory.size) {
        *next_cursor = cursor;
        return HIOS_EXT2_END_OF_DIRECTORY;
    }

    uint64_t current = cursor;
    while (current < directory.size) {
        const uint64_t logical_block = current / volume->block_size;
        const uint32_t block_offset =
            (uint32_t)(current % volume->block_size);
        uint32_t physical_block = 0u;
        status = map_file_block(volume, &directory, logical_block,
                                scratch, &physical_block);
        if (status != HIOS_EXT2_OK) return status;
        if (physical_block == 0u) return HIOS_EXT2_CORRUPT_METADATA;
        status = read_fs_block(volume, physical_block, scratch,
                               volume->block_size);
        if (status != HIOS_EXT2_OK) return status;

        const uint64_t file_offset = logical_block * volume->block_size;
        const uint64_t remaining = directory.size - file_offset;
        const uint32_t valid_bytes = (uint32_t)(
            remaining > volume->block_size ? volume->block_size : remaining);
        if (block_offset > valid_bytes ||
            valid_bytes - block_offset < 8u)
            return HIOS_EXT2_CORRUPT_METADATA;

        const uint8_t *entry = scratch + block_offset;
        const uint32_t inode = le32(entry);
        const uint16_t record_length = le16(entry + 4u);
        const uint16_t name_length =
            (volume->feature_incompat & EXT2_FEATURE_INCOMPAT_FILETYPE) != 0u
                ? entry[6] : le16(entry + 6u);
        if (record_length < 8u || (record_length & 3u) != 0u ||
            record_length > valid_bytes - block_offset ||
            name_length > HIOS_EXT2_MAX_NAME ||
            name_length > record_length - 8u ||
            (inode != 0u && inode > volume->inode_count))
            return HIOS_EXT2_CORRUPT_METADATA;

        current += record_length;
        if (inode == 0u) continue;
        if (name_length == 0u) return HIOS_EXT2_CORRUPT_METADATA;

        const uint8_t file_type =
            (volume->feature_incompat & EXT2_FEATURE_INCOMPAT_FILETYPE) != 0u
                ? entry[7] : 0u;
        if (file_type > 7u) return HIOS_EXT2_CORRUPT_METADATA;
        for (uint16_t i = 0u; i < name_length; ++i) {
            if (entry[8u + i] == 0u || entry[8u + i] == '/')
                return HIOS_EXT2_CORRUPT_METADATA;
        }

        hios_ext2_dirent_t candidate;
        memset(&candidate, 0, sizeof(candidate));
        candidate.inode = inode;
        candidate.file_type = file_type;
        candidate.name_length = name_length;
        memcpy(candidate.name, entry + 8u, name_length);
        *result = candidate;
        *next_cursor = current;
        return HIOS_EXT2_OK;
    }

    *next_cursor = directory.size;
    return HIOS_EXT2_END_OF_DIRECTORY;
}
