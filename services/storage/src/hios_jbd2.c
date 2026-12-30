/* HIOS JBD2 superblock inspector and read-only log scanner. SPDX-License-Identifier: MIT. */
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

static void write_be32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)(value >> 24);
    bytes[1] = (uint8_t)(value >> 16);
    bytes[2] = (uint8_t)(value >> 8);
    bytes[3] = (uint8_t)value;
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

hios_jbd2_status_t hios_jbd2_mark_empty_after_replay(
    void *bytes,
    size_t bytes_available,
    uint32_t expected_block_size,
    uint64_t journal_file_bytes,
    const uint8_t expected_uuid[16],
    uint32_t next_sequence,
    hios_jbd2_superblock_info_t *updated)
{
    if (bytes == NULL || expected_uuid == NULL || updated == NULL ||
        next_sequence == 0u ||
        bytes_available < HIOS_JBD2_SUPERBLOCK_BYTES)
        return HIOS_JBD2_BAD_ARGUMENT;

    hios_jbd2_superblock_info_t current;
    hios_jbd2_status_t status = hios_jbd2_parse_superblock(
        bytes, bytes_available, expected_block_size, journal_file_bytes,
        expected_uuid, &current);
    if (status != HIOS_JBD2_OK) return status;

    const uint32_t checksum_mask =
        HIOS_JBD2_INCOMPAT_CSUM_V2 | HIOS_JBD2_INCOMPAT_CSUM_V3;
    if ((current.feature_incompat & HIOS_JBD2_INCOMPAT_REVOKE) == 0u ||
        (current.feature_incompat & checksum_mask) == 0u ||
        current.checksum_verified == 0u ||
        current.error_code != 0u)
        return HIOS_JBD2_BAD_CHECKSUM_PROFILE;

    uint8_t *raw = bytes;
    write_be32(raw + 0x18u, next_sequence);           /* s_sequence */
    write_be32(raw + 0x1cu, 0u);                     /* s_start */
    write_be32(raw + 0x58u, current.first_log_block);/* empty-log head */

    write_be32(raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET, 0u);
    write_be32(raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
               jbd2_superblock_crc32c(raw));

    status = hios_jbd2_parse_superblock(
        raw, bytes_available, expected_block_size, journal_file_bytes,
        expected_uuid, updated);
    if (status != HIOS_JBD2_OK ||
        updated->start_block != 0u ||
        updated->sequence != next_sequence ||
        updated->head_block != updated->first_log_block) {
        memset(updated, 0, sizeof(*updated));
        return status == HIOS_JBD2_OK
            ? HIOS_JBD2_BAD_RECORD : status;
    }
    return HIOS_JBD2_OK;
}

hios_jbd2_status_t hios_jbd2_initialize_empty_superblock(
    void *bytes,
    size_t bytes_available,
    uint32_t block_size,
    uint32_t journal_length_blocks,
    const uint8_t uuid[16],
    uint32_t sequence,
    hios_jbd2_superblock_info_t *result)
{
    if (bytes == NULL || uuid == NULL || result == NULL ||
        bytes_available < HIOS_JBD2_SUPERBLOCK_BYTES ||
        !is_supported_block_size(block_size) ||
        journal_length_blocks < 8u ||
        journal_length_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS ||
        sequence == 0u)
        return HIOS_JBD2_BAD_ARGUMENT;

    uint8_t *raw = bytes;
    memset(raw, 0, HIOS_JBD2_SUPERBLOCK_BYTES);
    write_be32(raw + 0x00u, HIOS_JBD2_MAGIC);
    write_be32(raw + 0x04u, HIOS_JBD2_SUPERBLOCK_V2);
    write_be32(raw + 0x0cu, block_size);
    write_be32(raw + 0x10u, journal_length_blocks);
    write_be32(raw + 0x14u, 1u); /* first log block follows the superblock */
    write_be32(raw + 0x18u, sequence);
    write_be32(raw + 0x1cu, 0u); /* empty log */
    write_be32(raw + 0x20u, 0u); /* no journal error */
    write_be32(raw + 0x28u,
        HIOS_JBD2_INCOMPAT_REVOKE | HIOS_JBD2_INCOMPAT_CSUM_V2);
    memcpy(raw + 0x30u, uuid, 16u);
    write_be32(raw + 0x40u, 1u); /* one internal journal user */
    raw[0x50u] = 4u; /* CRC32C */
    write_be32(raw + 0x58u, 1u); /* empty-log head */
    write_be32(raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET, 0u);
    write_be32(raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
               jbd2_superblock_crc32c(raw));

    return hios_jbd2_parse_superblock(
        raw, HIOS_JBD2_SUPERBLOCK_BYTES, block_size,
        (uint64_t)journal_length_blocks * block_size, uuid, result);
}

