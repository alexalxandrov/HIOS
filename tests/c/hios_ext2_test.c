/*
 * Deterministic host tests for the HIOS ext2 read-only parser.
 * SPDX-License-Identifier: MIT
 */
#include "hios_block.h"
#include "hios_ext2.h"

#include <stdio.h>
#include <string.h>

#define SECTOR_SIZE 512u
#define FS_BLOCK_SIZE 1024u
#define FS_BLOCK_COUNT 64u
#define IMAGE_SIZE (SECTOR_SIZE * FS_BLOCK_SIZE * 0u + FS_BLOCK_SIZE * FS_BLOCK_COUNT)
#define WORKSPACE_SIZE HIOS_EXT2_WORKSPACE_SIZE
#define TEST_FILE_INODE 12u
#define TEST_FILE_SIZE (UINT64_C(0x100000000) + 10u)

#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); ++failures; \
} } while (0)

static unsigned checks;
static unsigned failures;
static uint8_t image[IMAGE_SIZE];
static uint8_t workspace[WORKSPACE_SIZE];
static uint8_t image_4k[FS_BLOCK_SIZE * 4u * FS_BLOCK_COUNT];
static uint8_t workspace_4k[WORKSPACE_SIZE];

static void put_le16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static void put_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint8_t *fs_block(uint32_t block)
{
    return image + (size_t)block * FS_BLOCK_SIZE;
}

static void set_bitmap_bit(uint8_t *bitmap, uint32_t bit)
{
    bitmap[bit >> 3] |= (uint8_t)(1u << (bit & 7u));
}

static uint8_t *inode_record(uint32_t inode_number)
{
    const uint32_t index = inode_number - 1u;
    const uint32_t table_block = 5u + (index * 128u) / FS_BLOCK_SIZE;
    const size_t within = (size_t)(index * 128u) % FS_BLOCK_SIZE;
    return fs_block(table_block) + within;
}

static void make_inode(
    uint32_t inode_number, uint16_t mode, uint32_t size_low,
    uint32_t size_high, uint32_t first_data_block)
{
    uint8_t *inode = inode_record(inode_number);
    memset(inode, 0, 128u);
    put_le16(inode, mode);
    put_le32(inode + 4u, size_low);
    put_le16(inode + 26u, (mode & 0xf000u) == 0x4000u ? 2u : 1u);
    put_le32(inode + 28u, first_data_block == 0u ? 0u : 2u);
    put_le32(inode + 40u, first_data_block);
    put_le32(inode + 108u, size_high);
}

static void put_dirent(
    uint8_t *record, uint32_t inode, uint16_t record_length,
    uint8_t name_length, uint8_t file_type, const char *name)
{
    put_le32(record, inode);
    put_le16(record + 4u, record_length);
    record[6] = name_length;
    record[7] = file_type;
    if (name != NULL && name_length != 0u) {
        memcpy(record + 8u, name, name_length);
    }
}

