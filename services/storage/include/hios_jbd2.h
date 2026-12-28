/* HIOS JBD2 journal superblock inspector. SPDX-License-Identifier: MIT. */
#ifndef HIOS_JBD2_H
#define HIOS_JBD2_H

#include <stddef.h>
#include <stdint.h>

#define HIOS_JBD2_SUPERBLOCK_BYTES 1024u
#define HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET 0x0fcu
#define HIOS_JBD2_MAGIC UINT32_C(0xc03b3998)
#define HIOS_JBD2_SUPERBLOCK_V1 UINT32_C(3)
#define HIOS_JBD2_SUPERBLOCK_V2 UINT32_C(4)

#define HIOS_JBD2_COMPAT_CHECKSUM UINT32_C(0x00000001)
#define HIOS_JBD2_INCOMPAT_REVOKE UINT32_C(0x00000001)
#define HIOS_JBD2_INCOMPAT_64BIT UINT32_C(0x00000002)
#define HIOS_JBD2_INCOMPAT_ASYNC_COMMIT UINT32_C(0x00000004)
#define HIOS_JBD2_INCOMPAT_CSUM_V2 UINT32_C(0x00000008)
#define HIOS_JBD2_INCOMPAT_CSUM_V3 UINT32_C(0x00000010)
#define HIOS_JBD2_INCOMPAT_FAST_COMMIT UINT32_C(0x00000020)
#define HIOS_JBD2_MAX_SCAN_BLOCKS 32768u
#define HIOS_JBD2_MAX_PLAN_ENTRIES 32768u
#define HIOS_JBD2_BLOCK_HEADER_BYTES 12u
#define HIOS_JBD2_DESCRIPTOR_BLOCK UINT32_C(1)
#define HIOS_JBD2_COMMIT_BLOCK UINT32_C(2)
#define HIOS_JBD2_REVOKE_BLOCK UINT32_C(5)

typedef enum {
    HIOS_JBD2_OK = 0,
    HIOS_JBD2_BAD_ARGUMENT = -1,
    HIOS_JBD2_BAD_MAGIC = -2,
    HIOS_JBD2_UNSUPPORTED_VERSION = -3,
    HIOS_JBD2_BAD_GEOMETRY = -4,
    HIOS_JBD2_UUID_MISMATCH = -5,
    HIOS_JBD2_UNSUPPORTED_FEATURE = -6,
    HIOS_JBD2_BAD_CHECKSUM_PROFILE = -7,
    HIOS_JBD2_CHECKSUM_MISMATCH = -8,
    HIOS_JBD2_BAD_RECORD = -9,
    HIOS_JBD2_IO_ERROR = -10,
    HIOS_JBD2_PLAN_TOO_SMALL = -11
} hios_jbd2_status_t;

/*
 * Structural fields from a JBD2 v2 superblock. This result deliberately has
 * no "clean" or "recovered" boolean: s_start == 0 is not proof that the log
 * is clean. Use the separate bounded scanner to inspect active log records.
 */
typedef struct {
    uint32_t block_size;
    uint32_t max_length_blocks;
    uint32_t first_log_block;
    uint32_t sequence;
    uint32_t start_block;
    uint32_t error_code;
    uint32_t feature_compat;
    uint32_t feature_incompat;
    uint32_t feature_ro_compat;
    uint32_t number_of_users;
    uint32_t number_of_fast_commit_blocks;
    uint32_t head_block;
    uint8_t checksum_type;
    uint8_t has_checksum_features;
    uint8_t checksum_verified; /* v2/v3 superblock CRC32C only */
    uint8_t replay_supported;  /* always zero for this structural parser */
    uint8_t uuid[16];
} hios_jbd2_superblock_info_t;

/*
 * Parse a 1024-byte JBD2 v2 superblock already read from a bounded image.
 * journal_file_bytes is the exact size of the internal journal inode.
 * expected_uuid comes from the caller's verified journal-binding policy. This
 * parser does not determine the binding source for internal/external journals.
 *
 * The function validates structure, geometry, supported flag encodings and
 * UUID binding. For CSUM_V2/V3 it verifies the superblock CRC32C at 0xFC
 * across all 1024 bytes with that field zeroed. Legacy checksum-v1 does not
 * use this superblock CRC and remains unverified. It does not validate
 * transaction checksums, scan journal records, infer cleanliness or replay.
 */
hios_jbd2_status_t hios_jbd2_parse_superblock(
    const void *bytes,
    size_t bytes_available,
    uint32_t expected_block_size,
    uint64_t journal_file_bytes,
    const uint8_t expected_uuid[16],
    hios_jbd2_superblock_info_t *result);