#define JBD2_TAG_FLAG_ESCAPE UINT32_C(0x00000001)
#define JBD2_TAG_FLAG_SAME_UUID UINT32_C(0x00000002)
#define JBD2_TAG_FLAG_DELETED UINT32_C(0x00000004)
#define JBD2_TAG_FLAG_LAST UINT32_C(0x00000008)
#define JBD2_TAG_FLAGS_ALLOWED UINT32_C(0x0000000f)
#define JBD2_COMMIT_CHECKSUM_OFFSET UINT32_C(0x10)
#define JBD2_REVOKE_HEADER_BYTES UINT32_C(16)

static uint16_t read_be16(const uint8_t *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8) | (uint16_t)bytes[1]);
}

static uint32_t jbd2_crc32c_zero_word(
    uint32_t seed,
    const uint8_t *bytes,
    uint32_t length,
    uint32_t zero_offset)
{
    static const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    uint32_t crc;
    if (zero_offset > length || length - zero_offset < sizeof(zeros))
        return 0u;
    crc = crc32c_update(seed, bytes, zero_offset);
    crc = crc32c_update(crc, zeros, sizeof(zeros));
    return crc32c_update(
        crc, bytes + zero_offset + sizeof(zeros),
        length - zero_offset - (uint32_t)sizeof(zeros));
}

static uint32_t jbd2_crc32c_seed(const uint8_t uuid[16])
{
    return crc32c_update(UINT32_MAX, uuid, 16u);
}

static uint32_t jbd2_ring_next(
    const hios_jbd2_superblock_info_t *superblock,
    uint32_t journal_block)
{
    ++journal_block;
    if (journal_block >= superblock->max_length_blocks)
        journal_block = superblock->first_log_block;
    return journal_block;
}

/* Returns 0 on read, 1 when the explicit scan budget is exhausted. */
static int jbd2_scan_read_block(
    const hios_jbd2_scan_request_t *request,
    uint32_t journal_block,
    uint8_t *destination,
    uint32_t *blocks_scanned)
{
    const hios_jbd2_superblock_info_t *superblock = request->superblock;
    if (*blocks_scanned >= request->max_scan_blocks)
        return 1;
    if (journal_block < superblock->first_log_block ||
        journal_block >= superblock->max_length_blocks)
        return HIOS_JBD2_BAD_RECORD;
    if (request->read_block(request->context, journal_block, destination,
                            superblock->block_size) != 0)
        return HIOS_JBD2_IO_ERROR;
    ++*blocks_scanned;
    return 0;
}

static hios_jbd2_status_t jbd2_validate_scan_profile(
    const hios_jbd2_superblock_info_t *superblock)
{
    const uint32_t checksum_mask =
        HIOS_JBD2_INCOMPAT_CSUM_V2 | HIOS_JBD2_INCOMPAT_CSUM_V3;
    const uint32_t checksum_features =
        superblock->feature_incompat & checksum_mask;
    const uint32_t expected_incompat =
        HIOS_JBD2_INCOMPAT_REVOKE | checksum_features;

    if (superblock->feature_compat != 0u ||
        superblock->feature_ro_compat != 0u ||
        checksum_features == 0u ||
        checksum_features == checksum_mask ||
        superblock->feature_incompat != expected_incompat ||
        superblock->checksum_verified == 0u ||
        superblock->has_checksum_features == 0u ||
        superblock->checksum_type != 4u ||
        superblock->number_of_users != 1u ||
        superblock->number_of_fast_commit_blocks != 0u ||
        superblock->error_code != 0u)
        return HIOS_JBD2_UNSUPPORTED_FEATURE;
    return HIOS_JBD2_OK;
}


