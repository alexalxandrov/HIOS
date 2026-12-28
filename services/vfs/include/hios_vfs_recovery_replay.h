/* HIOS bounded ext4/JBD2 recovery replay. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RECOVERY_REPLAY_H
#define HIOS_VFS_RECOVERY_REPLAY_H
#include <stddef.h>
#include <stdint.h>
#include "hios_vfs_recovery_capture.h"

typedef int (*hios_vfs_recovery_write_fs_block_fn)(
    void *context, uint32_t filesystem_block,
    const void *block_bytes, size_t block_size);
typedef int (*hios_vfs_recovery_flush_fn)(void *context);

typedef struct {
    uint32_t data_blocks_replayed;
    uint32_t transactions_replayed;
    uint32_t last_committed_sequence;
    uint8_t journal_was_empty;
    uint8_t ext4_recovery_flag_cleared;
    uint8_t reserved[2];
} hios_vfs_recovery_replay_result_t;

/*
 * Replay a SEALED, provenance-bound snapshot into an authorized ext4 volume.
 * The caller supplies an independent write capability: hios_block_device_t
 * and the normal ext4 read path remain read-only.
 *
 * Ordered barriers:
 *   home DATA blocks -> FLUSH -> JBD2 empty marker -> FLUSH ->
 *   ext4 RECOVER clear -> FLUSH -> retire/scrub volatile recovery store.
 *
 * All buffers must be disjoint. On failure the store remains SEALED. If a
 * restart occurs after the JBD2-empty barrier, the new service generation
 * must discard the old volatile store, capture a fresh empty-journal snapshot,
 * and resume by clearing ext4 RECOVER.
 */
hios_vfs_recovery_store_status_t hios_vfs_recovery_replay_from_store(
    hios_vfs_recovery_store_t *store, size_t store_bytes,
    const hios_vfs_recovery_binding_t *expected_binding,
    hios_ext4_journal_reader_t *reader,
    uint32_t max_scan_blocks,
    void *scan_workspace, size_t scan_workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries, uint32_t candidate_capacity,
    hios_jbd2_plan_entry_t *verified_entries, uint32_t verified_capacity,
    void *io_workspace, size_t io_workspace_bytes,
    hios_vfs_recovery_write_fs_block_fn write_fs_block,
    hios_vfs_recovery_flush_fn flush,
    void *write_context,
    hios_vfs_recovery_replay_result_t *result);

#endif
