/* HIOS fixed-capacity read-only VFS namespace. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_NAMESPACE_H
#define HIOS_VFS_NAMESPACE_H

#include <stddef.h>
#include <stdint.h>

#include "hios_vfs.h"

#ifndef HIOS_VFS_NS_MAX_MOUNTS
#define HIOS_VFS_NS_MAX_MOUNTS 8u
#endif
#ifndef HIOS_VFS_NS_MAX_HANDLES
#define HIOS_VFS_NS_MAX_HANDLES 16u
#endif
#ifndef HIOS_VFS_NS_MAX_MOUNT_PATH
#define HIOS_VFS_NS_MAX_MOUNT_PATH 128u
#endif
#define HIOS_VFS_NS_MAGIC UINT32_C(0x48494f53)
#define HIOS_VFS_MAX_NAME_BYTES 255u
#ifndef HIOS_VFS_BACKEND_DIR_STATE_BYTES
#define HIOS_VFS_BACKEND_DIR_STATE_BYTES 512u
#endif

typedef uint64_t hios_vfs_mount_id_t;
typedef uint64_t hios_vfs_file_t;
typedef uint64_t hios_vfs_dir_t;

typedef enum {
    HIOS_VFS_NODE_REGULAR = 1,
    HIOS_VFS_NODE_DIRECTORY = 2
} hios_vfs_node_type_t;

typedef struct {
    hios_vfs_node_type_t type;
    uint64_t size;
    /* Opaque backend flags; not portable POSIX mode/permission bits. */
    uint32_t flags;
} hios_vfs_node_t;

typedef struct {
    hios_vfs_node_type_t type;
    uint64_t size;
    /* Opaque backend flags; not portable POSIX mode/permission bits. */
    uint32_t flags;
    uint16_t name_length;
    char name[HIOS_VFS_MAX_NAME_BYTES + 1u];
} hios_vfs_dirent_t;

/*
 * Backend paths are canonical absolute paths relative to the mounted root.
 * Backends are borrowed and must remain alive until unmount. Operations are
 * serialized by the caller; this namespace contains no locks or heap use.
 * On HIOS_VFS_OK, stat/readdir callbacks must fully populate their result;
 * namespace wrappers stage and validate outputs before publishing them.
 * Backend context is borrowed and must not alias namespace or caller output storage.
 */
typedef struct {
    hios_vfs_status_t (*stat)(void *context, const char *path,
                              size_t path_length, hios_vfs_node_t *result);
    hios_vfs_status_t (*read)(void *context, const char *path,
                              size_t path_length, uint64_t offset,
                              void *destination, size_t capacity,
                              size_t *bytes_read);
    /* Optional stateful directory API; all three callbacks are required together. */
    hios_vfs_status_t (*opendir)(void *context, const char *path,
                                 size_t path_length, void *state,
                                 size_t state_bytes);
    hios_vfs_status_t (*readdir)(void *context, const char *path,
                                 size_t path_length, void *state,
                                 hios_vfs_dirent_t *result);
    hios_vfs_status_t (*closedir)(void *context, void *state,
                                  size_t state_bytes);
} hios_vfs_backend_ops_t;

typedef struct {
    char path[HIOS_VFS_NS_MAX_MOUNT_PATH + 1u];
    const hios_vfs_backend_ops_t *ops;
    void *context;
    uint32_t generation;
    uint32_t open_handles;
    uint8_t mounted;
    uint8_t retired;
} hios_vfs_mount_slot_t;

typedef struct {
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    uint64_t size;
    uint32_t generation;
    uint32_t mount_generation;
    uint8_t mount_slot;
    uint8_t active;
    uint8_t retired;
} hios_vfs_handle_slot_t;

typedef union {
    uint64_t alignment;
    uint8_t bytes[HIOS_VFS_BACKEND_DIR_STATE_BYTES];
} hios_vfs_backend_dir_state_t;

typedef struct {
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    hios_vfs_backend_dir_state_t backend_state;
    uint32_t generation;
    uint32_t mount_generation;
    uint8_t mount_slot;
    uint8_t active;
    uint8_t retired;
} hios_vfs_dir_handle_slot_t;

typedef struct {
    uint32_t magic;
    hios_vfs_mount_slot_t mounts[HIOS_VFS_NS_MAX_MOUNTS];
    hios_vfs_handle_slot_t handles[HIOS_VFS_NS_MAX_HANDLES];
    hios_vfs_dir_handle_slot_t directories[HIOS_VFS_NS_MAX_HANDLES];
} hios_vfs_namespace_t;

/* Initialize fresh caller-owned storage once, before mounting anything. */
void hios_vfs_namespace_init(hios_vfs_namespace_t *ns);

/* Mount path must be canonical and absolute ("/" or "/component/...").
 * Namespace, path, ops table and mount_id output must be disjoint. The path is
 * copied; ops/context are borrowed and must outlive the mount. */
hios_vfs_status_t hios_vfs_namespace_mount(
    hios_vfs_namespace_t *ns, const char *mount_path, size_t path_length,
    const hios_vfs_backend_ops_t *ops, void *context,
    hios_vfs_mount_id_t *mount_id);

/* Unmount is refused while any file or directory handle from the mount remains open. */
hios_vfs_status_t hios_vfs_namespace_unmount(
    hios_vfs_namespace_t *ns, hios_vfs_mount_id_t mount_id);

/* result must be disjoint from namespace and path; unchanged on failure. */
hios_vfs_status_t hios_vfs_namespace_stat(
    const hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_node_t *result);

/* Only read-only regular-file handles exist; there is deliberately no write API.
 * file output must be disjoint from namespace and path. */
hios_vfs_status_t hios_vfs_namespace_open(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_file_t *file);

/* bytes_read is zero on error; destination may be partially modified by a backend
 * before an I/O error and must be discarded on failure. */
hios_vfs_status_t hios_vfs_namespace_read(
    const hios_vfs_namespace_t *ns, hios_vfs_file_t file,
    uint64_t offset, void *destination, size_t capacity,
    size_t *bytes_read);

hios_vfs_status_t hios_vfs_namespace_close(
    hios_vfs_namespace_t *ns, hios_vfs_file_t file);

/* Read-only, generation-tagged directory handles; backend state is handle-owned.
 * directory output must be disjoint from namespace and path. */
hios_vfs_status_t hios_vfs_namespace_opendir(
    hios_vfs_namespace_t *ns, const char *path, size_t path_length,
    hios_vfs_dir_t *directory);

/* result must be disjoint from namespace and is unchanged on error. */
hios_vfs_status_t hios_vfs_namespace_readdir(
    hios_vfs_namespace_t *ns, hios_vfs_dir_t directory,
    hios_vfs_dirent_t *result);

hios_vfs_status_t hios_vfs_namespace_closedir(
    hios_vfs_namespace_t *ns, hios_vfs_dir_t directory);

#endif