static hios_jbd2_status_t jbd2_plan_append(
    const hios_jbd2_scan_request_t *request,
    uint32_t sequence,
    uint32_t target_block,
    uint32_t journal_block,
    uint32_t tag_flags,
    hios_jbd2_plan_kind_t kind,
    uint32_t *plan_count)
{
    if (request->plan_entries == NULL) return HIOS_JBD2_OK;
    if (*plan_count >= request->plan_capacity)
        return HIOS_JBD2_PLAN_TOO_SMALL;

    hios_jbd2_plan_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.sequence = sequence;
    entry.target_block = target_block;
    entry.journal_block = journal_block;
    entry.tag_flags = tag_flags;
    entry.kind = (uint8_t)kind;
    request->plan_entries[*plan_count] = entry;
    ++(*plan_count);
    return HIOS_JBD2_OK;
}

static hios_jbd2_status_t jbd2_scan_descriptor(
    const hios_jbd2_scan_request_t *request,
    uint32_t sequence,
    uint32_t *next_block,
    uint32_t *blocks_scanned,
    uint8_t *descriptor_bytes,
    uint8_t *data_bytes,
    uint32_t *plan_count,
    uint32_t *data_blocks)
{
    const hios_jbd2_superblock_info_t *superblock = request->superblock;
    const uint32_t block_size = superblock->block_size;
    const uint32_t checksum_seed = jbd2_crc32c_seed(superblock->uuid);
    const uint32_t descriptor_tail = block_size - 4u;
    const int checksum_v3 =
        (superblock->feature_incompat & HIOS_JBD2_INCOMPAT_CSUM_V3) != 0u;
    const uint32_t tag_bytes = checksum_v3 ? 12u : 8u;
    uint32_t offset = HIOS_JBD2_BLOCK_HEADER_BYTES;
    uint32_t data_count = 0u;
    int first_tag = 1;
    int found_last_tag = 0;

    const uint32_t provided_descriptor_checksum =
        read_be32(descriptor_bytes + descriptor_tail);
    const uint32_t calculated_descriptor_checksum =
        jbd2_crc32c_zero_word(checksum_seed, descriptor_bytes, block_size,
                              descriptor_tail);
    if (provided_descriptor_checksum != calculated_descriptor_checksum)
        return HIOS_JBD2_CHECKSUM_MISMATCH;

    while (offset <= descriptor_tail &&
           tag_bytes <= descriptor_tail - offset) {
        const uint8_t *tag = descriptor_bytes + offset;
        const uint32_t target_block = read_be32(tag);
        const uint32_t flags = checksum_v3
            ? read_be32(tag + 4u)
            : (uint32_t)read_be16(tag + 6u);
        const uint32_t data_checksum = checksum_v3
            ? read_be32(tag + 8u)
            : (uint32_t)read_be16(tag + 4u);

        if ((flags & ~JBD2_TAG_FLAGS_ALLOWED) != 0u ||
            (flags & JBD2_TAG_FLAG_DELETED) != 0u ||
            target_block >= request->filesystem_block_count)
            return HIOS_JBD2_BAD_RECORD;
        if (first_tag && (flags & JBD2_TAG_FLAG_SAME_UUID) != 0u)
            return HIOS_JBD2_BAD_RECORD;
        if (request->validate_data_target != NULL &&
            request->validate_data_target(request->context, target_block) != 0)
            return HIOS_JBD2_BAD_RECORD;

        offset += tag_bytes;
        if ((flags & JBD2_TAG_FLAG_SAME_UUID) == 0u) {
            if (offset > descriptor_tail || descriptor_tail - offset < 16u)
                return HIOS_JBD2_BAD_RECORD;
            if (memcmp(descriptor_bytes + offset, superblock->uuid, 16u) != 0)
                return HIOS_JBD2_UUID_MISMATCH;
            offset += 16u;
        }

        const uint32_t data_journal_block = *next_block;
        const int read_status = jbd2_scan_read_block(
            request, data_journal_block, data_bytes, blocks_scanned);
        if (read_status == 1)
            return (hios_jbd2_status_t)1;
        if (read_status < 0)
            return (hios_jbd2_status_t)read_status;

        uint8_t sequence_bytes[4] = {
            (uint8_t)(sequence >> 24),
            (uint8_t)(sequence >> 16),
            (uint8_t)(sequence >> 8),
            (uint8_t)sequence
        };
        uint32_t calculated_data_checksum =
            crc32c_update(checksum_seed, sequence_bytes,
                          sizeof(sequence_bytes));
        calculated_data_checksum =
            crc32c_update(calculated_data_checksum, data_bytes, block_size);
        if (checksum_v3) {
            if (data_checksum != calculated_data_checksum)
                return HIOS_JBD2_CHECKSUM_MISMATCH;
        } else if (data_checksum != (calculated_data_checksum & UINT32_C(0xffff))) {
            return HIOS_JBD2_CHECKSUM_MISMATCH;
        }

        hios_jbd2_status_t plan_status = jbd2_plan_append(
            request, sequence, target_block, data_journal_block, flags,
            HIOS_JBD2_PLAN_DATA, plan_count);
        if (plan_status != HIOS_JBD2_OK) return plan_status;

        ++data_count;
        *next_block = jbd2_ring_next(superblock, *next_block);
        if ((flags & JBD2_TAG_FLAG_LAST) != 0u) {
            found_last_tag = 1;
            break;
        }
        first_tag = 0;
    }

    if (!found_last_tag || data_count == 0u)
        return HIOS_JBD2_BAD_RECORD;
    *data_blocks = data_count;
    return HIOS_JBD2_OK;
}