static void build_valid_ext2_image(void)
{
    memset(image, 0, sizeof(image));

    uint8_t *super = image + 1024u;
    put_le32(super, 32u);                 /* s_inodes_count */
    put_le32(super + 4u, FS_BLOCK_COUNT); /* s_blocks_count */
    put_le32(super + 20u, 1u);            /* s_first_data_block */
    put_le32(super + 24u, 0u);            /* 1 KiB blocks */
    put_le32(super + 28u, 0u);            /* fragments match blocks */
    put_le32(super + 32u, 63u);           /* s_blocks_per_group */
    put_le32(super + 36u, 63u);           /* s_frags_per_group */
    put_le32(super + 40u, 32u);           /* s_inodes_per_group */
    put_le16(super + 56u, 0xef53u);       /* ext2 magic */
    put_le16(super + 58u, 1u);            /* clean filesystem */
    put_le32(super + 72u, 0u);            /* Linux creator OS */
    put_le32(super + 76u, 1u);            /* dynamic revision */
    put_le32(super + 84u, 11u);           /* first non-reserved inode */
    put_le16(super + 88u, 128u);          /* inode size */
    put_le32(super + 96u, 0x00000002u);   /* FILETYPE incompat */
    put_le32(super + 100u, 0x00000002u);  /* LARGE_FILE ro-compat */

    /* One group descriptor at filesystem block 2. */
    uint8_t *group = fs_block(2u);
    put_le32(group, 3u); /* block bitmap */
    put_le32(group + 4u, 4u); /* inode bitmap */
    put_le32(group + 8u, 5u); /* inode table occupies blocks 5..8 */

    /* Mark primary superblock/GDT, bitmaps, inode table and test data blocks. */
    uint8_t *block_bitmap = fs_block(3u);
    for (uint32_t block = 1u; block <= 19u; ++block) {
        set_bitmap_bit(block_bitmap, block - 1u);
    }
    uint8_t *inode_bitmap = fs_block(4u);
    set_bitmap_bit(inode_bitmap, 1u);  /* inode 2: root */
    set_bitmap_bit(inode_bitmap, 11u); /* inode 12: regular file */
    set_bitmap_bit(inode_bitmap, 12u); /* inode 13: subdirectory */

    make_inode(2u, 0x41edu, FS_BLOCK_SIZE, 0u, 9u);
    make_inode(TEST_FILE_INODE, 0x81a4u, 10u, 0u, 10u);
    make_inode(13u, 0x41edu, FS_BLOCK_SIZE, 0u, 11u);
    put_le16(inode_record(TEST_FILE_INODE) + 26u, 2u); /* two directory links */

    uint8_t *directory = fs_block(9u);
    put_dirent(directory, 2u, 12u, 1u, 2u, ".");
    put_dirent(directory + 12u, 2u, 12u, 2u, 2u, "..");
    put_dirent(directory + 24u, TEST_FILE_INODE, 20u,
               9u, 1u, "hello.txt");
    put_dirent(directory + 44u, 13u, 980u, 6u, 2u, "subdir");

    uint8_t *subdirectory = fs_block(11u);
    put_dirent(subdirectory, 13u, 12u, 1u, 2u, ".");
    put_dirent(subdirectory + 12u, 2u, 12u, 2u, 2u, "..");
    put_dirent(subdirectory + 24u, TEST_FILE_INODE, 1000u,
               10u, 1u, "nested.txt");
    memcpy(fs_block(10u), "HELLOWORLD", 10u);
}

static hios_ext2_status_t mount_image_data(
    hios_ext2_fs_t *filesystem,
    hios_block_device_t *device,
    hios_mem_block_provider_t *provider,
    hios_block_session_t *session,
    const void *image_data,
    size_t image_size,
    uint32_t logical_sector_size,
    void *workspace_data,
    size_t workspace_size)
{
    const hios_block_status_t device_status = hios_mem_block_device_init(
        device, provider, image_data, image_size, logical_sector_size, 16u, 1u);
    if (device_status != HIOS_BLOCK_OK) {
        return HIOS_EXT2_BAD_DEVICE;
    }
    if (hios_block_session_open(
            device, HIOS_BLOCK_RIGHTS_READ_ONLY, 16u, session) != HIOS_BLOCK_OK) {
        return HIOS_EXT2_BAD_DEVICE;
    }
    return hios_ext2_mount_read_only(
        session, workspace_data, workspace_size, filesystem);
}

static hios_ext2_status_t mount_image(
    hios_ext2_fs_t *filesystem,
    hios_block_device_t *device,
    hios_mem_block_provider_t *provider,
    hios_block_session_t *session,
    size_t workspace_size)
{
    return mount_image_data(
        filesystem, device, provider, session,
        image, sizeof(image), SECTOR_SIZE, workspace, workspace_size);
}

