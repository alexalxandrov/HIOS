/* HIOS ext2 read-only filesystem access. SPDX-License-Identifier: MIT. */
#ifndef HIOS_EXT2_H
#define HIOS_EXT2_H
#include <stddef.h>
#include <stdint.h>
#include "hios_block.h"

#define HIOS_EXT2_ROOT_INODE 2u
#define HIOS_EXT2_MAX_NAME 255u
#define HIOS_EXT2_MAX_BLOCK_SIZE 4096u
#define HIOS_EXT2_WORKSPACE_BYTES(block_size) ((size_t)(block_size) * 2u)

typedef enum {
    HIOS_EXT2_OK = 0,
    HIOS_EXT2_BAD_ARGUMENT = -1,
    HIOS_EXT2_BLOCK_ERROR = -2,
    HIOS_EXT2_BAD_SUPERBLOCK = -3,
    HIOS_EXT2_UNSUPPORTED = -4,
    HIOS_EXT2_OUT_OF_RANGE = -5,
    HIOS_EXT2_CORRUPT_METADATA = -6,
    HIOS_EXT2_BUFFER_TOO_SMALL = -7,
    HIOS_EXT2_NOT_FOUND = -8,
    HIOS_EXT2_NOT_DIRECTORY = -9,
    HIOS_EXT2_NOT_REGULAR = -10,
    HIOS_EXT2_END_OF_DIRECTORY = -11
} hios_ext2_status_t;

typedef struct {
    const hios_block_device_t *device;
    uint64_t partition_start_lba;
    uint64_t partition_block_count;
    uint64_t filesystem_block_count;
    uint32_t block_size;
    uint32_t inode_count;
    uint32_t first_data_block;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint32_t inode_size;
    uint32_t group_count;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint32_t gdt_start_block;
    uint32_t root_inode;
} hios_ext2_volume_t;

typedef struct {
    uint16_t mode;
    uint32_t flags;
    uint64_t size;
    uint32_t block[15];
} hios_ext2_inode_t;

typedef struct {
    uint32_t inode;
    uint8_t file_type; /* ext2 dirent type when FILETYPE is enabled; else 0 */
    uint16_t name_length;
    char name[HIOS_EXT2_MAX_NAME + 1u];
} hios_ext2_dirent_t;

/*
 * Caller buffers: output objects/workspaces must be disjoint from the volume
 * object and its block-device descriptor. hios_ext2_read destination must
 * be disjoint from workspace; lookup name bytes must be disjoint from
 * workspace. Invalid overlaps return HIOS_EXT2_BAD_ARGUMENT.
 * workspace must contain two filesystem blocks; mount validates root inode 2.
 */
hios_ext2_status_t hios_ext2_mount(const hios_block_device_t *device,
                                   uint64_t partition_start_lba,
                                   uint64_t partition_block_count,
                                   void *workspace, size_t workspace_bytes,
                                   hios_ext2_volume_t *volume);

hios_ext2_status_t hios_ext2_inode_read(const hios_ext2_volume_t *volume,
                                        uint32_t inode_number,
                                        void *workspace, size_t workspace_bytes,
                                        hios_ext2_inode_t *inode);

/* Read-only regular-file data at any 64-bit offset. Sparse blocks return zeroes. */
hios_ext2_status_t hios_ext2_read(const hios_ext2_volume_t *volume,
                                  uint32_t inode_number, uint64_t offset,
                                  void *destination, size_t length,
                                  void *workspace, size_t workspace_bytes);

/*
 * Enumerate one directory entry at a time. Start cursor at zero and pass each
 * returned next_cursor to the next call. Deleted entries are skipped.
 * HIOS_EXT2_END_OF_DIRECTORY is a normal terminal result.
 */
hios_ext2_status_t hios_ext2_readdir(
    const hios_ext2_volume_t *volume, uint32_t directory_inode,
    uint64_t cursor, void *workspace, size_t workspace_bytes,
    hios_ext2_dirent_t *result, uint64_t *next_cursor);

/* Looks up exactly one name component in a directory. No path traversal or symlink following. */
hios_ext2_status_t hios_ext2_lookup(const hios_ext2_volume_t *volume,
                                    uint32_t directory_inode,
                                    const char *name, size_t name_length,
                                    void *workspace, size_t workspace_bytes,
                                    uint32_t *result_inode);
#endif