static hios_jbd2_status_t jbd2_scan_revoke(
    const hios_jbd2_scan_request_t *request,
    const uint8_t *block,
    uint32_t journal_record_block,
    uint32_t sequence,
    uint32_t *plan_count,
    uint32_t *revoked_count)
{
    const hios_jbd2_superblock_info_t *superblock = request->superblock;
    const uint32_t block_size = superblock->block_size;
    const uint32_t checksum_seed = jbd2_crc32c_seed(superblock->uuid);
    const uint32_t tail_offset = block_size - 4u;
    const uint32_t used_bytes = read_be32(block + 12u);
    if (read_be32(block + tail_offset) !=
        jbd2_crc32c_zero_word(checksum_seed, block, block_size, tail_offset))
        return HIOS_JBD2_CHECKSUM_MISMATCH;
    if (used_bytes < JBD2_REVOKE_HEADER_BYTES ||
        used_bytes > tail_offset ||
        ((used_bytes - JBD2_REVOKE_HEADER_BYTES) % 4u) != 0u)
        return HIOS_JBD2_BAD_RECORD;

    const uint32_t count =
        (used_bytes - JBD2_REVOKE_HEADER_BYTES) / 4u;
    for (uint32_t index = 0u; index < count; ++index) {
        const uint32_t revoked_block =
            read_be32(block + JBD2_REVOKE_HEADER_BYTES + index * 4u);
        if (revoked_block >= request->filesystem_block_count)
            return HIOS_JBD2_BAD_RECORD;
        hios_jbd2_status_t plan_status = jbd2_plan_append(
            request, sequence, revoked_block, journal_record_block, 0u,
            HIOS_JBD2_PLAN_REVOKE, plan_count);
        if (plan_status != HIOS_JBD2_OK) return plan_status;
    }
    *revoked_count = count;
    return HIOS_JBD2_OK;
}

