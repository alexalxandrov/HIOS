/* HIOS bounded read-only VFS path layer. SPDX-License-Identifier: MIT. */
#include "hios_vfs.h"
#include <string.h>

#define EXT2_MODE_TYPE 0xf000u
#define EXT2_MODE_DIRECTORY 0x4000u
#define EXT2_MODE_REGULAR 0x8000u
#define EXT2_MODE_SYMLINK 0xa000u

static int memory_ranges_overlap(const void *left, size_t left_bytes,
                                 const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left, b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static hios_vfs_status_t map_ext2(hios_ext2_status_t status)
{
    switch (status) {
    case HIOS_EXT2_OK: return HIOS_VFS_OK;
    case HIOS_EXT2_NOT_FOUND: return HIOS_VFS_NOT_FOUND;
    case HIOS_EXT2_NOT_DIRECTORY: return HIOS_VFS_NOT_DIRECTORY;
    case HIOS_EXT2_NOT_REGULAR: return HIOS_VFS_NOT_REGULAR;
    case HIOS_EXT2_UNSUPPORTED: return HIOS_VFS_UNSUPPORTED;
    case HIOS_EXT2_BUFFER_TOO_SMALL: return HIOS_VFS_BUFFER_TOO_SMALL;
    case HIOS_EXT2_BAD_ARGUMENT: return HIOS_VFS_BAD_ARGUMENT;
    case HIOS_EXT2_BLOCK_ERROR: return HIOS_VFS_IO_ERROR;
    case HIOS_EXT2_BAD_SUPERBLOCK:
    case HIOS_EXT2_OUT_OF_RANGE:
    case HIOS_EXT2_CORRUPT_METADATA: return HIOS_VFS_CORRUPT;
    default: return HIOS_VFS_CORRUPT;
    }
}

hios_vfs_status_t hios_vfs_init(hios_vfs_t *vfs,
                                const hios_ext2_volume_t *volume,
                                void *workspace, size_t workspace_bytes)
{
    if (vfs == 0 || volume == 0 || workspace == 0)
        return HIOS_VFS_BAD_ARGUMENT;
    if (memory_ranges_overlap(volume, sizeof(*volume), workspace, workspace_bytes))
        return HIOS_VFS_BAD_ARGUMENT;
    if (volume->block_size == 0u ||
        workspace_bytes < (size_t)volume->block_size * 2u)
        return HIOS_VFS_BUFFER_TOO_SMALL;
    hios_ext2_inode_t root;
    hios_vfs_status_t status = map_ext2(hios_ext2_inode_read(
        volume, HIOS_EXT2_ROOT_INODE, workspace, workspace_bytes, &root));
    if (status != HIOS_VFS_OK) return status;
    if ((root.mode & EXT2_MODE_TYPE) != EXT2_MODE_DIRECTORY)
        return HIOS_VFS_CORRUPT;
    vfs->volume = volume;
    vfs->workspace = workspace;
    vfs->workspace_bytes = workspace_bytes;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t read_inode(const hios_vfs_t *vfs, uint32_t number,
                                    hios_ext2_inode_t *inode)
{
    return map_ext2(hios_ext2_inode_read(vfs->volume, number,
        vfs->workspace, vfs->workspace_bytes, inode));
}

hios_vfs_status_t hios_vfs_lookup(const hios_vfs_t *vfs,
                                  const char *path, size_t path_length,
                                  hios_vfs_stat_t *result)
{
    if (vfs == 0 || vfs->volume == 0 || vfs->workspace == 0 ||
        path == 0 || result == 0)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length == 0u || path[0] != '/')
        return HIOS_VFS_INVALID_PATH;
    if (path_length > HIOS_VFS_MAX_PATH_BYTES)
        return HIOS_VFS_PATH_TOO_LONG;
    for (size_t i = 0; i < path_length; ++i)
        if (path[i] == '\0') return HIOS_VFS_INVALID_PATH;
    if (vfs->workspace_bytes < (size_t)vfs->volume->block_size * 2u)
        return HIOS_VFS_BUFFER_TOO_SMALL;
    if (memory_ranges_overlap(path, path_length, vfs->workspace, vfs->workspace_bytes))
        return HIOS_VFS_BAD_ARGUMENT;

    uint32_t directory_stack[HIOS_VFS_MAX_COMPONENTS + 1u];
    uint32_t depth = 0u;
    uint32_t current = HIOS_EXT2_ROOT_INODE;
    int current_is_directory = 1;
    directory_stack[0] = current;

    size_t cursor = 1u;
    while (cursor < path_length) {
        while (cursor < path_length && path[cursor] == '/') ++cursor;
        if (cursor == path_length) break;

        const size_t start = cursor;
        while (cursor < path_length && path[cursor] != '/') ++cursor;
        const size_t component_length = cursor - start;
        if (component_length == 0u || component_length > HIOS_EXT2_MAX_NAME)
            return HIOS_VFS_INVALID_PATH;
        if (!current_is_directory) return HIOS_VFS_NOT_DIRECTORY;

        const char *component = path + start;
        if (component_length == 1u && component[0] == '.') continue;
        if (component_length == 2u && component[0] == '.' && component[1] == '.') {
            if (depth != 0u) --depth;
            current = directory_stack[depth];
            current_is_directory = 1;
            continue;
        }

        uint32_t child = 0u;
        hios_vfs_status_t status = map_ext2(hios_ext2_lookup(
            vfs->volume, current, component, component_length,
            vfs->workspace, vfs->workspace_bytes, &child));
        if (status != HIOS_VFS_OK) return status;

        hios_ext2_inode_t child_inode;
        status = read_inode(vfs, child, &child_inode);
        if (status != HIOS_VFS_OK) return status;
        const uint16_t type = child_inode.mode & EXT2_MODE_TYPE;
        if (type == EXT2_MODE_SYMLINK) return HIOS_VFS_UNSUPPORTED;
        if (type != EXT2_MODE_DIRECTORY && type != EXT2_MODE_REGULAR)
            return HIOS_VFS_UNSUPPORTED;

        current = child;
        current_is_directory = type == EXT2_MODE_DIRECTORY;
        if (current_is_directory) {
            if (depth >= HIOS_VFS_MAX_COMPONENTS) return HIOS_VFS_PATH_TOO_DEEP;
            directory_stack[++depth] = current;
        }
    }

    if (path_length > 1u && path[path_length - 1u] == '/' &&
        !current_is_directory)
        return HIOS_VFS_NOT_DIRECTORY;

    hios_ext2_inode_t final_inode;
    hios_vfs_status_t status = read_inode(vfs, current, &final_inode);
    if (status != HIOS_VFS_OK) return status;
    result->inode = current;
    result->mode = final_inode.mode;
    result->size = final_inode.size;
    result->flags = final_inode.flags;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_read(const hios_vfs_t *vfs,
                                const char *path, size_t path_length,
                                uint64_t offset, void *destination,
                                size_t length)
{
    if (vfs == 0 || destination == 0 || length == 0u)
        return HIOS_VFS_BAD_ARGUMENT;
    if (vfs->workspace == 0 ||
        memory_ranges_overlap(destination, length, vfs->workspace, vfs->workspace_bytes))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_stat_t stat;
    hios_vfs_status_t status = hios_vfs_lookup(vfs, path, path_length, &stat);
    if (status != HIOS_VFS_OK) return status;
    if ((stat.mode & EXT2_MODE_TYPE) != EXT2_MODE_REGULAR)
        return HIOS_VFS_NOT_REGULAR;
    return map_ext2(hios_ext2_read(vfs->volume, stat.inode, offset,
        destination, length, vfs->workspace, vfs->workspace_bytes));
}
