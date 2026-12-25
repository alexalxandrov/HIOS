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

static const hios_vfs_backend_ops_t ext2_ops = {
    ext2_backend_stat,
    ext2_backend_read
};

const hios_vfs_backend_ops_t *hios_vfs_ext2_backend(void)
{
    return &ext2_ops;
}