static hios_jbd2_status_t jbd2_scan_commit(
    const hios_jbd2_superblock_info_t *superblock,
    const uint8_t *block)
{
    const uint32_t checksum_seed = jbd2_crc32c_seed(superblock->uuid);
    if (block[12u] != 0u || block[13u] != 0u)
        return HIOS_JBD2_BAD_RECORD;
    if (read_be32(block + JBD2_COMMIT_CHECKSUM_OFFSET) !=
        jbd2_crc32c_zero_word(checksum_seed, block,
                              superblock->block_size,
                              JBD2_COMMIT_CHECKSUM_OFFSET))
        return HIOS_JBD2_CHECKSUM_MISMATCH;
    return HIOS_JBD2_OK;
}


static int jbd2_sequence_after(uint32_t left, uint32_t right)
{
    const uint32_t difference = left - right;
    return difference != 0u && difference < UINT32_C(0x80000000);
}

static uint32_t jbd2_plan_ring_distance(
    const hios_jbd2_superblock_info_t *superblock,
    uint32_t journal_block)
{
    const uint32_t capacity =
        superblock->max_length_blocks - superblock->first_log_block;
    if (journal_block >= superblock->start_block)
        return journal_block - superblock->start_block;
    return capacity - (superblock->start_block - journal_block);
}

/* mode 0: target/sequence order; mode 1: committed journal order. */
static int jbd2_plan_entry_less(
    const hios_jbd2_plan_entry_t *left,
    const hios_jbd2_plan_entry_t *right,
    const hios_jbd2_superblock_info_t *superblock,
    int mode)
{
    if (mode == 0) {
        if (left->target_block != right->target_block)
            return left->target_block < right->target_block;
        if (left->sequence != right->sequence)
            return jbd2_sequence_after(right->sequence, left->sequence);
        if (left->kind != right->kind)
            return left->kind < right->kind;
        return left->journal_block < right->journal_block;
    }

    if (left->sequence != right->sequence)
        return jbd2_sequence_after(right->sequence, left->sequence);
    return jbd2_plan_ring_distance(superblock, left->journal_block) <
           jbd2_plan_ring_distance(superblock, right->journal_block);
}

static void jbd2_plan_swap(
    hios_jbd2_plan_entry_t *left,
    hios_jbd2_plan_entry_t *right)
{
    const hios_jbd2_plan_entry_t temporary = *left;
    *left = *right;
    *right = temporary;
}

static void jbd2_plan_sift_down(
    hios_jbd2_plan_entry_t *entries,
    size_t root,
    size_t count,
    const hios_jbd2_superblock_info_t *superblock,
    int mode)
{
    for (;;) {
        const size_t left_child = root * 2u + 1u;
        if (left_child >= count) return;
        size_t larger = left_child;
        const size_t right_child = left_child + 1u;
        if (right_child < count &&
            jbd2_plan_entry_less(&entries[larger], &entries[right_child],
                                 superblock, mode))
            larger = right_child;
        if (!jbd2_plan_entry_less(&entries[root], &entries[larger],
                                  superblock, mode))
            return;
        jbd2_plan_swap(&entries[root], &entries[larger]);
        root = larger;
    }
}

static void jbd2_plan_heapsort(
    hios_jbd2_plan_entry_t *entries,
    uint32_t count,
    const hios_jbd2_superblock_info_t *superblock,
    int mode)
{
    if (count < 2u) return;
    for (size_t start = (size_t)count / 2u; start > 0u; --start)
        jbd2_plan_sift_down(entries, start - 1u, count, superblock, mode);
    for (size_t end = count; end > 1u; --end) {
        jbd2_plan_swap(&entries[0], &entries[end - 1u]);
        jbd2_plan_sift_down(entries, 0u, end - 1u, superblock, mode);
    }
}

