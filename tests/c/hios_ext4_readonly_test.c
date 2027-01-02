/* HIOS ext4 read-only extent backend tests. SPDX-License-Identifier: MIT. */
#include "hios_ext4.h"
#include "hios_jbd2.h"
#include "hios_block_service_client.h"
#include "hios_vfs_recovery_store.h"
#include "hios_vfs_recovery_capture.h"
#include "hios_vfs_recovery_replay.h"
#include "hios_vfs_ext4_backend.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DEVICE_BLOCK_SIZE 512u
#define DEVICE_BLOCK_COUNT 1024u
#define PARTITION_START 8u
#define PARTITION_BLOCK_COUNT 600u
#define FS_BLOCK_SIZE 1024u
#define FS_BLOCK_COUNT 96u

static uint8_t disk[DEVICE_BLOCK_SIZE * DEVICE_BLOCK_COUNT];
static uint8_t workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
static unsigned checks;
static uint8_t replay_journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
static uint8_t replay_journal_io_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
static uint8_t replay_scan_workspace[FS_BLOCK_SIZE * 2u];
static uint8_t replay_replay_io_workspace[FS_BLOCK_SIZE];
static hios_jbd2_plan_entry_t replay_plan[4];
static hios_jbd2_plan_entry_t replay_snapshot_entries[4];
static uint8_t clean_mount_workspace[FS_BLOCK_SIZE * 4u];
static uint8_t clean_mount_journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
static hios_ext4_journal_reader_t clean_mount_reader;
static hios_ext4_volume_t clean_mount_volume;

#define CHECK(expression) do { \
    ++checks; \
    if (!(expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression); \
        return 1; \
    } \
} while (0)

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static int memory_read(void *context, uint64_t lba, uint32_t count,
                       void *destination, size_t bytes)
{
    uint8_t *storage = context;
    if (storage == NULL || destination == NULL ||
        lba >= DEVICE_BLOCK_COUNT || count == 0u ||
        (uint64_t)count > DEVICE_BLOCK_COUNT - lba ||
        bytes != (size_t)count * DEVICE_BLOCK_SIZE)
        return -1;
    memcpy(destination, storage + (size_t)lba * DEVICE_BLOCK_SIZE, bytes);
    return 0;
}

static hios_block_device_t make_device(void)
{
    hios_block_device_t device = {
        disk, DEVICE_BLOCK_COUNT, DEVICE_BLOCK_SIZE, 1u, memory_read
    };
    return device;
}

static hios_block_provider_status_t block_service_disk_write_denied(
    void *context, uint64_t lba, uint32_t count,
    const void *buffer, size_t requested, size_t *completed)
{
    (void)context; (void)lba; (void)count; (void)buffer; (void)requested;
    if (completed != NULL) *completed = 0u;
    return HIOS_BLOCK_PROVIDER_IO_ERROR;
}

static hios_block_provider_status_t block_service_disk_flush_denied(void *context)
{
    (void)context;
    return HIOS_BLOCK_PROVIDER_IO_ERROR;
}

static hios_block_provider_status_t block_service_disk_read(
    void *context, uint64_t lba, uint32_t count,
    void *buffer, size_t requested, size_t *completed)
{
    uint8_t *storage = context;
    if (completed == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    *completed = 0u;
    if (storage == NULL || buffer == NULL || count == 0u ||
        lba >= DEVICE_BLOCK_COUNT ||
        (uint64_t)count > DEVICE_BLOCK_COUNT - lba ||
        requested != (size_t)count * DEVICE_BLOCK_SIZE)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    memcpy(buffer, storage + (size_t)lba * DEVICE_BLOCK_SIZE, requested);
    *completed = requested;
    return HIOS_BLOCK_PROVIDER_OK;
}

static uint8_t *fs_block(uint32_t number)
{
    return disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE +
        (size_t)number * FS_BLOCK_SIZE;
}

static void make_inode(uint8_t *inode, uint16_t mode, uint64_t size,
                       uint32_t generation)
{
    put16(inode, mode);
    put32(inode + 4u, (uint32_t)size);
    put32(inode + 108u, (uint32_t)(size >> 32));
    put32(inode + 32u, UINT32_C(0x00080000));
    put32(inode + 100u, generation);
}

static void make_extent_leaf(uint8_t *root, uint32_t logical,
                             uint16_t length, uint32_t physical)
{
    put16(root, UINT16_C(0xf30a));
    put16(root + 2u, 1u);
    put16(root + 4u, 4u);
    put16(root + 6u, 0u);
    put32(root + 12u, logical);
    put16(root + 16u, length);
    put16(root + 18u, 0u);
    put32(root + 20u, physical);
}

static void build_image(void);

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static uint32_t test_crc32c_seeded(
    uint32_t crc, const uint8_t *bytes, size_t length)
{
    for (size_t i = 0u; i < length; ++i) {
        crc ^= bytes[i];
        for (uint32_t bit = 0u; bit < 8u; ++bit) {
            const uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1u) ^ (UINT32_C(0x82f63b78) & mask);
        }
    }
    return crc;
}

static uint32_t test_crc32c(const uint8_t *bytes, size_t length)
{
    return test_crc32c_seeded(UINT32_MAX, bytes, length);
}

static void build_internal_journal_image(void)
{
    build_image();
    uint8_t *super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x0cu, 72u);
    put32(super + 0x10u, 2u);
    put32(super + 0x5cu, UINT32_C(0x0004)); /* HAS_JOURNAL */
    for (size_t i = 0u; i < 16u; ++i)
        super[0x68u + i] = (uint8_t)(0x10u + i); /* ext4 filesystem UUID */
    /* s_journal_uuid at 0xD0 is external-journal-only and stays zero. */
    put32(super + 0xe0u, 8u);
    put32(super + 0xe4u, 0u);

    uint8_t *group_desc = fs_block(2u);
    put16(group_desc + 12u, 72u);
    put16(group_desc + 14u, 2u);

    uint8_t *block_bitmap = fs_block(3u);
    memset(block_bitmap, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 23u; bit < 95u; ++bit)
        block_bitmap[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));

    uint8_t *inode_bitmap = fs_block(4u);
    memset(inode_bitmap, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 5u; bit < 7u; ++bit)
        inode_bitmap[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));

    uint8_t *table = fs_block(5u);
    uint8_t *journal_inode = table + 7u * 128u; /* reserved inode 8 */
    make_inode(journal_inode, UINT16_C(0x81a0), 8u * FS_BLOCK_SIZE, 8u);
    put16(journal_inode + 26u, 1u); /* i_links_count */
    put32(journal_inode + 28u, 16u); /* i_blocks in 512-byte sectors */
    make_extent_leaf(journal_inode + 40u, 0u, 8u, 15u);

    uint8_t *journal_super = fs_block(15u);
    memset(journal_super, 0, HIOS_JBD2_SUPERBLOCK_BYTES);
    put_be32(journal_super + 0x00u, HIOS_JBD2_MAGIC);
    put_be32(journal_super + 0x04u, HIOS_JBD2_SUPERBLOCK_V2);
    put_be32(journal_super + 0x0cu, FS_BLOCK_SIZE);
    put_be32(journal_super + 0x10u, 8u);
    put_be32(journal_super + 0x14u, 1u);
    put_be32(journal_super + 0x18u, 7u);
    put_be32(journal_super + 0x1cu, 2u);
    put_be32(journal_super + 0x28u,
             HIOS_JBD2_INCOMPAT_REVOKE | HIOS_JBD2_INCOMPAT_CSUM_V3);
    memcpy(journal_super + 0x30u, super + 0x68u, 16u);
    put_be32(journal_super + 0x40u, 1u);
    journal_super[0x50u] = 4u;
    put_be32(journal_super + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
             test_crc32c(journal_super, HIOS_JBD2_SUPERBLOCK_BYTES));

    uint8_t *descriptor = fs_block(17u); /* logical journal block 2 */
    uint8_t *payload = fs_block(18u);    /* logical journal block 3 */
    uint8_t *revoke = fs_block(19u);     /* logical journal block 4 */
    uint8_t *commit = fs_block(20u);     /* logical journal block 5 */
    const uint32_t checksum_seed =
        test_crc32c(journal_super + 0x30u, 16u);
    const uint8_t sequence_bytes[4] = {0u, 0u, 0u, 7u};
    const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    for (uint32_t i = 0u; i < FS_BLOCK_SIZE; ++i)
        payload[i] = (uint8_t)((i * 11u + 0x5au) & 0xffu);

    memset(descriptor, 0, FS_BLOCK_SIZE);
    put_be32(descriptor, HIOS_JBD2_MAGIC);
    put_be32(descriptor + 4u, HIOS_JBD2_DESCRIPTOR_BLOCK);
    put_be32(descriptor + 8u, 7u);
    put_be32(descriptor + 12u, 9u);
    put_be32(descriptor + 16u, UINT32_C(0x00000008)); /* LAST_TAG */
    uint32_t tag_checksum = test_crc32c_seeded(
        checksum_seed, sequence_bytes, sizeof(sequence_bytes));
    tag_checksum = test_crc32c_seeded(tag_checksum, payload, FS_BLOCK_SIZE);
    put_be32(descriptor + 20u, tag_checksum);
    memcpy(descriptor + 24u, journal_super + 0x30u, 16u);
    uint32_t descriptor_checksum = test_crc32c_seeded(
        checksum_seed, descriptor, FS_BLOCK_SIZE - 4u);
    descriptor_checksum = test_crc32c_seeded(
        descriptor_checksum, zeros, sizeof(zeros));
    put_be32(descriptor + FS_BLOCK_SIZE - 4u, descriptor_checksum);

    memset(revoke, 0, FS_BLOCK_SIZE);
    put_be32(revoke, HIOS_JBD2_MAGIC);
    put_be32(revoke + 4u, HIOS_JBD2_REVOKE_BLOCK);
    put_be32(revoke + 8u, 7u);
    put_be32(revoke + 12u, 20u); /* header plus one 32-bit revoked block */
    put_be32(revoke + 16u, 10u);
    uint32_t revoke_checksum = test_crc32c_seeded(
        checksum_seed, revoke, FS_BLOCK_SIZE - 4u);
    revoke_checksum = test_crc32c_seeded(
        revoke_checksum, zeros, sizeof(zeros));
    put_be32(revoke + FS_BLOCK_SIZE - 4u, revoke_checksum);

    memset(commit, 0, FS_BLOCK_SIZE);
    put_be32(commit, HIOS_JBD2_MAGIC);
    put_be32(commit + 4u, HIOS_JBD2_COMMIT_BLOCK);
    put_be32(commit + 8u, 7u);
    uint32_t commit_checksum = test_crc32c_seeded(
        checksum_seed, commit, 0x10u);
    commit_checksum = test_crc32c_seeded(
        commit_checksum, zeros, sizeof(zeros));
    commit_checksum = test_crc32c_seeded(
        commit_checksum, commit + 0x14u, FS_BLOCK_SIZE - 0x14u);
    put_be32(commit + 0x10u, commit_checksum);
}

