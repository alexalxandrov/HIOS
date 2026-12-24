/*
 * Single-volume read-only VFS facade for the HIOS ext2 prototype.
 * SPDX-License-Identifier: MIT
 */
#include "hios_vfs.h"

#include <string.h>

#define EXT2_MODE_TYPE_MASK 0xf000u
#define EXT2_MODE_REGULAR 0x8000u
#define EXT2_MODE_DIRECTORY 0x4000u

static hios_vfs_status_t map_ext2_status(hios_ext2_status_t status)
{
    switch (status) {
    case HIOS_EXT2_OK:
        return HIOS_VFS_OK;
    case HIOS_EXT2_END_OF_DIRECTORY:
        return HIOS_VFS_END_OF_DIRECTORY;
    case HIOS_EXT2_NOT_FOUND:
        return HIOS_VFS_NOT_FOUND;
    case HIOS_EXT2_OUT_OF_RANGE:
        return HIOS_VFS_OUT_OF_RANGE;
    case HIOS_EXT2_IO_ERROR:
        return HIOS_VFS_IO_ERROR;
    case HIOS_EXT2_UNSUPPORTED_FEATURE:
    case HIOS_EXT2_UNSUPPORTED_INODE:
        return HIOS_VFS_UNSUPPORTED;
    case HIOS_EXT2_BAD_ARGUMENT:
    case HIOS_EXT2_BAD_DEVICE:
    case HIOS_EXT2_WORKSPACE_TOO_SMALL:
    case HIOS_EXT2_BUFFER_TOO_SMALL:
        return HIOS_VFS_BAD_ARGUMENT;
    case HIOS_EXT2_BAD_SUPERBLOCK:
    case HIOS_EXT2_BAD_GEOMETRY:
    case HIOS_EXT2_BAD_GROUP_DESCRIPTOR:
    case HIOS_EXT2_BAD_INODE:
    case HIOS_EXT2_BAD_BLOCK_POINTER:
    case HIOS_EXT2_BAD_DIRECTORY:
        return HIOS_VFS_CORRUPT_FILESYSTEM;
    }
    return HIOS_VFS_CORRUPT_FILESYSTEM;
}

void hios_vfs_init(hios_vfs_t *vfs)
{
    if (vfs == NULL) {
        return;
    }
    memset(vfs, 0, sizeof(*vfs));
    vfs->initialized = true;
    vfs->mount_generation = 1u;
    vfs->next_handle_generation = 1u;
}

