/* HIOS fixed-capacity read-only VFS namespace. SPDX-License-Identifier: MIT. */
#include "hios_vfs_namespace.h"
#include "hios_vfs_internal.h"

#include <string.h>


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
    hios_vfs_status_t status = hios_vfs_validate_canonical_path(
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

hios_vfs_status_t hios_vfs_namespace_default_mount_id(
    const hios_vfs_namespace_t *ns, hios_vfs_mount_id_t *mount_id)
{
    if (!namespace_valid(ns) || mount_id == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), mount_id, sizeof(*mount_id)))
        return HIOS_VFS_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_MOUNTS; ++i) {
        const hios_vfs_mount_slot_t *slot = &ns->mounts[i];
        if (slot->mounted) {
            *mount_id = make_token(slot->generation, i);
            return HIOS_VFS_OK;
        }
    }
    return HIOS_VFS_NO_MOUNT;
}

hios_vfs_status_t hios_vfs_namespace_mount_id_valid(
    const hios_vfs_namespace_t *ns, hios_vfs_mount_id_t mount_id)
{
    if (!namespace_valid(ns)) return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation = 0u, index = 0u;
    if (!split_token(mount_id, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    const hios_vfs_mount_slot_t *slot = &ns->mounts[index];
    return slot->mounted && slot->generation == generation
        ? HIOS_VFS_OK : HIOS_VFS_STALE_HANDLE;
}

hios_vfs_status_t hios_vfs_namespace_path_mount_id(
    const hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_mount_id_t *mount_id)
{
    if (!namespace_valid(ns) || path == NULL || mount_id == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), mount_id, sizeof(*mount_id)) ||
        memory_ranges_overlap(path, path_length, mount_id, sizeof(*mount_id)))
        return HIOS_VFS_BAD_ARGUMENT;
    const hios_vfs_mount_slot_t *mount = NULL;
    uint32_t index = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    const hios_vfs_status_t status = resolve_mount(
        ns, path, path_length, &mount, &index, &relative, &relative_length);
    (void)relative;
    (void)relative_length;
    if (status != HIOS_VFS_OK) return status;
    *mount_id = make_token(mount->generation, index);
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_mount(
    hios_vfs_namespace_t *ns, const char *mount_path, size_t path_length,
    const hios_vfs_backend_ops_t *ops, void *context,
    hios_vfs_mount_id_t *mount_id)
{
    if (!namespace_valid(ns) || ops == NULL || ops->stat == NULL ||
        ops->read == NULL || context == NULL || mount_id == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), mount_path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), mount_id, sizeof(*mount_id)) ||
        memory_ranges_overlap(ns, sizeof(*ns), ops, sizeof(*ops)) ||
        memory_ranges_overlap(mount_path, path_length,
                              mount_id, sizeof(*mount_id)) ||
        memory_ranges_overlap(mount_path, path_length, ops, sizeof(*ops)) ||
        memory_ranges_overlap(ops, sizeof(*ops),
                              mount_id, sizeof(*mount_id)))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_status_t status = hios_vfs_validate_canonical_path(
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
        memory_ranges_overlap(ns, sizeof(*ns), result, sizeof(*result)) ||
        memory_ranges_overlap(path, path_length, result, sizeof(*result)))
        return HIOS_VFS_BAD_ARGUMENT;
    const hios_vfs_mount_slot_t *mount = NULL;
    uint32_t index;
    const char *relative;
    size_t relative_length;
    hios_vfs_status_t status = resolve_mount(
        ns, path, path_length, &mount, &index, &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;
    hios_vfs_node_t candidate;
    status = mount->ops->stat(
        mount->context, relative, relative_length, &candidate);
    if (status != HIOS_VFS_OK) return status;
    if (candidate.type != HIOS_VFS_NODE_REGULAR &&
        candidate.type != HIOS_VFS_NODE_DIRECTORY)
        return HIOS_VFS_CORRUPT;
    /* Copy fields individually: the freestanding seL4 entry stack is not
     * guaranteed to provide the alignment required by vectorized struct
     * assignment on every compiler/target combination. */
    result->type = candidate.type;
    result->size = candidate.size;
    result->flags = candidate.flags;
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_namespace_open(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_file_t *file)
{
    return hios_vfs_namespace_open_mode(
        ns, path, path_length, HIOS_VFS_OPEN_READ, file);
}

hios_vfs_status_t hios_vfs_namespace_open_mode(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    uint32_t open_mode, hios_vfs_file_t *file)
{
    if (!namespace_valid(ns) || file == NULL ||
        open_mode == 0u || (open_mode & ~HIOS_VFS_OPEN_ALL) != 0u ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), file, sizeof(*file)) ||
        memory_ranges_overlap(path, path_length, file, sizeof(*file)))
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
    if ((open_mode & HIOS_VFS_OPEN_READ) != 0u && mount->ops->read == NULL)
        return HIOS_VFS_UNSUPPORTED;
    if ((open_mode & HIOS_VFS_OPEN_WRITE) != 0u && mount->ops->write == NULL)
        return HIOS_VFS_UNSUPPORTED;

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
    handle->open_mode = open_mode;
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
    if ((handle->open_mode & HIOS_VFS_OPEN_READ) == 0u)
        return HIOS_VFS_PERMISSION_DENIED;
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
    handle->open_mode = 0u;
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
        memory_ranges_overlap(ns, sizeof(*ns), directory, sizeof(*directory)) ||
        memory_ranges_overlap(path, path_length, directory, sizeof(*directory)))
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
    if (slot->generation == HIOS_VFS_TOKEN_GENERATION_MAX) {
        slot->retired = 1u;
    } else {
        ++slot->generation;
    }
    return HIOS_VFS_OK;
}