static void build_image(void)
{
    memset(disk, 0, sizeof(disk));

    uint8_t *super =
        disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x00u, 8u);
    put32(super + 0x04u, FS_BLOCK_COUNT);
    put32(super + 0x08u, 1u);
    put32(super + 0x0cu, 80u);
    put32(super + 0x10u, 3u);
    put32(super + 0x14u, 1u);
    put32(super + 0x18u, 0u);
    put32(super + 0x1cu, 0u);
    put32(super + 0x20u, 95u);
    put32(super + 0x28u, 8u);
    put16(super + 0x38u, UINT16_C(0xef53));
    put16(super + 0x3au, 1u);
    put32(super + 0x4cu, 1u);
    put16(super + 0x58u, 128u);
    put32(super + 0x60u, UINT32_C(0x0042));
    put32(super + 0x64u, UINT32_C(0x0001));
    for (size_t i = 0u; i < 16u; ++i)
        super[0x68u + i] = (uint8_t)(0xa0u + i);

    /* Group 0 descriptor: initialized bitmaps and one-block inode table. */
    uint8_t *group_desc = fs_block(2u);
    put32(group_desc + 0u, 3u);  /* block bitmap */
    put32(group_desc + 4u, 4u);  /* inode bitmap */
    put32(group_desc + 8u, 5u);  /* inode table */
    put16(group_desc + 12u, 80u); /* free blocks */
    put16(group_desc + 14u, 3u);  /* free inodes */
    put16(group_desc + 16u, 1u);  /* used directories */

    uint8_t *block_bitmap = fs_block(3u);
    memset(block_bitmap, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 15u; bit < 95u; ++bit)
        block_bitmap[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));

    uint8_t *inode_bitmap = fs_block(4u);
    memset(inode_bitmap, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 5u; bit < 8u; ++bit)
        inode_bitmap[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));

    uint8_t *table = fs_block(5u);
    uint8_t *root = table + 128u;          /* inode 2 */
    make_inode(root, UINT16_C(0x41ed), FS_BLOCK_SIZE, 1u);
    make_extent_leaf(root + 40u, 0u, 1u, 7u);

    uint8_t *small = table + 256u;         /* inode 3 */
    make_inode(small, UINT16_C(0x81a4), 12u, 2u);
    make_extent_leaf(small + 40u, 0u, 1u, 8u);
    memcpy(fs_block(8u), "hello world!", 12u);

    uint8_t *sparse = table + 384u;        /* inode 4 */
    make_inode(sparse, UINT16_C(0x81a4), 3u * FS_BLOCK_SIZE + 4u, 3u);
    uint8_t *extent_root = sparse + 40u;
    put16(extent_root, UINT16_C(0xf30a));
    put16(extent_root + 2u, 2u);
    put16(extent_root + 4u, 4u);
    put16(extent_root + 6u, 0u);
    put32(extent_root + 12u, 0u);
    put16(extent_root + 16u, 2u);
    put32(extent_root + 20u, 9u);
    put32(extent_root + 24u, 3u);
    put16(extent_root + 28u, 1u);
    put32(extent_root + 32u, 11u);
    memset(fs_block(9u), 0x33, 2u * FS_BLOCK_SIZE);
    memcpy(fs_block(11u), "TAIL", 4u);

    uint8_t *directory_block = fs_block(7u);
    put32(directory_block, 2u);
    put16(directory_block + 4u, 12u);
    directory_block[6] = 1u; directory_block[7] = 2u;
    memcpy(directory_block + 8u, ".", 1u);
    put32(directory_block + 12u, 2u);
    put16(directory_block + 16u, 12u);
    directory_block[18] = 2u; directory_block[19] = 2u;
    memcpy(directory_block + 20u, "..", 2u);
    put32(directory_block + 24u, 3u);
    put16(directory_block + 28u, (uint16_t)(FS_BLOCK_SIZE - 24u));
    directory_block[30] = 9u; directory_block[31] = 1u;
    memcpy(directory_block + 32u, "hello.txt", 9u);

    uint8_t *tree = table + 512u;          /* inode 5 */
    make_inode(tree, UINT16_C(0x81a4), 12u, 4u);
    uint8_t *tree_root = tree + 40u;
    put16(tree_root, UINT16_C(0xf30a));
    put16(tree_root + 2u, 1u);
    put16(tree_root + 4u, 4u);
    put16(tree_root + 6u, 1u);
    put32(tree_root + 12u, 0u);
    put32(tree_root + 16u, 12u);
    put16(tree_root + 20u, 0u);
    put16(fs_block(12u), UINT16_C(0xf30a));
    put16(fs_block(12u) + 2u, 1u);
    put16(fs_block(12u) + 4u, 84u);
    put16(fs_block(12u) + 6u, 0u);
    put32(fs_block(12u) + 12u, 0u);
    put16(fs_block(12u) + 16u, 1u);
    put32(fs_block(12u) + 20u, 13u);
    memcpy(fs_block(13u), "extent-tree", 11u);
}

