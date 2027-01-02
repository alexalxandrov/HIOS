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
    case HIOS_EXT4_ALREADY_EXISTS: return HIOS_VFS_ALREADY_EXISTS;
    case HIOS_EXT4_NO_SPACE: return HIOS_VFS_NO_CAPACITY;
    case HIOS_EXT4_NOT_EMPTY: return HIOS_VFS_NOT_EMPTY;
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
        ranges_overlap(volume, sizeof(*volume), workspace, workspace_bytes) ||
        (volume->device != NULL &&
         (ranges_overlap(backend, sizeof(*backend), volume->device,
                         sizeof(*volume->device)) ||
          ranges_overlap(volume, sizeof(*volume), volume->device,
                         sizeof(*volume->device)) ||
          ranges_overlap(workspace, workspace_bytes, volume->device,
                         sizeof(*volume->device)))))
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



/*
 * Resolve the directory containing a final path component. The bounded
 * writable profile keeps all newly allocated inodes in group zero, but the
 * lookup path itself may descend through the existing directory tree.
 */
static hios_vfs_status_t ext4_resolve_parent_component(
    const hios_vfs_ext4_backend_t *backend,
    const char *path, size_t path_length,
    uint32_t *parent_inode_number,
    const char **name, size_t *name_length)
{
    if (backend == NULL || path == NULL || parent_inode_number == NULL ||
        name == NULL || name_length == NULL ||
        path_length < 2u || path_length > HIOS_VFS_MAX_PATH_BYTES ||
        path[0] != '/' || path[1] == '/' || path[path_length - 1u] == '/')
        return HIOS_VFS_INVALID_PATH;

    size_t separator = path_length;
    while (separator > 0u && path[separator - 1u] != '/') --separator;
    if (separator == 0u || separator >= path_length)
        return HIOS_VFS_INVALID_PATH;

    const size_t component_start = separator;
    const size_t component_length = path_length - component_start;
    const size_t parent_length = separator == 1u ? 1u : separator - 1u;
    if (component_length == 0u || component_length > HIOS_EXT4_MAX_NAME ||
        (component_length == 1u && path[component_start] == '.') ||
        (component_length == 2u && path[component_start] == '.' &&
         path[component_start + 1u] == '.'))
        return HIOS_VFS_INVALID_PATH;

    for (size_t i = 1u; i < path_length; ++i) {
        if (path[i] == '/' && (i + 1u == path_length || path[i + 1u] == '/'))
            return HIOS_VFS_INVALID_PATH;
    }

    hios_ext4_inode_t parent;
    uint32_t inode_number = 0u;
    const hios_vfs_status_t status = resolve_path(
        backend, path, parent_length, &parent, &inode_number);
    if (status != HIOS_VFS_OK) return status;
    if ((parent.mode & EXT4_MODE_TYPE) != EXT4_MODE_DIRECTORY)
        return HIOS_VFS_NOT_DIRECTORY;

    *parent_inode_number = inode_number;
    *name = path + component_start;
    *name_length = component_length;
    return HIOS_VFS_OK;
}


static hios_vfs_status_t ext4_writer_ready(
    const hios_vfs_ext4_backend_t *backend)
{
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    if (backend->writer_enabled != 1u || backend->write_volume == NULL ||
        backend->journal_reader == NULL ||
        backend->write_fs_block == NULL || backend->flush == NULL ||
        backend->write_workspace == NULL ||
        backend->candidate_entries == NULL ||
        backend->verified_entries == NULL ||
        backend->replacement_buffer == NULL)
        return HIOS_VFS_UNSUPPORTED;
    if (backend->write_volume->recovery_required != 0u ||
        backend->journal_reader->volume.recovery_required != 0u)
        return HIOS_VFS_BUSY;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t ext4_backend_create(
    void *context, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    uint32_t inode_number = 0u;
    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_create_file_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, data, data_length,
        backend->write_fs_block, backend->flush, backend->write_context,
        backend->write_workspace, backend->write_workspace_bytes,
        backend->candidate_entries, backend->verified_entries,
        &inode_number, &result));
}


static hios_vfs_status_t ext4_backend_mkdir(
    void *context, const char *path, size_t path_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    uint32_t inode_number = 0u;
    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_create_directory_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, backend->write_fs_block, backend->flush,
        backend->write_context, backend->write_workspace,
        backend->write_workspace_bytes, backend->candidate_entries,
        backend->verified_entries, &inode_number, &result));
}

static hios_vfs_status_t ext4_backend_write(
    void *context, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_overwrite_file_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, data, data_length,
        backend->write_fs_block, backend->flush, backend->write_context,
        backend->write_workspace, backend->write_workspace_bytes,
        backend->candidate_entries, backend->verified_entries, &result));
}


