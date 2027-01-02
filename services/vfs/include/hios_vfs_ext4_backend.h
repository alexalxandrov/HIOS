/* HIOS ext4 VFS adapter. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_EXT4_BACKEND_H
#define HIOS_VFS_EXT4_BACKEND_H

#include "hios_ext4.h"
#include "hios_ext4_write.h"
#include "hios_vfs_namespace.h"

typedef struct {
    const hios_ext4_volume_t *volume; /* borrowed read view */
    void *workspace;                  /* borrowed read/lookup workspace */
    size_t workspace_bytes;

    /* Optional bounded writer configuration. All storage is borrowed, private
     * to the serialized VFS service, and must outlive the mount. */
    hios_ext4_volume_t *write_volume;
    hios_ext4_journal_reader_t *journal_reader;
    hios_ext4_write_fs_block_fn write_fs_block;
    hios_ext4_flush_fn flush;
    void *write_context;
    void *write_workspace;
    size_t write_workspace_bytes;
    hios_jbd2_plan_entry_t *candidate_entries;
    hios_jbd2_plan_entry_t *verified_entries;
    void *replacement_buffer;
    size_t replacement_capacity;
    uint8_t writer_enabled;
} hios_vfs_ext4_backend_t;

/*
 * Initialize a read-only ext4 namespace backend. The volume and workspace are
 * borrowed and must outlive the mount. Caller serializes operations sharing
 * this workspace. Backend context, volume, the volume's Block-device
 * descriptor and workspace must be pairwise disjoint.
 */
hios_vfs_status_t hios_vfs_ext4_backend_init(
    hios_vfs_ext4_backend_t *backend,
    const hios_ext4_volume_t *volume,
    void *workspace,
    size_t workspace_bytes);


/*
 * Configure a writable HIOS ext4/JBD2 namespace backend. This only enables
 * the bounded backend operations; it does not expose them to clients.
 * The VFS RPC grant/session policy must independently grant CREATE/WRITE/etc.
 * Read workspace >= 2 blocks; write workspace >= 16 blocks; the replacement
 * buffer must hold a four-block file. The backend object and all read/write
 * scratch buffers must be disjoint from the volume and its Block-device
 * descriptor, and must remain private and stable for the mount lifetime.
 */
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
    size_t replacement_capacity);

const hios_vfs_backend_ops_t *hios_vfs_ext4_backend(void);
const hios_vfs_backend_ops_t *hios_vfs_ext4_backend_rw(
    const hios_vfs_ext4_backend_t *backend);
const hios_vfs_backend_ops_t *hios_vfs_ext4_backend_rw_core(
    const hios_vfs_ext4_backend_t *backend);

#endif
