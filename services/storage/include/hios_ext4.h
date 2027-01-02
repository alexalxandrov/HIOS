/* HIOS bounded ext4 read-only backend. SPDX-License-Identifier: MIT. */
#ifndef HIOS_EXT4_H
#define HIOS_EXT4_H

#include <stddef.h>
#include <stdint.h>

#include "hios_block.h"
#include "hios_jbd2.h"

#define HIOS_EXT4_SUPERBLOCK_BYTES 1024u
#define HIOS_EXT4_SUPERBLOCK_OFFSET 1024u
#define HIOS_EXT4_MAX_BLOCK_SIZE 4096u
#define HIOS_EXT4_MAX_GROUPS 4096u
#define HIOS_EXT4_MAX_JOURNAL_BLOCKS 32768u
#define HIOS_EXT4_ROOT_INODE 2u
#define HIOS_EXT4_MAX_NAME 255u
#define HIOS_EXT4_MAX_EXTENT_DEPTH 5u
#define HIOS_EXT4_WORKSPACE_BYTES(block_size) ((size_t)(block_size) * 2u)

typedef enum {
    HIOS_EXT4_OK = 0,
    HIOS_EXT4_BAD_ARGUMENT = -1,
    HIOS_EXT4_BLOCK_ERROR = -2,
    HIOS_EXT4_BAD_SUPERBLOCK = -3,
    HIOS_EXT4_UNSUPPORTED = -4,
    HIOS_EXT4_NEEDS_RECOVERY = -5,
    HIOS_EXT4_BAD_GEOMETRY = -6,
    HIOS_EXT4_CORRUPT_METADATA = -7,
    HIOS_EXT4_BUFFER_TOO_SMALL = -8,
    HIOS_EXT4_OUT_OF_RANGE = -9,
    HIOS_EXT4_NOT_FOUND = -10,
    HIOS_EXT4_NOT_REGULAR = -11,
    HIOS_EXT4_NOT_DIRECTORY = -12,
    HIOS_EXT4_END_OF_DIRECTORY = -13,
    HIOS_EXT4_NOT_BLANK = -14,
    HIOS_EXT4_ALREADY_EXISTS = -15,
    HIOS_EXT4_NO_SPACE = -16,
    HIOS_EXT4_NOT_EMPTY = -17
} hios_ext4_status_t;

typedef enum {
    HIOS_EXT4_JOURNAL_NONE = 0,
    HIOS_EXT4_JOURNAL_INTERNAL_INODE = 1,
    HIOS_EXT4_JOURNAL_EXTERNAL_DEVICE = 2
} hios_ext4_journal_kind_t;

typedef struct {
    hios_ext4_journal_kind_t kind;
    uint32_t inode_number;
    uint32_t device_number;
    uint8_t external_journal_uuid[16];
} hios_ext4_journal_binding_t;

typedef struct {
    uint64_t partition_start_lba;
    uint64_t partition_block_count;
    uint64_t filesystem_block_count;
    uint32_t block_size;
    uint32_t inode_count;
    uint32_t free_block_count;
    uint32_t free_inode_count;
    uint32_t first_data_block;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint32_t inode_size;
    uint32_t group_count;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint8_t uuid[16];
    uint8_t recovery_required;
    uint8_t reserved[3];
    hios_ext4_journal_binding_t journal_binding;
} hios_ext4_probe_result_t;


typedef struct {
    uint32_t magic;
    const hios_block_device_t *device;
    uint64_t partition_start_lba;
    uint64_t partition_block_count;
    uint64_t filesystem_block_count;
    uint32_t block_size;
    uint32_t inode_count;
    uint32_t free_block_count;
    uint32_t free_inode_count;
    uint32_t first_data_block;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint32_t inode_size;
    uint32_t group_count;
    uint32_t gdt_start_block;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint8_t uuid[16];
    uint8_t recovery_required;
    uint8_t reserved[3];
} hios_ext4_volume_t;