static hios_vfs_status_t ext4_backend_append(
    void *context, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_append_file_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, data, data_length,
        backend->replacement_buffer, backend->replacement_capacity,
        backend->write_fs_block, backend->flush, backend->write_context,
        backend->write_workspace, backend->write_workspace_bytes,
        backend->candidate_entries, backend->verified_entries, &result));
}


static hios_vfs_status_t ext4_backend_truncate(
    void *context, const char *path, size_t path_length, uint64_t new_size)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_truncate_file_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, new_size,
        backend->replacement_buffer, backend->replacement_capacity,
        backend->write_fs_block, backend->flush, backend->write_context,
        backend->write_workspace, backend->write_workspace_bytes,
        backend->candidate_entries, backend->verified_entries, &result));
}


static hios_vfs_status_t ext4_backend_rename(
    void *context,
    const char *old_path, size_t old_path_length,
    const char *new_path, size_t new_path_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t old_parent = 0u, new_parent = 0u;
    const char *old_name = NULL, *new_name = NULL;
    size_t old_name_length = 0u, new_name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, old_path, old_path_length,
        &old_parent, &old_name, &old_name_length);
    if (status != HIOS_VFS_OK) return status;
    status = ext4_resolve_parent_component(
        backend, new_path, new_path_length,
        &new_parent, &new_name, &new_name_length);
    if (status != HIOS_VFS_OK) return status;
    if (old_parent != new_parent) return HIOS_VFS_UNSUPPORTED;

    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_rename_file_at(
        backend->write_volume, backend->journal_reader, old_parent,
        old_name, old_name_length, new_name, new_name_length,
        backend->write_fs_block, backend->flush, backend->write_context,
        backend->write_workspace, backend->write_workspace_bytes,
        backend->candidate_entries, backend->verified_entries, &result));
}


static hios_vfs_status_t ext4_backend_unlink(
    void *context, const char *path, size_t path_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_unlink_file_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, backend->write_fs_block, backend->flush,
        backend->write_context, backend->write_workspace,
        backend->write_workspace_bytes, backend->candidate_entries,
        backend->verified_entries, &result));
}


static hios_vfs_status_t ext4_backend_rmdir(
    void *context, const char *path, size_t path_length)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;

    uint32_t parent_inode = 0u;
    const char *name = NULL;
    size_t name_length = 0u;
    status = ext4_resolve_parent_component(
        backend, path, path_length, &parent_inode, &name, &name_length);
    if (status != HIOS_VFS_OK) return status;

    hios_ext4_write_result_t result;
    return map_ext4_status(hios_ext4_remove_directory_at(
        backend->write_volume, backend->journal_reader, parent_inode,
        name, name_length, backend->write_fs_block, backend->flush,
        backend->write_context, backend->write_workspace,
        backend->write_workspace_bytes, backend->candidate_entries,
        backend->verified_entries, &result));
}

static hios_vfs_status_t ext4_backend_sync(void *context)
{
    const hios_vfs_ext4_backend_t *backend = context;
    if (backend == NULL) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = ext4_writer_ready(backend);
    if (status != HIOS_VFS_OK) return status;
    return map_ext4_status(hios_ext4_sync(
        backend->write_volume, backend->journal_reader,
        backend->flush, backend->write_context,
        backend->write_workspace, backend->write_workspace_bytes));
}

static const hios_vfs_backend_ops_t ext4_rw_ops = {
    .stat = ext4_backend_stat,
    .read = ext4_backend_read,
    .opendir = ext4_backend_opendir,
    .readdir = ext4_backend_readdir,
    .closedir = ext4_backend_closedir,
    .create = ext4_backend_create,
    .mkdir = ext4_backend_mkdir,
    .write = ext4_backend_write,
    .append = ext4_backend_append,
    .truncate = ext4_backend_truncate,
    .rename = ext4_backend_rename,
    .unlink = ext4_backend_unlink,
    .rmdir = ext4_backend_rmdir,
    .sync = ext4_backend_sync
};

/* Compact runtime profile: the isolated child currently exposes only the
 * mutation operations covered by its bounded FS-06 QEMU acceptance path.
 * The full host adapter above remains available to offline/host tests. */
static const hios_vfs_backend_ops_t ext4_rw_core_ops = {
    .stat = ext4_backend_stat,
    .read = ext4_backend_read,
    .create = ext4_backend_create,
    .write = ext4_backend_write,
    .sync = ext4_backend_sync
};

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

const hios_vfs_backend_ops_t *hios_vfs_ext4_backend_rw(
    const hios_vfs_ext4_backend_t *backend)
{
    return backend != NULL && backend->writer_enabled == 1u
        ? &ext4_rw_ops : &ext4_ops;
}

const hios_vfs_backend_ops_t *hios_vfs_ext4_backend_rw_core(
    const hios_vfs_ext4_backend_t *backend)
{
    return backend != NULL && backend->writer_enabled == 1u
        ? &ext4_rw_core_ops : &ext4_ops;
}