static void test_mount_root_directory_and_small_file(void)
{
    build_valid_ext2_image();
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    CHECK(hios_ext2_workspace_required() == WORKSPACE_SIZE);
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);
    CHECK(filesystem.mounted);
    CHECK(filesystem.block_size == FS_BLOCK_SIZE);
    CHECK(filesystem.block_count == FS_BLOCK_COUNT);
    CHECK(filesystem.group_count == 1u);
    CHECK(filesystem.inode_size == 128u);

    hios_ext2_inode_t root = {0};
    CHECK(hios_ext2_read_inode(&filesystem, 2u, workspace,
                               sizeof(workspace), &root) == HIOS_EXT2_OK);
    CHECK((root.mode & 0xf000u) == 0x4000u);
    CHECK(root.size == FS_BLOCK_SIZE);

    hios_ext2_inode_t looked_up = {0};
    CHECK(hios_ext2_lookup_name(
        &filesystem, &root, "hello.txt", 9u, workspace,
        sizeof(workspace), &looked_up) == HIOS_EXT2_OK);
    CHECK(looked_up.inode_number == TEST_FILE_INODE);
    CHECK((looked_up.mode & 0xf000u) == 0x8000u);
    CHECK(looked_up.size == 10u);
    CHECK(hios_ext2_lookup_name(
        &filesystem, &root, "missing", 7u, workspace,
        sizeof(workspace), &looked_up) == HIOS_EXT2_NOT_FOUND);
    CHECK(hios_ext2_lookup_name(
        &filesystem, &root, "bad/name", 8u, workspace,
        sizeof(workspace), &looked_up) == HIOS_EXT2_BAD_ARGUMENT);
    const char embedded_nul_name[5] = {'h', 'e', 'l', '\0', 'o'};
    CHECK(hios_ext2_lookup_name(
        &filesystem, &root, embedded_nul_name, sizeof(embedded_nul_name),
        workspace, sizeof(workspace), &looked_up) == HIOS_EXT2_BAD_ARGUMENT);

    /* The directory type hint must agree with the referenced inode type. */
    fs_block(9u)[24u + 7u] = 2u;
    CHECK(hios_ext2_lookup_name(
        &filesystem, &root, "hello.txt", 9u, workspace,
        sizeof(workspace), &looked_up) == HIOS_EXT2_BAD_DIRECTORY);
    fs_block(9u)[24u + 7u] = 1u;

    uint64_t cursor = 0u;
    hios_ext2_dirent_t entry = {0};
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_OK);
    CHECK(entry.inode_number == 2u);
    CHECK(strcmp(entry.name, ".") == 0);
    CHECK(cursor == 12u);
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_OK);
    CHECK(entry.inode_number == 2u);
    CHECK(strcmp(entry.name, "..") == 0);
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_OK);
    CHECK(entry.inode_number == TEST_FILE_INODE);
    CHECK(strcmp(entry.name, "hello.txt") == 0);
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_OK);
    CHECK(entry.inode_number == 13u);
    CHECK(strcmp(entry.name, "subdir") == 0);
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_END_OF_DIRECTORY);

    hios_ext2_inode_t file = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &file) == HIOS_EXT2_OK);
    char output[16] = {0};
    size_t bytes_read = 0u;
    CHECK(hios_ext2_read_file(
        &filesystem, &file, 0u, output, 10u, workspace,
        sizeof(workspace), &bytes_read) == HIOS_EXT2_OK);
    CHECK(bytes_read == 10u);
    CHECK(memcmp(output, "HELLOWORLD", 10u) == 0);
    CHECK(hios_ext2_read_file(
        &filesystem, &file, 8u, output, sizeof(output), workspace,
        sizeof(workspace), &bytes_read) == HIOS_EXT2_OK);
    CHECK(bytes_read == 2u);
    CHECK(memcmp(output, "LD", 2u) == 0);
}