typedef struct {
    uint16_t mode;
    uint16_t links_count;
    uint32_t blocks_512;
    uint32_t flags;
    uint32_t generation;
    uint64_t size;
    uint8_t extent_root[60];
} hios_ext4_inode_t;

typedef struct {
    uint32_t inode_number;
    uint16_t links_count;
    uint32_t blocks_512;
    uint32_t first_physical_block;
    uint32_t filesystem_block_size;
    uint64_t file_bytes;
    uint8_t filesystem_uuid[16];
} hios_ext4_journal_inode_info_t;

/*
 * Private read-only view of the validated internal journal inode. The
 * workspace remains caller-owned and must outlive all callback reads.
 */
typedef struct {
    uint32_t magic;
    hios_ext4_volume_t volume;
    hios_ext4_inode_t inode;
    hios_ext4_journal_inode_info_t info;
    void *workspace;
    size_t workspace_bytes;
} hios_ext4_journal_reader_t;

typedef struct {
    uint32_t group_number;
    uint32_t block_bitmap_block;
    uint32_t inode_bitmap_block;
    uint32_t inode_table_block;
    uint32_t blocks_in_group;
    uint32_t inodes_in_group;
    uint32_t free_blocks_count;
    uint32_t free_inodes_count;
    uint32_t used_dirs_count;
} hios_ext4_group_info_t;

typedef struct {
    uint32_t groups_audited;
    uint64_t free_blocks_count;
    uint64_t free_inodes_count;
} hios_ext4_audit_result_t;

typedef struct {
    uint32_t inode;
    uint8_t file_type;
    uint16_t name_length;
    char name[256];
} hios_ext4_dirent_t;

#define HIOS_EXT4_RECOVERY_SNAPSHOT_MAGIC UINT32_C(0x48525331)
#define HIOS_EXT4_RECOVERY_SNAPSHOT_VERSION UINT32_C(1)

/*
 * Summary for a verified, complete read-only recovery snapshot. The entry
 * array paired with this record is trusted only when both are stored in
 * service-private memory that no client can modify. This record is not a
 * cryptographic signature and does not itself enforce memory isolation.
 */
typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t entry_count;
    uint32_t transactions_committed;
    uint32_t journal_blocks_scanned;
    uint32_t last_committed_sequence;
    uint8_t empty;
    uint8_t reserved[3];
    uint8_t filesystem_uuid[16];
    uint8_t journal_uuid[16];
} hios_ext4_recovery_snapshot_t;


/*
 * Read and validate the primary ext4 superblock. This never writes, replays
 * the journal, repairs or mounts the filesystem. The v0 profile is strict.
 */
hios_ext4_status_t hios_ext4_probe(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_probe_result_t *result);

/*
 * Extract the journal binding from a 1024-byte ext4 superblock.
 * This does not mount the volume, read the journal inode or accept external
 * journal devices. UUID bytes are returned verbatim and are not interpreted.
 */
hios_ext4_status_t hios_ext4_journal_binding_parse(
    const void *superblock,
    size_t bytes_available,
    hios_ext4_journal_binding_t *binding);

/*
 * Read the first 1024 bytes of the internal journal through a private
 * inspection context. The complete journal inode logical extent map is
 * validated up to HIOS_EXT4_MAX_JOURNAL_BLOCKS. Ordinary probe/mount and VFS
 * paths still reject HAS_JOURNAL. External journals are not supported.
 * The reader borrows caller workspace and assumes the backing image remains
 * immutable for the reader/scanner lifetime.
 */
hios_ext4_status_t hios_ext4_journal_reader_open(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *superblock_bytes,
    size_t superblock_bytes_available,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_journal_reader_t *reader);

/* Callback-compatible reader for a logical block in the internal journal.
 * The backing image must remain immutable for the reader/scanner lifetime. */
int hios_ext4_journal_reader_read_block(
    void *context,
    uint32_t journal_block,
    void *destination,
    size_t destination_bytes);

/* Recovery-only helpers. They expose validated, partition-relative FS blocks;
 * the caller still needs a separately granted write capability to mutate them. */
