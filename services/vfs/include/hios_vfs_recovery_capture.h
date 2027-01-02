/* HIOS one-shot ext4/JBD2 recovery capture pipeline. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RECOVERY_CAPTURE_H
#define HIOS_VFS_RECOVERY_CAPTURE_H
#include <stddef.h>
#include <stdint.h>
#include "hios_vfs_recovery_store.h"

/*
 * Scan the internal JBD2 journal through an already-opened ext4 journal
 * reader, independently rebuild/validate the committed manifest, then seal
 * the result into an initialized EMPTY VFS-private recovery store.
 *
 * All buffers must be caller-owned and disjoint. Invalid or overlapping
 * argument ranges are rejected before any output is scrubbed; outputs remain
 * untouched on BAD_ARGUMENT. The reader/provider/image must remain stable for
 * the entire call. This API is READ-only: it never replays or writes blocks.
 */
hios_vfs_recovery_store_status_t hios_vfs_recovery_capture_from_reader(
    hios_vfs_recovery_store_t *store, size_t store_bytes,
    const hios_vfs_recovery_binding_t *binding,
    hios_ext4_journal_reader_t *reader, uint32_t max_scan_blocks,
    void *scan_workspace, size_t scan_workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries, uint32_t candidate_capacity,
    hios_jbd2_plan_entry_t *verified_entries, uint32_t verified_capacity,
    hios_ext4_recovery_snapshot_t *summary_out);
#endif
