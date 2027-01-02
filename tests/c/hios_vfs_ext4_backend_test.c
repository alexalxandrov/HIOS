/* HIOS ext4 VFS adapter integration tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs_ext4_backend.h"
#include "hios_block_cache.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DEVICE_BLOCK_SIZE 512u
#define DEVICE_BLOCK_COUNT 256u
#define PARTITION_START 8u
#define PARTITION_BLOCK_COUNT 192u
#define FS_BLOCK_SIZE 1024u
#define FS_BLOCK_COUNT 96u

static uint8_t disk[DEVICE_BLOCK_SIZE * DEVICE_BLOCK_COUNT];
static uint8_t fs_workspace[HIOS_EXT4_WORKSPACE_BYTES(FS_BLOCK_SIZE)];
static hios_vfs_namespace_t namespace_storage;
static hios_vfs_ext4_backend_t backend_context;
static hios_block_cache_t block_cache;
static hios_block_cache_entry_t cache_entries[8];
static uint8_t cache_storage[8u * DEVICE_BLOCK_SIZE];
static unsigned provider_reads;
static unsigned checks;

#define CHECK(expression) do { \
    ++checks; \
    if (!(expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\\n", __FILE__, __LINE__, #expression); \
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
    ++provider_reads;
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

static uint8_t *fs_block(uint32_t number)
{
    return disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE +
        (size_t)number * FS_BLOCK_SIZE;
}

static void make_inode(uint8_t *inode, uint16_t mode, uint32_t size)
{
    put16(inode, mode);
    put32(inode + 4u, size);
    put32(inode + 32u, UINT32_C(0x00080000));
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

    /* Group 0 descriptor: initialized bitmaps and one-block inode table. */
    uint8_t *group_desc = fs_block(2u);
    put32(group_desc + 0u, 3u);
    put32(group_desc + 4u, 4u);
    put32(group_desc + 8u, 5u);
    put16(group_desc + 12u, 80u);
    put16(group_desc + 14u, 3u);
    put16(group_desc + 16u, 1u);
    uint8_t *block_bitmap = fs_block(3u);
    memset(block_bitmap, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 15u; bit < 95u; ++bit)
        block_bitmap[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));
    uint8_t *inode_bitmap = fs_block(4u);
    memset(inode_bitmap, 0xff, FS_BLOCK_SIZE);
    for (uint32_t bit = 5u; bit < 8u; ++bit)
        inode_bitmap[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));

    uint8_t *table = fs_block(5u);
    uint8_t *root = table + 128u;
    make_inode(root, UINT16_C(0x41ed), FS_BLOCK_SIZE);
    make_extent_leaf(root + 40u, 0u, 1u, 7u);

    uint8_t *file = table + 256u;
    make_inode(file, UINT16_C(0x81a4), 12u);
    make_extent_leaf(file + 40u, 0u, 1u, 8u);
    memcpy(fs_block(8u), "hello world!", 12u);

    uint8_t *dir = fs_block(7u);
    put32(dir, 2u); put16(dir + 4u, 12u); dir[6] = 1u; dir[7] = 2u;
    memcpy(dir + 8u, ".", 1u);
    put32(dir + 12u, 2u); put16(dir + 16u, 12u); dir[18] = 2u; dir[19] = 2u;
    memcpy(dir + 20u, "..", 2u);
    put32(dir + 24u, 3u); put16(dir + 28u, 1000u); dir[30] = 9u; dir[31] = 1u;
    memcpy(dir + 32u, "hello.txt", 9u);
}

