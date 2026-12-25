/* HIOS fixed-capacity read-only VFS namespace. SPDX-License-Identifier: MIT. */
#include "hios_vfs_namespace.h"

#include <string.h>

#define HIOS_VFS_NS_MAX_COMPONENTS 32u
#define HIOS_VFS_NS_MAX_COMPONENT_BYTES 255u

static int namespace_valid(const hios_vfs_namespace_t *ns)
{
    return ns != NULL && ns->magic == HIOS_VFS_NS_MAGIC;
}

static int memory_ranges_overlap(const void *left, size_t left_bytes,
                                 const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

#define HIOS_VFS_TOKEN_GENERATION_MAX UINT32_C(0x7fffffff)
#define HIOS_VFS_DIRECTORY_TOKEN_TAG (UINT64_C(1) << 63)

static uint64_t make_token(uint32_t generation, uint32_t slot)
{
    return ((uint64_t)generation << 32) | (uint64_t)(slot + 1u);
}

static uint64_t make_directory_token(uint32_t generation, uint32_t slot)
{
    return HIOS_VFS_DIRECTORY_TOKEN_TAG |
        ((uint64_t)generation << 32) | (uint64_t)(slot + 1u);
}

static int split_token(uint64_t token, uint32_t *generation, uint32_t *slot)
{
    const uint32_t encoded_slot = (uint32_t)token;
    const uint32_t gen = (uint32_t)(token >> 32);
    if (token == 0u || (token & HIOS_VFS_DIRECTORY_TOKEN_TAG) != 0u ||
        encoded_slot == 0u || gen == 0u ||
        gen > HIOS_VFS_TOKEN_GENERATION_MAX ||
        generation == NULL || slot == NULL)
        return 0;
    *generation = gen;
    *slot = encoded_slot - 1u;
    return 1;
}

static int split_directory_token(
    uint64_t token, uint32_t *generation, uint32_t *slot)
{
    const uint32_t encoded_slot = (uint32_t)token;
    const uint32_t gen =
        (uint32_t)((token >> 32) & HIOS_VFS_TOKEN_GENERATION_MAX);
    if ((token & HIOS_VFS_DIRECTORY_TOKEN_TAG) == 0u ||
        encoded_slot == 0u || gen == 0u ||
        generation == NULL || slot == NULL)
        return 0;
    *generation = gen;
    *slot = encoded_slot - 1u;
    return 1;
}

/* Reject aliases: the namespace never resolves dot segments or repeated '/'. */
static hios_vfs_status_t validate_canonical_path(
    const char *path, size_t length, size_t maximum, int allow_root)
{
    if (path == NULL || length == 0u || path[0] != '/')
        return HIOS_VFS_INVALID_PATH;
    if (length > maximum) return HIOS_VFS_PATH_TOO_LONG;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = (unsigned char)path[i];
        if (c == 0u || c == '\\' || c < 0x20u)
            return HIOS_VFS_INVALID_PATH;
    }
    if (length == 1u) return allow_root ? HIOS_VFS_OK : HIOS_VFS_INVALID_PATH;
    if (path[length - 1u] == '/') return HIOS_VFS_INVALID_PATH;

    size_t cursor = 1u;
    size_t components = 0u;
    while (cursor < length) {
        const size_t start = cursor;
        while (cursor < length && path[cursor] != '/') {
            if (path[cursor] == ':') return HIOS_VFS_INVALID_PATH;
            ++cursor;
        }
        const size_t component_length = cursor - start;
        if (component_length == 0u ||
            component_length > HIOS_VFS_NS_MAX_COMPONENT_BYTES)
            return HIOS_VFS_INVALID_PATH;
        if ((component_length == 1u && path[start] == '.') ||
            (component_length == 2u && path[start] == '.' &&
             path[start + 1u] == '.'))
            return HIOS_VFS_INVALID_PATH;
        if (++components > HIOS_VFS_NS_MAX_COMPONENTS)
            return HIOS_VFS_PATH_TOO_DEEP;
        if (cursor < length) ++cursor;
    }
    return HIOS_VFS_OK;
}

