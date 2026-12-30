/* HIOS bounded ext4/JBD2 mutation prototype. SPDX-License-Identifier: MIT. */
#ifndef HIOS_EXT4_WRITE_H
#define HIOS_EXT4_WRITE_H
#include <stddef.h>
#include <stdint.h>
#include "hios_ext4.h"

#define HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES 8u
#define HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS 4u

typedef struct {
    uint32_t target_block;
    const void *block_bytes;
} hios_ext4_write_block_t;

typedef struct {
    uint32_t ordered_blocks_written;
    uint32_t metadata_blocks_journaled;
    uint32_t metadata_blocks_checkpointed;
    uint32_t transaction_sequence;
    uint32_t durable_flushes;
} hios_ext4_write_result_t;

/*
 * Writer API memory contract:
 * volume, reader, reader->workspace, workspace, both JBD2 plan arrays,
 * path components, input/replacement buffers, result, and scalar outputs must
 * be pairwise disjoint. Every entry point rejects overlapping ranges before
 * clearing result structures or changing scalar outputs. Buffer ownership and
 * lifetime remain with the serialized filesystem-service caller.
 */

/*
 * Commit one bounded, single-descriptor JBD2 v2 transaction.
 *
 * Ordered data blocks must be currently free in the allocation bitmap; they
 * are written and flushed before the metadata commit. Metadata targets must
 * already be allocated and must not alias the internal journal.
 *
 * The function sets ext4 RECOVER and flushes before the first home-data write,
 * writes descriptor/data/commit and flushes, publishes s_start and flushes,
 * independently rescans and verifies the transaction, checkpoints home
 * blocks and flushes, marks the journal empty and flushes, then clears RECOVER
 * and flushes. On any failure after RECOVER is set, the caller must stop using
 * the in-memory volume and run the recovery path before another mount.
 *
 * All buffers are caller-owned, mutually disjoint and private to the
 * filesystem service. workspace_bytes must hold four filesystem blocks;
 * reader->workspace is separate. The callback must be bound to the same
 * partition and provide full-block writes plus durable FLUSH.
 */
hios_ext4_status_t hios_ext4_journal_commit_blocks(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const hios_ext4_write_block_t *ordered_blocks,
    uint32_t ordered_count,
    const hios_ext4_write_block_t *metadata_blocks,
    uint32_t metadata_count,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    uint32_t candidate_capacity,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t verified_capacity,
    hios_ext4_write_result_t *result);

/*
 * Create a regular file as a child of parent_inode_number. Parent directories
 * are restricted to group zero and one-block extents. File data uses one
 * contiguous initialized extent of up to HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS
 * 1-KiB blocks; inode/data allocation may use any audited block group.
 *
 * The workspace is 16 filesystem blocks: 2 lookup/audit scratch + 6 metadata
 * images + 4 ordered-data images + 4 journal-writer scratch blocks. The two
 * plan arrays hold HIOS_EXT4_WRITE_MAX_BLOCK_UPDATES entries each and must
 * be disjoint.
 */
hios_ext4_status_t hios_ext4_create_file_at(
    hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, const char *name, size_t name_length,
    const void *data, size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block, hios_ext4_flush_fn flush,
    void *write_context, void *workspace, size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out, hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_create_file(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    const void *data,
    size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,
    hios_ext4_write_result_t *result);

/*
 * Replace one regular file in parent_inode_number using copy-on-write. The
 * bounded profile supports one contiguous initialized extent of up to four
 * 1-KiB blocks. New data is flushed before the inode extent/size and allocation
 * metadata are switched in one JBD2 transaction; the old extent is released
 * by that same commit.
 */
hios_ext4_status_t hios_ext4_overwrite_file_at(
    hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, const char *name, size_t name_length,
    const void *data, size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block, hios_ext4_flush_fn flush,
    void *write_context, void *workspace, size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries, hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_overwrite_file(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    const void *data,
    size_t data_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

/* The legacy create_directory entry point below creates a root child. */
/*
 * Create a single-block child directory beneath an existing directory inode.
 * Parent and new inode must be in block group zero; ".." names the parent.
 */
hios_ext4_status_t hios_ext4_create_directory_at(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,
    size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,
    hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_create_directory(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    uint32_t *inode_number_out,
    hios_ext4_write_result_t *result);

/* The legacy remove_directory entry point below removes a root child. */
/*
 * Remove an empty child directory from an existing group-zero parent.
 * The child's ".." entry must refer to parent_inode_number.
 */
hios_ext4_status_t hios_ext4_remove_directory_at(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *name,
    size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_remove_directory(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

/* Rename a regular file within one parent directory; inode/data are unchanged. */
hios_ext4_status_t hios_ext4_rename_file_at(
    hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number,
    const char *old_name, size_t old_name_length,
    const char *new_name, size_t new_name_length,
    hios_ext4_write_fs_block_fn write_fs_block, hios_ext4_flush_fn flush,
    void *write_context, void *workspace, size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries, hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_rename_file(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *old_name,
    size_t old_name_length,
    const char *new_name,
    size_t new_name_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

/*
 * Append bytes to a regular file in parent_inode_number using the same bounded
 * COW transaction as overwrite. replacement_buffer is caller-owned scratch
 * storage and must hold the resulting file (up to four 1-KiB blocks); it is
 * disjoint from append_data, workspace and the recovery plan arrays.
 */
hios_ext4_status_t hios_ext4_append_file_at(
    hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, const char *name, size_t name_length,
    const void *append_data, size_t append_length,
    void *replacement_buffer, size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block, hios_ext4_flush_fn flush,
    void *write_context, void *workspace, size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries, hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_append_file(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    const void *append_data,
    size_t append_length,
    void *replacement_buffer,
    size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

/*
 * Shrink a regular file in parent_inode_number to new_size. A zero-length
 * truncate releases all data blocks in one journaled metadata transaction.
 * Positive truncation commits a copy-on-write replacement.
 */
hios_ext4_status_t hios_ext4_truncate_file_at(
    hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, const char *name, size_t name_length,
    uint64_t new_size, void *replacement_buffer, size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block, hios_ext4_flush_fn flush,
    void *write_context, void *workspace, size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries, hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_truncate_file(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    uint64_t new_size,
    void *replacement_buffer,
    size_t replacement_capacity,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

/*
 * Remove one regular file from parent_inode_number. One contiguous initialized
 * extent of up to HIOS_EXT4_WRITE_MAX_ORDERED_BLOCKS blocks is supported.
 * Inode/data reclamation and parent directory entry removal are journaled
 * atomically with free-count updates.
 */
hios_ext4_status_t hios_ext4_unlink_file_at(
    hios_ext4_volume_t *volume, hios_ext4_journal_reader_t *reader,
    uint32_t parent_inode_number, const char *name, size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block, hios_ext4_flush_fn flush,
    void *write_context, void *workspace, size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries, hios_ext4_write_result_t *result);

hios_ext4_status_t hios_ext4_unlink_file(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    const char *name,
    size_t name_length,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    hios_jbd2_plan_entry_t *candidate_entries,
    hios_jbd2_plan_entry_t *verified_entries,
    hios_ext4_write_result_t *result);

/* Verify a clean/empty JBD2 journal and issue the final provider FLUSH. */
hios_ext4_status_t hios_ext4_sync(
    const hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes);

/* Sync first; on success invalidate both in-memory mount objects. */
hios_ext4_status_t hios_ext4_unmount(
    hios_ext4_volume_t *volume,
    hios_ext4_journal_reader_t *reader,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes);


#endif
