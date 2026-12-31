/* HIOS read-only FatFs storage bridge. SPDX-License-Identifier: MIT. */
#ifndef HIOS_FATFS_H
#define HIOS_FATFS_H

#include <stddef.h>
#include <stdint.h>

#include "hios_block.h"
#include "hios_gpt.h"
#include "ff.h"

#define HIOS_FATFS_MAX_PATH_BYTES 1024u
#define HIOS_FATFS_NAME_BYTES (FF_SFN_BUF + 1u)
#define HIOS_FATFS_GPT_WORKSPACE_BYTES (HIOS_GPT_MAX_ARRAY_BYTES + HIOS_BLOCK_MAX_SIZE)

typedef enum {
    HIOS_FATFS_OK = 0,
    HIOS_FATFS_BAD_ARGUMENT = -1,
    HIOS_FATFS_BUSY = -2,
    HIOS_FATFS_NOT_MOUNTED = -3,
    HIOS_FATFS_GPT_ERROR = -4,
    HIOS_FATFS_NO_FILESYSTEM = -5,
    HIOS_FATFS_BAD_PATH = -6,
    HIOS_FATFS_NOT_FOUND = -7,
    HIOS_FATFS_NOT_DIRECTORY = -8,
    HIOS_FATFS_BUFFER_TOO_SMALL = -9,
    HIOS_FATFS_IO_ERROR = -10,
    HIOS_FATFS_CORRUPT = -11,
    HIOS_FATFS_UNSUPPORTED = -12,
    HIOS_FATFS_READ_ONLY = -13
} hios_fatfs_status_t;

typedef struct {
    FATFS fs;
    hios_block_device_t device; /* copied descriptor; context remains borrowed */
    uint64_t first_lba;
    uint64_t partition_blocks;
    uint32_t generation;
    uint8_t mounted;
} hios_fatfs_volume_t;

typedef struct {
    uint32_t size;
    uint8_t attributes;
    uint16_t date;
    uint16_t time;
} hios_fatfs_stat_t;

typedef struct {
    char name[HIOS_FATFS_NAME_BYTES];
    uint32_t size;
    uint8_t attributes;
    uint16_t date;
    uint16_t time;
} hios_fatfs_dirent_t;

typedef struct {
    DIR handle;
    FILINFO info;
    hios_fatfs_volume_t *volume;
    uint32_t generation;
    uint8_t open;
} hios_fatfs_dir_t;

/*
 * Mount exactly one caller-selected, zero-based GPT partition as FAT32.
 * This prototype is a single-volume, serialized service: callers must not
 * enter FatFs concurrently. workspace is used only for bounded GPT checks.
 * Caller-owned outputs/handles must be disjoint from the volume and copied
 * device descriptor. read_file destination, bytes_read and path are pairwise
 * disjoint; dir_next outputs must be disjoint from the handle and each other.
 * Invalid overlaps return HIOS_FATFS_BAD_ARGUMENT.
 */
hios_fatfs_status_t hios_fatfs_mount_gpt(
    hios_fatfs_volume_t *volume, const hios_block_device_t *device,
    uint32_t partition_ordinal, void *workspace, size_t workspace_bytes);
hios_fatfs_status_t hios_fatfs_unmount(hios_fatfs_volume_t *volume);
int hios_fatfs_is_mounted(const hios_fatfs_volume_t *volume);

hios_fatfs_status_t hios_fatfs_stat(
    hios_fatfs_volume_t *volume, const char *path, size_t path_length,
    hios_fatfs_stat_t *result);
hios_fatfs_status_t hios_fatfs_read_file(
    hios_fatfs_volume_t *volume, const char *path, size_t path_length,
    uint64_t offset, void *destination, size_t length, size_t *bytes_read);

hios_fatfs_status_t hios_fatfs_dir_open(
    hios_fatfs_volume_t *volume, const char *path, size_t path_length,
    hios_fatfs_dir_t *directory);
hios_fatfs_status_t hios_fatfs_dir_next(
    hios_fatfs_dir_t *directory, hios_fatfs_dirent_t *entry, int *has_entry);
hios_fatfs_status_t hios_fatfs_dir_close(hios_fatfs_dir_t *directory);

#endif
