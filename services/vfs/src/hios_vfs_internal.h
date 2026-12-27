/* Shared internal VFS path validation. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_INTERNAL_H
#define HIOS_VFS_INTERNAL_H

#include "hios_vfs.h"

#define HIOS_VFS_CANONICAL_MAX_COMPONENT_BYTES 255u

/*
 * V1 paths are canonical absolute byte strings. The caller chooses the
 * applicable path-length limit; the component/depth policy is shared by the
 * low-level VFS and namespace layers.
 */
static inline hios_vfs_status_t hios_vfs_validate_canonical_path(
    const char *path, size_t length, size_t maximum, int allow_root)
{
    if (path == NULL || length == 0u || path[0] != '/')
        return HIOS_VFS_INVALID_PATH;
    if (length > maximum) return HIOS_VFS_PATH_TOO_LONG;
    if (length == 1u) return allow_root ? HIOS_VFS_OK : HIOS_VFS_INVALID_PATH;
    if (path[length - 1u] == '/') return HIOS_VFS_INVALID_PATH;

    size_t cursor = 1u;
    size_t components = 0u;
    while (cursor < length) {
        const size_t start = cursor;
        while (cursor < length && path[cursor] != '/') {
            const unsigned char c = (unsigned char)path[cursor];
            if (c == 0u || c == '\\' || c == ':' ||
                c < 0x20u || c == 0x7fu)
                return HIOS_VFS_INVALID_PATH;
            ++cursor;
        }

        const size_t component_length = cursor - start;
        if (component_length == 0u ||
            component_length > HIOS_VFS_CANONICAL_MAX_COMPONENT_BYTES)
            return HIOS_VFS_INVALID_PATH;
        if ((component_length == 1u && path[start] == '.') ||
            (component_length == 2u && path[start] == '.' &&
             path[start + 1u] == '.'))
            return HIOS_VFS_INVALID_PATH;
        if (++components > HIOS_VFS_MAX_COMPONENTS)
            return HIOS_VFS_PATH_TOO_DEEP;
        if (cursor < length) ++cursor;
    }
    return HIOS_VFS_OK;
}

#endif