static void test_large_file_sparse_hole(void)
{
    build_valid_ext2_image();
    make_inode(TEST_FILE_INODE, 0x81a4u, 10u, 1u, 0u);
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);

    hios_ext2_inode_t file = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &file) == HIOS_EXT2_OK);
    CHECK(file.size == TEST_FILE_SIZE);
    uint8_t output[10];
    memset(output, 0xa5, sizeof(output));
    size_t bytes_read = 0u;
    CHECK(hios_ext2_read_file(
        &filesystem, &file, UINT64_C(0x100000000), output,
        sizeof(output), workspace, sizeof(workspace), &bytes_read) ==
        HIOS_EXT2_OK);
    CHECK(bytes_read == sizeof(output));
    for (size_t i = 0; i < sizeof(output); ++i) {
        CHECK(output[i] == 0u);
    }
}

static void test_indirect_block_mapping(void)
{
    build_valid_ext2_image();
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);

    hios_ext2_inode_t inode = {
        .mode = 0x81a4u,
        .size = UINT64_C(70000) * FS_BLOCK_SIZE
    };
    inode.block[12] = 11u;
    put_le32(fs_block(11u), 12u);
    inode.block[13] = 13u;
    put_le32(fs_block(13u), 14u);
    put_le32(fs_block(14u), 15u);
    inode.block[14] = 16u;
    put_le32(fs_block(16u), 17u);
    put_le32(fs_block(17u), 18u);
    put_le32(fs_block(18u), 19u);

    uint32_t physical = 0u;
    CHECK(hios_ext2_resolve_file_block(
        &filesystem, &inode, 12u, workspace,
        sizeof(workspace), &physical) == HIOS_EXT2_OK);
    CHECK(physical == 12u);
    CHECK(hios_ext2_resolve_file_block(
        &filesystem, &inode, 12u + 256u, workspace,
        sizeof(workspace), &physical) == HIOS_EXT2_OK);
    CHECK(physical == 15u);
    CHECK(hios_ext2_resolve_file_block(
        &filesystem, &inode, 12u + 256u + 65536u, workspace,
        sizeof(workspace), &physical) == HIOS_EXT2_OK);
    CHECK(physical == 19u);
}

static void test_fail_closed_superblock_and_group_metadata(void)
{
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};

    build_valid_ext2_image();
    put_le16(image + 1024u + 56u, 0u);
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_BAD_SUPERBLOCK);

    build_valid_ext2_image();
    put_le32(image + 1024u + 96u, 0x42u); /* unsupported incompat bit */
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_UNSUPPORTED_FEATURE);

    build_valid_ext2_image();
    put_le32(image + 1024u + 92u, 0x04u); /* HAS_JOURNAL is not ext2 RO subset */
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_UNSUPPORTED_FEATURE);

    build_valid_ext2_image();
    put_le16(image + 1024u + 58u, 2u); /* unclean / errors */
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_BAD_SUPERBLOCK);

    build_valid_ext2_image();
    put_le32(fs_block(2u), 64u); /* out-of-group bitmap */
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_BAD_GROUP_DESCRIPTOR);

    build_valid_ext2_image();
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace) - 1u) == HIOS_EXT2_WORKSPACE_TOO_SMALL);
}

