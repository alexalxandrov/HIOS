/* HIOS JBD2 journal superblock inspector. SPDX-License-Identifier: MIT. */
#include "hios_jbd2.h"

#include <string.h>

#define JBD2_KNOWN_COMPAT HIOS_JBD2_COMPAT_CHECKSUM
#define JBD2_KNOWN_INCOMPAT \
    (HIOS_JBD2_INCOMPAT_REVOKE | HIOS_JBD2_INCOMPAT_64BIT | \
     HIOS_JBD2_INCOMPAT_ASYNC_COMMIT | HIOS_JBD2_INCOMPAT_CSUM_V2 | \
     HIOS_JBD2_INCOMPAT_CSUM_V3 | HIOS_JBD2_INCOMPAT_FAST_COMMIT)

static uint32_t read_be32(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24) |
           ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) |
           (uint32_t)bytes[3];
}

static int is_supported_block_size(uint32_t block_size)
{
    return block_size >= 1024u && block_size <= 4096u &&
           (block_size & (block_size - 1u)) == 0u;
}

static uint32_t crc32c_update(uint32_t crc, const uint8_t *bytes, size_t length)
{
    for (size_t i = 0u; i < length; ++i) {
        crc ^= bytes[i];
        for (uint32_t bit = 0u; bit < 8u; ++bit) {
            const uint32_t mask = 0u - (crc & 1u);
            crc = (crc >> 1u) ^ (UINT32_C(0x82f63b78) & mask);
        }
    }
    return crc;
}

/*
 * JBD2 stores the checksum in big-endian form at 0xFC. Linux computes CRC32C
 * with an initial ~0 over the complete 1024-byte journal_superblock_t after
 * temporarily zeroing this field. Avoid modifying the caller's read buffer.
 */
static uint32_t jbd2_superblock_crc32c(const uint8_t *raw)
{
    static const uint8_t zero_checksum[4] = {0u, 0u, 0u, 0u};
    uint32_t crc = UINT32_MAX;
    crc = crc32c_update(crc, raw, HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET);
    crc = crc32c_update(crc, zero_checksum, sizeof(zero_checksum));
    crc = crc32c_update(
        crc,
        raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET + sizeof(zero_checksum),
        HIOS_JBD2_SUPERBLOCK_BYTES -
            HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET - sizeof(zero_checksum));
    return crc;
}

