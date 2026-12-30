/* HIOS ext2 VFS namespace adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_namespace.h"

#include <string.h>

#define EXT2_MODE_TYPE 0xf000u
#define EXT2_MODE_DIRECTORY 0x4000u
#define EXT2_MODE_REGULAR 0x8000u

typedef struct {
    uint32_t inode;
    uint64_t cursor;
    uint8_t active;
} ext2_directory_state_t;

_Static_assert(sizeof(ext2_directory_state_t) <= HIOS_VFS_BACKEND_DIR_STATE_BYTES,
               "ext2 directory state must fit a VFS directory handle");

static hios_vfs_status_t ext2_backend_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    if (context == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_stat_t stat;
    const hios_vfs_status_t status = hios_vfs_lookup(
        (const hios_vfs_t *)context, path, path_length, &stat);
    if (status != HIOS_VFS_OK) return status;

    const uint16_t type = (uint16_t)(stat.mode & EXT2_MODE_TYPE);
    if (type == EXT2_MODE_DIRECTORY)
        result->type = HIOS_VFS_NODE_DIRECTORY;
    else if (type == EXT2_MODE_REGULAR)
        result->type = HIOS_VFS_NODE_REGULAR;
    else
        return HIOS_VFS_UNSUPPORTED;
    result->size = stat.size;
    result->flags = stat.flags;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext2_backend_read(
    void *context, const char *path, size_t path_length,
    uint64_t offset, void *destination, size_t capacity,
    size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    if (capacity == 0u) return HIOS_VFS_OK;
    const hios_vfs_status_t status = hios_vfs_read(
        (const hios_vfs_t *)context, path, path_length,
        offset, destination, capacity);
    if (status == HIOS_VFS_OK) *bytes_read = capacity;
    return status;
}

static hios_vfs_status_t ext2_backend_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(ext2_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    hios_vfs_stat_t stat;
    const hios_vfs_status_t status = hios_vfs_lookup(
        (const hios_vfs_t *)context, path, path_length, &stat);
    if (status != HIOS_VFS_OK) return status;
    if ((stat.mode & EXT2_MODE_TYPE) != EXT2_MODE_DIRECTORY)
        return HIOS_VFS_NOT_DIRECTORY;
    ext2_directory_state_t candidate = {
        .inode = stat.inode, .cursor = 0u, .active = 1u
    };
    memset(state, 0, state_bytes);
    memcpy(state, &candidate, sizeof(candidate));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext2_backend_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    if (context == NULL || path == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    ext2_directory_state_t *directory = state;
    if (directory->active != 1u || directory->inode == 0u)
        return HIOS_VFS_STALE_HANDLE;

    const hios_vfs_t *vfs = context;
    hios_ext2_dirent_t ext2_entry;
    uint64_t next_cursor = directory->cursor;
    const hios_ext2_status_t ext2_status = hios_ext2_readdir(
        vfs->volume, directory->inode, directory->cursor,
        vfs->workspace, vfs->workspace_bytes, &ext2_entry, &next_cursor);
    if (ext2_status == HIOS_EXT2_END_OF_DIRECTORY)
        return HIOS_VFS_END_OF_DIRECTORY;
    if (ext2_status == HIOS_EXT2_BUFFER_TOO_SMALL)
        return HIOS_VFS_BUFFER_TOO_SMALL;
    if (ext2_status == HIOS_EXT2_NOT_DIRECTORY)
        return HIOS_VFS_NOT_DIRECTORY;
    if (ext2_status != HIOS_EXT2_OK)
        return ext2_status == HIOS_EXT2_NOT_FOUND
            ? HIOS_VFS_NOT_FOUND : HIOS_VFS_CORRUPT;

    (void)path;
    (void)path_length;
    hios_ext2_inode_t child_inode;
    const hios_ext2_status_t inode_status = hios_ext2_inode_read(
        vfs->volume, ext2_entry.inode, vfs->workspace,
        vfs->workspace_bytes, &child_inode);
    if (inode_status != HIOS_EXT2_OK) {
        switch (inode_status) {
        case HIOS_EXT2_NOT_FOUND: return HIOS_VFS_NOT_FOUND;
        case HIOS_EXT2_BUFFER_TOO_SMALL: return HIOS_VFS_BUFFER_TOO_SMALL;
        case HIOS_EXT2_BLOCK_ERROR: return HIOS_VFS_IO_ERROR;
        default: return HIOS_VFS_CORRUPT;
        }
    }
    const uint16_t child_type = child_inode.mode & EXT2_MODE_TYPE;
    if (child_type != EXT2_MODE_DIRECTORY && child_type != EXT2_MODE_REGULAR)
        return HIOS_VFS_UNSUPPORTED;

    hios_vfs_dirent_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.type = child_type == EXT2_MODE_DIRECTORY
        ? HIOS_VFS_NODE_DIRECTORY : HIOS_VFS_NODE_REGULAR;
    candidate.size = child_inode.size;
    candidate.flags = child_inode.flags;
    candidate.name_length = ext2_entry.name_length;
    memcpy(candidate.name, ext2_entry.name, ext2_entry.name_length);
    directory->cursor = next_cursor;
    *result = candidate;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext2_backend_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(ext2_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    ext2_directory_state_t *directory = state;
    if (directory->active != 1u) return HIOS_VFS_STALE_HANDLE;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t ext2_ops = {
    .stat = ext2_backend_stat,
    .read = ext2_backend_read,
    .opendir = ext2_backend_opendir,
    .readdir = ext2_backend_readdir,
    .closedir = ext2_backend_closedir
};

const hios_vfs_backend_ops_t *hios_vfs_ext2_backend(void)
{
    return &ext2_ops;
}