static void test_inode_and_directory_corruption(void)
{
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    build_valid_ext2_image();
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);

    hios_ext2_inode_t inode = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, 1u, workspace, sizeof(workspace), &inode) ==
        HIOS_EXT2_BAD_INODE);
    CHECK(hios_ext2_read_inode(
        &filesystem, 33u, workspace, sizeof(workspace), &inode) ==
        HIOS_EXT2_OUT_OF_RANGE);

    make_inode(TEST_FILE_INODE, 0x81a4u, 10u, 0u, 20u);
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &inode) == HIOS_EXT2_OK);
    uint8_t output[10];
    size_t bytes_read = 0u;
    CHECK(hios_ext2_read_file(
        &filesystem, &inode, 0u, output, sizeof(output),
        workspace, sizeof(workspace), &bytes_read) ==
        HIOS_EXT2_BAD_BLOCK_POINTER);

    /* Block 20 is in range, but its allocation bitmap bit is clear. */
    make_inode(TEST_FILE_INODE, 0x81a4u, 10u, 0u, 20u);
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &inode) == HIOS_EXT2_OK);
    CHECK(hios_ext2_read_file(
        &filesystem, &inode, 0u, output, sizeof(output),
        workspace, sizeof(workspace), &bytes_read) ==
        HIOS_EXT2_BAD_BLOCK_POINTER);

    build_valid_ext2_image();
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);
    hios_ext2_inode_t root = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, 2u, workspace, sizeof(workspace), &root) == HIOS_EXT2_OK);
    put_le16(fs_block(9u) + 4u, 0u);
    uint64_t cursor = 0u;
    hios_ext2_dirent_t entry = {0};
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_BAD_DIRECTORY);
}

static void test_4k_filesystem_blocks_over_512_byte_provider(void)
{
    memset(image_4k, 0, sizeof(image_4k));
    uint8_t *super = image_4k + 1024u;
    put_le32(super, 32u);
    put_le32(super + 4u, FS_BLOCK_COUNT);
    put_le32(super + 20u, 0u);
    put_le32(super + 24u, 2u); /* 4096-byte blocks */
    put_le32(super + 28u, 2u);
    put_le32(super + 32u, 64u);
    put_le32(super + 36u, 64u);
    put_le32(super + 40u, 32u);
    put_le16(super + 56u, 0xef53u);
    put_le16(super + 58u, 1u);
    put_le32(super + 72u, 0u);
    put_le32(super + 76u, 1u);
    put_le32(super + 84u, 11u);
    put_le16(super + 88u, 128u);
    put_le32(super + 96u, 2u);
    put_le32(super + 100u, 2u);

    uint8_t *group = image_4k + 1u * 4096u;
    put_le32(group, 2u);
    put_le32(group + 4u, 3u);
    put_le32(group + 8u, 4u);

    uint8_t *block_bitmap = image_4k + 2u * 4096u;
    for (uint32_t block = 0u; block <= 12u; ++block) {
        set_bitmap_bit(block_bitmap, block);
    }
    uint8_t *inode_bitmap = image_4k + 3u * 4096u;
    set_bitmap_bit(inode_bitmap, 1u);  /* inode 2 */
    set_bitmap_bit(inode_bitmap, 11u); /* inode 12 */

    const uint32_t table_block = 4u;
    uint8_t *root_inode = image_4k + (size_t)table_block * 4096u + 128u;
    put_le16(root_inode, 0x41edu);
    put_le32(root_inode + 4u, 4096u);
    put_le16(root_inode + 26u, 2u);
    put_le32(root_inode + 28u, 8u);
    put_le32(root_inode + 40u, 8u);

    uint8_t *file_inode = image_4k + (size_t)table_block * 4096u + 11u * 128u;
    put_le16(file_inode, 0x81a4u);
    put_le32(file_inode + 4u, 9u);
    put_le16(file_inode + 26u, 1u);
    put_le32(file_inode + 28u, 8u);
    put_le32(file_inode + 40u, 9u);

    uint8_t *directory = image_4k + 8u * 4096u;
    put_dirent(directory, 2u, 12u, 1u, 2u, ".");
    put_dirent(directory + 12u, 2u, 12u, 2u, 2u, "..");
    put_dirent(directory + 24u, TEST_FILE_INODE, 4072u,
               9u, 1u, "hello.txt");
    memcpy(image_4k + 9u * 4096u, "HELLO4K!!", 9u);

    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    CHECK(mount_image_data(
        &filesystem, &device, &provider, &session,
        image_4k, sizeof(image_4k), SECTOR_SIZE,
        workspace_4k, sizeof(workspace_4k)) == HIOS_EXT2_OK);
    CHECK(filesystem.block_size == 4096u);
    hios_ext2_inode_t file = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace_4k,
        sizeof(workspace_4k), &file) == HIOS_EXT2_OK);
    uint8_t output[9] = {0};
    size_t bytes_read = 0u;
    CHECK(hios_ext2_read_file(
        &filesystem, &file, 0u, output, sizeof(output),
        workspace_4k, sizeof(workspace_4k), &bytes_read) == HIOS_EXT2_OK);
    CHECK(bytes_read == 9u);
    CHECK(memcmp(output, "HELLO4K!!", 9u) == 0);
}