hios_ext4_status_t hios_ext4_journal_reader_read_filesystem_block(
    hios_ext4_journal_reader_t *reader,
    uint32_t filesystem_block,
    void *destination,
    size_t destination_bytes);

hios_ext4_status_t hios_ext4_journal_reader_map_journal_block(
    hios_ext4_journal_reader_t *reader,
    uint32_t journal_block,
    uint32_t *filesystem_block_out);

/*
 * Conservative J3 DATA-target policy: accept only in-range ext4 blocks that
 * are allocated in the current home block bitmap. Returns zero on acceptance.
 * A bitmap bit that is still free causes fail-closed rejection; blocks newly
 * allocated but not checkpointed by the home bitmap are not supported yet.
 */
int hios_ext4_journal_reader_validate_data_target(
    void *context,
    uint32_t target_block);

/*
 * Validate a JBD2 candidate manifest against this ext4 volume's destination
 * policy. Targets must lie at or after s_first_data_block and below the
 * filesystem end. All in-range filesystem blocks (including superblock/GDT/
 * bitmap/inode-table metadata) remain possible journal targets, but a target
 * may not alias any data or extent-index block belonging to the journal inode.
 *
 * The plan is sorted temporarily and restored to logical journal order.
 * The backing image must remain immutable throughout this operation.
 */
hios_ext4_status_t hios_ext4_journal_reader_validate_manifest_targets(
    hios_ext4_journal_reader_t *reader,
    const hios_jbd2_superblock_info_t *jbd2,
    hios_jbd2_plan_entry_t *entries,
    uint32_t entry_count);

/*
 * Re-read and parse the JBD2 superblock from the reader's internal journal,
 * then compare a fresh complete DATA/REVOKE scan field-for-field with a
 * caller-supplied candidate. On success, copy verified entries to
 * snapshot_entries and fill the summary.
 *
 * The reader and backing image/provider must remain stable and private for
 * the entire call. scan_workspace must be separate from reader->workspace.
 * The caller must
 * keep snapshot_entries and snapshot in service-private memory inaccessible
 * for client writes before treating them as recovery authorization. This
 * routine performs no replay, write, allocation update or disk mutation.
 * Incomplete tails and scan-budget exhaustion fail closed.
 */
hios_ext4_status_t hios_ext4_journal_reader_build_recovery_snapshot(
    hios_ext4_journal_reader_t *reader,
    uint32_t max_scan_blocks,
    void *scan_workspace,
    size_t scan_workspace_bytes,
    const hios_jbd2_plan_entry_t *candidate_entries,
    uint32_t candidate_entry_count,
    hios_jbd2_plan_entry_t *snapshot_entries,
    uint32_t snapshot_capacity,
    hios_ext4_recovery_snapshot_t *snapshot);

/* Compatibility helper that returns only the validated J0 metadata. */
hios_ext4_status_t hios_ext4_journal_read_superblock(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *superblock_bytes,
    size_t superblock_bytes_available,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_journal_inode_info_t *journal_info);

/*
 * Mount the currently supported ext4 read-only profile and validate inode 2
 * as a directory. Workspace must contain two filesystem blocks.
 */
hios_ext4_status_t hios_ext4_mount(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_volume_t *volume);

/*
 * Mount a clean, journaled ext4 volume read-only. This path is deliberately
 * separate from hios_ext4_mount: it requires a caller-owned recovery reader,
 * an independent scan workspace, a valid JBD2 checksum profile, an empty
 * journal, and no ext4 RECOVER flag. The normal hios_ext4_probe and
 * hios_ext4_mount remain fail-closed for journaled images.
 *
 * Workspace layout: reader_workspace = first 2 filesystem blocks;
 * scan_workspace = next 2 filesystem blocks. journal_superblock_bytes must
 * hold 1024 bytes and must be disjoint from all other objects.
 */
hios_ext4_status_t hios_ext4_mount_clean_journal(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    void *journal_superblock_bytes,
    size_t journal_superblock_bytes_available,
    hios_ext4_journal_reader_t *journal_reader,
    hios_ext4_volume_t *volume);

