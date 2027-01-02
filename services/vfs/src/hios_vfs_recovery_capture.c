/* HIOS one-shot ext4/JBD2 recovery capture pipeline. SPDX-License-Identifier: MIT. */
#include "hios_vfs_recovery_capture.h"
#include <stdint.h>
#include <string.h>

static int ranges_overlap(const void *a, size_t an, const void *b, size_t bn)
{
    const uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
    if (an > UINTPTR_MAX - x || bn > UINTPTR_MAX - y) return 1;
    return x < y + bn && y < x + an;
}

static void scrub_outputs(hios_jbd2_plan_entry_t *candidate, uint32_t candidate_cap,
                          hios_jbd2_plan_entry_t *verified, uint32_t verified_cap,
                          hios_ext4_recovery_snapshot_t *summary)
{
    if (candidate != NULL && candidate_cap <= HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES)
        memset(candidate, 0, (size_t)candidate_cap * sizeof(candidate[0]));
    if (verified != NULL && verified_cap <= HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES)
        memset(verified, 0, (size_t)verified_cap * sizeof(verified[0]));
    if (summary != NULL) memset(summary, 0, sizeof(*summary));
}

hios_vfs_recovery_store_status_t hios_vfs_recovery_capture_from_reader(
    hios_vfs_recovery_store_t *store, size_t store_bytes,
    const hios_vfs_recovery_binding_t *binding,
    hios_ext4_journal_reader_t *reader, uint32_t max_scan_blocks,
    void *scan_workspace, size_t scan_workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries, uint32_t candidate_capacity,
    hios_jbd2_plan_entry_t *verified_entries, uint32_t verified_capacity,
    hios_ext4_recovery_snapshot_t *summary_out)
{
    if (store == NULL || binding == NULL || reader == NULL ||
        scan_workspace == NULL || candidate_entries == NULL ||
        verified_entries == NULL || summary_out == NULL ||
        store_bytes < sizeof(*store) || candidate_capacity == 0u ||
        candidate_capacity > HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES ||
        verified_capacity < candidate_capacity ||
        verified_capacity > HIOS_VFS_RECOVERY_STORE_MAX_ENTRIES ||
        max_scan_blocks == 0u || max_scan_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS ||
        binding->volume_id == 0u || binding->volume_generation == 0u ||
        binding->mount_generation == 0u || binding->reserved != 0u ||
        reader->magic != UINT32_C(0x484a5231) ||
        reader->workspace == NULL || reader->volume.device == NULL ||
        reader->volume.magic != UINT32_C(0x48344556) ||
        reader->volume.filesystem_block_count == 0u ||
        reader->volume.filesystem_block_count > UINT32_MAX ||
        binding->partition_start_lba != reader->volume.partition_start_lba ||
        binding->partition_block_count != reader->volume.partition_block_count ||
        reader->volume.block_size < HIOS_JBD2_SUPERBLOCK_BYTES ||
        reader->volume.block_size > HIOS_EXT4_MAX_BLOCK_SIZE ||
        reader->workspace_bytes < (size_t)reader->volume.block_size * 2u ||
        scan_workspace_bytes < (size_t)reader->volume.block_size * 2u) {
        /* Invalid pointers/ranges are not safe to scrub before disjointness is known. */
        return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
    }

    const size_t candidate_bytes = (size_t)candidate_capacity * sizeof(candidate_entries[0]);
    const size_t verified_bytes = (size_t)verified_capacity * sizeof(verified_entries[0]);
    const hios_block_device_t *device = reader->volume.device;
    void *reader_workspace = reader->workspace;
    const size_t reader_workspace_bytes = reader->workspace_bytes;
    if (ranges_overlap(candidate_entries, candidate_bytes, verified_entries, verified_bytes) ||
        ranges_overlap(store, store_bytes, binding, sizeof(*binding)) ||
        ranges_overlap(store, store_bytes, reader, sizeof(*reader)) ||
        ranges_overlap(store, store_bytes, reader_workspace, reader_workspace_bytes) ||
        ranges_overlap(store, store_bytes, device, sizeof(*device)) ||
        ranges_overlap(store, store_bytes, scan_workspace, scan_workspace_bytes) ||
        ranges_overlap(store, store_bytes, candidate_entries, candidate_bytes) ||
        ranges_overlap(store, store_bytes, verified_entries, verified_bytes) ||
        ranges_overlap(store, store_bytes, summary_out, sizeof(*summary_out)) ||
        ranges_overlap(binding, sizeof(*binding), reader, sizeof(*reader)) ||
        ranges_overlap(binding, sizeof(*binding), reader_workspace, reader_workspace_bytes) ||
        ranges_overlap(binding, sizeof(*binding), device, sizeof(*device)) ||
        ranges_overlap(binding, sizeof(*binding), scan_workspace, scan_workspace_bytes) ||
        ranges_overlap(binding, sizeof(*binding), candidate_entries, candidate_bytes) ||
        ranges_overlap(binding, sizeof(*binding), verified_entries, verified_bytes) ||
        ranges_overlap(binding, sizeof(*binding), summary_out, sizeof(*summary_out)) ||
        ranges_overlap(reader, sizeof(*reader), reader_workspace, reader_workspace_bytes) ||
        ranges_overlap(reader, sizeof(*reader), device, sizeof(*device)) ||
        ranges_overlap(reader, sizeof(*reader), scan_workspace, scan_workspace_bytes) ||
        ranges_overlap(reader, sizeof(*reader), candidate_entries, candidate_bytes) ||
        ranges_overlap(reader, sizeof(*reader), verified_entries, verified_bytes) ||
        ranges_overlap(reader, sizeof(*reader), summary_out, sizeof(*summary_out)) ||
        ranges_overlap(reader_workspace, reader_workspace_bytes, device, sizeof(*device)) ||
        ranges_overlap(reader_workspace, reader_workspace_bytes, scan_workspace, scan_workspace_bytes) ||
        ranges_overlap(reader_workspace, reader_workspace_bytes, candidate_entries, candidate_bytes) ||
        ranges_overlap(reader_workspace, reader_workspace_bytes, verified_entries, verified_bytes) ||
        ranges_overlap(reader_workspace, reader_workspace_bytes, summary_out, sizeof(*summary_out)) ||
        ranges_overlap(device, sizeof(*device), scan_workspace, scan_workspace_bytes) ||
        ranges_overlap(device, sizeof(*device), candidate_entries, candidate_bytes) ||
        ranges_overlap(device, sizeof(*device), verified_entries, verified_bytes) ||
        ranges_overlap(device, sizeof(*device), summary_out, sizeof(*summary_out)) ||
        ranges_overlap(scan_workspace, scan_workspace_bytes, candidate_entries, candidate_bytes) ||
        ranges_overlap(scan_workspace, scan_workspace_bytes, verified_entries, verified_bytes) ||
        ranges_overlap(scan_workspace, scan_workspace_bytes, summary_out, sizeof(*summary_out)) ||
        ranges_overlap(candidate_entries, candidate_bytes, summary_out, sizeof(*summary_out)) ||
        ranges_overlap(verified_entries, verified_bytes, summary_out, sizeof(*summary_out))) {
        /* Do not scrub any output: an overlap may alias protected input state. */
        return HIOS_VFS_RECOVERY_STORE_BAD_ARGUMENT;
    }

    const hios_vfs_recovery_store_status_t state =
        hios_vfs_recovery_store_validate(store, store_bytes);
    if (state != HIOS_VFS_RECOVERY_STORE_EMPTY) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        return state == HIOS_VFS_RECOVERY_STORE_OK
            ? HIOS_VFS_RECOVERY_STORE_BAD_STATE : state;
    }

    const uint32_t block_size = reader->volume.block_size;
    if (hios_ext4_journal_reader_read_block(
            reader, 0u, scan_workspace, block_size) != 0) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
    }

    hios_jbd2_superblock_info_t jbd2;
    const hios_jbd2_status_t parse_status = hios_jbd2_parse_superblock(
        scan_workspace, block_size, block_size, reader->info.file_bytes,
        reader->info.filesystem_uuid, &jbd2);
    if (parse_status != HIOS_JBD2_OK) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    }
    if (reader->volume.filesystem_block_count > UINT32_MAX) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    }

    hios_jbd2_scan_request_t request;
    memset(&request, 0, sizeof(request));
    request.superblock = &jbd2;
    request.filesystem_block_count = (uint32_t)reader->volume.filesystem_block_count;
    request.max_scan_blocks = max_scan_blocks;
    request.context = reader;
    request.read_block = hios_ext4_journal_reader_read_block;
    request.validate_data_target = hios_ext4_journal_reader_validate_data_target;
    request.workspace = scan_workspace;
    request.workspace_bytes = scan_workspace_bytes;
    request.plan_entries = candidate_entries;
    request.plan_capacity = candidate_capacity;

    hios_jbd2_scan_result_t scan_result;
    const hios_jbd2_status_t scan_status = hios_jbd2_scan_log(&request, &scan_result);
    if (scan_status != HIOS_JBD2_OK) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        if (scan_status == HIOS_JBD2_PLAN_TOO_SMALL)
            return HIOS_VFS_RECOVERY_STORE_CAPACITY;
        if (scan_status == HIOS_JBD2_IO_ERROR)
            return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
        return HIOS_VFS_RECOVERY_STORE_SCAN_ERROR;
    }
    if (scan_result.plan_available == 0u || scan_result.plan_complete == 0u ||
        scan_result.reached_end == 0u || scan_result.incomplete_tail != 0u ||
        scan_result.scan_limit_reached != 0u) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        return HIOS_VFS_RECOVERY_STORE_NEEDS_RECOVERY;
    }

    hios_ext4_recovery_snapshot_t verified_summary;
    memset(&verified_summary, 0, sizeof(verified_summary));
    const hios_ext4_status_t verify_status =
        hios_ext4_journal_reader_build_recovery_snapshot(
            reader, max_scan_blocks, scan_workspace, scan_workspace_bytes,
            candidate_entries, scan_result.plan_entry_count,
            verified_entries, verified_capacity, &verified_summary);
    if (verify_status != HIOS_EXT4_OK) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        if (verify_status == HIOS_EXT4_NEEDS_RECOVERY)
            return HIOS_VFS_RECOVERY_STORE_NEEDS_RECOVERY;
        if (verify_status == HIOS_EXT4_BLOCK_ERROR)
            return HIOS_VFS_RECOVERY_STORE_BLOCK_IO_ERROR;
        if (verify_status == HIOS_EXT4_BUFFER_TOO_SMALL)
            return HIOS_VFS_RECOVERY_STORE_CAPACITY;
        return HIOS_VFS_RECOVERY_STORE_INVALID_SNAPSHOT;
    }

    const hios_vfs_recovery_store_status_t commit_status =
        hios_vfs_recovery_store_commit(
            store, store_bytes, binding, &verified_summary,
            verified_entries, verified_summary.entry_count);
    if (commit_status != HIOS_VFS_RECOVERY_STORE_OK) {
        scrub_outputs(candidate_entries, candidate_capacity,
                      verified_entries, verified_capacity, summary_out);
        return commit_status;
    }
    *summary_out = verified_summary;
    return HIOS_VFS_RECOVERY_STORE_OK;
}
