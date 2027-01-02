/* HIOS ext2 read-only regression tests. SPDX-License-Identifier: MIT. */
#include "hios_ext2.h"
#include <stdio.h>
#include <string.h>

#define DEVICE_BLOCK_SIZE 512u
#define DEVICE_BLOCK_COUNT 512u
#define PARTITION_START 8u
#define PARTITION_BLOCK_COUNT 280u
#define FS_BLOCK_SIZE 1024u
#define FS_BLOCK_COUNT 127u

static uint8_t disk[DEVICE_BLOCK_SIZE * DEVICE_BLOCK_COUNT];
static uint8_t workspace[HIOS_EXT2_MAX_BLOCK_SIZE * 2u];
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; } } while (0)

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
    uint8_t *storage = (uint8_t *)context;
    if (lba >= DEVICE_BLOCK_COUNT || count > DEVICE_BLOCK_COUNT - lba ||
        bytes != (size_t)count * DEVICE_BLOCK_SIZE) return -1;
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
static void set_dir_entry(uint8_t *entry, uint32_t inode, uint16_t record_length,
                          uint8_t name_length, uint8_t type, const char *name)
{
    put32(entry, inode); put16(entry + 4u, record_length);
    entry[6] = name_length; entry[7] = type;
    memcpy(entry + 8u, name, name_length);
}
static void bitmap_set(uint8_t *bitmap, uint32_t bit)
{
    bitmap[bit / 8u] |= (uint8_t)(1u << (bit % 8u));
}
static void build_image(void)
{
    memset(disk, 0, sizeof(disk));
    uint8_t *super = disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u;
    put32(super, 32u);                    /* inodes_count */
    put32(super + 4u, FS_BLOCK_COUNT);    /* blocks_count */
    put32(super + 20u, 1u);               /* first_data_block */
    put32(super + 24u, 0u);               /* 1 KiB blocks */
    put32(super + 32u, 63u);              /* blocks_per_group */
    put32(super + 40u, 16u);              /* inodes_per_group */
    put16(super + 56u, 0xef53u);          /* ext2 magic */
    put16(super + 58u, 1u);               /* clean state */
    put32(super + 76u, 1u);               /* dynamic revision */
    put32(super + 84u, 11u);              /* first non-reserved inode */
    put16(super + 88u, 128u);             /* inode size */
    put32(super + 96u, 0x2u);             /* directory file type */
    put32(super + 100u, 0x3u);            /* SPARSE_SUPER | LARGE_FILE */

    uint8_t *group = fs_block(2u);
    put32(group, 3u);                     /* group 0 block bitmap */
    put32(group + 4u, 4u);                /* group 0 inode bitmap */
    put32(group + 8u, 5u);                /* group 0 inode table */

    uint8_t *block_bitmap = fs_block(3u);
    for (uint32_t block = 1u; block <= 10u; ++block)
        bitmap_set(block_bitmap, block - 1u);
    uint8_t *inode_bitmap = fs_block(4u);
    for (uint32_t inode = 1u; inode <= 5u; ++inode)
        bitmap_set(inode_bitmap, inode - 1u);

    /* Group 1 has the SPARSE_SUPER backup at blocks 64-65. */
    uint8_t *group1 = fs_block(2u) + 32u;
    put32(group1, 66u);
    put32(group1 + 4u, 67u);
    put32(group1 + 8u, 68u);
    for (uint32_t bit = 2u; bit <= 5u; ++bit)
        bitmap_set(fs_block(66u), bit);

    uint8_t *inode_table = fs_block(5u);
    uint8_t *root = inode_table + 128u;   /* inode 2 */
    put16(root, 0x41edu); put32(root + 4u, FS_BLOCK_SIZE);
    put32(root + 40u, 7u);                /* directory data */

    uint8_t *regular = inode_table + 256u; /* inode 3 */
    put16(regular, 0x81a4u); put32(regular + 4u, 12u);
    put32(regular + 40u, 8u);

    uint8_t *large_sparse = inode_table + 384u; /* inode 4 */
    put16(large_sparse, 0x81a4u);
    put32(large_sparse + 4u, 0x40000000u);
    put32(large_sparse + 108u, 1u);       /* 5 GiB total size */

    uint8_t *indirect_file = inode_table + 512u; /* inode 5 */
    put16(indirect_file, 0x81a4u);
    put32(indirect_file + 4u, 13u * FS_BLOCK_SIZE);
    put32(indirect_file + 40u + 12u * 4u, 9u); /* single indirect block */

    set_dir_entry(fs_block(7u), 2u, 12u, 1u, 2u, ".");
    set_dir_entry(fs_block(7u) + 12u, 2u, 12u, 2u, 2u, "..");
    set_dir_entry(fs_block(7u) + 24u, 3u, 1000u, 9u, 1u, "hello.txt");
    memcpy(fs_block(8u), "hello world!", 12u);
    put32(fs_block(9u), 10u);             /* inode 5 logical block 12 */
    memcpy(fs_block(10u), "tail", 4u);
}