static int test_vfs_namespace_ext4_backend(void)
{
    hios_block_device_t backing = make_device();
    hios_block_device_t device;
    hios_ext4_volume_t volume;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_file_t file = 0u;
    hios_vfs_dir_t directory = 0u;
    hios_vfs_node_t node;
    hios_vfs_dirent_t entry;
    char contents[16] = {0};
    size_t bytes_read = 0u;

    build_image();

    /* The backend output cannot overwrite the Block descriptor it borrows. */
    {
        union {
            hios_block_device_t device;
            hios_vfs_ext4_backend_t backend;
        } alias_storage;
        alias_storage.device = make_device();
        hios_ext4_volume_t alias_volume;
        CHECK(hios_ext4_mount(&alias_storage.device, PARTITION_START,
              PARTITION_BLOCK_COUNT, fs_workspace, sizeof(fs_workspace),
              &alias_volume) == HIOS_EXT4_OK);
        const hios_block_device_t device_before = alias_storage.device;
        CHECK(hios_vfs_ext4_backend_init(&alias_storage.backend,
              &alias_volume, fs_workspace, sizeof(fs_workspace)) ==
              HIOS_VFS_BAD_ARGUMENT);
        CHECK(memcmp(&alias_storage.device, &device_before,
              sizeof(device_before)) == 0);
        puts("HIOS_VFS_EXT4_BACKEND_DEVICE_ALIAS_PASS rejected=1 descriptor_unchanged=1");
    }

    provider_reads = 0u;
    CHECK(hios_block_cache_init(&block_cache, &backing, 1u,
          cache_entries, 8u, cache_storage, sizeof(cache_storage)) == 0);
    CHECK(hios_block_cache_make_device(&block_cache, &device) == 0);
    CHECK(hios_ext4_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          fs_workspace, sizeof(fs_workspace), &volume) ==
          HIOS_EXT4_OK);
    CHECK(hios_vfs_ext4_backend_init(&backend_context, &volume,
          fs_workspace, sizeof(fs_workspace)) == HIOS_VFS_OK);
    hios_vfs_namespace_init(&namespace_storage);
    CHECK(hios_vfs_namespace_mount(&namespace_storage, "/", 1u,
          hios_vfs_ext4_backend(), &backend_context, &mount_id) == HIOS_VFS_OK);

    CHECK(hios_vfs_namespace_stat(&namespace_storage, "/", 1u, &node) ==
          HIOS_VFS_OK);
    CHECK(node.type == HIOS_VFS_NODE_DIRECTORY && node.size == FS_BLOCK_SIZE);
    const uint64_t provider_reads_after_first_root_stat = block_cache.provider_reads;
    CHECK(hios_vfs_namespace_stat(&namespace_storage, "/", 1u, &node) ==
          HIOS_VFS_OK);
    CHECK(block_cache.provider_reads == provider_reads_after_first_root_stat);
    CHECK(block_cache.hits > 0u && provider_reads == block_cache.provider_reads);
    CHECK(hios_vfs_namespace_stat(&namespace_storage, "/hello.txt", 10u, &node) ==
          HIOS_VFS_OK);
    CHECK(node.type == HIOS_VFS_NODE_REGULAR && node.size == 12u);
    CHECK(hios_vfs_namespace_stat(&namespace_storage, "/missing", 8u, &node) ==
          HIOS_VFS_NOT_FOUND);
    CHECK(hios_vfs_namespace_open(&namespace_storage, "/hello.txt", 10u,
          &file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_read(&namespace_storage, file, 0u,
          contents, sizeof(contents), &bytes_read) == HIOS_VFS_OK);
    CHECK(bytes_read == 12u && memcmp(contents, "hello world!", 12u) == 0);
    CHECK(hios_vfs_namespace_read(&namespace_storage, file, 12u,
          contents, sizeof(contents), &bytes_read) == HIOS_VFS_OK);
    CHECK(bytes_read == 0u);
    CHECK(hios_vfs_namespace_opendir(&namespace_storage, "/", 1u,
          &directory) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_readdir(&namespace_storage, directory, &entry) ==
          HIOS_VFS_OK);
    CHECK(entry.type == HIOS_VFS_NODE_DIRECTORY &&
          entry.name_length == 1u && entry.name[0] == '.');
    CHECK(hios_vfs_namespace_readdir(&namespace_storage, directory, &entry) ==
          HIOS_VFS_OK);
    CHECK(entry.name_length == 2u && memcmp(entry.name, "..", 2u) == 0);
    CHECK(hios_vfs_namespace_readdir(&namespace_storage, directory, &entry) ==
          HIOS_VFS_OK);
    CHECK(entry.name_length == 9u && memcmp(entry.name, "hello.txt", 9u) == 0);
    CHECK(hios_vfs_namespace_readdir(&namespace_storage, directory, &entry) ==
          HIOS_VFS_END_OF_DIRECTORY);
    CHECK(hios_vfs_namespace_unmount(&namespace_storage, mount_id) ==
          HIOS_VFS_BUSY);
    CHECK(hios_vfs_namespace_closedir(&namespace_storage, directory) ==
          HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_close(&namespace_storage, file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace_storage, mount_id) ==
          HIOS_VFS_OK);
    CHECK(hios_block_cache_invalidate_all(&block_cache) == HIOS_BLOCK_OK);
    CHECK(hios_block_cache_shutdown(&block_cache) == HIOS_BLOCK_OK);
    return 0;
}

int main(void)
{
    if (test_vfs_namespace_ext4_backend() != 0) return 1;
    printf("HIOS_VFS_EXT4_BACKEND_TEST_PASS checks=%u\n", checks);
    return 0;
}