/* Initialize a minimal empty internal JBD2 v2 journal superblock with
 * REVOKE + checksum-v2. Returns only after reparsing the generated record. */
hios_jbd2_status_t hios_jbd2_initialize_empty_superblock(
    void *bytes,
    size_t bytes_available,
    uint32_t block_size,
    uint32_t journal_length_blocks,
    const uint8_t uuid[16],
    uint32_t sequence,
    hios_jbd2_superblock_info_t *result);


/*
 * Prepare a verified JBD2 v2 superblock for the EMPTY state after the caller
 * has replayed every committed DATA entry and durably flushed all home blocks.
 * The helper updates s_sequence, s_start, s_head and the v2/v3 CRC32C.
 * It performs no I/O and does not itself authorize replay or checkpointing.
 */
hios_jbd2_status_t hios_jbd2_mark_empty_after_replay(
    void *bytes,
    size_t bytes_available,
    uint32_t expected_block_size,
    uint64_t journal_file_bytes,
    const uint8_t expected_uuid[16],
    uint32_t next_sequence,
    hios_jbd2_superblock_info_t *updated);


/*
 * The scanner's read callback receives a logical JBD2 journal-file block
 * number (block zero is the JBD2 superblock). It must fill exactly one
 * journal block and return zero on success. No write callback exists.
 */
typedef int (*hios_jbd2_read_block_fn)(
    void *context,
    uint32_t journal_block,
    void *destination,
    size_t destination_bytes);

/* Returns zero only if a DATA destination is accepted by the caller policy. */
typedef int (*hios_jbd2_validate_data_target_fn)(
    void *context,
    uint32_t target_block);

typedef enum {
    HIOS_JBD2_PLAN_DATA = 1,
    HIOS_JBD2_PLAN_REVOKE = 2
} hios_jbd2_plan_kind_t;

typedef enum {
    HIOS_JBD2_PLAN_DISPOSITION_ACTIVE = 0,
    HIOS_JBD2_PLAN_DISPOSITION_REVOKED = 1
} hios_jbd2_plan_disposition_t;

typedef struct {
    uint32_t sequence;
    uint32_t target_block;
    uint32_t journal_block;
    uint32_t tag_flags;
    uint8_t kind;
    uint8_t disposition; /* DATA only: superseded by a committed revoke */
    uint8_t reserved[2];
} hios_jbd2_plan_entry_t;

typedef struct {
    const hios_jbd2_superblock_info_t *superblock;
    uint32_t filesystem_block_count;
    uint32_t max_scan_blocks;
    void *context;
    hios_jbd2_read_block_fn read_block;
    hios_jbd2_validate_data_target_fn validate_data_target;
    void *workspace;
    size_t workspace_bytes;
    hios_jbd2_plan_entry_t *plan_entries; /* optional caller-owned output */
    uint32_t plan_capacity;
} hios_jbd2_scan_request_t;

typedef struct {
    uint32_t transactions_committed;
    uint32_t journal_blocks_scanned;
    uint32_t descriptor_blocks;
    uint32_t data_blocks;
    uint32_t revoke_blocks;
    uint32_t revoked_blocks;
    uint32_t last_committed_sequence;
    uint32_t plan_entry_count; /* committed entries only */
    uint8_t plan_available;
    uint8_t plan_complete; /* false if an incomplete tail or scan cap was seen */
    uint8_t empty;
    uint8_t reached_end;
    uint8_t incomplete_tail;
    uint8_t scan_limit_reached;
} hios_jbd2_scan_result_t;

/*
 * Read-only integrity scan of a bounded JBD2 ring. The first supported
 * profile requires REVOKE plus checksum-v2 or checksum-v3, and rejects
 * 64-bit tags, async commit, fast commit and legacy checksum-v1. The caller
 * supplies two block-sized workspace buffers (record + data payload).
 *
 * Complete transactions are counted only after a valid commit block. An
 * uncommitted tail is reported explicitly. If plan_entries is supplied,
 * committed DATA and REVOKE operations are emitted in log order into the
 * caller-owned bounded array. A second bounded pass applies JBD2 revoke
 * semantics: DATA at or before the latest committed revoke for the same
 * target is marked REVOKED; later DATA remains ACTIVE. For a manifest request,
 * validate_data_target is mandatory and is called for each DATA tag. Entries
 * belonging to an incomplete tail are discarded. This is a read-only
 * candidate manifest, not permission to replay: idempotence and full metadata
 * destination policy still require later recovery gates. No write callback exists.
 */
hios_jbd2_status_t hios_jbd2_scan_log(
    const hios_jbd2_scan_request_t *request,
    hios_jbd2_scan_result_t *result);

#endif
