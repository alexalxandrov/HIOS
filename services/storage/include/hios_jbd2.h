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

typedef enum {
    HIOS_JBD2_OK = 0,
    HIOS_JBD2_BAD_ARGUMENT = -1,
    HIOS_JBD2_BAD_MAGIC = -2,
    HIOS_JBD2_UNSUPPORTED_VERSION = -3,
    HIOS_JBD2_BAD_GEOMETRY = -4,
    HIOS_JBD2_UUID_MISMATCH = -5,
    HIOS_JBD2_UNSUPPORTED_FEATURE = -6,
    HIOS_JBD2_BAD_CHECKSUM_PROFILE = -7,
    HIOS_JBD2_CHECKSUM_MISMATCH = -8
} hios_jbd2_status_t;

/*
 * Structural fields from a JBD2 v2 superblock. This result deliberately has
 * no "clean" or "recovered" boolean: s_start == 0 is not proof that the log
 * is clean. No transaction scan, checksum verification or replay is done.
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

#endif
