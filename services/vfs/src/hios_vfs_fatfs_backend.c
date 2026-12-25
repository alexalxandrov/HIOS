/* HIOS FatFs VFS namespace adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_namespace.h"
#include "hios_fatfs.h"

static hios_vfs_status_t map_fatfs_status(hios_fatfs_status_t status)
{
    switch (status) {
    case HIOS_FATFS_OK: return HIOS_VFS_OK;
    case HIOS_FATFS_BAD_ARGUMENT: return HIOS_VFS_BAD_ARGUMENT;
    case HIOS_FATFS_NOT_MOUNTED: return HIOS_VFS_NO_MOUNT;
    case HIOS_FATFS_NO_FILESYSTEM:
    case HIOS_FATFS_GPT_ERROR:
    case HIOS_FATFS_CORRUPT: return HIOS_VFS_CORRUPT;
    case HIOS_FATFS_BAD_PATH: return HIOS_VFS_INVALID_PATH;
    case HIOS_FATFS_NOT_FOUND: return HIOS_VFS_NOT_FOUND;
    case HIOS_FATFS_NOT_DIRECTORY: return HIOS_VFS_NOT_DIRECTORY;
    case HIOS_FATFS_BUFFER_TOO_SMALL: return HIOS_VFS_BUFFER_TOO_SMALL;
    case HIOS_FATFS_IO_ERROR: return HIOS_VFS_IO_ERROR;
    case HIOS_FATFS_UNSUPPORTED: return HIOS_VFS_UNSUPPORTED;
    case HIOS_FATFS_READ_ONLY: return HIOS_VFS_UNSUPPORTED;
    case HIOS_FATFS_BUSY: return HIOS_VFS_BUSY;
    default: return HIOS_VFS_CORRUPT;
    }
}

static hios_vfs_status_t fatfs_backend_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    if (context == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    hios_fatfs_stat_t stat;
    const hios_fatfs_status_t status = hios_fatfs_stat(
        (hios_fatfs_volume_t *)context, path, path_length, &stat);
    if (status != HIOS_FATFS_OK) return map_fatfs_status(status);
    result->type = (stat.attributes & AM_DIR) != 0u
        ? HIOS_VFS_NODE_DIRECTORY : HIOS_VFS_NODE_REGULAR;
    result->size = stat.size;
    result->flags = stat.attributes;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t fatfs_backend_read(
    void *context, const char *path, size_t path_length,
    uint64_t offset, void *destination, size_t capacity,
    size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    return map_fatfs_status(hios_fatfs_read_file(
        (hios_fatfs_volume_t *)context, path, path_length,
        offset, destination, capacity, bytes_read));
}

static const hios_vfs_backend_ops_t fatfs_ops = {
    .stat = fatfs_backend_stat,
    .read = fatfs_backend_read,
    .readdir = NULL
};

const hios_vfs_backend_ops_t *hios_vfs_fatfs_backend(void)
{
    return &fatfs_ops;
}