hios_vfs_status_t hios_vfs_mount_read_only(
    hios_vfs_t *vfs,
    const hios_block_session_t *session,
    void *workspace,
    size_t workspace_size)
{
    if (vfs == NULL || session == NULL || workspace == NULL) {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    if (!vfs->initialized) {
        return HIOS_VFS_NOT_INITIALIZED;
    }
    if (vfs->mounted || vfs->open_handles != 0u) {
        return HIOS_VFS_BUSY;
    }
    if (vfs->mount_generation == 0u) {
        return HIOS_VFS_GENERATION_EXHAUSTED;
    }
    hios_ext2_fs_t filesystem = {0};
    hios_ext2_inode_t root = {0};
    hios_ext2_status_t status = hios_ext2_mount_read_only(
        session, workspace, workspace_size, &filesystem);
    if (status != HIOS_EXT2_OK) {
        return map_ext2_status(status);
    }
    status = hios_ext2_read_inode(
        &filesystem, 2u, workspace, workspace_size, &root);
    if (status != HIOS_EXT2_OK) {
        return map_ext2_status(status);
    }
    if ((root.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return HIOS_VFS_CORRUPT_FILESYSTEM;
    }

    vfs->filesystem = filesystem;
    vfs->root_inode = root;
    vfs->session = session;
    vfs->workspace = workspace;
    vfs->workspace_size = workspace_size;
    memset(vfs->handles, 0, sizeof(vfs->handles));
    vfs->open_handles = 0u;
    vfs->mounted = true;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_unmount(hios_vfs_t *vfs)
{
    if (vfs == NULL) {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    if (!vfs->initialized) {
        return HIOS_VFS_NOT_INITIALIZED;
    }
    if (!vfs->mounted) {
        return HIOS_VFS_NOT_MOUNTED;
    }
    if (vfs->open_handles != 0u) {
        return HIOS_VFS_BUSY;
    }
    vfs->mounted = false;
    vfs->filesystem.mounted = false;
    memset(&vfs->filesystem, 0, sizeof(vfs->filesystem));
    memset(&vfs->root_inode, 0, sizeof(vfs->root_inode));
    vfs->session = NULL;
    vfs->workspace = NULL;
    vfs->workspace_size = 0u;
    if (vfs->mount_generation == UINT64_MAX) {
        vfs->mount_generation = 0u;
        return HIOS_VFS_GENERATION_EXHAUSTED;
    }
    vfs->mount_generation++;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t resolve_absolute_path(
    hios_vfs_t *vfs,
    const char *path,
    size_t path_length,
    hios_ext2_inode_t *inode_out)
{
    if (vfs == NULL || path == NULL || inode_out == NULL ||
        path_length == 0u || path[0] != '/') {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    if (path_length > HIOS_VFS_MAX_PATH) {
        return HIOS_VFS_PATH_TOO_LONG;
    }
    for (size_t i = 0; i < path_length; ++i) {
        if (path[i] == '\0') {
            return HIOS_VFS_BAD_ARGUMENT;
        }
    }

    hios_ext2_inode_t current = vfs->root_inode;
    hios_ext2_inode_t parents[HIOS_VFS_MAX_PATH_DEPTH];
    size_t depth = 0u;
    size_t position = 1u;
    const bool trailing_slash =
        path_length > 1u && path[path_length - 1u] == '/';

    while (position < path_length) {
        while (position < path_length && path[position] == '/') {
            ++position;
        }
        if (position == path_length) {
            break;
        }
        const size_t start = position;
        while (position < path_length && path[position] != '/') {
            ++position;
        }
        const size_t component_length = position - start;
        if (component_length == 0u ||
            component_length > HIOS_EXT2_NAME_MAX) {
            return HIOS_VFS_PATH_TOO_LONG;
        }
        if ((current.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
            return HIOS_VFS_NOT_DIRECTORY;
        }

        if (component_length == 1u && path[start] == '.') {
            continue;
        }
        if (component_length == 2u && path[start] == '.' &&
            path[start + 1u] == '.') {
            if (depth != 0u) {
                current = parents[--depth];
            } else {
                current = vfs->root_inode;
            }
            continue;
        }

        hios_ext2_inode_t child = {0};
        const hios_ext2_status_t lookup = hios_ext2_lookup_name(
            &vfs->filesystem, &current, path + start, component_length,
            vfs->workspace, vfs->workspace_size, &child);
        if (lookup != HIOS_EXT2_OK) {
            return map_ext2_status(lookup);
        }

        size_t next = position;
        while (next < path_length && path[next] == '/') {
            ++next;
        }
        const bool has_more = next < path_length;
        if ((child.mode & EXT2_MODE_TYPE_MASK) == EXT2_MODE_DIRECTORY) {
            if (has_more) {
                if (depth >= HIOS_VFS_MAX_PATH_DEPTH) {
                    return HIOS_VFS_PATH_TOO_DEEP;
                }
                parents[depth++] = current;
            }
            current = child;
        } else if ((child.mode & EXT2_MODE_TYPE_MASK) == EXT2_MODE_REGULAR) {
            if (has_more || trailing_slash) {
                return HIOS_VFS_NOT_DIRECTORY;
            }
            current = child;
        } else {
            return HIOS_VFS_UNSUPPORTED;
        }
    }

    if (trailing_slash &&
        (current.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return HIOS_VFS_NOT_DIRECTORY;
    }
    *inode_out = current;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_open_path(
    hios_vfs_t *vfs,
    const char *path,
    size_t path_length,
    uint32_t rights,
    hios_vfs_handle_t *handle_out)
{
    if (handle_out != NULL) {
        memset(handle_out, 0, sizeof(*handle_out));
    }
    if (vfs == NULL || path == NULL || handle_out == NULL) {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    if (!vfs->initialized) {
        return HIOS_VFS_NOT_INITIALIZED;
    }
    if (!vfs->mounted) {
        return HIOS_VFS_NOT_MOUNTED;
    }
    if (rights != HIOS_VFS_RIGHTS_READ_ONLY) {
        return HIOS_VFS_BAD_RIGHTS;
    }
    if (vfs->open_handles >= HIOS_VFS_MAX_HANDLES) {
        return HIOS_VFS_TOO_MANY_HANDLES;
    }
    if (vfs->next_handle_generation == 0u) {
        return HIOS_VFS_GENERATION_EXHAUSTED;
    }

    hios_ext2_inode_t inode = {0};
    const hios_vfs_status_t resolve = resolve_absolute_path(
        vfs, path, path_length, &inode);
    if (resolve != HIOS_VFS_OK) {
        return resolve;
    }

    size_t slot_index = HIOS_VFS_MAX_HANDLES;
    for (size_t i = 0; i < HIOS_VFS_MAX_HANDLES; ++i) {
        if (!vfs->handles[i].active) {
            slot_index = i;
            break;
        }
    }
    if (slot_index == HIOS_VFS_MAX_HANDLES) {
        return HIOS_VFS_TOO_MANY_HANDLES;
    }

    const uint64_t generation = vfs->next_handle_generation;
    if (generation == UINT64_MAX) {
        vfs->next_handle_generation = 0u;
    } else {
        vfs->next_handle_generation++;
    }
    hios_vfs_handle_slot_t *slot = &vfs->handles[slot_index];
    memset(slot, 0, sizeof(*slot));
    slot->active = true;
    slot->generation = generation;
    slot->mount_generation = vfs->mount_generation;
    slot->inode = inode;
    vfs->open_handles++;

    handle_out->slot = (uint32_t)slot_index;
    handle_out->generation = generation;
    handle_out->mount_generation = vfs->mount_generation;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t get_handle_slot(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    hios_vfs_handle_slot_t **slot_out)
{
    if (slot_out != NULL) {
        *slot_out = NULL;
    }
    if (vfs == NULL || slot_out == NULL) {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    if (!vfs->initialized) {
        return HIOS_VFS_NOT_INITIALIZED;
    }
    if (!vfs->mounted) {
        return HIOS_VFS_NOT_MOUNTED;
    }
    if (handle.slot >= HIOS_VFS_MAX_HANDLES ||
        handle.generation == 0u ||
        handle.mount_generation != vfs->mount_generation) {
        return HIOS_VFS_STALE_HANDLE;
    }
    hios_vfs_handle_slot_t *slot = &vfs->handles[handle.slot];
    if (!slot->active || slot->generation != handle.generation ||
        slot->mount_generation != handle.mount_generation) {
        return HIOS_VFS_STALE_HANDLE;
    }
    *slot_out = slot;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_read(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    void *destination,
    size_t length,
    size_t *bytes_read_out)
{
    if (bytes_read_out != NULL) {
        *bytes_read_out = 0u;
    }
    if (vfs == NULL || bytes_read_out == NULL ||
        (length != 0u && destination == NULL)) {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    hios_vfs_handle_slot_t *slot = NULL;
    hios_vfs_status_t status = get_handle_slot(vfs, handle, &slot);
    if (status != HIOS_VFS_OK) {
        return status;
    }
    if ((slot->inode.mode & EXT2_MODE_TYPE_MASK) == EXT2_MODE_DIRECTORY) {
        return HIOS_VFS_IS_DIRECTORY;
    }
    if ((slot->inode.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_REGULAR) {
        return HIOS_VFS_UNSUPPORTED;
    }

    size_t bytes_read = 0u;
    const hios_ext2_status_t read_status = hios_ext2_read_file(
        &vfs->filesystem, &slot->inode, slot->offset,
        destination, length, vfs->workspace, vfs->workspace_size,
        &bytes_read);
    status = map_ext2_status(read_status);
    if (status != HIOS_VFS_OK) {
        return status;
    }
    if (slot->offset > UINT64_MAX - bytes_read) {
        return HIOS_VFS_OUT_OF_RANGE;
    }
    slot->offset += bytes_read;
    *bytes_read_out = bytes_read;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_seek(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    uint64_t offset)
{
    hios_vfs_handle_slot_t *slot = NULL;
    hios_vfs_status_t status = get_handle_slot(vfs, handle, &slot);
    if (status != HIOS_VFS_OK) {
        return status;
    }
    if ((slot->inode.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_REGULAR) {
        return HIOS_VFS_UNSUPPORTED;
    }
    if (offset > slot->inode.size) {
        return HIOS_VFS_OUT_OF_RANGE;
    }
    slot->offset = offset;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_readdir(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle,
    hios_ext2_dirent_t *entry_out)
{
    if (entry_out != NULL) {
        memset(entry_out, 0, sizeof(*entry_out));
    }
    if (entry_out == NULL) {
        return HIOS_VFS_BAD_ARGUMENT;
    }
    hios_vfs_handle_slot_t *slot = NULL;
    hios_vfs_status_t status = get_handle_slot(vfs, handle, &slot);
    if (status != HIOS_VFS_OK) {
        return status;
    }
    if ((slot->inode.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return HIOS_VFS_NOT_DIRECTORY;
    }
    return map_ext2_status(hios_ext2_directory_next(
        &vfs->filesystem, &slot->inode, &slot->directory_cursor,
        vfs->workspace, vfs->workspace_size, entry_out));
}

hios_vfs_status_t hios_vfs_rewinddir(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle)
{
    hios_vfs_handle_slot_t *slot = NULL;
    const hios_vfs_status_t status = get_handle_slot(vfs, handle, &slot);
    if (status != HIOS_VFS_OK) {
        return status;
    }
    if ((slot->inode.mode & EXT2_MODE_TYPE_MASK) != EXT2_MODE_DIRECTORY) {
        return HIOS_VFS_NOT_DIRECTORY;
    }
    slot->directory_cursor = 0u;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_close(
    hios_vfs_t *vfs,
    hios_vfs_handle_t handle)
{
    hios_vfs_handle_slot_t *slot = NULL;
    const hios_vfs_status_t status = get_handle_slot(vfs, handle, &slot);
    if (status != HIOS_VFS_OK) {
        return status;
    }
    if (vfs->open_handles == 0u) {
        return HIOS_VFS_CORRUPT_FILESYSTEM;
    }
    memset(slot, 0, sizeof(*slot));
    vfs->open_handles--;
    return HIOS_VFS_OK;
}

const char *hios_vfs_status_string(hios_vfs_status_t status)
{
    static const char *const names[] = {
        "ok", "end_of_directory", "bad_argument", "not_initialized",
        "not_mounted", "bad_rights", "not_found", "not_directory",
        "is_directory", "unsupported", "too_many_handles", "stale_handle",
        "busy", "path_too_long", "path_too_deep", "out_of_range",
        "io_error", "corrupt_filesystem", "generation_exhausted"
    };
    const size_t count = sizeof(names) / sizeof(names[0]);
    return (unsigned)status < count ? names[status] : "unknown";
}