hios_jbd2_status_t hios_jbd2_parse_superblock(
    const void *bytes,
    size_t bytes_available,
    uint32_t expected_block_size,
    uint64_t journal_file_bytes,
    const uint8_t expected_uuid[16],
    hios_jbd2_superblock_info_t *result)
{
    if (result == NULL) return HIOS_JBD2_BAD_ARGUMENT;
    memset(result, 0, sizeof(*result));

    if (bytes == NULL || expected_uuid == NULL ||
        bytes_available < HIOS_JBD2_SUPERBLOCK_BYTES ||
        !is_supported_block_size(expected_block_size) ||
        journal_file_bytes == 0u)
        return HIOS_JBD2_BAD_ARGUMENT;

    const uint8_t *raw = bytes;
    if (read_be32(raw + 0x00u) != HIOS_JBD2_MAGIC)
        return HIOS_JBD2_BAD_MAGIC;
    if (read_be32(raw + 0x04u) != HIOS_JBD2_SUPERBLOCK_V2)
        return HIOS_JBD2_UNSUPPORTED_VERSION;

    hios_jbd2_superblock_info_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.block_size = read_be32(raw + 0x0cu);
    candidate.max_length_blocks = read_be32(raw + 0x10u);
    candidate.first_log_block = read_be32(raw + 0x14u);
    candidate.sequence = read_be32(raw + 0x18u);
    candidate.start_block = read_be32(raw + 0x1cu);
    candidate.error_code = read_be32(raw + 0x20u);
    candidate.feature_compat = read_be32(raw + 0x24u);
    candidate.feature_incompat = read_be32(raw + 0x28u);
    candidate.feature_ro_compat = read_be32(raw + 0x2cu);
    memcpy(candidate.uuid, raw + 0x30u, sizeof(candidate.uuid));
    candidate.number_of_users = read_be32(raw + 0x40u);
    candidate.checksum_type = raw[0x50u];
    candidate.number_of_fast_commit_blocks = read_be32(raw + 0x54u);
    candidate.head_block = read_be32(raw + 0x58u);

    if (candidate.block_size != expected_block_size ||
        !is_supported_block_size(candidate.block_size) ||
        candidate.max_length_blocks <= 1u ||
        candidate.first_log_block == 0u ||
        candidate.first_log_block >= candidate.max_length_blocks ||
        candidate.start_block >= candidate.max_length_blocks ||
        (candidate.start_block != 0u &&
         candidate.start_block < candidate.first_log_block) ||
        (candidate.start_block == 0u &&
         candidate.head_block >= candidate.max_length_blocks) ||
        candidate.number_of_users != 1u ||
        (uint64_t)candidate.max_length_blocks * candidate.block_size >
            journal_file_bytes)
        return HIOS_JBD2_BAD_GEOMETRY;

    if ((candidate.feature_compat & ~JBD2_KNOWN_COMPAT) != 0u ||
        (candidate.feature_incompat & ~JBD2_KNOWN_INCOMPAT) != 0u ||
        candidate.feature_ro_compat != 0u)
        return HIOS_JBD2_UNSUPPORTED_FEATURE;

    const uint32_t checksum_formats =
        candidate.feature_incompat &
        (HIOS_JBD2_INCOMPAT_CSUM_V2 | HIOS_JBD2_INCOMPAT_CSUM_V3);
    if (checksum_formats ==
        (HIOS_JBD2_INCOMPAT_CSUM_V2 | HIOS_JBD2_INCOMPAT_CSUM_V3))
        return HIOS_JBD2_BAD_CHECKSUM_PROFILE;

    const int legacy_checksum =
        (candidate.feature_compat & HIOS_JBD2_COMPAT_CHECKSUM) != 0u;
    const int checksum_v2_or_v3 = checksum_formats != 0u;
    if (legacy_checksum && checksum_v2_or_v3)
        return HIOS_JBD2_BAD_CHECKSUM_PROFILE;

    if (legacy_checksum || checksum_v2_or_v3) {
        if (checksum_v2_or_v3) {
            if (candidate.checksum_type != 4u)
                return HIOS_JBD2_BAD_CHECKSUM_PROFILE;
        } else if (candidate.checksum_type != 1u &&
                   candidate.checksum_type != 4u) {
            return HIOS_JBD2_BAD_CHECKSUM_PROFILE;
        }
        candidate.has_checksum_features = 1u;
    } else if (candidate.checksum_type != 0u) {
        return HIOS_JBD2_BAD_CHECKSUM_PROFILE;
    }

    if ((candidate.feature_incompat & HIOS_JBD2_INCOMPAT_FAST_COMMIT) == 0u &&
        candidate.number_of_fast_commit_blocks != 0u)
        return HIOS_JBD2_BAD_GEOMETRY;
    if (candidate.number_of_fast_commit_blocks >=
        candidate.max_length_blocks)
        return HIOS_JBD2_BAD_GEOMETRY;

    if (memcmp(candidate.uuid, expected_uuid, sizeof(candidate.uuid)) != 0)
        return HIOS_JBD2_UUID_MISMATCH;

    candidate.checksum_verified = 0u;
    if (checksum_v2_or_v3) {
        const uint32_t stored_checksum =
            read_be32(raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET);
        const uint32_t computed_checksum = jbd2_superblock_crc32c(raw);
        if (stored_checksum != computed_checksum)
            return HIOS_JBD2_CHECKSUM_MISMATCH;
        candidate.checksum_verified = 1u;
    }
    /* Transaction checksums and replay remain explicitly unsupported. */
    candidate.replay_supported = 0u;
    *result = candidate;
    return HIOS_JBD2_OK;
}