static void jbd2_plan_apply_revokes(
    hios_jbd2_plan_entry_t *entries,
    uint32_t count,
    const hios_jbd2_superblock_info_t *superblock)
{
    if (count == 0u) return;

    /*
     * JBD2 recovery first collects revokes, then tests each DATA tag against
     * the latest revoke sequence for that target. A revoke at TID R suppresses
     * DATA at TID R and all earlier TIDs; DATA at a later TID is replayable.
     */
    jbd2_plan_heapsort(entries, count, superblock, 0);
    uint32_t group_start = 0u;
    while (group_start < count) {
        uint32_t group_end = group_start + 1u;
        while (group_end < count &&
               entries[group_end].target_block ==
                   entries[group_start].target_block)
            ++group_end;

        int has_revoke = 0;
        uint32_t latest_revoke_sequence = 0u;
        for (uint32_t index = group_start; index < group_end; ++index) {
            if (entries[index].kind != HIOS_JBD2_PLAN_REVOKE)
                continue;
            if (has_revoke == 0 ||
                jbd2_sequence_after(entries[index].sequence,
                                    latest_revoke_sequence)) {
                latest_revoke_sequence = entries[index].sequence;
                has_revoke = 1;
            }
        }

        if (has_revoke != 0) {
            for (uint32_t index = group_start; index < group_end; ++index) {
                if (entries[index].kind == HIOS_JBD2_PLAN_DATA &&
                    (entries[index].sequence == latest_revoke_sequence ||
                     !jbd2_sequence_after(entries[index].sequence,
                                          latest_revoke_sequence))) {
                    entries[index].disposition =
                        HIOS_JBD2_PLAN_DISPOSITION_REVOKED;
                }
            }
        }
        group_start = group_end;
    }

    /* Restore stable logical chronology: TID first, then ring position. */
    jbd2_plan_heapsort(entries, count, superblock, 1);
}

