/* HIOS bounded read-only VFS path layer. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_H
#define HIOS_VFS_H
#include <stddef.h>
#include <stdint.h>
#include "hios_ext2.h"

#ifndef HIOS_VFS_MAX_PATH_BYTES
#define HIOS_VFS_MAX_PATH_BYTES 1024u
#endif
#ifndef HIOS_VFS_MAX_COMPONENTS
#define HIOS_VFS_MAX_COMPONENTS 32u
#endif

typedef enum {
    HIOS_VFS_OK = 0,
    HIOS_VFS_BAD_ARGUMENT = -1,
    HIOS_VFS_INVALID_PATH = -2,
    HIOS_VFS_PATH_TOO_LONG = -3,
    HIOS_VFS_PATH_TOO_DEEP = -4,
    HIOS_VFS_NOT_FOUND = -5,
    HIOS_VFS_NOT_DIRECTORY = -6,
    HIOS_VFS_NOT_REGULAR = -7,
    HIOS_VFS_UNSUPPORTED = -8,
    HIOS_VFS_CORRUPT = -9,
    HIOS_VFS_BUFFER_TOO_SMALL = -10,
    HIOS_VFS_IO_ERROR = -11,
    HIOS_VFS_BUSY = -12,
    HIOS_VFS_NO_MOUNT = -13,
    HIOS_VFS_STALE_HANDLE = -14,
    HIOS_VFS_ALREADY_MOUNTED = -15,
    HIOS_VFS_NO_CAPACITY = -16,
    HIOS_VFS_PERMISSION_DENIED = -17,
    HIOS_VFS_END_OF_DIRECTORY = -18,
    HIOS_VFS_ALREADY_EXISTS = -19,
    HIOS_VFS_NOT_EMPTY = -20
} hios_vfs_status_t;

typedef struct {
    const hios_ext2_volume_t *volume; /* borrowed */
    void *workspace;                  /* borrowed, at least two ext2 blocks */
    size_t workspace_bytes;
} hios_vfs_t;

typedef struct {
    uint32_t inode;       /* ext2 inode number; low-level ext2 identity only */
    uint16_t mode;        /* ext2 mode bits; not a cross-backend permission ABI */
    uint64_t size;
    uint32_t flags;       /* ext2 inode flags */
} hios_vfs_stat_t;

/* vfs, volume, volume->device and workspace storage must be pairwise
 * disjoint; volume/workspace are borrowed. */
hios_vfs_status_t hios_vfs_init(hios_vfs_t *vfs,
                                const hios_ext2_volume_t *volume,
                                void *workspace, size_t workspace_bytes);

/* Canonical absolute paths only. result must be disjoint from path, vfs,
 * volume, volume->device and workspace. result is populated only after
 * successful lookup. */
hios_vfs_status_t hios_vfs_lookup(const hios_vfs_t *vfs,
                                  const char *path, size_t path_length,
                                  hios_vfs_stat_t *result);

/* Read-only regular-file read. Symlinks are not followed. destination must be
 * disjoint from path, vfs, volume, volume->device and workspace. A failed multi-block read may
 * have partially modified destination; discard it when the call returns error. */
hios_vfs_status_t hios_vfs_read(const hios_vfs_t *vfs,
                                const char *path, size_t path_length,
                                uint64_t offset, void *destination,
                                size_t length);
#endif