static int mount_matches(const char *mount_path, size_t mount_length,
                         const char *path, size_t path_length)
{
    if (mount_length == 1u && mount_path[0] == '/') return 1;
    if (path_length < mount_length ||
        memcmp(mount_path, path, mount_length) != 0)
        return 0;
    return path_length == mount_length || path[mount_length] == '/';
}

static hios_vfs_status_t resolve_mount(
    const hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    const hios_vfs_mount_slot_t **mount_result, uint32_t *slot_result,
    const char **backend_path, size_t *backend_path_length)
{
    hios_vfs_status_t status = validate_canonical_path(
        path, path_length, HIOS_VFS_MAX_PATH_BYTES, 1);
    if (status != HIOS_VFS_OK) return status;

    const hios_vfs_mount_slot_t *best = NULL;
    uint32_t best_slot = 0u;
    size_t best_length = 0u;
    for (uint32_t i = 0; i < HIOS_VFS_NS_MAX_MOUNTS; ++i) {
        const hios_vfs_mount_slot_t *candidate = &ns->mounts[i];
        if (!candidate->mounted) continue;
        const size_t candidate_length = strlen(candidate->path);
        if (candidate_length < best_length ||
            !mount_matches(candidate->path, candidate_length, path, path_length))
            continue;
        best = candidate;
        best_slot = i;
        best_length = candidate_length;
    }
    if (best == NULL) return HIOS_VFS_NO_MOUNT;

    if (best_length == 1u && best->path[0] == '/') {
        *backend_path = path;
        *backend_path_length = path_length;
    } else if (path_length == best_length) {
        *backend_path = "/";
        *backend_path_length = 1u;
    } else {
        *backend_path = path + best_length;
        *backend_path_length = path_length - best_length;
    }
    *mount_result = best;
    *slot_result = best_slot;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t resolve_mount_mutable(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_mount_slot_t **mount_result, uint32_t *slot_result,
    const char **backend_path, size_t *backend_path_length)
{
    const hios_vfs_mount_slot_t *mount = NULL;
    hios_vfs_status_t status = resolve_mount(
        ns, path, path_length, &mount, slot_result,
        backend_path, backend_path_length);
    if (status == HIOS_VFS_OK)
        *mount_result = &ns->mounts[*slot_result];
    return status;
}

void hios_vfs_namespace_init(hios_vfs_namespace_t *ns)
{
    if (ns == NULL) return;
    memset(ns, 0, sizeof(*ns));
    ns->magic = HIOS_VFS_NS_MAGIC;
    for (size_t i = 0; i < HIOS_VFS_NS_MAX_MOUNTS; ++i)
        ns->mounts[i].generation = 1u;
    for (size_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i)
        ns->handles[i].generation = 1u;
    for (size_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i)
        ns->directories[i].generation = 1u;
}

hios_vfs_status_t hios_vfs_namespace_mount(
    hios_vfs_namespace_t *ns, const char *mount_path, size_t path_length,
    const hios_vfs_backend_ops_t *ops, void *context,
    hios_vfs_mount_id_t *mount_id)
{
    if (!namespace_valid(ns) || ops == NULL || ops->stat == NULL ||
        ops->read == NULL || context == NULL || mount_id == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), mount_path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), mount_id, sizeof(*mount_id)))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = validate_canonical_path(
        mount_path, path_length, HIOS_VFS_NS_MAX_MOUNT_PATH, 1);
    if (status != HIOS_VFS_OK) return status;

    uint32_t free_slot = HIOS_VFS_NS_MAX_MOUNTS;
    for (uint32_t i = 0; i < HIOS_VFS_NS_MAX_MOUNTS; ++i) {
        hios_vfs_mount_slot_t *slot = &ns->mounts[i];
        if (slot->mounted && strlen(slot->path) == path_length &&
            memcmp(slot->path, mount_path, path_length) == 0)
            return HIOS_VFS_ALREADY_MOUNTED;
        if (!slot->mounted && !slot->retired && free_slot == HIOS_VFS_NS_MAX_MOUNTS)
            free_slot = i;
    }
    if (free_slot == HIOS_VFS_NS_MAX_MOUNTS) return HIOS_VFS_NO_CAPACITY;

    hios_vfs_mount_slot_t *slot = &ns->mounts[free_slot];
    memcpy(slot->path, mount_path, path_length);
    slot->path[path_length] = '\0';
    slot->ops = ops;
    slot->context = context;
    slot->open_handles = 0u;
    slot->mounted = 1u;
    *mount_id = make_token(slot->generation, free_slot);
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_unmount(
    hios_vfs_namespace_t *ns, hios_vfs_mount_id_t mount_id)
{
    if (!namespace_valid(ns)) return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation, index;
    if (!split_token(mount_id, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_mount_slot_t *slot = &ns->mounts[index];
    if (!slot->mounted || slot->generation != generation)
        return HIOS_VFS_STALE_HANDLE;
    if (slot->open_handles != 0u) return HIOS_VFS_BUSY;

    memset(slot->path, 0, sizeof(slot->path));
    slot->ops = NULL;
    slot->context = NULL;
    slot->mounted = 0u;
    if (slot->generation == HIOS_VFS_TOKEN_GENERATION_MAX) {
        slot->retired = 1u;
    } else {
        ++slot->generation;
    }
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_stat(
    const hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    if (!namespace_valid(ns) || result == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), result, sizeof(*result)))
        return HIOS_VFS_BAD_ARGUMENT;
    const hios_vfs_mount_slot_t *mount = NULL;
    uint32_t index;
    const char *relative;
    size_t relative_length;
    hios_vfs_status_t status = resolve_mount(
        ns, path, path_length, &mount, &index, &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;
    status = mount->ops->stat(mount->context, relative, relative_length, result);
    if (status != HIOS_VFS_OK) return status;
    if (result->type != HIOS_VFS_NODE_REGULAR &&
        result->type != HIOS_VFS_NODE_DIRECTORY)
        return HIOS_VFS_CORRUPT;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_open(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_file_t *file)
{
    if (!namespace_valid(ns) || file == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), file, sizeof(*file)))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t mount_index;
    const char *relative;
    size_t relative_length;
    hios_vfs_status_t status = resolve_mount_mutable(
        ns, path, path_length, &mount, &mount_index, &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;

    hios_vfs_node_t node;
    status = mount->ops->stat(mount->context, relative, relative_length, &node);
    if (status != HIOS_VFS_OK) return status;
    if (node.type == HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_REGULAR;
    if (node.type != HIOS_VFS_NODE_REGULAR) return HIOS_VFS_CORRUPT;

    uint32_t free_slot = HIOS_VFS_NS_MAX_HANDLES;
    for (uint32_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        if (!ns->handles[i].active && !ns->handles[i].retired) {
            free_slot = i;
            break;
        }
    }
    if (free_slot == HIOS_VFS_NS_MAX_HANDLES) return HIOS_VFS_NO_CAPACITY;

    hios_vfs_handle_slot_t *handle = &ns->handles[free_slot];
    memcpy(handle->path, relative, relative_length);
    handle->path[relative_length] = '\0';
    handle->size = node.size;
    handle->mount_slot = (uint8_t)mount_index;
    handle->mount_generation = mount->generation;
    handle->active = 1u;
    ++mount->open_handles;
    *file = make_token(handle->generation, free_slot);
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_read(
    const hios_vfs_namespace_t *ns, hios_vfs_file_t file,
    uint64_t offset, void *destination, size_t capacity,
    size_t *bytes_read)
{
    if (!namespace_valid(ns) || bytes_read == NULL ||
        (destination == NULL && capacity != 0u) ||
        memory_ranges_overlap(ns, sizeof(*ns), bytes_read, sizeof(*bytes_read)) ||
        (capacity != 0u && memory_ranges_overlap(
            ns, sizeof(*ns), destination, capacity)) ||
        (capacity != 0u && memory_ranges_overlap(
            bytes_read, sizeof(*bytes_read), destination, capacity)))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;

    uint32_t generation, index;
    if (!split_token(file, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_HANDLES)
        return HIOS_VFS_STALE_HANDLE;
    const hios_vfs_handle_slot_t *handle = &ns->handles[index];
    if (!handle->active || handle->generation != generation ||
        handle->mount_slot >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    const hios_vfs_mount_slot_t *mount = &ns->mounts[handle->mount_slot];
    if (!mount->mounted || mount->generation != handle->mount_generation)
        return HIOS_VFS_STALE_HANDLE;
    if (capacity == 0u || offset >= handle->size) return HIOS_VFS_OK;

    const uint64_t remaining = handle->size - offset;
    size_t request = capacity;
    if ((uint64_t)request > remaining) request = (size_t)remaining;
    *bytes_read = 0u;
    const hios_vfs_status_t status = mount->ops->read(
        mount->context, handle->path, strlen(handle->path), offset,
        destination, request, bytes_read);
    if (status != HIOS_VFS_OK) {
        *bytes_read = 0u;
        return status;
    }
    if (*bytes_read > request) {
        *bytes_read = 0u;
        return HIOS_VFS_CORRUPT;
    }
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_close(
    hios_vfs_namespace_t *ns, hios_vfs_file_t file)
{
    if (!namespace_valid(ns)) return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation, index;
    if (!split_token(file, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_HANDLES)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_handle_slot_t *handle = &ns->handles[index];
    if (!handle->active || handle->generation != generation ||
        handle->mount_slot >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_mount_slot_t *mount = &ns->mounts[handle->mount_slot];
    if (!mount->mounted || mount->generation != handle->mount_generation ||
        mount->open_handles == 0u)
        return HIOS_VFS_CORRUPT;

    --mount->open_handles;
    handle->active = 0u;
    handle->size = 0u;
    handle->mount_generation = 0u;
    handle->mount_slot = 0u;
    memset(handle->path, 0, sizeof(handle->path));
    if (handle->generation == HIOS_VFS_TOKEN_GENERATION_MAX) {
        handle->retired = 1u;
    } else {
        ++handle->generation;
    }
    return HIOS_VFS_OK;
}


hios_vfs_status_t hios_vfs_namespace_opendir(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_dir_t *directory)
{
    if (!namespace_valid(ns) || directory == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), directory, sizeof(*directory)))
        return HIOS_VFS_BAD_ARGUMENT;

    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t mount_index = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    hios_vfs_status_t status = resolve_mount_mutable(
        ns, path, path_length, &mount, &mount_index,
        &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;

    if (mount->ops->opendir == NULL || mount->ops->readdir == NULL ||
        mount->ops->closedir == NULL)
        return HIOS_VFS_UNSUPPORTED;
    hios_vfs_node_t node;
    status = mount->ops->stat(
        mount->context, relative, relative_length, &node);
    if (status != HIOS_VFS_OK) return status;
    if (node.type != HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_DIRECTORY;

    uint32_t free_slot = HIOS_VFS_NS_MAX_HANDLES;
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        const hios_vfs_dir_handle_slot_t *slot = &ns->directories[i];
        if (!slot->active && !slot->retired) {
            free_slot = i;
            break;
        }
    }
    if (free_slot == HIOS_VFS_NS_MAX_HANDLES) return HIOS_VFS_NO_CAPACITY;

    hios_vfs_dir_handle_slot_t *slot = &ns->directories[free_slot];
    memset(&slot->backend_state, 0, sizeof(slot->backend_state));
    status = mount->ops->opendir(
        mount->context, relative, relative_length,
        slot->backend_state.bytes, sizeof(slot->backend_state.bytes));
    if (status != HIOS_VFS_OK) {
        memset(&slot->backend_state, 0, sizeof(slot->backend_state));
        return status;
    }

    memcpy(slot->path, relative, relative_length);
    slot->path[relative_length] = '\0';
    slot->mount_slot = (uint8_t)mount_index;
    slot->mount_generation = mount->generation;
    slot->active = 1u;
    ++mount->open_handles;
    *directory = make_directory_token(slot->generation, free_slot);
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_readdir(
    hios_vfs_namespace_t *ns, hios_vfs_dir_t directory,
    hios_vfs_dirent_t *result)
{
    if (!namespace_valid(ns) || result == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), result, sizeof(*result)))
        return HIOS_VFS_BAD_ARGUMENT;

    uint32_t generation = 0u, index = 0u;
    if (!split_directory_token(directory, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_HANDLES)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_dir_handle_slot_t *slot = &ns->directories[index];
    if (!slot->active || slot->generation != generation ||
        slot->mount_slot >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;

    hios_vfs_mount_slot_t *mount = &ns->mounts[slot->mount_slot];
    if (!mount->mounted || mount->generation != slot->mount_generation)
        return HIOS_VFS_STALE_HANDLE;
    if (mount->ops == NULL || mount->ops->readdir == NULL)
        return HIOS_VFS_UNSUPPORTED;

    hios_vfs_dirent_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    const hios_vfs_status_t status = mount->ops->readdir(
        mount->context, slot->path, strlen(slot->path),
        slot->backend_state.bytes, &candidate);
    if (status != HIOS_VFS_OK) return status;

    if (candidate.name_length == 0u ||
        candidate.name_length > HIOS_VFS_MAX_NAME_BYTES ||
        candidate.name[candidate.name_length] != '\0' ||
        (candidate.type != HIOS_VFS_NODE_REGULAR &&
         candidate.type != HIOS_VFS_NODE_DIRECTORY))
        return HIOS_VFS_CORRUPT;
    for (uint16_t i = 0u; i < candidate.name_length; ++i) {
        if (candidate.name[i] == '\0' || candidate.name[i] == '/')
            return HIOS_VFS_CORRUPT;
    }

    *result = candidate;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_closedir(
    hios_vfs_namespace_t *ns, hios_vfs_dir_t directory)
{
    if (!namespace_valid(ns)) return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation = 0u, index = 0u;
    if (!split_directory_token(directory, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_HANDLES)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_dir_handle_slot_t *slot = &ns->directories[index];
    if (!slot->active || slot->generation != generation ||
        slot->mount_slot >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;

    hios_vfs_mount_slot_t *mount = &ns->mounts[slot->mount_slot];
    if (!mount->mounted || mount->generation != slot->mount_generation ||
        mount->open_handles == 0u)
        return HIOS_VFS_CORRUPT;
    if (mount->ops == NULL || mount->ops->closedir == NULL)
        return HIOS_VFS_UNSUPPORTED;

    const hios_vfs_status_t status = mount->ops->closedir(
        mount->context, slot->backend_state.bytes,
        sizeof(slot->backend_state.bytes));
    if (status != HIOS_VFS_OK) return status;

    --mount->open_handles;
    slot->active = 0u;
    slot->mount_generation = 0u;
    slot->mount_slot = 0u;
    memset(slot->path, 0, sizeof(slot->path));
    memset(&slot->backend_state, 0, sizeof(slot->backend_state));
    if (slot->generation == UINT32_MAX) {
        slot->retired = 1u;
    } else {
        ++slot->generation;
    }
    return HIOS_VFS_OK;
}