static int namespace_path_protected(
    const hios_vfs_namespace_t *ns, const char *path, size_t path_length)
{
    if (path_length == 1u && path[0] == '/') return 1;
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_MOUNTS; ++i) {
        const hios_vfs_mount_slot_t *mount = &ns->mounts[i];
        if (!mount->mounted) continue;
        const size_t mount_length = strlen(mount->path);
        if (mount_length == path_length &&
            memcmp(path, mount->path, path_length) == 0)
            return 1;
        if (path_length < mount_length &&
            memcmp(path, mount->path, path_length) == 0 &&
            mount->path[path_length] == '/')
            return 1;
    }
    return 0;
}

static hios_vfs_status_t namespace_resolve_mutation(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_mount_slot_t **mount_out, uint32_t *slot_out,
    const char **relative_out, size_t *relative_length_out)
{
    if (!namespace_valid(ns) || path == NULL ||
        mount_out == NULL || slot_out == NULL ||
        relative_out == NULL || relative_length_out == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length))
        return HIOS_VFS_BAD_ARGUMENT;
    const hios_vfs_status_t validation = hios_vfs_validate_canonical_path(
        path, path_length, HIOS_VFS_MAX_PATH_BYTES, 1);
    if (validation != HIOS_VFS_OK) return validation;
    if (namespace_path_protected(ns, path, path_length))
        return HIOS_VFS_PERMISSION_DENIED;
    return resolve_mount_mutable(
        ns, path, path_length, mount_out, slot_out,
        relative_out, relative_length_out);
}

static int namespace_file_path_is_open(
    const hios_vfs_namespace_t *ns, uint32_t mount_slot,
    const char *relative, size_t relative_length)
{
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        const hios_vfs_handle_slot_t *file = &ns->handles[i];
        if (file->active && file->mount_slot == mount_slot &&
            strlen(file->path) == relative_length &&
            memcmp(file->path, relative, relative_length) == 0)
            return 1;
    }
    return 0;
}

static int namespace_directory_path_is_open(
    const hios_vfs_namespace_t *ns, uint32_t mount_slot,
    const char *relative, size_t relative_length)
{
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        const hios_vfs_dir_handle_slot_t *directory = &ns->directories[i];
        if (directory->active && directory->mount_slot == mount_slot &&
            strlen(directory->path) == relative_length &&
            memcmp(directory->path, relative, relative_length) == 0)
            return 1;
    }
    return 0;
}

