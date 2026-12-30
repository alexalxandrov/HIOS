/* HIOS read-only storage parser fuzz target. SPDX-License-Identifier: MIT.
 *
 * The backing image is immutable and every parser is invoked only through
 * read-only APIs. The FatFs disk-write hook is separately fail-closed.
 */
#include "hios_block.h"
#include "hios_ext2.h"
#include "hios_ext4.h"
#include "hios_fatfs.h"
#include "hios_gpt.h"
#include "hios_jbd2.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Reuse the committed, valid GPT+FAT32 integration fixture as a deterministic
 * base image. Fuzzer input is a bounded list of byte-XOR patches into the
 * FAT32 partition, so every iteration can reach deep FatFs paths without a
 * 35 MiB corpus file. */
#define main hios_fatfs_fixture_test_main
#include "../c/hios_fatfs_test.c"
#undef main

#define FUZZ_SECTOR_SIZE 512u
#define FUZZ_MAX_TRANSFER 128u
#define FUZZ_JOURNAL_WORKSPACE (4u * HIOS_EXT4_MAX_BLOCK_SIZE)

typedef struct {
    const uint8_t *bytes;
    size_t length;
} fuzz_image_t;

static uint8_t gpt_workspace[HIOS_GPT_MAX_ARRAY_BYTES + HIOS_BLOCK_MAX_SIZE];
static uint8_t ext2_workspace[2u * HIOS_EXT2_MAX_BLOCK_SIZE];
static uint8_t ext4_workspace[FUZZ_JOURNAL_WORKSPACE];
static uint8_t journal_superblock[HIOS_JBD2_SUPERBLOCK_BYTES];
static uint8_t journal_workspace[FUZZ_JOURNAL_WORKSPACE];
static uint8_t fatfs_workspace[HIOS_FATFS_GPT_WORKSPACE_BYTES];

static int fuzz_read(void *context, uint64_t lba, uint32_t count,
                     void *destination, size_t destination_bytes)
{
    const fuzz_image_t *image = (const fuzz_image_t *)context;
    if (image == NULL || image->bytes == NULL || destination == NULL ||
        count == 0u || lba > UINT64_MAX / FUZZ_SECTOR_SIZE)
        return -1;

    const uint64_t offset64 = lba * FUZZ_SECTOR_SIZE;
    const uint64_t length64 = (uint64_t)count * FUZZ_SECTOR_SIZE;
    if (length64 > SIZE_MAX || destination_bytes != (size_t)length64 ||
        offset64 > image->length || length64 > image->length - (size_t)offset64)
        return -1;

    memcpy(destination, image->bytes + (size_t)offset64, destination_bytes);
    return 0;
}


typedef struct {
    const uint8_t *patches;
    size_t patch_bytes;
} fat32_patch_context_t;

static int fuzz_fat32_read(void *context, uint64_t lba, uint32_t count,
                           void *destination, size_t destination_bytes)
{
    const fat32_patch_context_t *patches =
        (const fat32_patch_context_t *)context;
    if (patches == NULL || destination == NULL || count == 0u ||
        lba >= DISK_BLOCKS || (uint64_t)count > DISK_BLOCKS - lba ||
        destination_bytes != (size_t)count * BLOCK_SIZE)
        return -1;

    const size_t base_offset = (size_t)lba * BLOCK_SIZE;
    memcpy(destination, disk + base_offset, destination_bytes);
    uint8_t *output = (uint8_t *)destination;
    const size_t records = patches->patch_bytes / 5u < 64u ?
                           patches->patch_bytes / 5u : 64u;
    for (size_t i = 0u; i < records; ++i) {
        const uint8_t *record = patches->patches + i * 5u;
        const uint32_t raw_offset = (uint32_t)record[0] |
            ((uint32_t)record[1] << 8) |
            ((uint32_t)record[2] << 16) |
            ((uint32_t)record[3] << 24);
        const size_t partition_bytes = (size_t)PART_BLOCKS * BLOCK_SIZE;
        const size_t absolute = (size_t)PART_START * BLOCK_SIZE +
                                (size_t)raw_offset % partition_bytes;
        if (absolute >= base_offset &&
            absolute - base_offset < destination_bytes)
            output[absolute - base_offset] ^= record[4];
    }
    return 0;
}