int main(void)
{
    hios_block_device_t device = make_device();
    hios_ext2_volume_t volume;
    hios_ext2_inode_t inode;
    char output[16] = {0};
    uint32_t found = 0;

    build_image();
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
    CHECK(volume.block_size == FS_BLOCK_SIZE);
    CHECK(volume.filesystem_block_count == FS_BLOCK_COUNT);
    CHECK(volume.group_count == 2u && volume.root_inode == HIOS_EXT2_ROOT_INODE);

    /* Caller output/workspace overlap must fail before scratch/output mutation. */
    {
        hios_ext2_inode_t *overlap_inode = (hios_ext2_inode_t *)(void *)workspace;
        uint32_t *overlap_result = (uint32_t *)(void *)workspace;
        CHECK(hios_ext2_inode_read(&volume, 3u, workspace, sizeof(workspace),
                                   overlap_inode) == HIOS_EXT2_BAD_ARGUMENT);
        CHECK(hios_ext2_read(&volume, 3u, 0u, workspace, 12u,
                             workspace, sizeof(workspace)) == HIOS_EXT2_BAD_ARGUMENT);
        CHECK(hios_ext2_lookup(&volume, 2u, "hello.txt", 9u, workspace,
                               sizeof(workspace), overlap_result) == HIOS_EXT2_BAD_ARGUMENT);
        CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                              workspace, sizeof(workspace),
                              (hios_ext2_volume_t *)(void *)workspace) == HIOS_EXT2_BAD_ARGUMENT);
    }

    /* Public operations must revalidate even a caller-mutated volume descriptor. */
    {
        hios_ext2_volume_t forged = volume;
        forged.block_size = 0u;
        CHECK(hios_ext2_inode_read(&forged, 3u, workspace,
                                   sizeof(workspace), &inode) == HIOS_EXT2_UNSUPPORTED);
        forged = volume;
        forged.feature_incompat |= 0x40u;
        CHECK(hios_ext2_read(&forged, 3u, 0u, output, 1u,
                             workspace, sizeof(workspace)) == HIOS_EXT2_UNSUPPORTED);
    }

    CHECK(hios_ext2_inode_read(&volume, 3u, workspace, sizeof(workspace),
                               &inode) == HIOS_EXT2_OK);
    CHECK(inode.size == 12u && (inode.mode & 0xf000u) == 0x8000u);
    CHECK(hios_ext2_read(&volume, 3u, 0u, output, 12u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_OK);
    CHECK(memcmp(output, "hello world!", 12u) == 0);
    CHECK(hios_ext2_lookup(&volume, 2u, "hello.txt", 9u,
                           workspace, sizeof(workspace), &found) == HIOS_EXT2_OK);
    CHECK(found == 3u);
    CHECK(hios_ext2_lookup(&volume, 2u, "missing", 7u,
                           workspace, sizeof(workspace), &found) == HIOS_EXT2_NOT_FOUND);
    CHECK(hios_ext2_read(&volume, 3u, 12u, output, 1u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_OUT_OF_RANGE);
    CHECK(hios_ext2_read(&volume, 2u, 0u, output, 1u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_NOT_REGULAR);

    /* A large sparse regular file can be read above the 4 GiB boundary. */
    CHECK(hios_ext2_inode_read(&volume, 4u, workspace, sizeof(workspace),
                               &inode) == HIOS_EXT2_OK);
    CHECK(inode.size == 0x140000000ULL);
    memset(output, 0xa5, sizeof(output));
    CHECK(hios_ext2_read(&volume, 4u, 0x100000000ULL, output, 4u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_OK);
    CHECK(output[0] == 0u && output[1] == 0u && output[2] == 0u && output[3] == 0u);

    /* The first single-indirect block is resolved through the bounded scratch buffer. */
    CHECK(hios_ext2_read(&volume, 5u, 12u * FS_BLOCK_SIZE, output, 4u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_OK);
    CHECK(memcmp(output, "tail", 4u) == 0);

    build_image();
    put16(fs_block(7u) + 4u, 4u); /* invalid directory record length */
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
    CHECK(hios_ext2_lookup(&volume, 2u, "hello.txt", 9u,
                           workspace, sizeof(workspace), &found) == HIOS_EXT2_CORRUPT_METADATA);

    build_image();
    put16(fs_block(5u) + 128u, 0x81a4u); /* root inode is not a directory */
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_BAD_SUPERBLOCK);

    build_image();
    put32(disk + (size_t)PARTITION_START * DEVICE_BLOCK_SIZE + 1024u + 96u, 0x42u);
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_UNSUPPORTED);

    build_image();
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
    put32(fs_block(5u) + 128u + 40u, 0x1000u);
    CHECK(hios_ext2_lookup(&volume, 2u, "hello.txt", 9u,
                           workspace, sizeof(workspace), &found) == HIOS_EXT2_CORRUPT_METADATA);

    build_image();
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
    put32(fs_block(5u) + 256u + 40u, 99u);
    CHECK(hios_ext2_read(&volume, 3u, 0u, output, 4u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_CORRUPT_METADATA);

    /* Unallocated inodes must not be exposed through ordinary reads. */
    build_image();
    fs_block(4u)[0] &= (uint8_t)~(1u << 2u); /* inode 3 is free */
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
    CHECK(hios_ext2_inode_read(&volume, 3u, workspace, sizeof(workspace),
                               &inode) == HIOS_EXT2_CORRUPT_METADATA);
    CHECK(hios_ext2_read(&volume, 3u, 0u, output, 4u,
                         workspace, sizeof(workspace)) == HIOS_EXT2_CORRUPT_METADATA);

    /* Ordinary data pointers cannot expose reserved or unallocated blocks. */
    {
        const uint32_t forbidden[] = {1u, 2u, 3u, 4u, 5u, 6u, 11u, 64u, 65u, 71u};
        for (size_t i = 0u; i < sizeof(forbidden) / sizeof(forbidden[0]); ++i) {
            build_image();
            put32(fs_block(5u) + 256u + 40u, forbidden[i]);
            CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                                  workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
            CHECK(hios_ext2_read(&volume, 3u, 0u, output, 4u,
                                 workspace, sizeof(workspace)) ==
                  HIOS_EXT2_CORRUPT_METADATA);
        }
    }

    /* The inode-table extent may not alias superblock, GDT or bitmaps. */
    {
        const uint32_t bad_tables[] = {1u, 2u, 3u, 4u};
        for (size_t i = 0u; i < sizeof(bad_tables) / sizeof(bad_tables[0]); ++i) {
            build_image();
            put32(fs_block(2u) + 8u, bad_tables[i]);
            CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                                  workspace, sizeof(workspace), &volume) !=
                  HIOS_EXT2_OK);
        }
    }

    /* Both the indirect node and the final indirect data block are validated. */
    {
        const uint32_t bad_indirect[] = {3u, 11u, 64u, 65u};
        for (size_t i = 0u; i < sizeof(bad_indirect) / sizeof(bad_indirect[0]); ++i) {
            build_image();
            put32(fs_block(5u) + 512u + 40u + 12u * 4u, bad_indirect[i]);
            CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                                  workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
            CHECK(hios_ext2_read(&volume, 5u, 12u * FS_BLOCK_SIZE,
                                 output, 4u, workspace, sizeof(workspace)) ==
                  HIOS_EXT2_CORRUPT_METADATA);
        }
        build_image();
        put32(fs_block(9u), 11u); /* valid indirect block points at free block */
        CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                              workspace, sizeof(workspace), &volume) == HIOS_EXT2_OK);
        CHECK(hios_ext2_read(&volume, 5u, 12u * FS_BLOCK_SIZE,
                             output, 4u, workspace, sizeof(workspace)) ==
              HIOS_EXT2_CORRUPT_METADATA);
    }

    /* Online-resize reserved GDT blocks are not in this parser profile. */
    build_image();
    put32(fs_block(1u) + 1024u + 92u, 0x10u);
    CHECK(hios_ext2_mount(&device, PARTITION_START, PARTITION_BLOCK_COUNT,
                          workspace, sizeof(workspace), &volume) ==
          HIOS_EXT2_UNSUPPORTED);

    puts("HIOS_EXT2_TEST_PASS");
    printf("HIOS_EXT2_TEST_CHECKS=%u\n", checks);
    return 0;
}
