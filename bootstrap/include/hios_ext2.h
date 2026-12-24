/*
 * HIOS ext2 read-only parser prototype.
 * Host/image-backed only; no write, repair, journal replay or stable ABI.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_EXT2_H
#define HIOS_EXT2_H

#include "hios_block.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HIOS_EXT2_MIN_BLOCK_SIZE 1024u
#define HIOS_EXT2_MAX_BLOCK_SIZE 4096u
#define HIOS_EXT2_MAX_GROUPS 4096u
#define HIOS_EXT2_INODE_POINTERS 15u
#define HIOS_EXT2_NAME_MAX 255u
#define HIOS_EXT2_WORKSPACE_SIZE (2u * HIOS_EXT2_MAX_BLOCK_SIZE)

typedef enum {
    HIOS_EXT2_OK = 0,
    HIOS_EXT2_END_OF_DIRECTORY,
    HIOS_EXT2_BAD_ARGUMENT,
    HIOS_EXT2_BAD_DEVICE,
    HIOS_EXT2_WORKSPACE_TOO_SMALL,
    HIOS_EXT2_IO_ERROR,
    HIOS_EXT2_BAD_SUPERBLOCK,
    HIOS_EXT2_UNSUPPORTED_FEATURE,
    HIOS_EXT2_BAD_GEOMETRY,
    HIOS_EXT2_BAD_GROUP_DESCRIPTOR,
    HIOS_EXT2_BAD_INODE,
    HIOS_EXT2_UNSUPPORTED_INODE,
    HIOS_EXT2_BAD_BLOCK_POINTER,
    HIOS_EXT2_BAD_DIRECTORY,
    HIOS_EXT2_OUT_OF_RANGE,
    HIOS_EXT2_BUFFER_TOO_SMALL,
    HIOS_EXT2_NOT_FOUND
} hios_ext2_status_t;

typedef struct {
    const hios_block_session_t *session;
    uint64_t block_count;
    uint32_t inode_count;
    uint32_t first_data_block;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint32_t group_count;
    uint32_t block_size;
    uint32_t inode_size;
    uint32_t first_inode;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint64_t group_descriptor_start;
    bool mounted;
} hios_ext2_fs_t;

typedef struct {
    uint32_t inode_number;
    uint16_t mode;
    uint16_t links_count;
    uint32_t flags;
    uint32_t blocks_512;
    uint64_t size;
    uint32_t block[HIOS_EXT2_INODE_POINTERS];
} hios_ext2_inode_t;

typedef struct {
    uint32_t inode_number;
    uint8_t name_length;
    uint8_t file_type;
    char name[HIOS_EXT2_NAME_MAX + 1u];
} hios_ext2_dirent_t;

size_t hios_ext2_workspace_required(void);

hios_ext2_status_t hios_ext2_mount_read_only(
    const hios_block_session_t *session,
    void *workspace,
    size_t workspace_size,
    hios_ext2_fs_t *filesystem);

hios_ext2_status_t hios_ext2_read_inode(
    const hios_ext2_fs_t *filesystem,
    uint32_t inode_number,
    void *workspace,
    size_t workspace_size,
    hios_ext2_inode_t *inode_out);

hios_ext2_status_t hios_ext2_resolve_file_block(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *inode,
    uint64_t logical_block,
    void *workspace,
    size_t workspace_size,
    uint32_t *physical_block_out);

hios_ext2_status_t hios_ext2_read_file(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *inode,
    uint64_t offset,
    void *destination,
    size_t length,
    void *workspace,
    size_t workspace_size,
    size_t *bytes_read_out);

hios_ext2_status_t hios_ext2_directory_next(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *directory,
    uint64_t *cursor_offset,
    void *workspace,
    size_t workspace_size,
    hios_ext2_dirent_t *entry_out);

hios_ext2_status_t hios_ext2_lookup_name(
    const hios_ext2_fs_t *filesystem,
    const hios_ext2_inode_t *directory,
    const char *name,
    size_t name_length,
    void *workspace,
    size_t workspace_size,
    hios_ext2_inode_t *inode_out);

const char *hios_ext2_status_string(hios_ext2_status_t status);

#endif