static void fuzz_valid_fat32_fixture(const uint8_t *data, size_t size)
{
    fat32_patch_context_t patches = {
        .patches = data,
        .patch_bytes = size
    };
    hios_block_device_t device = {
        .context = &patches,
        .block_count = DISK_BLOCKS,
        .block_size = BLOCK_SIZE,
        .max_transfer_blocks = HIOS_BLOCK_MAX_TRANSFER_BLOCKS,
        .read = fuzz_fat32_read
    };
    hios_fatfs_volume_t volume;
    memset(&volume, 0, sizeof(volume));
    memset(workspace, 0, sizeof(workspace));

    const hios_fatfs_status_t mounted = hios_fatfs_mount_gpt(
        &volume, &device, 0u, workspace, sizeof(workspace));
    if (mounted != HIOS_FATFS_OK) return;

    hios_fatfs_stat_t stat;
    (void)hios_fatfs_stat(&volume, "/", 1u, &stat);
    uint8_t contents[32];
    size_t bytes_read = 0u;
    (void)hios_fatfs_read_file(
        &volume, "/HELLO.TXT", 10u, 0u, contents, sizeof(contents),
        &bytes_read);

    hios_fatfs_dir_t directory;
    memset(&directory, 0, sizeof(directory));
    if (hios_fatfs_dir_open(&volume, "/", 1u, &directory) == HIOS_FATFS_OK) {
        for (unsigned i = 0u; i < 8u; ++i) {
            hios_fatfs_dirent_t entry;
            int has_entry = 0;
            if (hios_fatfs_dir_next(&directory, &entry, &has_entry) !=
                HIOS_FATFS_OK || has_entry == 0)
                break;
        }
        (void)hios_fatfs_dir_close(&directory);
    }
    (void)hios_fatfs_unmount(&volume);
}

static void fuzz_gpt_and_fatfs(const hios_block_device_t *device)
{
    hios_gpt_info_t info;
    if (hios_gpt_validate(device, gpt_workspace, sizeof(gpt_workspace),
                          &info) == HIOS_GPT_OK) {
        const uint32_t probes = info.partition_count < 4u ?
                                info.partition_count : 4u;
        for (uint32_t ordinal = 0u; ordinal < probes; ++ordinal) {
            hios_gpt_partition_t partition;
            (void)hios_gpt_get_partition(
                device, gpt_workspace, sizeof(gpt_workspace),
                ordinal, &partition);
        }
    }

    hios_fatfs_volume_t volume;
    memset(&volume, 0, sizeof(volume));
    const hios_fatfs_status_t mounted = hios_fatfs_mount_gpt(
        &volume, device, 0u, fatfs_workspace, sizeof(fatfs_workspace));
    if (mounted == HIOS_FATFS_OK) {
        hios_fatfs_stat_t stat;
        (void)hios_fatfs_stat(&volume, "/", 1u, &stat);
        hios_fatfs_dir_t directory;
        memset(&directory, 0, sizeof(directory));
        if (hios_fatfs_dir_open(&volume, "/", 1u, &directory) ==
            HIOS_FATFS_OK) {
            for (unsigned i = 0u; i < 8u; ++i) {
                hios_fatfs_dirent_t entry;
                int has_entry = 0;
                if (hios_fatfs_dir_next(&directory, &entry, &has_entry) !=
                    HIOS_FATFS_OK || has_entry == 0)
                    break;
            }
            (void)hios_fatfs_dir_close(&directory);
        }
        (void)hios_fatfs_unmount(&volume);
    }
}

static void fuzz_ext2(const hios_block_device_t *device)
{
    hios_ext2_volume_t volume;
    memset(&volume, 0, sizeof(volume));
    if (hios_ext2_mount(device, 0u, device->block_count,
                        ext2_workspace, sizeof(ext2_workspace),
                        &volume) != HIOS_EXT2_OK)
        return;

    hios_ext2_inode_t inode;
    (void)hios_ext2_inode_read(&volume, HIOS_EXT2_ROOT_INODE,
                               ext2_workspace, sizeof(ext2_workspace), &inode);
    uint64_t cursor = 0u;
    for (unsigned i = 0u; i < 8u; ++i) {
        hios_ext2_dirent_t entry;
        uint64_t next = cursor;
        const hios_ext2_status_t status = hios_ext2_readdir(
            &volume, HIOS_EXT2_ROOT_INODE, cursor, ext2_workspace,
            sizeof(ext2_workspace), &entry, &next);
        if (status != HIOS_EXT2_OK || next <= cursor) break;
        cursor = next;
        (void)hios_ext2_inode_read(&volume, entry.inode,
                                   ext2_workspace, sizeof(ext2_workspace),
                                   &inode);
    }
}