static hios_jbd2_status_t jbd2_scan_log_impl(
    const hios_jbd2_scan_request_t *request,
    hios_jbd2_scan_result_t *result)
{
    if (result == NULL) return HIOS_JBD2_BAD_ARGUMENT;
    memset(result, 0, sizeof(*result));
    if (request == NULL || request->superblock == NULL ||
        request->read_block == NULL || request->workspace == NULL ||
        request->filesystem_block_count == 0u ||
        request->max_scan_blocks == 0u ||
        request->max_scan_blocks > HIOS_JBD2_MAX_SCAN_BLOCKS ||
        ((request->plan_entries == NULL) != (request->plan_capacity == 0u)) ||
        (request->plan_entries != NULL &&
         request->validate_data_target == NULL) ||
        request->plan_capacity > HIOS_JBD2_MAX_PLAN_ENTRIES)
        return HIOS_JBD2_BAD_ARGUMENT;

    const hios_jbd2_superblock_info_t *superblock = request->superblock;
    const uint32_t block_size = superblock->block_size;
    if (!is_supported_block_size(block_size) ||
        request->workspace_bytes < (size_t)block_size * 2u ||
        superblock->first_log_block == 0u ||
        superblock->first_log_block >= superblock->max_length_blocks ||
        superblock->max_length_blocks <= superblock->first_log_block)
        return HIOS_JBD2_BAD_ARGUMENT;

    const uint32_t ring_capacity =
        superblock->max_length_blocks - superblock->first_log_block;
    if (request->max_scan_blocks > ring_capacity)
        return HIOS_JBD2_BAD_ARGUMENT;

    hios_jbd2_status_t status = jbd2_validate_scan_profile(superblock);
    if (status != HIOS_JBD2_OK) return status;

    hios_jbd2_scan_result_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    if (superblock->start_block == 0u) {
        candidate.empty = 1u;
        candidate.reached_end = 1u;
        candidate.plan_available = (uint8_t)(request->plan_entries != NULL);
        candidate.plan_complete = candidate.plan_available;
        *result = candidate;
        return HIOS_JBD2_OK;
    }
    if (superblock->start_block < superblock->first_log_block ||
        superblock->start_block >= superblock->max_length_blocks)
        return HIOS_JBD2_BAD_RECORD;

    uint8_t *record_bytes = request->workspace;
    uint8_t *data_bytes = record_bytes + block_size;
    uint32_t next_block = superblock->start_block;
    uint32_t expected_sequence = superblock->sequence;
    uint32_t pending_descriptor_blocks = 0u;
    uint32_t pending_data_blocks = 0u;
    uint32_t pending_revoke_blocks = 0u;
    uint32_t pending_revoked_blocks = 0u;
    uint32_t pending_plan_entries = 0u;
    uint32_t committed_plan_entries = 0u;
    int pending_transaction = 0;
    int saw_valid_header = 0;

    for (;;) {
        const int read_status = jbd2_scan_read_block(
            request, next_block, record_bytes,
            &candidate.journal_blocks_scanned);
        if (read_status == 1) {
            candidate.scan_limit_reached = 1u;
            if (pending_transaction) candidate.incomplete_tail = 1u;
            break;
        }
        if (read_status < 0)
            return (hios_jbd2_status_t)read_status;

        const uint32_t magic = read_be32(record_bytes);
        const uint32_t block_type = read_be32(record_bytes + 4u);
        const uint32_t sequence = read_be32(record_bytes + 8u);
        if (magic != HIOS_JBD2_MAGIC || sequence != expected_sequence) {
            if (!saw_valid_header)
                return HIOS_JBD2_BAD_RECORD;
            if (pending_transaction) candidate.incomplete_tail = 1u;
            else candidate.reached_end = 1u;
            break;
        }
        saw_valid_header = 1;
        pending_transaction = 1;
        const uint32_t current_record_block = next_block;
        next_block = jbd2_ring_next(superblock, next_block);

        if (block_type == HIOS_JBD2_DESCRIPTOR_BLOCK) {
            uint32_t data_count = 0u;
            status = jbd2_scan_descriptor(
                request, sequence, &next_block,
                &candidate.journal_blocks_scanned,
                record_bytes, data_bytes, &pending_plan_entries,
                &data_count);
            if ((int)status == 1) {
                candidate.scan_limit_reached = 1u;
                candidate.incomplete_tail = 1u;
                break;
            }
            if (status != HIOS_JBD2_OK)
                return status;
            ++pending_descriptor_blocks;
            pending_data_blocks += data_count;
        } else if (block_type == HIOS_JBD2_REVOKE_BLOCK) {
            uint32_t revoked_count = 0u;
            status = jbd2_scan_revoke(
                request, record_bytes, current_record_block, sequence,
                &pending_plan_entries, &revoked_count);
            if (status != HIOS_JBD2_OK) return status;
            ++pending_revoke_blocks;
            pending_revoked_blocks += revoked_count;
        } else if (block_type == HIOS_JBD2_COMMIT_BLOCK) {
            if (pending_descriptor_blocks == 0u &&
                pending_revoke_blocks == 0u)
                return HIOS_JBD2_BAD_RECORD;
            status = jbd2_scan_commit(superblock, record_bytes);
            if (status != HIOS_JBD2_OK) return status;

            ++candidate.transactions_committed;
            candidate.descriptor_blocks += pending_descriptor_blocks;
            candidate.data_blocks += pending_data_blocks;
            candidate.revoke_blocks += pending_revoke_blocks;
            candidate.revoked_blocks += pending_revoked_blocks;
            candidate.last_committed_sequence = sequence;
            committed_plan_entries = pending_plan_entries;
            ++expected_sequence;
            pending_descriptor_blocks = 0u;
            pending_data_blocks = 0u;
            pending_revoke_blocks = 0u;
            pending_revoked_blocks = 0u;
            pending_transaction = 0;
        } else {
            return HIOS_JBD2_BAD_RECORD;
        }
    }

    if (pending_plan_entries > committed_plan_entries &&
        request->plan_entries != NULL) {
        memset(request->plan_entries + committed_plan_entries, 0,
               (size_t)(pending_plan_entries - committed_plan_entries) *
                   sizeof(request->plan_entries[0]));
    }
    if (request->plan_entries != NULL)
        jbd2_plan_apply_revokes(request->plan_entries,
                                committed_plan_entries, superblock);
    candidate.plan_available = (uint8_t)(request->plan_entries != NULL);
    candidate.plan_entry_count = committed_plan_entries;
    candidate.plan_complete = (uint8_t)(
        candidate.plan_available != 0u &&
        candidate.reached_end != 0u &&
        candidate.incomplete_tail == 0u &&
        candidate.scan_limit_reached == 0u);
    *result = candidate;
    return HIOS_JBD2_OK;
}