hios_vfs_status_t hios_vfs_namespace_write(
    hios_vfs_namespace_t *ns, hios_vfs_file_t file,
    const void *data, size_t data_length)
{
    if (!namespace_valid(ns) || (data == NULL && data_length != 0u) ||
        (data_length != 0u &&
         memory_ranges_overlap(ns, sizeof(*ns), data, data_length)))
        return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation = 0u, index = 0u;
    if (!split_token(file, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_HANDLES)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_handle_slot_t *handle = &ns->handles[index];
    if (!handle->active || handle->generation != generation ||
        handle->mount_slot >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    if ((handle->open_mode & HIOS_VFS_OPEN_WRITE) == 0u)
        return HIOS_VFS_PERMISSION_DENIED;
    hios_vfs_mount_slot_t *mount = &ns->mounts[handle->mount_slot];
    if (!mount->mounted || mount->generation != handle->mount_generation)
        return HIOS_VFS_STALE_HANDLE;
    if (mount->ops == NULL || mount->ops->write == NULL)
        return HIOS_VFS_UNSUPPORTED;
    const hios_vfs_status_t status = mount->ops->write(
        mount->context, handle->path, strlen(handle->path),
        data, data_length);
    if (status == HIOS_VFS_OK) handle->size = data_length;
    return status;
}

hios_vfs_status_t hios_vfs_namespace_append(
    hios_vfs_namespace_t *ns, hios_vfs_file_t file,
    const void *data, size_t data_length)
{
    if (!namespace_valid(ns) || (data == NULL && data_length != 0u) ||
        (data_length != 0u &&
         memory_ranges_overlap(ns, sizeof(*ns), data, data_length)))
        return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation = 0u, index = 0u;
    if (!split_token(file, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_HANDLES)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_handle_slot_t *handle = &ns->handles[index];
    if (!handle->active || handle->generation != generation ||
        handle->mount_slot >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    if ((handle->open_mode & HIOS_VFS_OPEN_WRITE) == 0u)
        return HIOS_VFS_PERMISSION_DENIED;
    hios_vfs_mount_slot_t *mount = &ns->mounts[handle->mount_slot];
    if (!mount->mounted || mount->generation != handle->mount_generation)
        return HIOS_VFS_STALE_HANDLE;
    if (mount->ops == NULL || mount->ops->append == NULL)
        return HIOS_VFS_UNSUPPORTED;
    if ((uint64_t)data_length > UINT64_MAX - handle->size)
        return HIOS_VFS_NO_CAPACITY;
    const hios_vfs_status_t status = mount->ops->append(
        mount->context, handle->path, strlen(handle->path),
        data, data_length);
    if (status == HIOS_VFS_OK) handle->size += data_length;
    return status;
}

hios_vfs_status_t hios_vfs_namespace_create(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    if (!namespace_valid(ns) || path == NULL ||
        (data == NULL && data_length != 0u) ||
        memory_ranges_overlap(ns, sizeof(*ns), path, path_length) ||
        (data_length != 0u &&
         (memory_ranges_overlap(ns, sizeof(*ns), data, data_length) ||
          memory_ranges_overlap(path, path_length, data, data_length))))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t slot = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    hios_vfs_status_t status = namespace_resolve_mutation(
        ns, path, path_length, &mount, &slot, &relative, &relative_length);
    (void)slot;
    if (status != HIOS_VFS_OK) return status;
    if (mount->ops == NULL || mount->ops->create == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return mount->ops->create(
        mount->context, relative, relative_length, data, data_length);
}

hios_vfs_status_t hios_vfs_namespace_mkdir(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length)
{
    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t slot = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    hios_vfs_status_t status = namespace_resolve_mutation(
        ns, path, path_length, &mount, &slot, &relative, &relative_length);
    (void)slot;
    if (status != HIOS_VFS_OK) return status;
    if (mount->ops == NULL || mount->ops->mkdir == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return mount->ops->mkdir(mount->context, relative, relative_length);
}

hios_vfs_status_t hios_vfs_namespace_truncate(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    uint64_t new_size)
{
    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t slot = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    hios_vfs_status_t status = namespace_resolve_mutation(
        ns, path, path_length, &mount, &slot, &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;
    if (namespace_file_path_is_open(ns, slot, relative, relative_length))
        return HIOS_VFS_BUSY;
    if (mount->ops == NULL || mount->ops->truncate == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return mount->ops->truncate(
        mount->context, relative, relative_length, new_size);
}

hios_vfs_status_t hios_vfs_namespace_rename(
    hios_vfs_namespace_t *ns, const char *old_path,
    size_t old_path_length, const char *new_path,
    size_t new_path_length)
{
    if (!namespace_valid(ns) || old_path == NULL || new_path == NULL ||
        memory_ranges_overlap(ns, sizeof(*ns), old_path, old_path_length) ||
        memory_ranges_overlap(ns, sizeof(*ns), new_path, new_path_length) ||
        memory_ranges_overlap(old_path, old_path_length,
                              new_path, new_path_length))
        return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_mount_slot_t *old_mount = NULL, *new_mount = NULL;
    uint32_t old_slot = 0u, new_slot = 0u;
    const char *old_relative = NULL, *new_relative = NULL;
    size_t old_relative_length = 0u, new_relative_length = 0u;
    hios_vfs_status_t status = namespace_resolve_mutation(
        ns, old_path, old_path_length, &old_mount, &old_slot,
        &old_relative, &old_relative_length);
    if (status != HIOS_VFS_OK) return status;
    status = namespace_resolve_mutation(
        ns, new_path, new_path_length, &new_mount, &new_slot,
        &new_relative, &new_relative_length);
    if (status != HIOS_VFS_OK) return status;
    if (old_slot != new_slot || old_mount != new_mount)
        return HIOS_VFS_PERMISSION_DENIED;
    if (namespace_file_path_is_open(ns, old_slot,
                                    old_relative, old_relative_length) ||
        namespace_file_path_is_open(ns, new_slot,
                                    new_relative, new_relative_length))
        return HIOS_VFS_BUSY;
    if (old_mount->ops == NULL || old_mount->ops->rename == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return old_mount->ops->rename(
        old_mount->context, old_relative, old_relative_length,
        new_relative, new_relative_length);
}

hios_vfs_status_t hios_vfs_namespace_unlink(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length)
{
    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t slot = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    hios_vfs_status_t status = namespace_resolve_mutation(
        ns, path, path_length, &mount, &slot, &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;
    if (namespace_file_path_is_open(ns, slot, relative, relative_length))
        return HIOS_VFS_BUSY;
    if (mount->ops == NULL || mount->ops->unlink == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return mount->ops->unlink(mount->context, relative, relative_length);
}

hios_vfs_status_t hios_vfs_namespace_rmdir(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length)
{
    hios_vfs_mount_slot_t *mount = NULL;
    uint32_t slot = 0u;
    const char *relative = NULL;
    size_t relative_length = 0u;
    hios_vfs_status_t status = namespace_resolve_mutation(
        ns, path, path_length, &mount, &slot, &relative, &relative_length);
    if (status != HIOS_VFS_OK) return status;
    if (namespace_directory_path_is_open(ns, slot, relative, relative_length))
        return HIOS_VFS_BUSY;
    if (mount->ops == NULL || mount->ops->rmdir == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return mount->ops->rmdir(mount->context, relative, relative_length);
}

hios_vfs_status_t hios_vfs_namespace_sync(hios_vfs_namespace_t *ns)
{
    if (!namespace_valid(ns)) return HIOS_VFS_BAD_ARGUMENT;
    int found = 0;
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_MOUNTS; ++i) {
        hios_vfs_mount_slot_t *mount = &ns->mounts[i];
        if (!mount->mounted) continue;
        found = 1;
        if (mount->ops == NULL || mount->ops->sync == NULL)
            return HIOS_VFS_UNSUPPORTED;
        const hios_vfs_status_t status = mount->ops->sync(mount->context);
        if (status != HIOS_VFS_OK) return status;
    }
    return found ? HIOS_VFS_OK : HIOS_VFS_NO_MOUNT;
}

hios_vfs_status_t hios_vfs_namespace_sync_mount(
    hios_vfs_namespace_t *ns, hios_vfs_mount_id_t mount_id)
{
    if (!namespace_valid(ns)) return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation = 0u, index = 0u;
    if (!split_token(mount_id, &generation, &index) ||
        index >= HIOS_VFS_NS_MAX_MOUNTS)
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_mount_slot_t *mount = &ns->mounts[index];
    if (!mount->mounted || mount->generation != generation)
        return HIOS_VFS_STALE_HANDLE;
    if (mount->ops == NULL || mount->ops->sync == NULL)
        return HIOS_VFS_UNSUPPORTED;
    return mount->ops->sync(mount->context);
}