static void test_inode_bitmap_and_acl_fail_closed(void)
{
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    build_valid_ext2_image();
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);

    /* Inode 12 exists in the inode table but is not allocated in its bitmap. */
    uint8_t *inode_bitmap = fs_block(4u);
    inode_bitmap[11u >> 3] &= (uint8_t)~(1u << (11u & 7u));
    hios_ext2_inode_t inode = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &inode) == HIOS_EXT2_BAD_INODE);

    build_valid_ext2_image();
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);
    uint8_t *record = inode_record(TEST_FILE_INODE);
    put_le32(record + 104u, 20u); /* external ACL block is unsupported */
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &inode) == HIOS_EXT2_UNSUPPORTED_INODE);
}

static void test_inode_pointer_cannot_target_inode_table(void)
{
    build_valid_ext2_image();
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);

    make_inode(TEST_FILE_INODE, 0x81a4u, 10u, 0u, 5u);
    hios_ext2_inode_t inode = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, TEST_FILE_INODE, workspace,
        sizeof(workspace), &inode) == HIOS_EXT2_OK);
    uint8_t output[10];
    size_t bytes_read = 0u;
    CHECK(hios_ext2_read_file(
        &filesystem, &inode, 0u, output, sizeof(output),
        workspace, sizeof(workspace), &bytes_read) ==
        HIOS_EXT2_BAD_BLOCK_POINTER);
}

static void test_deleted_directory_entry_skips_stale_name_bytes(void)
{
    build_valid_ext2_image();
    hios_ext2_fs_t filesystem = {0};
    hios_block_device_t device = {0};
    hios_mem_block_provider_t provider = {0};
    hios_block_session_t session = {0};
    CHECK(mount_image(&filesystem, &device, &provider, &session,
                      sizeof(workspace)) == HIOS_EXT2_OK);
    hios_ext2_inode_t root = {0};
    CHECK(hios_ext2_read_inode(
        &filesystem, 2u, workspace, sizeof(workspace), &root) == HIOS_EXT2_OK);

    uint8_t *record = fs_block(9u) + 24u;
    put_le32(record, 0u);
    put_le16(record + 4u, 1000u);
    record[6] = 0xffu;
    record[7] = 0xffu;
    memset(record + 8u, 0xff, 255u);

    uint64_t cursor = 24u;
    hios_ext2_dirent_t entry = {0};
    CHECK(hios_ext2_directory_next(
        &filesystem, &root, &cursor, workspace,
        sizeof(workspace), &entry) == HIOS_EXT2_END_OF_DIRECTORY);
    CHECK(cursor == FS_BLOCK_SIZE);
}

int main(void)
{
    build_valid_ext2_image();
    test_mount_root_directory_and_small_file();
    test_large_file_sparse_hole();
    test_indirect_block_mapping();
    test_fail_closed_superblock_and_group_metadata();
    test_inode_and_directory_corruption();
    test_inode_bitmap_and_acl_fail_closed();
    test_inode_pointer_cannot_target_inode_table();
    test_deleted_directory_entry_skips_stale_name_bytes();
    test_4k_filesystem_blocks_over_512_byte_provider();
    printf("HIOS_EXT2_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