static void fuzz_ext4(const hios_block_device_t *device)
{
    hios_ext4_probe_result_t probe;
    memset(&probe, 0, sizeof(probe));
    (void)hios_ext4_probe(device, 0u, device->block_count,
                          ext4_workspace, sizeof(ext4_workspace), &probe);

    hios_ext4_volume_t volume;
    memset(&volume, 0, sizeof(volume));
    if (hios_ext4_mount(device, 0u, device->block_count,
                        ext4_workspace, sizeof(ext4_workspace),
                        &volume) == HIOS_EXT4_OK) {
        hios_ext4_audit_result_t audit;
        (void)hios_ext4_audit(&volume, ext4_workspace,
                              sizeof(ext4_workspace), &audit);
        uint64_t cursor = 0u;
        for (unsigned i = 0u; i < 8u; ++i) {
            hios_ext4_dirent_t entry;
            uint64_t next = cursor;
            const hios_ext4_status_t status = hios_ext4_readdir(
                &volume, HIOS_EXT4_ROOT_INODE, cursor, &entry, &next,
                ext4_workspace, sizeof(ext4_workspace));
            if (status != HIOS_EXT4_OK || next <= cursor) break;
            cursor = next;
            hios_ext4_inode_t child;
            (void)hios_ext4_inode_read(
                &volume, entry.inode, ext4_workspace,
                sizeof(ext4_workspace), &child);
        }
    }

    hios_ext4_journal_reader_t reader;
    memset(&reader, 0, sizeof(reader));
    (void)hios_ext4_journal_reader_open(
        device, 0u, device->block_count,
        journal_superblock, sizeof(journal_superblock),
        journal_workspace, sizeof(journal_workspace), &reader);
}

static void fuzz_jbd2(const uint8_t *data, size_t size)
{
    if (size < HIOS_JBD2_SUPERBLOCK_BYTES) return;
    uint8_t uuid[16];
    memcpy(uuid, data, sizeof(uuid));
    const uint32_t block_sizes[] = {1024u, 2048u, 4096u};
    for (size_t i = 0u; i < sizeof(block_sizes) / sizeof(block_sizes[0]); ++i) {
        hios_jbd2_superblock_info_t info;
        (void)hios_jbd2_parse_superblock(
            data, size, block_sizes[i], (uint64_t)size, uuid, &info);
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    build_disk();
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (data == NULL || size > 1024u * 1024u) return 0;

    memset(gpt_workspace, 0, sizeof(gpt_workspace));
    memset(ext2_workspace, 0, sizeof(ext2_workspace));
    memset(ext4_workspace, 0, sizeof(ext4_workspace));
    memset(journal_superblock, 0, sizeof(journal_superblock));
    memset(journal_workspace, 0, sizeof(journal_workspace));
    memset(fatfs_workspace, 0, sizeof(fatfs_workspace));
    fuzz_jbd2(data, size);
    fuzz_valid_fat32_fixture(data, size);
    if (size < FUZZ_SECTOR_SIZE) return 0;

    const fuzz_image_t image = {.bytes = data, .length = size};
    const uint64_t sectors = (uint64_t)(size / FUZZ_SECTOR_SIZE);
    if (sectors == 0u) return 0;

    const hios_block_device_t device = {
        .context = (void *)&image,
        .block_count = sectors,
        .block_size = FUZZ_SECTOR_SIZE,
        .max_transfer_blocks = FUZZ_MAX_TRANSFER,
        .read = fuzz_read
    };

    fuzz_gpt_and_fatfs(&device);
    fuzz_ext2(&device);
    fuzz_ext4(&device);
    return 0;
}
