/* HIOS concrete read-only VFS backend adapters. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_BACKENDS_H
#define HIOS_VFS_BACKENDS_H

#include "hios_vfs_namespace.h"
#include "hios_vfs_ext4_backend.h"

const hios_vfs_backend_ops_t *hios_vfs_ext2_backend(void);
const hios_vfs_backend_ops_t *hios_vfs_fatfs_backend(void);
const hios_vfs_backend_ops_t *hios_vfs_ext4_backend(void);

#endif
