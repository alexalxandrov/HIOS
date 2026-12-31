/* HIOS FatFs R0.16 read-only integration tests. SPDX-License-Identifier: MIT. */
#include "hios_fatfs.h"
#include "hios_vfs_namespace.h"
#include "hios_vfs_backends.h"
#include "diskio.h"

#include <stdio.h>
#include <string.h>

#define BLOCK_SIZE 512u
#define DISK_BLOCKS 70000u
#define PART_START 2048u
#define PART_END 69000u
#define PART_BLOCKS (PART_END - PART_START + 1u)
#define RESERVED_SECTORS 32u
#define FAT_SECTORS 520u
#define FAT_COUNT 2u
#define FAT_AREA_SECTORS (FAT_SECTORS * FAT_COUNT)
#define DATA_START (RESERVED_SECTORS + FAT_AREA_SECTORS)
#define DATA_CLUSTERS (PART_BLOCKS - DATA_START)
#define GPT_ARRAY_LBA 2u
#define GPT_BACKUP_ARRAY_LBA (DISK_BLOCKS - 1u - 32u)
#define GPT_ARRAY_BYTES (128u * 128u)
#define GPT_ARRAY_SECTORS (GPT_ARRAY_BYTES / BLOCK_SIZE)

_Static_assert(DATA_CLUSTERS >= 65525u, "fixture must be detected as FAT32");

static uint8_t disk[DISK_BLOCKS * BLOCK_SIZE];
static uint8_t workspace[HIOS_FATFS_GPT_WORKSPACE_BYTES];
static hios_fatfs_volume_t volume;
static hios_block_device_t device;

static unsigned checks;
static unsigned failures;

#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

static void put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void put64(uint8_t *p, uint64_t v)
{
    put32(p, (uint32_t)v);
    put32(p + 4u, (uint32_t)(v >> 32));
}

static uint32_t crc32(const uint8_t *p, size_t length)
{
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < length; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8u; ++bit)
            crc = (crc >> 1) ^
                (0xedb88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return ~crc;
}

static uint32_t gpt_header_crc(const uint8_t *header)
{
    uint8_t copy[BLOCK_SIZE];
    memcpy(copy, header, sizeof(copy));
    memset(copy + 16u, 0, 4u);
    return crc32(copy, 92u);
}

static int memory_read(void *context, uint64_t lba, uint32_t count,
                       void *destination, size_t destination_bytes)
{
    uint8_t *source = (uint8_t *)context;
    if (source == NULL || destination == NULL || count == 0u ||
        lba >= DISK_BLOCKS || (uint64_t)count > DISK_BLOCKS - lba ||
        destination_bytes != (size_t)count * BLOCK_SIZE)
        return -1;
    memcpy(destination, source + (size_t)lba * BLOCK_SIZE,
           destination_bytes);
    return 0;
}

static void write_gpt_header(uint64_t current, uint64_t backup,
                             uint64_t entries_lba)
{
    uint8_t *header = disk + (size_t)current * BLOCK_SIZE;
    memset(header, 0, BLOCK_SIZE);
    memcpy(header, "EFI PART", 8u);
    put32(header + 8u, 0x00010000u);
    put32(header + 12u, 92u);
    put64(header + 24u, current);
    put64(header + 32u, backup);
    put64(header + 40u, 34u);
    put64(header + 48u, DISK_BLOCKS - 34u);
    for (unsigned i = 0; i < 16u; ++i) header[56u + i] = (uint8_t)(0x31u + i);
    put64(header + 72u, entries_lba);
    put32(header + 80u, 128u);
    put32(header + 84u, 128u);
    put32(header + 88u,
          crc32(disk + (size_t)entries_lba * BLOCK_SIZE, GPT_ARRAY_BYTES));
    put32(header + 16u, gpt_header_crc(header));
}

