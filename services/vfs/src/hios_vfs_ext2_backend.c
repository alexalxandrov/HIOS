/* HIOS ext2 VFS namespace adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_namespace.h"

#include <string.h>

#define EXT2_MODE_TYPE 0xf000u
#define EXT2_MODE_DIRECTORY 0x4000u
#define EXT2_MODE_REGULAR 0x8000u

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

static hios_vfs_status_t ext2_backend_readdir(
    void *context, const char *path, size_t path_length, uint64_t cursor,
    hios_vfs_dirent_t *result, uint64_t *next_cursor)
{
    if (context == NULL || path == NULL || result == NULL ||
        next_cursor == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    const hios_vfs_t *vfs = context;
    hios_vfs_stat_t directory_stat;
    hios_vfs_status_t status = hios_vfs_lookup(
        vfs, path, path_length, &directory_stat);
    if (status != HIOS_VFS_OK) return status;

    hios_ext2_dirent_t ext2_entry;
    uint64_t ext2_next = cursor;
    const hios_ext2_status_t ext2_status = hios_ext2_readdir(
        vfs->volume, directory_stat.inode, cursor,
        vfs->workspace, vfs->workspace_bytes, &ext2_entry, &ext2_next);
    if (ext2_status == HIOS_EXT2_END_OF_DIRECTORY) {
        *next_cursor = ext2_next;
        return HIOS_VFS_END_OF_DIRECTORY;
    }
    if (ext2_status == HIOS_EXT2_BUFFER_TOO_SMALL)
        return HIOS_VFS_BUFFER_TOO_SMALL;
    if (ext2_status == HIOS_EXT2_NOT_DIRECTORY)
        return HIOS_VFS_NOT_DIRECTORY;
    if (ext2_status != HIOS_EXT2_OK)
        return ext2_status == HIOS_EXT2_NOT_FOUND
            ? HIOS_VFS_NOT_FOUND : HIOS_VFS_CORRUPT;

    const size_t separator = path_length == 1u && path[0] == '/' ? 0u : 1u;
    if (path_length > HIOS_VFS_MAX_PATH_BYTES ||
        separator + path_length + ext2_entry.name_length >
            HIOS_VFS_MAX_PATH_BYTES)
        return HIOS_VFS_PATH_TOO_LONG;
    char child_path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    memcpy(child_path, path, path_length);
    size_t child_length = path_length;
    if (separator != 0u) child_path[child_length++] = '/';
    memcpy(child_path + child_length, ext2_entry.name,
           ext2_entry.name_length);
    child_length += ext2_entry.name_length;
    child_path[child_length] = '\0';

    hios_vfs_stat_t child_stat;
    status = hios_vfs_lookup(vfs, child_path, child_length, &child_stat);
    if (status != HIOS_VFS_OK) return status;

    hios_vfs_dirent_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.type = (child_stat.mode & EXT2_MODE_TYPE) == EXT2_MODE_DIRECTORY
        ? HIOS_VFS_NODE_DIRECTORY : HIOS_VFS_NODE_REGULAR;
    candidate.size = child_stat.size;
    candidate.flags = child_stat.flags;
    candidate.name_length = ext2_entry.name_length;
    memcpy(candidate.name, ext2_entry.name, ext2_entry.name_length);
    *result = candidate;
    *next_cursor = ext2_next;
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t ext2_ops = {
    .stat = ext2_backend_stat,
    .read = ext2_backend_read,
    .readdir = ext2_backend_readdir
};

const hios_vfs_backend_ops_t *hios_vfs_ext2_backend(void)
{
    return &ext2_ops;
}
