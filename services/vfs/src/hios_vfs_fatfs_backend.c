/* HIOS FatFs VFS namespace adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_namespace.h"
#include "hios_fatfs.h"

#include <string.h>

_Static_assert(sizeof(hios_fatfs_dir_t) <= HIOS_VFS_BACKEND_DIR_STATE_BYTES,
               "FatFs directory state must fit a VFS directory handle");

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

static hios_vfs_status_t fatfs_backend_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(hios_fatfs_dir_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    return map_fatfs_status(hios_fatfs_dir_open(
        (hios_fatfs_volume_t *)context, path, path_length,
        (hios_fatfs_dir_t *)state));
}

static hios_vfs_status_t fatfs_backend_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    (void)path;
    (void)path_length;
    if (context == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    hios_fatfs_dir_t *directory = state;
    if (directory->open == 0u || directory->volume != context)
        return HIOS_VFS_STALE_HANDLE;

    hios_fatfs_dirent_t fat_entry;
    int has_entry = 0;
    const hios_fatfs_status_t status = hios_fatfs_dir_next(
        directory, &fat_entry, &has_entry);
    if (status != HIOS_FATFS_OK) return map_fatfs_status(status);
    if (has_entry == 0) return HIOS_VFS_END_OF_DIRECTORY;

    size_t name_length = 0u;
    while (name_length < sizeof(fat_entry.name) &&
           fat_entry.name[name_length] != '\0')
        ++name_length;
    if (name_length == 0u || name_length > HIOS_VFS_MAX_NAME_BYTES)
        return HIOS_VFS_CORRUPT;

    hios_vfs_dirent_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.type = (fat_entry.attributes & AM_DIR) != 0u
        ? HIOS_VFS_NODE_DIRECTORY : HIOS_VFS_NODE_REGULAR;
    candidate.size = fat_entry.size;
    candidate.flags = fat_entry.attributes;
    candidate.name_length = (uint16_t)name_length;
    memcpy(candidate.name, fat_entry.name, name_length);
    *result = candidate;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t fatfs_backend_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(hios_fatfs_dir_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    hios_fatfs_dir_t *directory = state;
    if (directory->open == 0u || directory->volume != context)
        return HIOS_VFS_STALE_HANDLE;
    const hios_vfs_status_t status = map_fatfs_status(
        hios_fatfs_dir_close(directory));
    if (status == HIOS_VFS_OK) memset(state, 0, state_bytes);
    return status;
}

static const hios_vfs_backend_ops_t fatfs_ops = {
    .stat = fatfs_backend_stat,
    .read = fatfs_backend_read,
    .opendir = fatfs_backend_opendir,
    .readdir = fatfs_backend_readdir,
    .closedir = fatfs_backend_closedir
};

const hios_vfs_backend_ops_t *hios_vfs_fatfs_backend(void)
{
    return &fatfs_ops;
}
