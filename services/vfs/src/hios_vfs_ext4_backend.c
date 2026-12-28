/* HIOS ext4 VFS adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_ext4_backend.h"

#include <stdint.h>
#include <string.h>

#define EXT4_MODE_TYPE UINT16_C(0xf000)
#define EXT4_MODE_DIRECTORY UINT16_C(0x4000)
#define EXT4_MODE_REGULAR UINT16_C(0x8000)
#define EXT4_FEATURE_COMPAT_HAS_JOURNAL UINT32_C(0x0004)

typedef struct {
    uint32_t inode;
    uint64_t cursor;
    uint8_t active;
} ext4_directory_state_t;

_Static_assert(sizeof(ext4_directory_state_t) <=
               HIOS_VFS_BACKEND_DIR_STATE_BYTES,
               "ext4 directory state must fit VFS directory handle");

static int ranges_overlap(const void *a, size_t a_bytes,
                          const void *b, size_t b_bytes)
{
    const uintptr_t left = (uintptr_t)a;
    const uintptr_t right = (uintptr_t)b;
    if (a_bytes > UINTPTR_MAX - left || b_bytes > UINTPTR_MAX - right)
        return 1;
    return left < right + b_bytes && right < left + a_bytes;
}

static hios_vfs_status_t map_ext4_status(hios_ext4_status_t status)
{
    switch (status) {
    case HIOS_EXT4_OK: return HIOS_VFS_OK;
    case HIOS_EXT4_BAD_ARGUMENT: return HIOS_VFS_BAD_ARGUMENT;
    case HIOS_EXT4_BLOCK_ERROR: return HIOS_VFS_IO_ERROR;
    case HIOS_EXT4_BAD_SUPERBLOCK:
    case HIOS_EXT4_CORRUPT_METADATA: return HIOS_VFS_CORRUPT;
    case HIOS_EXT4_UNSUPPORTED:
    case HIOS_EXT4_NEEDS_RECOVERY: return HIOS_VFS_UNSUPPORTED;
    case HIOS_EXT4_BAD_GEOMETRY:
    case HIOS_EXT4_BUFFER_TOO_SMALL: return HIOS_VFS_BUFFER_TOO_SMALL;
    case HIOS_EXT4_OUT_OF_RANGE: return HIOS_VFS_NOT_FOUND;
    case HIOS_EXT4_NOT_FOUND: return HIOS_VFS_NOT_FOUND;
    case HIOS_EXT4_NOT_REGULAR: return HIOS_VFS_NOT_REGULAR;
    case HIOS_EXT4_NOT_DIRECTORY: return HIOS_VFS_NOT_DIRECTORY;
    case HIOS_EXT4_END_OF_DIRECTORY: return HIOS_VFS_END_OF_DIRECTORY;
    default: return HIOS_VFS_CORRUPT;
    }
}

hios_vfs_status_t hios_vfs_ext4_backend_init(
    hios_vfs_ext4_backend_t *backend,
    const hios_ext4_volume_t *volume,
    void *workspace,
    size_t workspace_bytes)
{
    if (backend == NULL || volume == NULL || workspace == NULL ||
        ranges_overlap(backend, sizeof(*backend), volume, sizeof(*volume)) ||
        ranges_overlap(backend, sizeof(*backend), workspace, workspace_bytes) ||
        ranges_overlap(volume, sizeof(*volume), workspace, workspace_bytes))
        return HIOS_VFS_BAD_ARGUMENT;

    if (volume->magic != UINT32_C(0x48344556) ||
        volume->device == NULL || volume->block_size == 0u ||
        (volume->feature_compat != 0u &&
         volume->feature_compat != EXT4_FEATURE_COMPAT_HAS_JOURNAL) ||
        volume->recovery_required != 0u)
        return HIOS_VFS_CORRUPT;
    if (workspace_bytes < (size_t)volume->block_size * 2u)
        return HIOS_VFS_BUFFER_TOO_SMALL;

    hios_vfs_ext4_backend_t candidate = {
        .volume = volume,
        .workspace = workspace,
        .workspace_bytes = workspace_bytes
    };
    *backend = candidate;
    return HIOS_VFS_OK;
}

/*
 * Resolve one canonical absolute path without following symlinks. The ext4
 * lookup API resolves exactly one name component, so every intermediate inode
 * is checked as a directory before descent.
 */