typedef int (*hios_ext4_write_fs_block_fn)(
    void *context, uint32_t filesystem_block,
    const void *block_bytes, size_t block_size);
typedef int (*hios_ext4_flush_fn)(void *context);

/*
 * Format a completely blank disposable/authorized partition using the HIOS
 * ext4 profile: 1 KiB blocks, 128 inodes per group and an internal JBD2
 * checksum-v2 journal. The journal length is explicit so small RAM-backed
 * runtime volumes can use a proportionally smaller journal; it must be at
 * least 16 blocks and fit the formatter/JBD2 profile. The complete target
 * range is checked for zeroes before the first write. The device object,
 * UUID, workspace and output-count range must be pairwise non-overlapping;
 * overlapping ranges are rejected before the output is cleared or I/O begins.
 * Callbacks receive filesystem-block-relative addresses and must implement
 * full-block writes and durable FLUSH. The ext4 superblock is written last.
 */
hios_ext4_status_t hios_ext4_format_blank_profile(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    const uint8_t filesystem_uuid[16],
    uint32_t journal_blocks,
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    uint64_t *filesystem_block_count_out);

/* Compatibility profile retained for host images and existing callers. */
hios_ext4_status_t hios_ext4_format_blank(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    const uint8_t filesystem_uuid[16],
    hios_ext4_write_fs_block_fn write_fs_block,
    hios_ext4_flush_fn flush,
    void *write_context,
    void *workspace,
    size_t workspace_bytes,
    uint64_t *filesystem_block_count_out);

/* Read-only offline consistency check for a clean, supported ext4 volume. */
hios_ext4_status_t hios_ext4_check_clean(
    const hios_block_device_t *device,
    uint64_t partition_start_lba,
    uint64_t partition_block_count,
    void *workspace,
    size_t workspace_bytes,
    void *journal_superblock_bytes,
    size_t journal_superblock_bytes_available,
    hios_ext4_journal_reader_t *journal_reader,
    hios_ext4_volume_t *volume,
    hios_ext4_audit_result_t *audit_result);


hios_ext4_status_t hios_ext4_inode_read(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_inode_t *inode);

/* Verify one initialized 32-byte block-group descriptor and both bitmaps. */
hios_ext4_status_t hios_ext4_group_audit(
    const hios_ext4_volume_t *volume,
    uint32_t group_number,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_group_info_t *group_info);

/* Audit all groups and reconcile their free counts with the superblock. */
hios_ext4_status_t hios_ext4_audit(
    const hios_ext4_volume_t *volume,
    void *workspace,
    size_t workspace_bytes,
    hios_ext4_audit_result_t *audit_result);

/* Read regular-file bytes through bounded extent-tree traversal. */
hios_ext4_status_t hios_ext4_read(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    uint64_t offset,
    void *destination,
    size_t length,
    size_t *bytes_read,
    void *workspace,
    size_t workspace_bytes);

/* Iterate a classic linear directory. HTree/indexed directories are rejected. */
hios_ext4_status_t hios_ext4_readdir(
    const hios_ext4_volume_t *volume,
    uint32_t directory_inode,
    uint64_t cursor,
    hios_ext4_dirent_t *entry,
    uint64_t *next_cursor,
    void *workspace,
    size_t workspace_bytes);

hios_ext4_status_t hios_ext4_lookup(
    const hios_ext4_volume_t *volume,
    uint32_t directory_inode,
    const char *name,
    size_t name_length,
    uint32_t *inode_number,
    void *workspace,
    size_t workspace_bytes);

/* Resolve one initialized file/directory logical block through a validated
 * extent tree. Workspace must contain two filesystem blocks. A hole is
 * reported with physical_block_out=0 and is_hole_out=1. */
hios_ext4_status_t hios_ext4_inode_map_block(
    const hios_ext4_volume_t *volume,
    uint32_t inode_number,
    uint32_t logical_block,
    void *workspace,
    size_t workspace_bytes,
    uint32_t *physical_block_out,
    int *is_hole_out);

#endif