static int test_mount_and_read_small_file(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_inode_t inode;
    char output[16] = {0};
    size_t bytes_read = 0u;

    build_image();
    const hios_ext4_status_t mount_status = hios_ext4_mount(
        &device, PARTITION_START, PARTITION_BLOCK_COUNT,
        workspace, sizeof(workspace), &volume);
    if (mount_status != HIOS_EXT4_OK)
        fprintf(stderr, "HIOS_EXT4_MOUNT_STATUS=%d\\n", (int)mount_status);
    CHECK(mount_status == HIOS_EXT4_OK);
    CHECK(volume.block_size == FS_BLOCK_SIZE);
    CHECK(volume.group_count == 1u);
    CHECK(hios_ext4_inode_read(&volume, 3u, workspace, sizeof(workspace),
                               &inode) == HIOS_EXT4_OK);
    CHECK(inode.size == 12u && inode.generation == 2u);
    CHECK(hios_ext4_read(&volume, 3u, 0u, output, 12u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(bytes_read == 12u && memcmp(output, "hello world!", 12u) == 0);
    return 0;
}

static int test_sparse_extents(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    uint8_t output[FS_BLOCK_SIZE + 4u];
    size_t bytes_read = 0u;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    memset(output, 0xa5, sizeof(output));
    CHECK(hios_ext4_read(&volume, 4u, 2u * FS_BLOCK_SIZE, output,
                         sizeof(output), &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(bytes_read == sizeof(output));
    for (size_t i = 0u; i < FS_BLOCK_SIZE; ++i) CHECK(output[i] == 0u);
    CHECK(memcmp(output + FS_BLOCK_SIZE, "TAIL", 4u) == 0);
    return 0;
}

static int test_external_extent_tree(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    char output[16] = {0};
    size_t bytes_read = 0u;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(hios_ext4_read(&volume, 5u, 0u, output, 11u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(bytes_read == 11u && memcmp(output, "extent-tree", 11u) == 0);
    return 0;
}

static int test_rejects_bad_extent_metadata(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    char output[8];
    size_t bytes_read = 0u;
    uint8_t *file_inode;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    file_inode = fs_block(5u) + 256u;
    put16(file_inode + 40u, 0u);
    CHECK(hios_ext4_read(&volume, 3u, 0u, output, 4u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    file_inode = fs_block(5u) + 256u;
    put16(file_inode + 56u, UINT16_C(0x8001)); /* unwritten extent not in v0 */
    CHECK(hios_ext4_read(&volume, 3u, 0u, output, 4u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_UNSUPPORTED);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    file_inode = fs_block(5u) + 256u;
    put16(file_inode + 56u, UINT16_C(0x8000)); /* 32768 is initialized */
    CHECK(hios_ext4_read(&volume, 3u, 0u, output, 4u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    file_inode = fs_block(5u) + 256u;
    put32(file_inode + 60u, UINT32_C(0x7fffffff)); /* out-of-range physical block */
    CHECK(hios_ext4_read(&volume, 3u, 0u, output, 4u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_CORRUPT_METADATA);
    return 0;
}

static int test_ordinary_inode_and_extent_allocation_enforced(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_inode_t inode;
    char output[16];
    size_t bytes_read = 99u;
    uint8_t *file_inode;
    uint8_t *super;
    uint8_t *group_desc;
    uint8_t *inode_bitmap;

    /* An inode with a clear allocation bit must not be returned as live. */
    build_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    group_desc = fs_block(2u);
    inode_bitmap = fs_block(4u);
    inode_bitmap[0] &= (uint8_t)~(1u << 2u); /* inode 3 is free */
    put32(super + 0x10u, 4u);
    put16(group_desc + 14u, 4u);
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(hios_ext4_inode_read(&volume, 3u, workspace, sizeof(workspace),
                               &inode) == HIOS_EXT4_CORRUPT_METADATA);
    bytes_read = 99u;
    CHECK(hios_ext4_read(&volume, 3u, 0u, output, 4u, &bytes_read,
                         workspace, sizeof(workspace)) ==
          HIOS_EXT4_CORRUPT_METADATA);
    CHECK(bytes_read == 0u);

    /*
     * Ordinary file extents must be allocated data blocks, not the primary
     * superblock, primary GDT, inode table or an unallocated/free block.
     */
    const uint32_t forbidden_targets[] = {1u, 2u, 3u, 4u, 5u, 16u};
    for (size_t i = 0u;
         i < sizeof(forbidden_targets) / sizeof(forbidden_targets[0]); ++i) {
        build_image();
        file_inode = fs_block(5u) + 256u; /* inode 3 */
        make_extent_leaf(file_inode + 40u, 0u, 1u, forbidden_targets[i]);
        CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                              workspace, sizeof(workspace), &volume) ==
              HIOS_EXT4_OK);
        memset(output, 0xa5, sizeof(output));
        bytes_read = 99u;
        CHECK(hios_ext4_read(&volume, 3u, 0u, output, 4u, &bytes_read,
                             workspace, sizeof(workspace)) ==
              HIOS_EXT4_CORRUPT_METADATA);
        CHECK(bytes_read == 0u);
    }

    /*
     * External extent-index nodes are untrusted physical references too.
     * Point inode 5 at a syntactically valid index node in a free block.
     */
    build_image();
    file_inode = fs_block(5u) + 512u; /* inode 5 */
    put32(file_inode + 56u, 16u);
    memcpy(fs_block(16u), fs_block(12u), FS_BLOCK_SIZE);
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    memset(output, 0xa5, sizeof(output));
    bytes_read = 99u;
    CHECK(hios_ext4_read(&volume, 5u, 0u, output, 4u, &bytes_read,
                         workspace, sizeof(workspace)) ==
          HIOS_EXT4_CORRUPT_METADATA);
    CHECK(bytes_read == 0u);
    return 0;
}

static int test_linear_directory_iteration_and_lookup(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_dirent_t entry;
    uint64_t cursor = 0u;
    uint64_t next_cursor = 0u;
    uint32_t found_inode = 0u;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(hios_ext4_readdir(&volume, 2u, cursor, &entry, &next_cursor,
                            workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(entry.inode == 2u && entry.name_length == 1u &&
          memcmp(entry.name, ".", 1u) == 0 && next_cursor == 12u);
    cursor = next_cursor;
    CHECK(hios_ext4_readdir(&volume, 2u, cursor, &entry, &next_cursor,
                            workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(entry.inode == 2u && entry.name_length == 2u &&
          memcmp(entry.name, "..", 2u) == 0 && next_cursor == 24u);
    cursor = next_cursor;
    CHECK(hios_ext4_readdir(&volume, 2u, cursor, &entry, &next_cursor,
                            workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(entry.inode == 3u && entry.file_type == 1u &&
          entry.name_length == 9u &&
          memcmp(entry.name, "hello.txt", 9u) == 0 &&
          next_cursor == FS_BLOCK_SIZE);
    CHECK(hios_ext4_readdir(&volume, 2u, next_cursor, &entry, &cursor,
                            workspace, sizeof(workspace)) ==
          HIOS_EXT4_END_OF_DIRECTORY);
    CHECK(hios_ext4_lookup(&volume, 2u, "hello.txt", 9u, &found_inode,
                           workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(found_inode == 3u);
    CHECK(hios_ext4_lookup(&volume, 2u, "missing", 7u, &found_inode,
                           workspace, sizeof(workspace)) == HIOS_EXT4_NOT_FOUND);
    CHECK(hios_ext4_readdir(&volume, 3u, 0u, &entry, &next_cursor,
                            workspace, sizeof(workspace)) ==
          HIOS_EXT4_NOT_DIRECTORY);
    return 0;
}

static int test_rejects_malformed_directory_entries(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_dirent_t entry;
    uint64_t next_cursor = 0u;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    put16(fs_block(7u) + 4u, 0u);
    CHECK(hios_ext4_readdir(&volume, 2u, 0u, &entry, &next_cursor,
                            workspace, sizeof(workspace)) ==
          HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    put32(fs_block(7u), 99u);
    CHECK(hios_ext4_readdir(&volume, 2u, 0u, &entry, &next_cursor,
                            workspace, sizeof(workspace)) ==
          HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    fs_block(7u)[6] = 250u;
    CHECK(hios_ext4_readdir(&volume, 2u, 0u, &entry, &next_cursor,
                            workspace, sizeof(workspace)) ==
          HIOS_EXT4_CORRUPT_METADATA);
    return 0;
}

static int test_group_bitmap_audit(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_group_info_t group;
    hios_ext4_audit_result_t audit;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_OK);
    CHECK(group.block_bitmap_block == 3u);
    CHECK(group.inode_bitmap_block == 4u);
    CHECK(group.inode_table_block == 5u);
    CHECK(group.blocks_in_group == 95u && group.inodes_in_group == 8u);
    CHECK(group.free_blocks_count == 80u && group.free_inodes_count == 3u);
    CHECK(hios_ext4_audit(&volume, workspace, sizeof(workspace), &audit) ==
          HIOS_EXT4_OK);
    CHECK(audit.groups_audited == 1u);
    CHECK(audit.free_blocks_count == 80u && audit.free_inodes_count == 3u);
    CHECK(hios_ext4_group_audit(&volume, 1u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_OUT_OF_RANGE);
    return 0;
}

static int test_rejects_bitmap_count_and_padding_mismatch(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_group_info_t group;
    uint8_t *super;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    fs_block(3u)[15u / 8u] |= (uint8_t)(1u << (15u % 8u));
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    fs_block(3u)[95u / 8u] &= (uint8_t)~(1u << (95u % 8u));
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    fs_block(4u)[5u / 8u] |= (uint8_t)(1u << (5u % 8u));
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x0cu, 79u); /* disagree with the group summary */
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) ==
          HIOS_EXT4_CORRUPT_METADATA);
    return 0;
}

static int test_rejects_bad_group_descriptor_locations(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_group_info_t group;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    put32(fs_block(2u), FS_BLOCK_COUNT); /* block bitmap outside the volume */
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    put16(fs_block(2u) + 18u, UINT16_C(0x0002)); /* BLOCK_UNINIT */
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_UNSUPPORTED);
    return 0;
}

static void build_multi_group_image(void)
{
    memset(disk, 0, sizeof(disk));
    uint8_t *super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x00u, 8u);
    put32(super + 0x04u, 90u);
    put32(super + 0x08u, 1u);
    put32(super + 0x0cu, 75u);
    put32(super + 0x10u, 4u);
    put32(super + 0x14u, 1u);
    put32(super + 0x18u, 0u);
    put32(super + 0x1cu, 0u);
    put32(super + 0x20u, 64u);
    put32(super + 0x28u, 4u);
    put16(super + 0x38u, UINT16_C(0xef53));
    put16(super + 0x3au, 1u);
    put32(super + 0x4cu, 1u);
    put16(super + 0x58u, 128u);
    put32(super + 0x60u, UINT32_C(0x0042));
    put32(super + 0x64u, UINT32_C(0x0001));

    uint8_t *gdt = fs_block(2u);
    put32(gdt + 0u, 3u); put32(gdt + 4u, 4u); put32(gdt + 8u, 5u);
    put16(gdt + 12u, 56u); put16(gdt + 14u, 1u); put16(gdt + 16u, 1u);
    put32(gdt + 32u, 67u); put32(gdt + 36u, 68u); put32(gdt + 40u, 69u);
    put16(gdt + 44u, 19u); put16(gdt + 46u, 3u); put16(gdt + 48u, 0u);

    memset(fs_block(3u), 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 8u; bit < 64u; ++bit)
        fs_block(3u)[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));
    memset(fs_block(4u), 0xff, FS_BLOCK_SIZE);
    fs_block(4u)[0] &= (uint8_t)~(1u << 3u);
    memset(fs_block(67u), 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 6u; bit < 25u; ++bit)
        fs_block(67u)[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));
    memset(fs_block(68u), 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 1u; bit < 4u; ++bit)
        fs_block(68u)[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));

    uint8_t *table0 = fs_block(5u);
    make_inode(table0 + 128u, UINT16_C(0x41ed), FS_BLOCK_SIZE, 1u);
    make_extent_leaf(table0 + 128u + 40u, 0u, 1u, 7u);
    make_inode(table0 + 256u, UINT16_C(0x81a4), 5u, 2u);
    make_extent_leaf(table0 + 256u + 40u, 0u, 1u, 8u);
    memcpy(fs_block(8u), "group", 5u);

    uint8_t *table1 = fs_block(69u);
    make_inode(table1, UINT16_C(0x81a4), 5u, 5u);
    make_extent_leaf(table1 + 40u, 0u, 1u, 70u);
    memcpy(fs_block(70u), "second", 5u);
}

static int test_multi_group_descriptor_bitmap_and_inode_audit(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_group_info_t group0, group1;
    hios_ext4_audit_result_t audit;
    hios_ext4_inode_t inode;
    char contents[8] = {0};
    size_t bytes_read = 0u;
    build_multi_group_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(volume.group_count == 2u);
    CHECK(hios_ext4_group_audit(&volume, 0u, workspace, sizeof(workspace), &group0) == HIOS_EXT4_OK);
    CHECK(hios_ext4_group_audit(&volume, 1u, workspace, sizeof(workspace), &group1) == HIOS_EXT4_OK);
    CHECK(group0.blocks_in_group == 64u && group1.blocks_in_group == 25u);
    CHECK(group0.free_blocks_count == 56u && group1.free_blocks_count == 19u);
    CHECK(group0.free_inodes_count == 1u && group1.free_inodes_count == 3u);
    CHECK(group1.block_bitmap_block == 67u && group1.inode_bitmap_block == 68u && group1.inode_table_block == 69u);
    CHECK(hios_ext4_audit(&volume, workspace, sizeof(workspace), &audit) == HIOS_EXT4_OK);
    CHECK(audit.groups_audited == 2u && audit.free_blocks_count == 75u && audit.free_inodes_count == 4u);
    CHECK(hios_ext4_inode_read(&volume, 5u, workspace, sizeof(workspace), &inode) == HIOS_EXT4_OK);
    CHECK(inode.size == 5u && inode.generation == 5u);
    CHECK(hios_ext4_read(&volume, 5u, 0u, contents, 5u, &bytes_read, workspace, sizeof(workspace)) == HIOS_EXT4_OK);
    CHECK(bytes_read == 5u && memcmp(contents, "secon", 5u) == 0);
    return 0;
}
static void build_many_group_image(void)
{
    memset(disk, 0, sizeof(disk));
    uint8_t *super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x00u, 66u);
    put32(super + 0x04u, 265u);
    put32(super + 0x08u, 1u);
    put32(super + 0x0cu, 66u);
    put32(super + 0x10u, 64u);
    put32(super + 0x14u, 1u);
    put32(super + 0x18u, 0u);
    put32(super + 0x1cu, 0u);
    put32(super + 0x20u, 8u);
    put32(super + 0x28u, 2u);
    put16(super + 0x38u, UINT16_C(0xef53));
    put16(super + 0x3au, 1u);
    put32(super + 0x4cu, 1u);
    put16(super + 0x58u, 128u);
    put32(super + 0x60u, UINT32_C(0x0042));
    put32(super + 0x64u, UINT32_C(0x0001));

    uint8_t *gdt = fs_block(2u); /* 33 * 32 bytes -> two 1 KiB blocks */
    for (uint32_t group = 0u; group < 33u; ++group) {
        uint8_t *descriptor = gdt + (size_t)group * 32u;
        const uint32_t first_block = 1u + group * 8u;
        put32(descriptor + 0u, first_block + 3u);
        put32(descriptor + 4u, first_block + 4u);
        put32(descriptor + 8u, first_block + 5u);
        put16(descriptor + 12u, 2u);
        put16(descriptor + 14u, group == 0u ? 0u : 2u);
        put16(descriptor + 16u, group == 0u ? 1u : 0u);

        uint8_t *block_bitmap = fs_block(first_block + 3u);
        memset(block_bitmap, 0xff, FS_BLOCK_SIZE);
        block_bitmap[0] = UINT8_C(0x3f); /* six allocated, two free */

        uint8_t *inode_bitmap = fs_block(first_block + 4u);
        memset(inode_bitmap, 0xff, FS_BLOCK_SIZE);
        if (group != 0u) inode_bitmap[0] = UINT8_C(0xfc);
    }

    uint8_t *root = fs_block(6u) + 128u; /* inode 2 in group 0 */
    make_inode(root, UINT16_C(0x41ed), 0u, 1u);
}

static int test_large_group_descriptor_table_crosses_block(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    hios_ext4_group_info_t group;
    hios_ext4_audit_result_t audit;
    build_many_group_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(volume.group_count == 33u);
    CHECK(hios_ext4_group_audit(&volume, 32u, workspace, sizeof(workspace),
                                &group) == HIOS_EXT4_OK);
    CHECK(group.group_number == 32u);
    CHECK(group.block_bitmap_block == 260u);
    CHECK(group.inode_bitmap_block == 261u);
    CHECK(group.inode_table_block == 262u);
    CHECK(group.blocks_in_group == 8u && group.free_blocks_count == 2u);
    CHECK(group.inodes_in_group == 2u && group.free_inodes_count == 2u);
    CHECK(hios_ext4_audit(&volume, workspace, sizeof(workspace), &audit) == HIOS_EXT4_OK);
    CHECK(audit.groups_audited == 33u);
    CHECK(audit.free_blocks_count == 66u && audit.free_inodes_count == 64u);
    return 0;
}
static int test_rejects_unbounded_group_count(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_probe_result_t probe;
    uint8_t *super;

    build_image();
    device.block_count = 30000u;
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x00u, 8193u); /* 8193 inodes */
    put32(super + 0x04u, 8194u); /* 8193 data blocks */
    put32(super + 0x08u, 0u);
    put32(super + 0x0cu, 0u);
    put32(super + 0x10u, 0u);
    put32(super + 0x20u, 1u);
    put32(super + 0x28u, 1u);
    CHECK(hios_ext4_probe(&device, PARTITION_START, 20000u,
                          workspace, sizeof(workspace), &probe) ==
          HIOS_EXT4_BAD_GEOMETRY);
    CHECK(probe.group_count == 0u);
    return 0;
}

static int test_internal_journal_inode_to_jbd2_superblock(void)
{
    hios_block_device_t device = make_device();
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_inode_info_t journal_info;
    hios_jbd2_superblock_info_t jbd2_info;
    hios_ext4_probe_result_t public_probe;

    build_internal_journal_image();
    CHECK(hios_ext4_probe(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &public_probe) ==
          HIOS_EXT4_UNSUPPORTED);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_OK);
    CHECK(journal_info.inode_number == 8u);
    CHECK(journal_info.links_count == 1u);
    CHECK(journal_info.first_physical_block == 15u);
    CHECK(journal_info.filesystem_block_size == FS_BLOCK_SIZE);
    CHECK(journal_info.file_bytes == 8u * FS_BLOCK_SIZE);
    CHECK(hios_jbd2_parse_superblock(
          journal_super, sizeof(journal_super), FS_BLOCK_SIZE,
          journal_info.file_bytes, journal_info.filesystem_uuid, &jbd2_info) ==
          HIOS_JBD2_OK);
    CHECK(jbd2_info.checksum_verified == 1u);
    CHECK(jbd2_info.max_length_blocks == 8u);
    CHECK(jbd2_info.uuid[0] == 0x10u && jbd2_info.uuid[15] == 0x1fu);
    CHECK(journal_info.filesystem_uuid[0] == 0x10u &&
          journal_info.filesystem_uuid[15] == 0x1fu);

    /* An internal journal must bind to ext4 s_uuid, not external s_journal_uuid. */
    for (size_t i = 0u; i < 16u; ++i)
        journal_super[0x30u + i] = (uint8_t)(0x40u + i);
    put_be32(journal_super + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET, 0u);
    put_be32(journal_super + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
             test_crc32c(journal_super, HIOS_JBD2_SUPERBLOCK_BYTES));
    CHECK(hios_jbd2_parse_superblock(
          journal_super, sizeof(journal_super), FS_BLOCK_SIZE,
          journal_info.file_bytes, journal_info.filesystem_uuid, &jbd2_info) ==
          HIOS_JBD2_UUID_MISMATCH);
    return 0;
}


static int test_recovery_snapshot_reparses_jbd2_superblock(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_journal_reader_t reader;
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t reader_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
    uint8_t scan_workspace[FS_BLOCK_SIZE * 2u];
    hios_jbd2_plan_entry_t snapshot_entries[4];
    hios_ext4_recovery_snapshot_t snapshot;

    build_internal_journal_image();
    CHECK(hios_ext4_journal_reader_open(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super),
          reader_workspace, sizeof(reader_workspace), &reader) == HIOS_EXT4_OK);

    /*
     * Change the journal UUID after reader-open but recompute a valid CRC.
     * This isolates the UUID-binding check from checksum-failure handling.
     */
    uint8_t *journal_superblock = fs_block(15u);
    journal_superblock[0x30u] ^= 1u;
    put_be32(journal_superblock + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET, 0u);
    put_be32(journal_superblock + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
             test_crc32c(journal_superblock, HIOS_JBD2_SUPERBLOCK_BYTES));
    memset(snapshot_entries, 0xa5, sizeof(snapshot_entries));
    memset(&snapshot, 0xa5, sizeof(snapshot));
    CHECK(hios_ext4_journal_reader_build_recovery_snapshot(
          &reader, 7u, scan_workspace, sizeof(scan_workspace),
          NULL, 0u, snapshot_entries, 4u, &snapshot) ==
          HIOS_EXT4_CORRUPT_METADATA);
    CHECK(snapshot.magic == 0u);
    CHECK(snapshot.entry_count == 0u);
    CHECK(snapshot_entries[0].kind == 0u);
    CHECK(snapshot_entries[1].kind == 0u);
    return 0;
}

static int test_recovery_snapshot_rejects_incomplete_tail(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_journal_reader_t reader;
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t reader_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
    uint8_t scan_workspace[FS_BLOCK_SIZE * 2u];
    hios_jbd2_superblock_info_t jbd2_info;
    hios_jbd2_plan_entry_t snapshot_entries[4];
    hios_ext4_recovery_snapshot_t snapshot;

    build_internal_journal_image();
    CHECK(hios_ext4_journal_reader_open(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super),
          reader_workspace, sizeof(reader_workspace), &reader) == HIOS_EXT4_OK);
    CHECK(hios_jbd2_parse_superblock(
          journal_super, sizeof(journal_super), FS_BLOCK_SIZE,
          reader.info.file_bytes, reader.info.filesystem_uuid,
          &jbd2_info) == HIOS_JBD2_OK);

    /* Logical journal block five maps to physical ext4 block twenty. */
    memset(fs_block(20u), 0, FS_BLOCK_SIZE);
    memset(snapshot_entries, 0xa5, sizeof(snapshot_entries));
    memset(&snapshot, 0xa5, sizeof(snapshot));
    CHECK(hios_ext4_journal_reader_build_recovery_snapshot(
          &reader, 7u, scan_workspace, sizeof(scan_workspace),
          NULL, 0u, snapshot_entries, 4u, &snapshot) ==
          HIOS_EXT4_NEEDS_RECOVERY);
    CHECK(snapshot.magic == 0u);
    CHECK(snapshot.entry_count == 0u);
    CHECK(snapshot_entries[0].kind == 0u);
    CHECK(snapshot_entries[1].kind == 0u);
    return 0;
}

static int test_internal_journal_data_target_allocation_policy(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_journal_reader_t reader;
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t reader_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
    build_internal_journal_image();
    CHECK(hios_ext4_journal_reader_open(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super),
          reader_workspace, sizeof(reader_workspace), &reader) == HIOS_EXT4_OK);

    /* Block 9 is allocated by the synthetic ext4 image and is admissible. */
    CHECK(hios_ext4_journal_reader_validate_data_target(&reader, 9u) == 0);
    /* Block 30 is in-range but its home bitmap bit is free. */
    CHECK(hios_ext4_journal_reader_validate_data_target(&reader, 30u) != 0);
    CHECK(hios_ext4_journal_reader_validate_data_target(
          &reader, (uint32_t)reader.volume.filesystem_block_count) != 0);
    /* A 1 KiB ext4 volume starts data blocks at block one. */
    CHECK(hios_ext4_journal_reader_validate_data_target(&reader, 0u) != 0);
    return 0;
}

static int test_internal_journal_reader_and_jbd2_scanner_integration(void)
{
    const uint64_t block_client_badge = UINT64_C(0xb88);
    hios_block_provider_t provider;
    hios_block_service_t block_service;
    hios_block_service_client_t block_client;
    hios_block_device_t device;
    uint8_t block_service_staging[DEVICE_BLOCK_SIZE * 4u];
    uint64_t block_service_session = 0u;
    hios_ext4_journal_reader_t reader;
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t journal_io_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
    uint8_t scan_workspace[FS_BLOCK_SIZE * 2u];
    uint8_t block[FS_BLOCK_SIZE];
    hios_jbd2_superblock_info_t jbd2_info;
    hios_jbd2_scan_result_t scan_result;
    hios_jbd2_plan_entry_t plan[4];
    hios_jbd2_plan_entry_t snapshot_entries[4];
    hios_ext4_recovery_snapshot_t snapshot;
    hios_vfs_recovery_store_t private_store;
    hios_vfs_recovery_store_t captured_store;
    hios_vfs_recovery_binding_t recovery_binding, stored_binding;
    hios_ext4_recovery_snapshot_t stored_summary;
    hios_jbd2_plan_entry_t stored_entry;

    build_internal_journal_image();
    memset(&provider, 0, sizeof(provider));
    provider.context = disk;
    provider.context_bytes = sizeof(disk);
    provider.device_id = UINT64_C(0x48494f534a424432);
    provider.block_count = DEVICE_BLOCK_COUNT;
    provider.generation = 1u;
    provider.block_size = DEVICE_BLOCK_SIZE;
    provider.max_transfer_blocks = 4u;
    provider.read = block_service_disk_read;
    /* Writes and FLUSH are wired to fail closed; this test grants READ only. */
    provider.write = block_service_disk_write_denied;
    provider.flush = block_service_disk_flush_denied;
    CHECK(hios_block_service_init(&block_service, &provider, 1u) ==
          HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_service_grant(
          &block_service, block_client_badge, UINT64_C(0x1005), 1u,
          0u, DEVICE_BLOCK_COUNT, HIOS_BLOCK_SERVICE_RIGHT_READ,
          &block_service_session) == HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_service_client_init(
          &block_client, hios_block_service_client_dispatch_direct,
          &block_service, block_client_badge, block_service_session,
          DEVICE_BLOCK_COUNT, DEVICE_BLOCK_SIZE, 4u,
          block_service_staging, sizeof(block_service_staging)) == 0);
    CHECK(hios_block_service_client_make_device(&block_client, &device) == 0);
    CHECK(hios_block_device_validate(&device) == HIOS_BLOCK_OK);

    CHECK(hios_ext4_journal_reader_open(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super),
          journal_io_workspace, sizeof(journal_io_workspace),
          (hios_ext4_journal_reader_t *)(void *)&device) ==
          HIOS_EXT4_BAD_ARGUMENT);
    CHECK(hios_ext4_journal_reader_open(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super),
          journal_io_workspace, sizeof(journal_io_workspace),
          &reader) == HIOS_EXT4_OK);
    CHECK(reader.info.inode_number == 8u);
    CHECK(reader.info.file_bytes == 8u * FS_BLOCK_SIZE);
    CHECK(hios_ext4_journal_reader_read_block(
          &reader, 0u, (void *)&reader, FS_BLOCK_SIZE) != 0);
    CHECK(hios_ext4_journal_reader_read_block(
          &reader, 0u, block, sizeof(block)) == 0);
    CHECK(memcmp(block, journal_super, sizeof(journal_super)) == 0);
    CHECK(hios_ext4_journal_reader_read_block(
          &reader, 8u, block, sizeof(block)) != 0);

    CHECK(hios_jbd2_parse_superblock(
          journal_super, sizeof(journal_super), FS_BLOCK_SIZE,
          reader.info.file_bytes, reader.info.filesystem_uuid,
          &jbd2_info) == HIOS_JBD2_OK);
    hios_jbd2_scan_request_t request;
    memset(&request, 0, sizeof(request));
    request.superblock = &jbd2_info;
    request.filesystem_block_count =
        (uint32_t)reader.volume.filesystem_block_count;
    request.max_scan_blocks = 7u;
    request.context = &reader;
    request.read_block = hios_ext4_journal_reader_read_block;
    request.validate_data_target =
        hios_ext4_journal_reader_validate_data_target;
    request.workspace = scan_workspace;
    request.workspace_bytes = sizeof(scan_workspace);
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    CHECK(hios_jbd2_scan_log(&request, &scan_result) == HIOS_JBD2_OK);
    CHECK(scan_result.transactions_committed == 1u);
    CHECK(scan_result.descriptor_blocks == 1u);
    CHECK(scan_result.data_blocks == 1u);
    CHECK(scan_result.revoke_blocks == 1u);
    CHECK(scan_result.revoked_blocks == 1u);
    CHECK(scan_result.last_committed_sequence == 7u);
    CHECK(scan_result.reached_end == 1u);
    CHECK(scan_result.plan_available == 1u);
    CHECK(scan_result.plan_complete == 1u);
    CHECK(scan_result.plan_entry_count == 2u);
    CHECK(plan[0].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(plan[0].sequence == 7u);
    CHECK(plan[0].target_block == 9u);
    CHECK(plan[0].journal_block == 3u);
    CHECK((plan[0].tag_flags & UINT32_C(0x00000008)) != 0u);
    CHECK(plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[1].sequence == 7u);
    CHECK(plan[1].target_block == 10u);
    CHECK(plan[1].journal_block == 4u);

    /* A fresh complete scan must exactly reproduce the caller's candidate. */
    CHECK(hios_ext4_journal_reader_build_recovery_snapshot(
          &reader, 7u, scan_workspace, sizeof(scan_workspace),
          plan, scan_result.plan_entry_count, snapshot_entries, 4u,
          &snapshot) == HIOS_EXT4_OK);
    CHECK(snapshot.magic == HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC);
    CHECK(snapshot.version == HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION);
    CHECK(snapshot.entry_count == 2u);
    CHECK(snapshot.transactions_committed == 1u);
    CHECK(snapshot.last_committed_sequence == 7u);
    CHECK(snapshot.filesystem_uuid[0] == 0x10u);
    CHECK(snapshot.journal_uuid[15] == 0x1fu);
    CHECK(snapshot_entries[0].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(snapshot_entries[0].target_block == 9u);
    CHECK(snapshot_entries[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(snapshot_entries[1].target_block == 10u);

    /*
     * Exercise the real ext4/JBD2 snapshot output through the VFS store API.
     * The image is synthetic; the store is a separate bounded copy target.
     */
    CHECK(hios_vfs_recovery_store_init(
          &private_store, sizeof(private_store)) == HIOS_VFS_RECOVERY_STORE_OK);
    recovery_binding.volume_id = UINT64_C(0x1005);
    recovery_binding.volume_generation = 1u;
    recovery_binding.partition_start_lba = PARTITION_START;
    recovery_binding.partition_block_count = PARTITION_BLOCK_COUNT;
    recovery_binding.mount_generation = 1u;
    CHECK(hios_vfs_recovery_store_commit(
          &private_store, sizeof(private_store), &recovery_binding, &snapshot,
          snapshot_entries, snapshot.entry_count) == HIOS_VFS_RECOVERY_STORE_OK);
    snapshot_entries[0].target_block = 999u;
    CHECK(hios_vfs_recovery_store_read_summary(
          &private_store, sizeof(private_store), &stored_summary) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(stored_summary.filesystem_uuid[0] == 0x10u);
    CHECK(stored_summary.journal_uuid[15] == 0x1fu);
    CHECK(stored_summary.entry_count == 2u);
    CHECK(hios_vfs_recovery_store_read_binding(
          &private_store, sizeof(private_store), &stored_binding) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(stored_binding.volume_id == UINT64_C(0x1005));
    CHECK(stored_binding.volume_generation == 1u);
    CHECK(hios_vfs_recovery_store_match_binding(
          &private_store, sizeof(private_store), &recovery_binding) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(stored_binding.partition_start_lba == PARTITION_START);
    CHECK(stored_binding.partition_block_count == PARTITION_BLOCK_COUNT);
    CHECK(stored_binding.mount_generation == 1u);
    CHECK(hios_vfs_recovery_store_read_entry(
          &private_store, sizeof(private_store), 0u, &stored_entry) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(stored_entry.target_block == 9u);
    CHECK(stored_entry.kind == HIOS_JBD2_PLAN_DATA);
    CHECK(hios_vfs_recovery_store_read_entry(
          &private_store, sizeof(private_store), 1u, &stored_entry) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(stored_entry.target_block == 10u);
    CHECK(stored_entry.kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(hios_vfs_recovery_store_clear(
          &private_store, sizeof(private_store)) == HIOS_VFS_RECOVERY_STORE_OK);

    /* End-to-end host capture: initial scan, fresh verification, bound seal. */
    CHECK(hios_vfs_recovery_store_init(
          &captured_store, sizeof(captured_store)) == HIOS_VFS_RECOVERY_STORE_OK);
    memset(plan, 0xa5, sizeof(plan));
    memset(snapshot_entries, 0xa5, sizeof(snapshot_entries));
    memset(&snapshot, 0xa5, sizeof(snapshot));
    CHECK(hios_vfs_recovery_capture_from_reader(
          &captured_store, sizeof(captured_store), &recovery_binding,
          &reader, 7u, scan_workspace, sizeof(scan_workspace),
          plan, 4u, snapshot_entries, 4u, &snapshot) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(snapshot.entry_count == 2u);
    CHECK(snapshot.transactions_committed == 1u);
    CHECK(snapshot.last_committed_sequence == 7u);
    CHECK(plan[0].target_block == 9u);
    CHECK(snapshot_entries[0].target_block == 9u);
    CHECK(snapshot_entries[1].target_block == 10u);
    CHECK(hios_vfs_recovery_store_validate(
          &captured_store, sizeof(captured_store)) == HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(hios_vfs_recovery_store_match_binding(
          &captured_store, sizeof(captured_store), &recovery_binding) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(hios_vfs_recovery_store_read_summary(
          &captured_store, sizeof(captured_store), &stored_summary) ==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(stored_summary.entry_count == 2u);
    CHECK(hios_vfs_recovery_store_clear(
          &captured_store, sizeof(captured_store)) == HIOS_VFS_RECOVERY_STORE_OK);

    /* A modified caller-owned candidate is not accepted as authorization. */
    snapshot_entries[0].target_block = 9u;
    plan[0].tag_flags ^= UINT32_C(0x00000001);
    CHECK(hios_ext4_journal_reader_build_recovery_snapshot(
          &reader, 7u, scan_workspace, sizeof(scan_workspace),
          plan, scan_result.plan_entry_count, snapshot_entries, 4u,
          &snapshot) == HIOS_EXT4_CORRUPT_METADATA);
    CHECK(snapshot.magic == 0u);
    CHECK(snapshot_entries[0].kind == 0u);
    plan[0].tag_flags ^= UINT32_C(0x00000001);

    /* Same destination and TID may contain DATA+REVOKE, but not duplicate DATA. */
    plan[1].kind = HIOS_JBD2_PLAN_DATA;
    plan[1].target_block = 9u;
    plan[1].sequence = 8u;
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_OK);
    plan[1].sequence = 7u;
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_CORRUPT_METADATA);
    plan[1].kind = HIOS_JBD2_PLAN_REVOKE;
    plan[1].target_block = 9u;
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_OK);
    plan[1].target_block = 10u;
    plan[1].sequence = 7u;

    /* In-range superblock/metadata targets are permitted destinations. */
    plan[0].target_block = 1u;
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_OK);
    CHECK(plan[0].target_block == 1u);
    CHECK(plan[1].target_block == 10u);

    /* The journal must not overwrite its own data or extent-index blocks. */
    plan[0].target_block = 18u; /* physical journal payload block */
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_CORRUPT_METADATA);
    CHECK(plan[0].target_block == 18u);
    CHECK(plan[1].target_block == 10u);

    plan[0].target_block = 0u; /* reserved before s_first_data_block in 1 KiB ext4 */
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_CORRUPT_METADATA);
    /* DATA entries are rechecked against the bitmap after caller ownership. */
    plan[0].target_block = 30u; /* in-range, but marked free in this image */
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_CORRUPT_METADATA);

    /* A REVOKE may legitimately reference a free block; no allocation check. */
    plan[0].target_block = 1u;
    plan[1].target_block = (uint32_t)reader.volume.filesystem_block_count;
    CHECK(hios_ext4_journal_reader_validate_manifest_targets(
          &reader, &jbd2_info, plan, scan_result.plan_entry_count) ==
          HIOS_EXT4_CORRUPT_METADATA);

    /* The complete JBD2 read used only the READ-scoped Block Service session. */
    CHECK(block_client.active == 1u);
    CHECK(block_client.next_sequence > 1u);
    CHECK(hios_block_service_revoke(
          &block_service, block_service_session) == HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_read(&device, 0u, 1u, block, sizeof(block)) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(block_client.active == 0u);
    return 0;
}

static int test_internal_journal_inode_validation_fail_closed(void)
{
    hios_block_device_t device = make_device();
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_inode_info_t journal_info;
    uint8_t *inode;

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    put16(inode, UINT16_C(0x41a0)); /* journal inode is a directory */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_NOT_REGULAR);

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    put16(inode + 26u, 0u); /* no hard links */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    put32(inode + 28u, 1u); /* i_blocks too small for i_size */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    put32(inode + 4u, 8u * FS_BLOCK_SIZE + 1u); /* unaligned file size */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    make_extent_leaf(inode + 40u, 1u, 7u, 16u); /* logical block zero is a hole */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    build_internal_journal_image();
    uint8_t *super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x60u, UINT32_C(0x0046)); /* FILETYPE|EXTENTS|RECOVER */
    hios_ext4_journal_reader_t recovery_reader;
    CHECK(hios_ext4_journal_reader_open(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &recovery_reader) == HIOS_EXT4_OK);
    CHECK(recovery_reader.volume.recovery_required == 1u);
    CHECK(hios_ext4_probe(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          workspace, sizeof(workspace), &(hios_ext4_probe_result_t){0}) ==
          HIOS_EXT4_NEEDS_RECOVERY);
    return 0;
}

static int test_internal_journal_full_extent_map_rejections(void)
{
    hios_block_device_t device = make_device();
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_inode_info_t journal_info;
    uint8_t *inode;
    uint8_t *super;
    uint8_t *gdesc;
    uint8_t *bitmap;

    /* A logical hole inside the journal is not allowed. */
    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    uint8_t *root = inode + 40u;
    put16(root + 2u, 2u);
    put32(root + 12u, 0u);
    put16(root + 16u, 1u);
    put16(root + 18u, 0u);
    put32(root + 20u, 15u);
    put32(root + 24u, 2u);
    put16(root + 28u, 6u);
    put16(root + 30u, 0u);
    put32(root + 32u, 16u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    /* A data extent pointing into the inode table must be rejected. */
    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    make_extent_leaf(inode + 40u, 0u, 8u, 5u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    /* A mapped journal data block must be allocated in the block bitmap. */
    build_internal_journal_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    gdesc = fs_block(2u);
    bitmap = fs_block(3u);
    bitmap[15u / 8u] &= (uint8_t)~(1u << (15u % 8u));
    put32(super + 0x0cu, 73u);
    put16(gdesc + 12u, 73u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    /* A leaf extent beyond the journal file's logical end is corrupt. */
    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    root = inode + 40u;
    put16(root + 2u, 2u);
    put32(root + 24u, 8u);
    put16(root + 28u, 1u);
    put16(root + 30u, 0u);
    put32(root + 32u, 23u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    /* An external extent-index block must itself be allocated. */
    build_internal_journal_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    gdesc = fs_block(2u);
    bitmap = fs_block(3u);
    put32(super + 0x0cu, 73u);
    put16(gdesc + 12u, 73u);
    bitmap[23u / 8u] &= (uint8_t)~(1u << (23u % 8u));
    inode = fs_block(5u) + 7u * 128u;
    put32(inode + 28u, 18u);
    memset(inode + 40u, 0, 60u);
    put16(inode + 40u, UINT16_C(0xf30a));
    put16(inode + 42u, 1u);
    put16(inode + 44u, 4u);
    put16(inode + 46u, 1u);
    put32(inode + 52u, 0u);
    put32(inode + 56u, 23u);
    make_extent_leaf(fs_block(23u), 0u, 8u, 15u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    /* The first-release profile has a hard upper bound on journal work. */
    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    put32(inode + 4u, (HIOS_EXT4_MAX_JOURNAL_BLOCKS + 1u) * FS_BLOCK_SIZE);
    put32(inode + 28u, 70000u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_UNSUPPORTED);
    return 0;
}

static int test_internal_journal_external_extent_and_inode_allocation(void)
{
    hios_block_device_t device = make_device();
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_inode_info_t journal_info;
    uint8_t *inode;
    uint8_t *super;
    uint8_t *group_desc;

    /* A valid journal inode whose depth-1 extent tree lives in block 23. */
    build_internal_journal_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x0cu, 71u);
    group_desc = fs_block(2u);
    put16(group_desc + 12u, 71u);
    fs_block(3u)[23u / 8u] |= (uint8_t)(1u << (23u % 8u));
    inode = fs_block(5u) + 7u * 128u;
    put32(inode + 28u, 18u); /* eight data blocks + one extent-index block */
    memset(inode + 40u, 0, 60u);
    put16(inode + 40u, UINT16_C(0xf30a));
    put16(inode + 42u, 1u);
    put16(inode + 44u, 4u);
    put16(inode + 46u, 1u); /* depth 1 */
    put32(inode + 52u, 0u); /* first logical block */
    put32(inode + 56u, 23u); /* external extent-index block */
    put16(inode + 60u, 0u);
    make_extent_leaf(fs_block(23u), 0u, 8u, 15u);
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_OK);
    CHECK(journal_info.first_physical_block == 15u);
    CHECK(journal_info.file_bytes == 8u * FS_BLOCK_SIZE);

    /* The inode contents exist, but the allocation bitmap marks inode 8 free. */
    build_internal_journal_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x10u, 3u);
    put16(fs_block(2u) + 14u, 3u);
    fs_block(4u)[7u / 8u] &= (uint8_t)~(1u << (7u % 8u));
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    /* External journal references are recognized but never opened here. */
    build_internal_journal_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0xe0u, 0u);
    put32(super + 0xe4u, UINT32_C(0x00010002));
    for (size_t i = 0u; i < 16u; ++i)
        super[0xd0u + i] = (uint8_t)(0x60u + i); /* external journal UUID */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_UNSUPPORTED);
    return 0;
}

static void build_backup_super_journal_image(void)
{
    memset(disk, 0, sizeof(disk));
    uint8_t *super =
        disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super + 0x00u, 64u);
    put32(super + 0x04u, 129u);
    put32(super + 0x08u, 0u);
    put32(super + 0x0cu, 112u);
    put32(super + 0x10u, 62u);
    put32(super + 0x14u, 1u);
    put32(super + 0x18u, 0u);
    put32(super + 0x1cu, 0u);
    put32(super + 0x20u, 64u);
    put32(super + 0x28u, 32u);
    put16(super + 0x38u, UINT16_C(0xef53));
    put16(super + 0x3au, 1u);
    put32(super + 0x4cu, 1u);
    put16(super + 0x58u, 128u);
    put32(super + 0x60u, UINT32_C(0x0042));
    put32(super + 0x64u, UINT32_C(0x0001));
    put32(super + 0x5cu, UINT32_C(0x0004)); /* HAS_JOURNAL */
    put32(super + 0xe0u, 8u); /* internal journal inode */

    uint8_t *gdt = fs_block(2u);
    put32(gdt + 0u, 3u);
    put32(gdt + 4u, 4u);
    put32(gdt + 8u, 5u);
    put16(gdt + 12u, 56u);
    put16(gdt + 14u, 30u);

    put32(gdt + 32u + 0u, 67u);
    put32(gdt + 32u + 4u, 68u);
    put32(gdt + 32u + 8u, 69u);
    put16(gdt + 32u + 12u, 56u);
    put16(gdt + 32u + 14u, 32u);

    uint8_t *bb0 = fs_block(3u);
    uint8_t *bb1 = fs_block(67u);
    memset(bb0, 0xff, FS_BLOCK_SIZE);
    memset(bb1, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 8u; bit < 64u; ++bit) {
        bb0[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));
        bb1[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));
    }

    uint8_t *ib0 = fs_block(4u);
    uint8_t *ib1 = fs_block(68u);
    memset(ib0, 0u, FS_BLOCK_SIZE);
    memset(ib1, 0u, FS_BLOCK_SIZE);
    for (uint32_t bit = 32u; bit < FS_BLOCK_SIZE * 8u; ++bit) {
        ib0[bit / 8u] |= (uint8_t)(1u << (bit % 8u));
        ib1[bit / 8u] |= (uint8_t)(1u << (bit % 8u));
    }
    ib0[1u / 8u] |= (uint8_t)(1u << (1u % 8u)); /* inode 2 */
    ib0[7u / 8u] |= (uint8_t)(1u << (7u % 8u)); /* inode 8 */

    uint8_t *journal_inode = fs_block(5u) + 7u * 128u;
    make_inode(journal_inode, UINT16_C(0x81a0), 8u * FS_BLOCK_SIZE, 8u);
    put16(journal_inode + 26u, 1u);
    put32(journal_inode + 28u, 16u);
    make_extent_leaf(journal_inode + 40u, 0u, 8u, 65u);
}

static int test_journal_rejects_primary_backup_and_reserved_metadata(void)
{
    hios_block_device_t device = make_device();
    uint8_t journal_super[HIOS_JBD2_SUPERBLOCK_BYTES];
    hios_ext4_journal_inode_info_t journal_info;
    uint8_t *super;
    uint8_t *inode;

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    make_extent_leaf(inode + 40u, 0u, 8u, 1u); /* primary superblock */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    build_internal_journal_image();
    inode = fs_block(5u) + 7u * 128u;
    make_extent_leaf(inode + 40u, 0u, 8u, 2u); /* primary GDT */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);

    build_internal_journal_image();
    super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put16(super + 0xceu, 1u); /* reserved GDT blocks are not in the profile */
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_UNSUPPORTED);

    build_backup_super_journal_image();
    CHECK(hios_ext4_journal_read_superblock(
          &device, PARTITION_START, PARTITION_BLOCK_COUNT,
          journal_super, sizeof(journal_super), workspace, sizeof(workspace),
          &journal_info) == HIOS_EXT4_CORRUPT_METADATA);
    return 0;
}

static int test_rejects_bad_inode_and_bounds(void)
{
    hios_block_device_t device = make_device();
    hios_ext4_volume_t volume;
    char output[16];
    size_t bytes_read = 0u;

    build_image();
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT4_OK);
    CHECK(hios_ext4_inode_read(&volume, 0u, workspace, sizeof(workspace),
                               &(hios_ext4_inode_t){0}) == HIOS_EXT4_OUT_OF_RANGE);
    CHECK(hios_ext4_read(&volume, 3u, 8u, output, 8u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_OUT_OF_RANGE);
    CHECK(hios_ext4_read(&volume, 2u, 0u, output, 1u, &bytes_read,
                         workspace, sizeof(workspace)) == HIOS_EXT4_NOT_REGULAR);
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, FS_BLOCK_SIZE, &volume) ==
          HIOS_EXT4_BUFFER_TOO_SMALL);
    return 0;
}

static uint32_t replay_get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t replay_get_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
typedef struct {
    uint32_t writes, flushes, fail_write_at, fail_flush_at, partial_write_at;
} replay_test_io_t;
static int replay_test_write_fs_block(
    void *context,uint32_t block,const void *bytes,size_t length)
{
    replay_test_io_t *io=context;
    if(io==NULL||bytes==NULL||block>=FS_BLOCK_COUNT||length!=FS_BLOCK_SIZE)
        return -1;
    ++io->writes;
    if(io->fail_write_at==io->writes)return -1;
    if(io->partial_write_at==io->writes){
        memcpy(fs_block(block),bytes,length/2u);
        return -1;
    }
    memcpy(fs_block(block),bytes,length);
    return 0;
}
static int replay_test_flush(void *context)
{
    replay_test_io_t *io=context;
    if(io==NULL)return -1;
    ++io->flushes;
    return io->fail_flush_at==io->flushes?-1:0;
}
static int replay_open_reader(hios_block_device_t *device,hios_ext4_journal_reader_t *reader)
{
    return hios_ext4_journal_reader_open(
        device,PARTITION_START,PARTITION_BLOCK_COUNT,
        replay_journal_super,sizeof(replay_journal_super),replay_journal_io_workspace,
        sizeof(replay_journal_io_workspace),reader)==HIOS_EXT4_OK?0:-1;
}
static int replay_capture_store(
    hios_vfs_recovery_store_t *store,hios_block_device_t *device,
    hios_ext4_journal_reader_t *reader,hios_vfs_recovery_binding_t *binding,
    uint64_t mount_generation)
{
    if(replay_open_reader(device,reader)!=0)return -1;
    memset(store,0,sizeof(*store));
    if(hios_vfs_recovery_store_init(store,sizeof(*store))!=HIOS_VFS_RECOVERY_STORE_OK)
        return -1;
    binding->volume_id=UINT64_C(0x1005);
    binding->volume_generation=1u;
    binding->partition_start_lba=PARTITION_START;
    binding->partition_block_count=PARTITION_BLOCK_COUNT;
    binding->mount_generation=mount_generation;
    binding->reserved=0u;
    hios_ext4_recovery_snapshot_t summary;
    return hios_vfs_recovery_capture_from_reader(
        store,sizeof(*store),binding,reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,
        replay_snapshot_entries,4u,&summary)==HIOS_VFS_RECOVERY_STORE_OK?0:-1;
}
static int test_recovery_rejects_device_and_reader_workspace_aliases(void)
{
    build_internal_journal_image();
    uint8_t *super=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+1024u;
    put32(super+0x60u,UINT32_C(0x0046));
    union {
        hios_block_device_t device;
        uint8_t bytes[FS_BLOCK_SIZE * 2u];
    } alias;
    memset(&alias,0,sizeof(alias));
    alias.device=make_device();
    const hios_block_device_t saved_device=alias.device;

    hios_ext4_journal_reader_t reader;
    hios_vfs_recovery_store_t store;
    hios_vfs_recovery_binding_t binding;
    replay_test_io_t io;
    memset(&io,0,sizeof(io));
    CHECK(replay_capture_store(&store,&alias.device,&reader,&binding,5u)==0);
    uint8_t saved_reader_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
    CHECK(reader.workspace_bytes==sizeof(saved_reader_workspace));
    memcpy(saved_reader_workspace,reader.workspace,sizeof(saved_reader_workspace));

    hios_vfs_recovery_replay_result_t *result_alias=
        (hios_vfs_recovery_replay_result_t *)(void *)&alias.device;
    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,
        replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,result_alias)==
        HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
    CHECK(memcmp(&alias.device,&saved_device,sizeof(saved_device))==0);
    CHECK(io.writes==0u&&io.flushes==0u);

    hios_vfs_recovery_replay_result_t result;
    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        (void *)&alias.device,sizeof(alias.bytes),replay_plan,4u,
        replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
    CHECK(memcmp(&alias.device,&saved_device,sizeof(saved_device))==0);

    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,
        replay_snapshot_entries,4u,
        (void *)&alias.device,sizeof(alias.device),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
    CHECK(memcmp(&alias.device,&saved_device,sizeof(saved_device))==0);

    hios_ext4_recovery_snapshot_t snapshot;
    CHECK(hios_ext4_journal_reader_build_recovery_snapshot(
        &reader,7u,(void *)&alias.device,sizeof(alias.bytes),
        NULL,0u,replay_snapshot_entries,4u,&snapshot)==
        HIOS_EXT4_BAD_ARGUMENT);
    CHECK(memcmp(&alias.device,&saved_device,sizeof(saved_device))==0);

    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),
        (hios_jbd2_plan_entry_t *)(void *)&alias.device,4u,
        replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
    CHECK(memcmp(&alias.device,&saved_device,sizeof(saved_device))==0);

    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,
        (hios_jbd2_plan_entry_t *)reader.workspace,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
    CHECK(memcmp(reader.workspace,saved_reader_workspace,
                 sizeof(saved_reader_workspace))==0);

    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),
        replay_plan,4u,(hios_jbd2_plan_entry_t *)reader.workspace,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT);
    CHECK(memcmp(reader.workspace,saved_reader_workspace,
                 sizeof(saved_reader_workspace))==0);
    CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(io.writes==0u&&io.flushes==0u);
    return 0;
}