static void build_gpt(void)
{
    uint8_t *mbr = disk;
    mbr[446u + 4u] = 0xeeu;
    put32(mbr + 446u + 8u, 1u);
    put32(mbr + 446u + 12u, DISK_BLOCKS - 1u);
    mbr[510u] = 0x55u;
    mbr[511u] = 0xaau;

    uint8_t *entries = disk + (size_t)GPT_ARRAY_LBA * BLOCK_SIZE;
    memset(entries, 0, GPT_ARRAY_BYTES);
    for (unsigned i = 0; i < 16u; ++i) {
        entries[i] = (uint8_t)(0xa0u + i);
        entries[16u + i] = (uint8_t)(0x50u + i);
    }
    put64(entries + 32u, PART_START);
    put64(entries + 40u, PART_END);
    memcpy(disk + (size_t)GPT_BACKUP_ARRAY_LBA * BLOCK_SIZE,
           entries, GPT_ARRAY_BYTES);

    write_gpt_header(1u, DISK_BLOCKS - 1u, GPT_ARRAY_LBA);
    write_gpt_header(DISK_BLOCKS - 1u, 1u, GPT_BACKUP_ARRAY_LBA);
}

static uint8_t *partition_sector(uint32_t relative_lba)
{
    return disk + ((size_t)PART_START + relative_lba) * BLOCK_SIZE;
}

static void write_fsinfo(uint8_t *sector)
{
    memset(sector, 0, BLOCK_SIZE);
    put32(sector + 0u, 0x41615252u);
    put32(sector + 484u, 0x61417272u);
    put32(sector + 488u, UINT32_MAX);
    put32(sector + 492u, UINT32_MAX);
    put32(sector + 508u, 0xaa550000u);
}

static void build_fat32(void)
{
    uint8_t *boot = partition_sector(0u);
    memset(boot, 0, BLOCK_SIZE);
    boot[0] = 0xebu; boot[1] = 0x58u; boot[2] = 0x90u;
    memcpy(boot + 3u, "MSWIN4.1", 8u);
    put16(boot + 11u, BLOCK_SIZE);
    boot[13u] = 1u; /* sectors per cluster */
    put16(boot + 14u, RESERVED_SECTORS);
    boot[16u] = FAT_COUNT;
    put16(boot + 17u, 0u);
    put16(boot + 19u, 0u);
    boot[21u] = 0xf8u;
    put16(boot + 22u, 0u);
    put16(boot + 24u, 63u);
    put16(boot + 26u, 255u);
    put32(boot + 28u, PART_START);
    put32(boot + 32u, PART_BLOCKS);
    put32(boot + 36u, FAT_SECTORS);
    put16(boot + 40u, 0u);
    put16(boot + 42u, 0u);
    put32(boot + 44u, 2u); /* root directory cluster */
    put16(boot + 48u, 1u);
    put16(boot + 50u, 6u);
    boot[64u] = 0x80u;
    boot[66u] = 0x29u;
    put32(boot + 67u, 0x48494f53u);
    memcpy(boot + 71u, "HIOS TEST  ", 11u);
    memcpy(boot + 82u, "FAT32   ", 8u);
    boot[510u] = 0x55u;
    boot[511u] = 0xaau;

    write_fsinfo(partition_sector(1u));
    memcpy(partition_sector(6u), boot, BLOCK_SIZE);
    memcpy(partition_sector(7u), partition_sector(1u), BLOCK_SIZE);

    /* The first FAT copy is at relative sector 32; mirror it at +520. */
    uint8_t *fat1 = partition_sector(RESERVED_SECTORS);
    uint8_t *fat2 = partition_sector(RESERVED_SECTORS + FAT_SECTORS);
    memset(fat1, 0, (size_t)FAT_SECTORS * BLOCK_SIZE);
    put32(fat1 + 0u, 0x0ffffff8u);
    put32(fat1 + 4u, 0xffffffffu);
    put32(fat1 + 8u, 0x0fffffffu);  /* root cluster 2: EOC */
    put32(fat1 + 12u, 0x0fffffffu); /* HELLO.TXT cluster 3: EOC */
    put32(fat1 + 16u, 0x0fffffffu); /* CP866 short-name file cluster 4: EOC */
    memcpy(fat2, fat1, (size_t)FAT_SECTORS * BLOCK_SIZE);

    uint8_t *root = partition_sector(DATA_START);
    memset(root, 0, BLOCK_SIZE);
    memcpy(root, "HELLO   TXT", 11u);
    root[11u] = 0x20u; /* archive */
    put16(root + 20u, 0u); /* high cluster word */
    put16(root + 26u, 3u); /* low cluster word */
    put32(root + 28u, 12u);

    const uint8_t cp866_short_name[11] = {
        0x92u, 0x85u, 0x91u, 0x92u, ' ', ' ', ' ', ' ', 'T', 'X', 'T'
    };
    memcpy(root + 32u, cp866_short_name, sizeof(cp866_short_name));
    root[43u] = 0x20u; /* archive */
    put16(root + 52u, 0u); /* high cluster word */
    put16(root + 58u, 4u); /* low cluster word */
    put32(root + 60u, 4u);

    memcpy(partition_sector(DATA_START + 1u), "hello world!", 12u);
    memcpy(partition_sector(DATA_START + 2u), "test", 4u);
}