static int jbd2_ranges_overlap(
    const void *left_pointer,
    size_t left_bytes,
    const void *right_pointer,
    size_t right_bytes)
{
    const uintptr_t left = (uintptr_t)left_pointer;
    const uintptr_t right = (uintptr_t)right_pointer;
    if (left_bytes > UINTPTR_MAX - left ||
        right_bytes > UINTPTR_MAX - right)
        return 1;
    return left < right + right_bytes && right < left + left_bytes;
}

hios_jbd2_status_t hios_jbd2_scan_log(
    const hios_jbd2_scan_request_t *request,
    hios_jbd2_scan_result_t *result)
{
    if (result == NULL) return HIOS_JBD2_BAD_ARGUMENT;
    if (request != NULL &&
        (jbd2_ranges_overlap(result, sizeof(*result),
                             request, sizeof(*request)) ||
         (request->workspace != NULL &&
          jbd2_ranges_overlap(result, sizeof(*result),
                              request->workspace,
                              request->workspace_bytes)) ||
         (request->superblock != NULL &&
          jbd2_ranges_overlap(result, sizeof(*result),
                              request->superblock,
                              sizeof(*request->superblock)))))
        return HIOS_JBD2_BAD_ARGUMENT;

    if (request != NULL && request->plan_entries != NULL) {
        if (request->plan_capacity == 0u ||
            request->plan_capacity > HIOS_JBD2_MAX_PLAN_ENTRIES) {
            memset(result, 0, sizeof(*result));
            return HIOS_JBD2_BAD_ARGUMENT;
        }
        const size_t plan_bytes =
            (size_t)request->plan_capacity *
            sizeof(request->plan_entries[0]);
        if (jbd2_ranges_overlap(request->plan_entries, plan_bytes,
                                result, sizeof(*result)))
            return HIOS_JBD2_BAD_ARGUMENT;
    }

    memset(result, 0, sizeof(*result));
    if (request != NULL && request->plan_entries != NULL) {
        const size_t plan_bytes =
            (size_t)request->plan_capacity *
            sizeof(request->plan_entries[0]);
        if (jbd2_ranges_overlap(request->plan_entries, plan_bytes,
                                request, sizeof(*request)) ||
            (request->workspace != NULL &&
             jbd2_ranges_overlap(request->plan_entries, plan_bytes,
                                 request->workspace,
                                 request->workspace_bytes)) ||
            (request->superblock != NULL &&
             jbd2_ranges_overlap(request->plan_entries, plan_bytes,
                                 request->superblock,
                                 sizeof(*request->superblock))))
            return HIOS_JBD2_BAD_ARGUMENT;

        memset(request->plan_entries, 0, plan_bytes);
    }

    hios_jbd2_status_t status = jbd2_scan_log_impl(request, result);
    if (status != HIOS_JBD2_OK) {
        if (request != NULL && request->plan_entries != NULL) {
            memset(request->plan_entries, 0,
                   (size_t)request->plan_capacity *
                       sizeof(request->plan_entries[0]));
        }
        memset(result, 0, sizeof(*result));
    }
    return status;
}