hios_vfs_status_t hios_vfs_ext4_backend_init_rw(
    hios_vfs_ext4_backend_t *backend,
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *journal_reader,
    void *read_workspace,
    size_t read_workspace_bytes,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *write_workspace,
    size_t write_workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    void *replacement_buffer,
    size_t replacement_capacity)
{
    const size_t plan_bytes =
        sizeof(*candidate_entries) * HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES;
    if (backend == NULL || volume == NULL || journal_reader == NULL ||
        read_workspace == NULL || write_fs_block == NULL || flush == NULL ||
        write_context == NULL || write_workspace == NULL ||
        candidate_entries == NULL || verified_entries == NULL ||
        replacement_buffer == NULL ||
        ranges_overlap(backend, sizeof(*backend), volume, sizeof(*volume)) ||
        (volume->device != NULL &&
         (ranges_overlap(backend, sizeof(*backend), volume->device,
                         sizeof(*volume->device)) ||
          ranges_overlap(volume, sizeof(*volume), volume->device,
                         sizeof(*volume->device)))) ||
        ranges_overlap(backend, sizeof(*backend), journal_reader,
                       sizeof(*journal_reader)) ||
        ranges_overlap(backend, sizeof(*backend), read_workspace,
                       read_workspace_bytes) ||
        ranges_overlap(backend, sizeof(*backend), write_workspace,
                       write_workspace_bytes) ||
        ranges_overlap(backend, sizeof(*backend), candidate_entries, plan_bytes) ||
        ranges_overlap(backend, sizeof(*backend), verified_entries, plan_bytes) ||
        ranges_overlap(backend, sizeof(*backend), replacement_buffer,
                       replacement_capacity))
        return HIOS_VFS_BAD_ARGUMENT;

    /* Read I/O is serialized; read_workspace may be the reader's workspace.
     * Every writable workspace and manifest is private and pairwise disjoint. */
    const struct { const void *pointer; size_t bytes; } private_ranges[] = {
        { volume, sizeof(*volume) },
        { volume->device, volume->device != NULL ? sizeof(*volume->device) : 0u },
        { journal_reader, sizeof(*journal_reader) },
        { write_workspace, write_workspace_bytes },
        { candidate_entries, plan_bytes },
        { verified_entries, plan_bytes },
        { replacement_buffer, replacement_capacity }
    };
    for (size_t i = 0u; i < sizeof(private_ranges) / sizeof(private_ranges[0]); ++i) {
        if (ranges_overlap(read_workspace, read_workspace_bytes,
                           private_ranges[i].pointer, private_ranges[i].bytes))
            return HIOS_VFS_BAD_ARGUMENT;
        for (size_t j = i + 1u;
             j < sizeof(private_ranges) / sizeof(private_ranges[0]); ++j) {
            if (ranges_overlap(private_ranges[i].pointer,
                               private_ranges[i].bytes,
                               private_ranges[j].pointer,
                               private_ranges[j].bytes))
                return HIOS_VFS_BAD_ARGUMENT;
        }
    }
    if (journal_reader->magic != UINT32_C(0x484a5231) ||
        journal_reader->workspace == NULL ||
        journal_reader->volume.magic != UINT32_C(0x48344556) ||
        journal_reader->volume.device != volume->device ||
        journal_reader->volume.partition_start_lba != volume->partition_start_lba ||
        journal_reader->volume.partition_block_count != volume->partition_block_count ||
        journal_reader->volume.filesystem_block_count != volume->filesystem_block_count ||
        journal_reader->volume.block_size != volume->block_size ||
        memcmp(journal_reader->volume.uuid, volume->uuid, sizeof(volume->uuid)) != 0)
        return HIOS_VFS_BAD_ARGUMENT;
    if (volume->magic != UINT32_C(0x48344556) ||
        volume->device == NULL || volume->block_size == 0u ||
        volume->recovery_required != 0u ||
        journal_reader->volume.recovery_required != 0u)
        return HIOS_VFS_CORRUPT;
    if (read_workspace_bytes < (size_t)volume->block_size * 2u ||
        write_workspace_bytes < (size_t)volume->block_size * 16u ||
        replacement_capacity < (size_t)volume->block_size *
            HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS)
        return HIOS_VFS_BUFFER_TOO_SMALL;

    const hios_vfs_ext4_backend_t candidate = {
        .volume = volume,
        .workspace = read_workspace,
        .workspace_bytes = read_workspace_bytes,
        .write_volume = volume,
        .journal_reader = journal_reader,
        .write_fs_block = write_fs_block,
        .flush = flush,
        .write_context = write_context,
        .write_workspace = write_workspace,
        .write_workspace_bytes = write_workspace_bytes,
        .candidate_entries = candidate_entries,
        .verified_entries = verified_entries,
        .replacement_buffer = replacement_buffer,
        .replacement_capacity = replacement_capacity,
        .writer_enabled = 1u
    };
    *backend = candidate;
    return HIOS_VFS_OK;
}