static hios_vfs_status_t resolve_path(
    const hios_vfs_ext4_backend_t *backend,
    const char *path,
    size_t path_length,
    hios_ext4_inode_t *result_inode,
    uint32_t *result_number)
{
    if (backend == NULL || backend->volume == NULL ||
        backend->workspace == NULL || path == NULL ||
        result_inode == NULL || result_number == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length == 0u || path_length > HIOS_VFS_MAX_PATH_BYTES ||
        path[0] != '/')
        return HIOS_VFS_INVALID_PATH;

    uint32_t current_inode = HIOS_EXT4_ROOT_INODE;
    size_t offset = 1u;
    uint32_t components = 0u;

    while (offset < path_length) {
        while (offset < path_length && path[offset] == '/') ++offset;
        if (offset == path_length) break;

        const size_t component_start = offset;
        while (offset < path_length && path[offset] != '/') ++offset;
        const size_t component_length = offset - component_start;
        if (component_length == 0u ||
            component_length > HIOS_EXT4_MAX_NAME ||
            ++components > HIOS_VFS_MAX_COMPONENTS)
            return HIOS_VFS_INVALID_PATH;

        hios_ext4_inode_t current;
        hios_ext4_status_t ext_status = hios_ext4_inode_read(
            backend->volume, current_inode,
            backend->workspace, backend->workspace_bytes, &current);
        if (ext_status != HIOS_EXT4_OK)
            return map_ext4_status(ext_status);
        if ((current.mode & EXT4_MODE_TYPE) != EXT4_MODE_DIRECTORY)
            return HIOS_VFS_NOT_DIRECTORY;

        uint32_t next_inode = 0u;
        ext_status = hios_ext4_lookup(
            backend->volume, current_inode,
            path + component_start, component_length, &next_inode,
            backend->workspace, backend->workspace_bytes);
        if (ext_status != HIOS_EXT4_OK)
            return map_ext4_status(ext_status);
        current_inode = next_inode;
    }

    hios_ext4_status_t ext_status = hios_ext4_inode_read(
        backend->volume, current_inode,
        backend->workspace, backend->workspace_bytes, result_inode);
    if (ext_status != HIOS_EXT4_OK)
        return map_ext4_status(ext_status);
    *result_number = current_inode;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext4_backend_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    if (context == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    hios_ext4_inode_t inode;
    uint32_t inode_number = 0u;
    hios_vfs_status_t status = resolve_path(
        context, path, path_length, &inode, &inode_number);
    (void)inode_number;
    if (status != HIOS_VFS_OK) return status;

    const uint16_t type = inode.mode & EXT4_MODE_TYPE;
    hios_vfs_node_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    if (type == EXT4_MODE_DIRECTORY)
        candidate.type = HIOS_VFS_NODE_DIRECTORY;
    else if (type == EXT4_MODE_REGULAR)
        candidate.type = HIOS_VFS_NODE_REGULAR;
    else
        return HIOS_VFS_UNSUPPORTED;
    candidate.size = inode.size;
    candidate.flags = inode.flags;
    *result = candidate;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext4_backend_read(
    void *context, const char *path, size_t path_length,
    uint64_t offset, void *destination, size_t capacity,
    size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    if (capacity == 0u) return HIOS_VFS_OK;

    hios_ext4_inode_t inode;
    uint32_t inode_number = 0u;
    hios_vfs_status_t status = resolve_path(
        context, path, path_length, &inode, &inode_number);
    if (status != HIOS_VFS_OK) return status;
    if ((inode.mode & EXT4_MODE_TYPE) != EXT4_MODE_REGULAR)
        return HIOS_VFS_NOT_REGULAR;
    if (offset >= inode.size) return HIOS_VFS_OK;

    size_t request = capacity;
    if ((uint64_t)request > inode.size - offset)
        request = (size_t)(inode.size - offset);

    const hios_vfs_ext4_backend_t *backend = context;
    return map_ext4_status(hios_ext4_read(
        backend->volume, inode_number, offset, destination, request,
        bytes_read, backend->workspace, backend->workspace_bytes));
}

static hios_vfs_status_t ext4_backend_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(ext4_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;

    const hios_vfs_ext4_backend_t *backend = context;
    hios_ext4_inode_t inode;
    uint32_t inode_number = 0u;
    hios_vfs_status_t status = resolve_path(
        backend, path, path_length, &inode, &inode_number);
    if (status != HIOS_VFS_OK) return status;
    if ((inode.mode & EXT4_MODE_TYPE) != EXT4_MODE_DIRECTORY)
        return HIOS_VFS_NOT_DIRECTORY;

    const ext4_directory_state_t candidate = {
        .inode = inode_number,
        .cursor = 0u,
        .active = 1u
    };
    memset(state, 0, state_bytes);
    memcpy(state, &candidate, sizeof(candidate));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext4_backend_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    (void)path;
    (void)path_length;
    if (context == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    ext4_directory_state_t *directory = state;
    if (directory->active != 1u || directory->inode == 0u)
        return HIOS_VFS_STALE_HANDLE;

    const hios_vfs_ext4_backend_t *backend = context;
    hios_ext4_dirent_t ext4_entry;
    uint64_t next_cursor = directory->cursor;
    const hios_ext4_status_t ext_status = hios_ext4_readdir(
        backend->volume, directory->inode, directory->cursor,
        &ext4_entry, &next_cursor,
        backend->workspace, backend->workspace_bytes);
    if (ext_status != HIOS_EXT4_OK)
        return map_ext4_status(ext_status);

    hios_ext4_inode_t child;
    const hios_ext4_status_t child_status = hios_ext4_inode_read(
        backend->volume, ext4_entry.inode,
        backend->workspace, backend->workspace_bytes, &child);
    if (child_status != HIOS_EXT4_OK)
        return map_ext4_status(child_status);

    const uint16_t child_type = child.mode & EXT4_MODE_TYPE;
    hios_vfs_dirent_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    if (child_type == EXT4_MODE_DIRECTORY)
        candidate.type = HIOS_VFS_NODE_DIRECTORY;
    else if (child_type == EXT4_MODE_REGULAR)
        candidate.type = HIOS_VFS_NODE_REGULAR;
    else
        return HIOS_VFS_UNSUPPORTED;
    candidate.size = child.size;
    candidate.flags = child.flags;
    candidate.name_length = ext4_entry.name_length;
    memcpy(candidate.name, ext4_entry.name, ext4_entry.name_length);
    directory->cursor = next_cursor;
    *result = candidate;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext4_backend_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(ext4_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    ext4_directory_state_t *directory = state;
    if (directory->active != 1u)
        return HIOS_VFS_STALE_HANDLE;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t ext4_ops = {
    .stat = ext4_backend_stat,
    .read = ext4_backend_read,
    .opendir = ext4_backend_opendir,
    .readdir = ext4_backend_readdir,
    .closedir = ext4_backend_closedir
};

const hios_vfs_backend_ops_t *hios_vfs_ext4_backend(void)
{
    return &ext4_ops;
}