static void build_disk(void)
{
    memset(disk, 0, sizeof(disk));
    memset(&volume, 0, sizeof(volume));
    device.context = disk;
    device.block_count = DISK_BLOCKS;
    device.block_size = BLOCK_SIZE;
    device.max_transfer_blocks = HIOS_BLOCK_MAX_TRANSFER_BLOCKS;
    device.read = memory_read;
    build_gpt();
    build_fat32();
}

static void test_source_configuration(void)
{
    CHECK(FF_FS_READONLY == 1);
    CHECK(FF_FS_EXFAT == 0);
    CHECK(FF_USE_LFN == 0);
    CHECK(FF_MIN_SS == 512);
    CHECK(FF_MAX_SS == 4096);
}

static void test_gpt_and_fat32_mount(void)
{
    build_disk();
    CHECK(hios_fatfs_mount_gpt(&volume, &device, 0u,
                              workspace, sizeof(workspace)) == HIOS_FATFS_OK);
    CHECK(hios_fatfs_is_mounted(&volume) == 1);
    CHECK(volume.first_lba == PART_START);
    CHECK(hios_fatfs_stat(&volume, "/", 1u,
          (hios_fatfs_stat_t *)(void *)&volume) == HIOS_FATFS_BAD_ARGUMENT);
    CHECK(hios_fatfs_dir_open(&volume, "/", 1u,
          (hios_fatfs_dir_t *)(void *)&volume) == HIOS_FATFS_BAD_ARGUMENT);
    CHECK(hios_fatfs_is_mounted(&volume) == 1);
    CHECK(volume.partition_blocks == PART_BLOCKS);

    hios_fatfs_stat_t stat;
    memset(&stat, 0, sizeof(stat));
    CHECK(hios_fatfs_stat(&volume, "/", 1u, &stat) == HIOS_FATFS_OK);
    CHECK((stat.attributes & AM_DIR) != 0u);
    hios_fatfs_status_t stat_status =
        hios_fatfs_stat(&volume, "/HELLO.TXT", 10u, &stat);
    CHECK(stat_status == HIOS_FATFS_OK);
    CHECK(stat.size == 12u);
    CHECK((stat.attributes & AM_DIR) == 0u);
    CHECK(hios_fatfs_stat(&volume, "/hello.txt", 10u, &stat) == HIOS_FATFS_OK);
    const char cp866_path[] = {
        '/', (char)0x92, (char)0x85, (char)0x91, (char)0x92, '.', 'T', 'X', 'T'
    };
    const char cp866_display_name[] = {
        (char)0x92, (char)0x85, (char)0x91, (char)0x92, '.', 'T', 'X', 'T', 0
    };
    CHECK(hios_fatfs_stat(&volume, cp866_path, sizeof(cp866_path), &stat) == HIOS_FATFS_OK);
    CHECK(stat.size == 4u && (stat.attributes & AM_DIR) == 0u);

    char output[32] = {0};
    size_t bytes_read = 0u;
    CHECK(hios_fatfs_read_file(&volume, "/HELLO.TXT", 10u,
                              0u, output, sizeof(output),
                              (size_t *)(void *)output) == HIOS_FATFS_BAD_ARGUMENT);
    CHECK(hios_fatfs_read_file(&volume, "/HELLO.TXT", 10u,
                              0u, output, sizeof(output),
                              &bytes_read) == HIOS_FATFS_OK);
    CHECK(bytes_read == 12u);
    CHECK(memcmp(output, "hello world!", 12u) == 0);
    memset(output, 0, sizeof(output));
    bytes_read = 0u;
    CHECK(hios_fatfs_read_file(&volume, cp866_path, sizeof(cp866_path),
          0u, output, sizeof(output), &bytes_read) == HIOS_FATFS_OK);
    CHECK(bytes_read == 4u && memcmp(output, "test", 4u) == 0);

    memset(output, 0, sizeof(output));
    bytes_read = 0u;
    CHECK(hios_fatfs_read_file(&volume, "/HELLO.TXT", 10u,
                              6u, output, 6u, &bytes_read) == HIOS_FATFS_OK);
    CHECK(bytes_read == 6u && memcmp(output, "world!", 6u) == 0);

    hios_fatfs_dir_t directory;
    hios_fatfs_dirent_t entry;
    int has_entry = 0;
    CHECK(hios_fatfs_dir_open(&volume, "/", 1u, &directory) == HIOS_FATFS_OK);
    CHECK(hios_fatfs_dir_next((hios_fatfs_dir_t *)(void *)&volume,
          &entry, &has_entry) == HIOS_FATFS_BAD_ARGUMENT);
    CHECK(hios_fatfs_dir_close((hios_fatfs_dir_t *)(void *)&volume) ==
          HIOS_FATFS_BAD_ARGUMENT);
    CHECK(hios_fatfs_dir_next(&directory,
          (hios_fatfs_dirent_t *)(void *)&directory, &has_entry) ==
          HIOS_FATFS_BAD_ARGUMENT);
    CHECK(hios_fatfs_dir_next(&directory, &entry, &has_entry) == HIOS_FATFS_OK);
    CHECK(has_entry == 1 && strcmp(entry.name, "HELLO.TXT") == 0);
    CHECK(entry.size == 12u && (entry.attributes & AM_DIR) == 0u);
    CHECK(hios_fatfs_dir_next(&directory, &entry, &has_entry) == HIOS_FATFS_OK);
    CHECK(has_entry == 1 && strcmp(entry.name, cp866_display_name) == 0);
    CHECK(entry.size == 4u && (entry.attributes & AM_DIR) == 0u);
    CHECK(hios_fatfs_dir_next(&directory, &entry, &has_entry) == HIOS_FATFS_OK);
    CHECK(has_entry == 0);
    CHECK(hios_fatfs_dir_close(&directory) == HIOS_FATFS_OK);

    /* The same namespace contract serves FAT32 without exposing FatFs handles. */
    hios_vfs_namespace_t namespace;
    hios_vfs_mount_id_t mount_id;
    hios_vfs_file_t file, stale_file;
    hios_vfs_dir_t directory_handle;
    hios_vfs_dirent_t directory_entry;
    hios_vfs_node_t node;
    size_t namespace_bytes = 0u;
    char namespace_output[16] = {0};
    hios_vfs_namespace_init(&namespace);
    CHECK(hios_vfs_namespace_mount(&namespace, "/", 1u,
          hios_vfs_fatfs_backend(), &volume, &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_stat(&namespace, "/HELLO.TXT", 10u, &node) == HIOS_VFS_OK);
    CHECK(node.type == HIOS_VFS_NODE_REGULAR && node.size == 12u);
    CHECK(hios_vfs_namespace_stat(&namespace, "/MISSING.TXT", 12u, &node) ==
          HIOS_VFS_NOT_FOUND);
    CHECK(hios_vfs_namespace_stat(&namespace, cp866_path,
          sizeof(cp866_path), &node) == HIOS_VFS_OK);
    CHECK(node.type == HIOS_VFS_NODE_REGULAR && node.size == 4u);
    CHECK(hios_vfs_namespace_opendir(&namespace, "/", 1u,
          &directory_handle) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace, mount_id) == HIOS_VFS_BUSY);
    CHECK(hios_vfs_namespace_readdir(&namespace, directory_handle,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(strcmp(directory_entry.name, "HELLO.TXT") == 0);
    CHECK(directory_entry.type == HIOS_VFS_NODE_REGULAR &&
          directory_entry.size == 12u);
    CHECK(hios_vfs_namespace_readdir(&namespace, directory_handle,
          &directory_entry) == HIOS_VFS_OK);
    CHECK(memcmp(directory_entry.name, cp866_display_name,
          sizeof(cp866_display_name)) == 0 && directory_entry.size == 4u);
    CHECK(hios_vfs_namespace_readdir(&namespace, directory_handle,
          &directory_entry) == HIOS_VFS_END_OF_DIRECTORY);
    CHECK(hios_vfs_namespace_closedir(&namespace, directory_handle) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_open(&namespace, cp866_path,
          sizeof(cp866_path), &file) == HIOS_VFS_OK);
    memset(namespace_output, 0, sizeof(namespace_output));
    CHECK(hios_vfs_namespace_read(&namespace, file, 0u, namespace_output,
          sizeof(namespace_output), &namespace_bytes) == HIOS_VFS_OK);
    CHECK(namespace_bytes == 4u && memcmp(namespace_output, "test", 4u) == 0);
    CHECK(hios_vfs_namespace_close(&namespace, file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_open(&namespace, "/HELLO.TXT", 10u, &file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&namespace, mount_id) == HIOS_VFS_BUSY);
    CHECK(hios_vfs_namespace_read(&namespace, file, 6u, namespace_output,
          sizeof(namespace_output), &namespace_bytes) == HIOS_VFS_OK);
    CHECK(namespace_bytes == 6u && memcmp(namespace_output, "world!", 6u) == 0);
    stale_file = file;
    CHECK(hios_vfs_namespace_close(&namespace, file) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_read(&namespace, stale_file, 0u, namespace_output,
          sizeof(namespace_output), &namespace_bytes) == HIOS_VFS_STALE_HANDLE);
    CHECK(hios_vfs_namespace_unmount(&namespace, mount_id) == HIOS_VFS_OK);

    CHECK(hios_fatfs_stat(&volume, "/../HELLO.TXT", 13u, &stat) == HIOS_FATFS_BAD_PATH);
    CHECK(hios_fatfs_stat(&volume, "HELLO.TXT", 9u, &stat) == HIOS_FATFS_BAD_PATH);
    CHECK(hios_fatfs_stat(&volume, "/A//B", 5u, &stat) == HIOS_FATFS_BAD_PATH);
    CHECK(hios_fatfs_stat(&volume, "/TOO-LONG-FILENAME.TXT", 22u, &stat) == HIOS_FATFS_BAD_PATH);
    CHECK(hios_fatfs_mount_gpt(&volume, &device, 0u,
                              workspace, sizeof(workspace)) == HIOS_FATFS_BUSY);
    CHECK(disk_write(0u, NULL, 0u, 1u) == RES_WRPRT);
    uint8_t sector[BLOCK_SIZE];
    CHECK(disk_read(0u, sector, (LBA_t)PART_BLOCKS, 1u) == RES_PARERR);
    hios_vfs_namespace_t offline_namespace;
    hios_vfs_mount_id_t offline_mount;
    hios_vfs_namespace_init(&offline_namespace);
    CHECK(hios_vfs_namespace_mount(&offline_namespace, "/", 1u,
          hios_vfs_fatfs_backend(), &volume, &offline_mount) == HIOS_VFS_OK);
    CHECK(hios_fatfs_unmount(&volume) == HIOS_FATFS_OK);
    CHECK(hios_fatfs_is_mounted(&volume) == 0);
    CHECK(hios_fatfs_stat(&volume, "/HELLO.TXT", 10u, &stat) == HIOS_FATFS_NOT_MOUNTED);
    CHECK(hios_vfs_namespace_stat(&offline_namespace, "/", 1u, &node) ==
          HIOS_VFS_NO_MOUNT);
    CHECK(hios_vfs_namespace_unmount(&offline_namespace, offline_mount) ==
          HIOS_VFS_OK);
}

static void test_bad_partition_and_workspace(void)
{
    build_disk();
    CHECK(hios_fatfs_mount_gpt(&volume, &device, 1u,
                              workspace, sizeof(workspace)) == HIOS_FATFS_GPT_ERROR);
    CHECK(hios_fatfs_is_mounted(&volume) == 0);
    CHECK(hios_fatfs_mount_gpt(&volume, &device, 0u,
                              workspace, 64u) == HIOS_FATFS_BUFFER_TOO_SMALL);
    CHECK(hios_fatfs_is_mounted(&volume) == 0);

    build_disk();
    partition_sector(0u)[510u] = 0u; /* invalid FAT boot signature */
    CHECK(hios_fatfs_mount_gpt(&volume, &device, 0u,
                              workspace, sizeof(workspace)) == HIOS_FATFS_NO_FILESYSTEM);
    CHECK(hios_fatfs_is_mounted(&volume) == 0);
}

int main(void)
{
    test_source_configuration();
    test_gpt_and_fat32_mount();
    test_bad_partition_and_workspace();
    printf("HIOS_FATFS_READONLY_TEST checks=%u failures=%u\n",
           checks, failures);
    return failures == 0u ? 0 : 1;
}
