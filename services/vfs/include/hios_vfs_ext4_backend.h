/* HIOS ext4 VFS adapter. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_EXT4_BACKEND_H
#define HIOS_VFS_EXT4_BACKEND_H

#include "hios_ext4.h"
#include "hios_vfs_namespace.h"

typedef struct {
    const hios_ext4_volume_t *volume; /* borrowed */
    void *workspace;                  /* borrowed, serialized by namespace caller */
    size_t workspace_bytes;
} hios_vfs_ext4_backend_t;

/*
 * Initialize a read-only ext4 namespace backend. The volume and workspace are
 * borrowed and must outlive the mount. Caller serializes operations sharing
 * this workspace. Backend context, volume and workspace must be disjoint.
 */
hios_vfs_status_t hios_vfs_ext4_backend_init(
    hios_vfs_ext4_backend_t *backend,
    const hios_ext4_volume_t *volume,
    void *workspace,
    size_t workspace_bytes);

const hios_vfs_backend_ops_t *hios_vfs_ext4_backend(void);

#endif
