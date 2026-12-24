/*
 * HIOS single-volume read-only VFS facade prototype.
 * Host-side only; handles are not seL4 capabilities or stable IPC ABI.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_VFS_H
#define HIOS_VFS_H

#include "hios_ext2.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HIOS_VFS_MAX_HANDLES 16u
#define HIOS_VFS_MAX_PATH 1024u
#define HIOS_VFS_MAX_PATH_DEPTH 32u
#define HIOS_VFS_RIGHT_READ 0x00000001u
#define HIOS_VFS_RIGHTS_READ_ONLY HIOS_VFS_RIGHT_READ

typedef enum {
    HIOS_VFS_OK = 0,
    HIOS_VFS_END_OF_DIRECTORY,
    HIOS_VFS_BAD_ARGUMENT,
    HIOS_VFS_NOT_INITIALIZED,
    HIOS_VFS_NOT_MOUNTED,
    HIOS_VFS_BAD_RIGHTS,
    HIOS_VFS_NOT_FOUND,
    HIOS_VFS_NOT_DIRECTORY,
    HIOS_VFS_IS_DIRECTORY,
    HIOS_VFS_UNSUPPORTED,
    HIOS_VFS_TOO_MANY_HANDLES,
    HIOS_VFS_STALE_HANDLE,
    HIOS_VFS_BUSY,
    HIOS_VFS_PATH_TOO_LONG,
    HIOS_VFS_PATH_TOO_DEEP,
    HIOS_VFS_OUT_OF_RANGE,
    HIOS_VFS_IO_ERROR,
    HIOS_VFS_CORRUPT_FILESYSTEM,
    HIOS_VFS_GENERATION_EXHAUSTED
} hios_vfs_status_t;

typedef struct {
    uint32_t slot;
    uint64_t generation;
    uint64_t mount_generation;
} hios_vfs_handle_t;

typedef struct {
    bool active;
    uint64_t generation;
    uint64_t mount_generation;
    hios_ext2_inode_t inode;
    uint64_t offset;
    uint64_t directory_cursor;
} hios_vfs_handle_slot_t;

typedef struct {
    bool initialized;
    bool mounted;
    uint64_t mount_generation;
    uint64_t next_handle_generation;
    uint32_t open_handles;
    const hios_block_session_t *session;
    void *workspace;
    size_t workspace_size;
    hios_ext2_fs_t filesystem;
    hios_ext2_inode_t root_inode;
    hios_vfs_handle_slot_t handles[HIOS_VFS_MAX_HANDLES];
} hios_vfs_t;

/* Initialize exactly once before mount; do not reinitialize an active mount. */
void hios_vfs_init(hios_vfs_t *vfs);

hios_vfs_status_t hios_vfs_mount_read_only(
    hios_vfs_t *vfs,
    const hios_block_session_t *session,
    void *workspace,
    size_t workspace_size);

hios_vfs_status_t hios_vfs_unmount(hios_vfs_t *vfs);

/* Absolute paths only. One volume, no symlink traversal, no write rights. */
hios_vfs_status_t hios_vfs_open_path(
    hios_vfs_t *vfs,
    const char *path,
    size_t path_length,
    uint32_t rights,
    hios_vfs_handle_t *handle_out);

hios_vfs_status_t hios_vfs_read(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    void *destination,
    size_t length,
    size_t *bytes_read_out);

hios_vfs_status_t hios_vfs_seek(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    uint64_t offset);

hios_vfs_status_t hios_vfs_readdir(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    hios_ext2_dirent_t *entry_out);

hios_vfs_status_t hios_vfs_rewinddir(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle);

hios_vfs_status_t hios_vfs_close(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle);

const char *hios_vfs_status_string(hios_vfs_status_t status);

#endif