static int test_replay_retries_partial_home_write(void)
{
    build_internal_journal_image();
    uint8_t *super=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+1024u;
    put32(super+0x60u,UINT32_C(0x0046)); /* FILETYPE|EXTENTS|RECOVER */
    hios_block_device_t device=make_device();
    hios_ext4_journal_reader_t reader;
    hios_vfs_recovery_store_t store;
    hios_vfs_recovery_binding_t binding;
    replay_test_io_t io;
    memset(&io,0,sizeof(io));
    CHECK(replay_capture_store(&store,&device,&reader,&binding,3u)==0);
    CHECK(reader.volume.recovery_required==1u);
    CHECK(hios_ext4_mount_clean_journal(
        &device, PARTITION_START, PARTITION_BLOCK_COUNT,
        clean_mount_workspace, sizeof(clean_mount_workspace),
        clean_mount_journal_super, sizeof(clean_mount_journal_super),
        &clean_mount_reader, &clean_mount_volume) == HIOS_EXT4_NEEDS_RECOVERY);
    uint8_t expected[FS_BLOCK_SIZE];
    memcpy(expected,fs_block(18u),sizeof(expected));

    io.partial_write_at=1u;
    hios_vfs_recovery_replay_result_t result;
    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR);
    CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
          HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(memcmp(fs_block(9u),expected,FS_BLOCK_SIZE/2u)==0);
    CHECK(memcmp(fs_block(9u)+FS_BLOCK_SIZE/2u,
                 expected+FS_BLOCK_SIZE/2u,FS_BLOCK_SIZE/2u)!=0);

    io.partial_write_at=0u;io.writes=0u;io.flushes=0u;
    CHECK(hios_vfs_recovery_replay_from_store(
        &store,sizeof(store),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(result.data_blocks_replayed==1u);
    CHECK(result.transactions_replayed==1u);
    CHECK(result.ext4_recovery_flag_cleared==1u);
    CHECK(io.writes==3u&&io.flushes==3u);
    CHECK(memcmp(fs_block(9u),expected,FS_BLOCK_SIZE)==0);
    CHECK((replay_get_le32(super+0x60u)&UINT32_C(0x0004))==0u);
    CHECK(replay_get_be32(fs_block(15u)+0x1cu)==0u);
    CHECK(hios_vfs_recovery_store_validate(&store,sizeof(store))==
          HIOS_VFS_RECOVERY_STORE_RETIRED);

    /* Only the clean, empty journal can be mounted after replay. */
    CHECK(hios_ext4_mount_clean_journal(
        &device, PARTITION_START, PARTITION_BLOCK_COUNT,
        clean_mount_workspace, sizeof(clean_mount_workspace),
        clean_mount_journal_super, sizeof(clean_mount_journal_super),
        &clean_mount_reader, &clean_mount_volume) == HIOS_EXT4_OK);
    CHECK(clean_mount_volume.feature_compat == UINT32_C(0x0004));
    CHECK(clean_mount_volume.recovery_required == 0u);
    hios_vfs_ext4_backend_t backend;
    CHECK(hios_vfs_ext4_backend_init(
        &backend, &clean_mount_volume, clean_mount_workspace,
        sizeof(clean_mount_workspace)) == HIOS_VFS_OK);
    CHECK(hios_ext4_mount(
        &device, PARTITION_START, PARTITION_BLOCK_COUNT,
        clean_mount_workspace, sizeof(clean_mount_workspace),
        &(hios_ext4_volume_t){0}) == HIOS_EXT4_UNSUPPORTED);
    return 0;
}
static int test_restart_after_jbd2_empty_checkpoint(void)
{
    build_internal_journal_image();
    uint8_t *super=disk+(size_t)PARTITION_START*DEVICE_BLOCK_SIZE+1024u;
    put32(super+0x60u,UINT32_C(0x0046));
    hios_block_device_t device=make_device();
    hios_ext4_journal_reader_t reader;
    hios_vfs_recovery_store_t first,second;
    hios_vfs_recovery_binding_t binding;
    replay_test_io_t io;
    memset(&io,0,sizeof(io));
    CHECK(replay_capture_store(&first,&device,&reader,&binding,3u)==0);
    io.fail_write_at=3u; /* JBD2 empty checkpoint durable; ext4 RECOVER clear fails. */
    hios_vfs_recovery_replay_result_t result;
    CHECK(hios_vfs_recovery_replay_from_store(
        &first,sizeof(first),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR);
    CHECK(replay_get_be32(fs_block(15u)+0x1cu)==0u);
    CHECK((replay_get_le32(super+0x60u)&UINT32_C(0x0004))!=0u);
    CHECK(hios_vfs_recovery_store_clear(&first,sizeof(first))==
          HIOS_VFS_RECOVERY_STORE_OK);

    /* Simulate a restarted VFS service with a new mount/service generation. */
    memset(&io,0,sizeof(io));
    CHECK(replay_capture_store(&second,&device,&reader,&binding,4u)==0);
    CHECK(hios_vfs_recovery_replay_from_store(
        &second,sizeof(second),&binding,&reader,7u,
        replay_scan_workspace,sizeof(replay_scan_workspace),replay_plan,4u,replay_snapshot_entries,4u,
        replay_replay_io_workspace,sizeof(replay_replay_io_workspace),
        replay_test_write_fs_block,replay_test_flush,&io,&result)==
        HIOS_VFS_RECOVERY_STORE_OK);
    CHECK(result.journal_was_empty==1u);
    CHECK(result.data_blocks_replayed==0u);
    CHECK(result.ext4_recovery_flag_cleared==1u);
    CHECK(io.writes==1u&&io.flushes==2u);
    CHECK((replay_get_le32(super+0x60u)&UINT32_C(0x0004))==0u);
    CHECK(memcmp(fs_block(9u),fs_block(18u),FS_BLOCK_SIZE)==0);
    return 0;
}

int main(void)
{
    if (test_mount_and_read_small_file() != 0 ||
        test_sparse_extents() != 0 ||
        test_external_extent_tree() != 0 ||
        test_rejects_bad_extent_metadata() != 0 ||
        test_ordinary_inode_and_extent_allocation_enforced() != 0 ||
        test_linear_directory_iteration_and_lookup() != 0 ||
        test_rejects_malformed_directory_entries() != 0 ||
        test_group_bitmap_audit() != 0 ||
        test_rejects_bitmap_count_and_padding_mismatch() != 0 ||
        test_rejects_bad_group_descriptor_locations() != 0 ||
        test_multi_group_descriptor_bitmap_and_inode_audit() != 0 ||
        test_large_group_descriptor_table_crosses_block() != 0 ||
        test_rejects_unbounded_group_count() != 0 ||
        test_internal_journal_inode_to_jbd2_superblock() != 0 ||
        test_internal_journal_reader_and_jbd2_scanner_integration() != 0 ||
        test_recovery_snapshot_reparses_jbd2_superblock() != 0 ||
        test_recovery_snapshot_rejects_incomplete_tail() != 0 ||
        test_internal_journal_data_target_allocation_policy() != 0 ||
        test_internal_journal_inode_validation_fail_closed() != 0 ||
        test_internal_journal_external_extent_and_inode_allocation() != 0 ||
        test_internal_journal_full_extent_map_rejections() != 0 ||
        test_journal_rejects_primary_backup_and_reserved_metadata() != 0 ||
        test_rejects_bad_inode_and_bounds() != 0 ||
        test_recovery_rejects_device_and_reader_workspace_aliases() != 0 ||
        test_replay_retries_partial_home_write() != 0 ||
        test_restart_after_jbd2_empty_checkpoint() != 0)
        return 1;

    printf("HIOS_EXT4_READONLY_TEST_PASS checks=%u\n", checks);
    return 0;
}
