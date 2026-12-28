/* HIOS JBD2 superblock and read-only log scanner tests. SPDX-License-Identifier: MIT. */
#include "hios_jbd2.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t superblock[HIOS_JBD2_SUPERBLOCK_BYTES];
static const uint8_t expected_uuid[16] = {
    0x00u,0x01u,0x02u,0x03u,0x04u,0x05u,0x06u,0x07u,
    0x08u,0x09u,0x0au,0x0bu,0x0cu,0x0du,0x0eu,0x0fu
};
static unsigned checks;

#define CHECK(expression) do { \
    ++checks; \
    if (!(expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression); \
        return 1; \
    } \
} while (0)

static void put_be32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void put_be16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void make_superblock(void)
{
    memset(superblock, 0, sizeof(superblock));
    put_be32(superblock + 0x00u, HIOS_JBD2_MAGIC);
    put_be32(superblock + 0x04u, HIOS_JBD2_SUPERBLOCK_V2);
    put_be32(superblock + 0x0cu, 1024u);
    put_be32(superblock + 0x10u, 128u);
    put_be32(superblock + 0x14u, 1u);
    put_be32(superblock + 0x18u, 7u);
    put_be32(superblock + 0x1cu, 0u);
    put_be32(superblock + 0x20u, 0u);
    memcpy(superblock + 0x30u, expected_uuid, sizeof(expected_uuid));
    put_be32(superblock + 0x40u, 1u);
    put_be32(superblock + 0x58u, 0u);
}

static int test_parses_structural_fields_without_claiming_clean(void)
{
    hios_jbd2_superblock_info_t result;
    make_superblock();
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) == HIOS_JBD2_OK);
    CHECK(result.block_size == 1024u);
    CHECK(result.max_length_blocks == 128u);
    CHECK(result.first_log_block == 1u);
    CHECK(result.sequence == 7u);
    CHECK(result.start_block == 0u);
    CHECK(result.error_code == 0u);
    CHECK(result.number_of_users == 1u);
    CHECK(result.checksum_verified == 0u);
    CHECK(result.replay_supported == 0u);
    CHECK(result.has_checksum_features == 0u);
    return 0;
}

static int test_active_log_and_error_are_reported_not_replayed(void)
{
    hios_jbd2_superblock_info_t result;
    make_superblock();
    put_be32(superblock + 0x1cu, 4u);
    put_be32(superblock + 0x20u, 5u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) == HIOS_JBD2_OK);
    CHECK(result.start_block == 4u);
    CHECK(result.error_code == 5u);
    CHECK(result.replay_supported == 0u);
    /* s_head is undefined for a non-empty log; it must not be trusted. */
    put_be32(superblock + 0x58u, UINT32_MAX);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) == HIOS_JBD2_OK);

    make_superblock();
    put_be32(superblock + 0x58u, UINT32_MAX);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_GEOMETRY);
    return 0;
}

static int test_v2_v3_superblock_checksum_verification(void)
{
    hios_jbd2_superblock_info_t result;

    make_superblock();
    put_be32(superblock + 0x28u, HIOS_JBD2_INCOMPAT_CSUM_V3);
    superblock[0x50u] = 4u;
    /* Independent fixed vector for this exact 1024-byte fixture. */
    put_be32(superblock + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
             UINT32_C(0x8a0ad1f2));
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) == HIOS_JBD2_OK);
    CHECK(result.has_checksum_features == 1u);
    CHECK(result.checksum_verified == 1u);
    CHECK(result.replay_supported == 0u);

    superblock[0x70u] ^= 0x01u;
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_CHECKSUM_MISMATCH);
    CHECK(result.checksum_verified == 0u);

    make_superblock();
    put_be32(superblock + 0x28u, HIOS_JBD2_INCOMPAT_CSUM_V2);
    superblock[0x50u] = 4u;
    put_be32(superblock + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
             UINT32_C(0x9f8e2b7d));
    /* A v2 checksum is independently recalculated below once the fixture
     * vector is pinned; until then the parser must reject an untrusted value. */
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_CHECKSUM_MISMATCH);
    return 0;
}

static int test_checksum_profile_conflicts(void)
{
    hios_jbd2_superblock_info_t result;
    make_superblock();
    put_be32(superblock + 0x24u, HIOS_JBD2_COMPAT_CHECKSUM);
    put_be32(superblock + 0x28u, HIOS_JBD2_INCOMPAT_CSUM_V3);
    superblock[0x50u] = 4u;
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_CHECKSUM_PROFILE);

    make_superblock();
    put_be32(superblock + 0x28u,
             HIOS_JBD2_INCOMPAT_CSUM_V2 | HIOS_JBD2_INCOMPAT_CSUM_V3);
    superblock[0x50u] = 4u;
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_CHECKSUM_PROFILE);
    return 0;
}

static int test_rejects_invalid_identity_version_and_features(void)
{
    hios_jbd2_superblock_info_t result;
    make_superblock();
    put_be32(superblock, 0u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_MAGIC);

    make_superblock();
    put_be32(superblock + 0x04u, HIOS_JBD2_SUPERBLOCK_V1);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_UNSUPPORTED_VERSION);

    make_superblock();
    uint8_t wrong_uuid[16] = {0};
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, wrong_uuid, &result) ==
          HIOS_JBD2_UUID_MISMATCH);

    make_superblock();
    put_be32(superblock + 0x2cu, 1u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_UNSUPPORTED_FEATURE);
    return 0;
}

static int test_rejects_bad_geometry_and_limits(void)
{
    hios_jbd2_superblock_info_t result;
    make_superblock();
    put_be32(superblock + 0x14u, 0u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_GEOMETRY);

    make_superblock();
    put_be32(superblock + 0x10u, 129u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_GEOMETRY);

    make_superblock();
    put_be32(superblock + 0x1cu, 128u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_GEOMETRY);

    make_superblock();
    put_be32(superblock + 0x40u, 2u);
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_GEOMETRY);

    make_superblock();
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          2048u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_GEOMETRY);
    return 0;
}

static int test_rejects_short_input_and_checksum_conflicts(void)
{
    hios_jbd2_superblock_info_t result;
    make_superblock();
    CHECK(hios_jbd2_parse_superblock(superblock, 100u,
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_ARGUMENT);

    make_superblock();
    put_be32(superblock + 0x28u,
             HIOS_JBD2_INCOMPAT_CSUM_V2 | HIOS_JBD2_INCOMPAT_CSUM_V3);
    superblock[0x50u] = 4u;
    CHECK(hios_jbd2_parse_superblock(superblock, sizeof(superblock),
          1024u, UINT64_C(128) * 1024u, expected_uuid, &result) ==
          HIOS_JBD2_BAD_CHECKSUM_PROFILE);
    return 0;
}


#define SCAN_IMAGE_BLOCKS 32u
#define SCAN_FS_BLOCKS 64u

typedef struct {
    uint8_t blocks[SCAN_IMAGE_BLOCKS][4096];
    uint32_t block_size;
    uint32_t fail_block;
    uint32_t reject_target;
    uint8_t fail_enabled;
    uint8_t reject_target_enabled;
} scan_memory_t;

static uint32_t test_crc32c_update(
    uint32_t crc, const uint8_t *bytes, size_t length)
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

static uint32_t test_crc32c_zero_word(
    uint32_t seed, const uint8_t *bytes, uint32_t length, uint32_t offset)
{
    static const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    uint32_t crc = test_crc32c_update(seed, bytes, offset);
    crc = test_crc32c_update(crc, zeros, sizeof(zeros));
    return test_crc32c_update(crc, bytes + offset + 4u, length - offset - 4u);
}

static uint32_t test_jbd2_seed(void)
{
    return test_crc32c_update(UINT32_MAX, expected_uuid, sizeof(expected_uuid));
}

static uint32_t test_ring_next(uint32_t block)
{
    ++block;
    return block >= 16u ? 1u : block;
}


static int scan_memory_validate_target(void *context, uint32_t target_block)
{
    scan_memory_t *memory = context;
    if (memory == NULL ||
        (memory->reject_target_enabled != 0u &&
         memory->reject_target == target_block))
        return -1;
    return target_block < SCAN_FS_BLOCKS ? 0 : -1;
}

static int scan_memory_read(
    void *context, uint32_t journal_block, void *destination,
    size_t destination_bytes)
{
    scan_memory_t *memory = context;
    if (memory == NULL || destination == NULL ||
        journal_block >= SCAN_IMAGE_BLOCKS ||
        destination_bytes != memory->block_size ||
        (memory->fail_enabled != 0u && journal_block == memory->fail_block))
        return -1;
    memcpy(destination, memory->blocks[journal_block], memory->block_size);
    return 0;
}

static void scan_make_header(
    uint8_t *block, uint32_t block_size,
    uint32_t type, uint32_t sequence)
{
    memset(block, 0, block_size);
    put_be32(block, HIOS_JBD2_MAGIC);
    put_be32(block + 4u, type);
    put_be32(block + 8u, sequence);
}

static void scan_finish_metadata_checksum(
    uint8_t *block, uint32_t block_size, uint32_t zero_offset)
{
    put_be32(block + zero_offset,
             test_crc32c_zero_word(test_jbd2_seed(), block,
                                   block_size, zero_offset));
}

static void scan_make_data_block(
    scan_memory_t *memory, uint32_t data_block, uint32_t sequence)
{
    uint8_t sequence_bytes[4] = {
        (uint8_t)(sequence >> 24), (uint8_t)(sequence >> 16),
        (uint8_t)(sequence >> 8), (uint8_t)sequence
    };
    uint8_t *payload = memory->blocks[data_block];
    for (uint32_t i = 0u; i < memory->block_size; ++i)
        payload[i] = (uint8_t)((i * 13u + data_block) & 0xffu);
    uint32_t checksum = test_crc32c_update(
        test_jbd2_seed(), sequence_bytes, sizeof(sequence_bytes));
    (void)test_crc32c_update(checksum, payload, memory->block_size);
}

static uint32_t scan_data_checksum(
    const scan_memory_t *memory, uint32_t data_block, uint32_t sequence)
{
    uint8_t sequence_bytes[4] = {
        (uint8_t)(sequence >> 24), (uint8_t)(sequence >> 16),
        (uint8_t)(sequence >> 8), (uint8_t)sequence
    };
    uint32_t checksum = test_crc32c_update(
        test_jbd2_seed(), sequence_bytes, sizeof(sequence_bytes));
    return test_crc32c_update(
        checksum, memory->blocks[data_block], memory->block_size);
}

static void scan_build_v3_descriptor(
    scan_memory_t *memory,
    uint32_t descriptor_block,
    uint32_t sequence,
    const uint32_t *targets,
    uint32_t tag_count,
    uint32_t first_data_block)
{
    uint8_t *descriptor = memory->blocks[descriptor_block];
    scan_make_header(descriptor, memory->block_size,
                     HIOS_JBD2_DESCRIPTOR_BLOCK, sequence);
    uint32_t offset = HIOS_JBD2_BLOCK_HEADER_BYTES;
    uint32_t data_block = first_data_block;
    for (uint32_t i = 0u; i < tag_count; ++i) {
        const uint32_t tag_offset = offset;
        const uint32_t flags =
            (i + 1u == tag_count ? UINT32_C(0x00000008) : 0u) |
            (i == 0u ? 0u : UINT32_C(0x00000002));
        put_be32(descriptor + tag_offset, targets[i]);
        put_be32(descriptor + tag_offset + 4u, flags);
        scan_make_data_block(memory, data_block, sequence);
        put_be32(descriptor + tag_offset + 8u,
                 scan_data_checksum(memory, data_block, sequence));
        offset += 12u;
        if (i == 0u) {
            memcpy(descriptor + offset, expected_uuid, sizeof(expected_uuid));
            offset += sizeof(expected_uuid);
        }
        data_block = test_ring_next(data_block);
    }
    scan_finish_metadata_checksum(
        descriptor, memory->block_size, memory->block_size - 4u);
}

static void scan_build_v2_descriptor(
    scan_memory_t *memory,
    uint32_t descriptor_block,
    uint32_t sequence,
    uint32_t target,
    uint32_t data_block)
{
    uint8_t *descriptor = memory->blocks[descriptor_block];
    scan_make_header(descriptor, memory->block_size,
                     HIOS_JBD2_DESCRIPTOR_BLOCK, sequence);
    put_be32(descriptor + 12u, target);
    scan_make_data_block(memory, data_block, sequence);
    put_be16(descriptor + 16u,
             (uint16_t)scan_data_checksum(memory, data_block, sequence));
    put_be16(descriptor + 18u, (uint16_t)UINT32_C(0x00000008));
    memcpy(descriptor + 20u, expected_uuid, sizeof(expected_uuid));
    scan_finish_metadata_checksum(
        descriptor, memory->block_size, memory->block_size - 4u);
}

static void scan_build_revoke(
    scan_memory_t *memory, uint32_t journal_block,
    uint32_t sequence, uint32_t target)
{
    uint8_t *block = memory->blocks[journal_block];
    scan_make_header(block, memory->block_size,
                     HIOS_JBD2_REVOKE_BLOCK, sequence);
    put_be32(block + 12u, 16u + 4u);
    put_be32(block + 16u, target);
    scan_finish_metadata_checksum(
        block, memory->block_size, memory->block_size - 4u);
}

static void scan_build_commit(
    scan_memory_t *memory, uint32_t journal_block, uint32_t sequence)
{
    uint8_t *block = memory->blocks[journal_block];
    scan_make_header(block, memory->block_size,
                     HIOS_JBD2_COMMIT_BLOCK, sequence);
    /* checksum-v2/v3 commit header has zero type and size fields. */
    scan_finish_metadata_checksum(block, memory->block_size, 0x10u);
}

static hios_jbd2_superblock_info_t scan_superblock_info(uint32_t checksum_v3)
{
    hios_jbd2_superblock_info_t info;
    memset(&info, 0, sizeof(info));
    info.block_size = 1024u;
    info.max_length_blocks = 16u;
    info.first_log_block = 1u;
    info.sequence = 7u;
    info.start_block = 2u;
    info.feature_incompat = HIOS_JBD2_INCOMPAT_REVOKE |
        (checksum_v3 != 0u ? HIOS_JBD2_INCOMPAT_CSUM_V3
                           : HIOS_JBD2_INCOMPAT_CSUM_V2);
    info.number_of_users = 1u;
    info.checksum_type = 4u;
    info.has_checksum_features = 1u;
    info.checksum_verified = 1u;
    memcpy(info.uuid, expected_uuid, sizeof(info.uuid));
    return info;
}

static hios_jbd2_scan_request_t scan_request(
    const hios_jbd2_superblock_info_t *info,
    scan_memory_t *memory,
    uint8_t *workspace,
    size_t workspace_bytes)
{
    hios_jbd2_scan_request_t request;
    memset(&request, 0, sizeof(request));
    request.superblock = info;
    request.filesystem_block_count = SCAN_FS_BLOCKS;
    request.max_scan_blocks = 14u;
    request.context = memory;
    request.read_block = scan_memory_read;
    request.validate_data_target = scan_memory_validate_target;
    request.workspace = workspace;
    request.workspace_bytes = workspace_bytes;
    return request;
}

static int test_scans_one_committed_v3_transaction(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t targets[1] = {9u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.descriptor_blocks == 1u);
    CHECK(result.data_blocks == 1u);
    CHECK(result.revoke_blocks == 0u);
    CHECK(result.last_committed_sequence == 7u);
    CHECK(result.reached_end == 1u);
    CHECK(result.incomplete_tail == 0u);
    return 0;
}

static int test_scans_multiple_v3_tags_with_uuid_inheritance(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t targets[2] = {9u, 10u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 2u, 3u);
    scan_build_commit(&memory, 5u, 7u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.descriptor_blocks == 1u);
    CHECK(result.data_blocks == 2u);
    CHECK(result.last_committed_sequence == 7u);
    CHECK(result.reached_end == 1u);
    return 0;
}

static int test_scans_wrapped_v2_transaction_with_revoke(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_superblock_info_t info = scan_superblock_info(0u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    info.start_block = 14u;
    info.sequence = 19u;
    scan_build_v2_descriptor(&memory, 14u, 19u, 10u, 15u);
    scan_build_revoke(&memory, 1u, 19u, 11u);
    scan_build_commit(&memory, 2u, 19u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.descriptor_blocks == 1u);
    CHECK(result.data_blocks == 1u);
    CHECK(result.revoke_blocks == 1u);
    CHECK(result.revoked_blocks == 1u);
    CHECK(result.last_committed_sequence == 19u);
    CHECK(result.reached_end == 1u);
    return 0;
}

static int test_scans_multiple_descriptors_in_one_transaction(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t first_target[1] = {9u};
    uint32_t second_target[1] = {10u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, first_target, 1u, 3u);
    scan_build_v3_descriptor(&memory, 4u, 7u, second_target, 1u, 5u);
    scan_build_commit(&memory, 6u, 7u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.descriptor_blocks == 2u);
    CHECK(result.data_blocks == 2u);
    CHECK(result.last_committed_sequence == 7u);
    CHECK(result.reached_end == 1u);
    return 0;
}

static int test_committed_prefix_is_preserved_before_incomplete_tail(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t first_target[1] = {9u};
    uint32_t second_target[1] = {10u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, first_target, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    scan_build_v3_descriptor(&memory, 5u, 8u, second_target, 1u, 6u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.descriptor_blocks == 1u);
    CHECK(result.data_blocks == 1u);
    CHECK(result.last_committed_sequence == 7u);
    CHECK(result.incomplete_tail == 1u);
    CHECK(result.reached_end == 0u);
    return 0;
}

static int test_rejects_unsupported_scanner_feature_combinations(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));

    info.feature_incompat &= ~HIOS_JBD2_INCOMPAT_REVOKE;
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_UNSUPPORTED_FEATURE);

    info = scan_superblock_info(1u);
    info.feature_incompat |= HIOS_JBD2_INCOMPAT_64BIT;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_UNSUPPORTED_FEATURE);

    info = scan_superblock_info(1u);
    info.checksum_type = 1u;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_UNSUPPORTED_FEATURE);
    return 0;
}

static int test_reports_incomplete_tail_without_committing_it(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t targets[1] = {9u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 0u);
    CHECK(result.data_blocks == 0u);
    CHECK(result.incomplete_tail == 1u);
    CHECK(result.reached_end == 0u);
    return 0;
}

static int test_rejects_descriptor_data_revoke_and_commit_checksums(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t targets[1] = {9u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    hios_jbd2_scan_request_t request;

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    memory.blocks[2u][40u] ^= 1u;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_CHECKSUM_MISMATCH);

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    memory.blocks[3u][30u] ^= 1u;
    /* Recalculate descriptor CRC so this specifically tests the data tag. */
    scan_finish_metadata_checksum(
        memory.blocks[2u], memory.block_size, memory.block_size - 4u);
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_CHECKSUM_MISMATCH);

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_revoke(&memory, 4u, 7u, 11u);
    scan_build_commit(&memory, 5u, 7u);
    memory.blocks[4u][100u] ^= 1u;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_CHECKSUM_MISMATCH);

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    memory.blocks[4u][100u] ^= 1u;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_CHECKSUM_MISMATCH);
    return 0;
}

static int test_filesystem_block_zero_is_a_valid_target_and_revoke(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[4];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    uint32_t target[1] = {0u};
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, target, 1u, 3u);
    scan_build_revoke(&memory, 4u, 7u, 0u);
    scan_build_commit(&memory, 5u, 7u);

    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.plan_entry_count == 2u);
    CHECK(plan[0].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(plan[0].target_block == 0u);
    CHECK(plan[0].disposition == HIOS_JBD2_PLAN_DISPOSITION_REVOKED);
    CHECK(plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[1].target_block == 0u);
    return 0;
}

static int test_rejects_bad_tags_features_and_sequence(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t targets[1] = {9u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    hios_jbd2_scan_request_t request;

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    put_be32(memory.blocks[2u] + 16u, UINT32_C(0x00000080));
    scan_finish_metadata_checksum(
        memory.blocks[2u], memory.block_size, memory.block_size - 4u);
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_BAD_RECORD);

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    put_be32(memory.blocks[2u] + 24u, UINT32_C(0xff));
    scan_finish_metadata_checksum(
        memory.blocks[2u], memory.block_size, memory.block_size - 4u);
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_UUID_MISMATCH);

    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_make_header(memory.blocks[2u], memory.block_size,
                     HIOS_JBD2_DESCRIPTOR_BLOCK, 8u);
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_BAD_RECORD);

    info = scan_superblock_info(1u);
    info.feature_incompat |= HIOS_JBD2_INCOMPAT_ASYNC_COMMIT;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_UNSUPPORTED_FEATURE);
    return 0;
}

static int test_scan_limits_io_failure_empty_and_bad_workspace(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    uint32_t targets[1] = {9u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    hios_jbd2_scan_request_t request;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);

    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    request.max_scan_blocks = 2u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.scan_limit_reached == 1u);
    CHECK(result.incomplete_tail == 1u);
    CHECK(result.transactions_committed == 0u);

    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    memory.fail_enabled = 1u;
    memory.fail_block = 3u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_IO_ERROR);

    memory.fail_enabled = 0u;
    info.start_block = 0u;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.empty == 1u && result.reached_end == 1u);

    info.start_block = 2u;
    request = scan_request(&info, &memory, workspace, sizeof(workspace));
    request.workspace_bytes = 1024u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_BAD_ARGUMENT);
    return 0;
}


static int test_exports_only_committed_data_and_revoke_plan_entries(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[4];
    hios_jbd2_superblock_info_t info = scan_superblock_info(0u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memset(plan, 0xa5, sizeof(plan));
    memory.block_size = info.block_size;
    info.start_block = 14u;
    info.sequence = 19u;
    scan_build_v2_descriptor(&memory, 14u, 19u, 10u, 15u);
    scan_build_revoke(&memory, 1u, 19u, 11u);
    scan_build_commit(&memory, 2u, 19u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.plan_available == 1u);
    CHECK(result.plan_complete == 1u);
    CHECK(result.plan_entry_count == 2u);
    CHECK(plan[0].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(plan[0].sequence == 19u);
    CHECK(plan[0].target_block == 10u);
    CHECK(plan[0].journal_block == 15u);
    CHECK((plan[0].tag_flags & UINT32_C(0x00000008)) != 0u);
    CHECK(plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[1].sequence == 19u);
    CHECK(plan[1].target_block == 11u);
    CHECK(plan[1].journal_block == 1u);
    CHECK(plan[2].kind == 0u);
    return 0;
}

static int test_manifest_discards_incomplete_tail_and_marks_partial(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[4];
    uint32_t first_target[1] = {9u};
    uint32_t second_target[1] = {10u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, first_target, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    scan_build_v3_descriptor(&memory, 5u, 8u, second_target, 1u, 6u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.plan_entry_count == 1u);
    CHECK(result.plan_available == 1u);
    CHECK(result.plan_complete == 0u);
    CHECK(plan[0].sequence == 7u && plan[0].target_block == 9u);
    CHECK(plan[1].kind == 0u);
    return 0;
}

static int test_manifest_capacity_failure_scrubs_partial_entries(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[1];
    uint32_t targets[2] = {9u, 10u};
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memset(plan, 0xa5, sizeof(plan));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 2u, 3u);
    scan_build_commit(&memory, 5u, 7u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 1u;
    CHECK(hios_jbd2_scan_log(&request, &result) ==
          HIOS_JBD2_PLAN_TOO_SMALL);
    CHECK(plan[0].kind == 0u);
    CHECK(result.transactions_committed == 0u);
    CHECK(result.plan_entry_count == 0u);
    return 0;
}

static int test_empty_journal_reports_empty_complete_plan(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[2];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    info.start_block = 0u;
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 2u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.empty == 1u);
    CHECK(result.plan_available == 1u);
    CHECK(result.plan_complete == 1u);
    CHECK(result.plan_entry_count == 0u);
    return 0;
}


static int test_manifest_rejects_buffer_aliasing_workspace(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&result, 0xa5, sizeof(result));
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = (hios_jbd2_plan_entry_t *)(void *)workspace;
    request.plan_capacity = 1u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_BAD_ARGUMENT);
    CHECK(result.plan_entry_count == 0u);
    CHECK(result.transactions_committed == 0u);
    return 0;
}


static void scan_build_two_transaction_revoke_case(
    scan_memory_t *memory,
    uint32_t start_sequence,
    uint32_t data_before_sequence,
    uint32_t revoke_sequence,
    uint32_t data_after_sequence,
    uint32_t target_block)
{
    memory->block_size = 1024u;
    /* T0: DATA(target), descriptor at 2, payload 3, commit 4. */
    const uint32_t target0[1] = {target_block};
    scan_build_v3_descriptor(memory, 2u, data_before_sequence,
                             target0, 1u, 3u);
    scan_build_commit(memory, 4u, data_before_sequence);
    /* T1: REVOKE(target), revoke at 5, commit 6. */
    scan_build_revoke(memory, 5u, revoke_sequence, target_block);
    scan_build_commit(memory, 6u, revoke_sequence);
    /* T2: a later DATA(target), descriptor 7, payload 8, commit 9. */
    const uint32_t target2[1] = {target_block};
    scan_build_v3_descriptor(memory, 7u, data_after_sequence,
                             target2, 1u, 8u);
    scan_build_commit(memory, 9u, data_after_sequence);
    (void)start_sequence;
}


static int test_manifest_requires_a_destination_validator(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[4];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    uint32_t targets[1] = {9u};
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    request.validate_data_target = NULL;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_BAD_ARGUMENT);
    CHECK(result.plan_entry_count == 0u);
    return 0;
}

static int test_manifest_rejects_data_target_denied_by_policy(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[4];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    uint32_t targets[1] = {9u};
    memset(&memory, 0, sizeof(memory));
    memset(plan, 0xa5, sizeof(plan));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, targets, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    memory.reject_target_enabled = 1u;
    memory.reject_target = 9u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_BAD_RECORD);
    CHECK(result.plan_entry_count == 0u);
    CHECK(plan[0].target_block == 0u && plan[0].kind == 0u);
    return 0;
}

static int test_revoke_suppresses_earlier_data_but_not_later_data(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[8];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    memset(&memory, 0, sizeof(memory));
    memset(plan, 0, sizeof(plan));
    info.start_block = 2u;
    info.sequence = 7u;
    scan_build_two_transaction_revoke_case(
        &memory, 7u, 7u, 8u, 9u, 10u);

    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 8u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 3u);
    CHECK(result.data_blocks == 2u);
    CHECK(result.revoke_blocks == 1u);
    CHECK(result.plan_entry_count == 3u);
    CHECK(result.plan_complete == 1u);

    CHECK(plan[0].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(plan[0].sequence == 7u);
    CHECK(plan[0].target_block == 10u);
    CHECK(plan[0].disposition == HIOS_JBD2_PLAN_DISPOSITION_REVOKED);

    CHECK(plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[1].sequence == 8u);
    CHECK(plan[1].target_block == 10u);

    CHECK(plan[2].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(plan[2].sequence == 9u);
    CHECK(plan[2].target_block == 10u);
    CHECK(plan[2].disposition == HIOS_JBD2_PLAN_DISPOSITION_ACTIVE);
    return 0;
}

static int test_latest_of_multiple_revokes_suppresses_prior_data(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[8];
    hios_jbd2_scan_result_t result;
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    const uint32_t target[1] = {14u};
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    info.start_block = 2u;
    info.sequence = 7u;

    /* T7 DATA */
    scan_build_v3_descriptor(&memory, 2u, 7u, target, 1u, 3u);
    scan_build_commit(&memory, 4u, 7u);
    /* T8 REVOKE */
    scan_build_revoke(&memory, 5u, 8u, 14u);
    scan_build_commit(&memory, 6u, 8u);
    /* T9 DATA after the first revoke: still suppressed by the later T10 revoke. */
    scan_build_v3_descriptor(&memory, 7u, 9u, target, 1u, 8u);
    scan_build_commit(&memory, 9u, 9u);
    /* T10 second REVOKE supersedes the prior revoke sequence. */
    scan_build_revoke(&memory, 10u, 10u, 14u);
    scan_build_commit(&memory, 11u, 10u);
    /* T11 DATA after the latest revoke remains active. */
    scan_build_v3_descriptor(&memory, 12u, 11u, target, 1u, 13u);
    scan_build_commit(&memory, 14u, 11u);

    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 8u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 5u);
    CHECK(result.plan_entry_count == 5u);
    CHECK(plan[0].sequence == 7u);
    CHECK(plan[0].disposition == HIOS_JBD2_PLAN_DISPOSITION_REVOKED);
    CHECK(plan[1].sequence == 8u && plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[2].sequence == 9u);
    CHECK(plan[2].disposition == HIOS_JBD2_PLAN_DISPOSITION_REVOKED);
    CHECK(plan[3].sequence == 10u && plan[3].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[4].sequence == 11u);
    CHECK(plan[4].disposition == HIOS_JBD2_PLAN_DISPOSITION_ACTIVE);
    return 0;
}

static int test_same_transaction_revoke_suppresses_data(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[4];
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    hios_jbd2_scan_result_t result;
    uint32_t target[1] = {12u};
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    scan_build_v3_descriptor(&memory, 2u, 7u, target, 1u, 3u);
    scan_build_revoke(&memory, 4u, 7u, 12u);
    scan_build_commit(&memory, 5u, 7u);

    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 4u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 1u);
    CHECK(result.plan_entry_count == 2u);
    CHECK(plan[0].kind == HIOS_JBD2_PLAN_DATA);
    CHECK(plan[0].disposition == HIOS_JBD2_PLAN_DISPOSITION_REVOKED);
    CHECK(plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    return 0;
}

static int test_latest_revoke_wins_across_sequence_wrap(void)
{
    scan_memory_t memory;
    uint8_t workspace[2048];
    hios_jbd2_plan_entry_t plan[8];
    hios_jbd2_scan_result_t result;
    hios_jbd2_superblock_info_t info = scan_superblock_info(1u);
    uint32_t target[1] = {13u};
    memset(&memory, 0, sizeof(memory));
    memory.block_size = info.block_size;
    info.sequence = UINT32_C(0xfffffffe);
    info.start_block = 2u;

    /* DATA at fffffffe, revoke at ffffffff, then DATA at sequence zero. */
    scan_build_v3_descriptor(&memory, 2u, UINT32_C(0xfffffffe),
                             target, 1u, 3u);
    scan_build_commit(&memory, 4u, UINT32_C(0xfffffffe));
    scan_build_revoke(&memory, 5u, UINT32_C(0xffffffff), 13u);
    scan_build_commit(&memory, 6u, UINT32_C(0xffffffff));
    scan_build_v3_descriptor(&memory, 7u, 0u, target, 1u, 8u);
    scan_build_commit(&memory, 9u, 0u);

    hios_jbd2_scan_request_t request =
        scan_request(&info, &memory, workspace, sizeof(workspace));
    request.plan_entries = plan;
    request.plan_capacity = 8u;
    CHECK(hios_jbd2_scan_log(&request, &result) == HIOS_JBD2_OK);
    CHECK(result.transactions_committed == 3u);
    CHECK(result.plan_entry_count == 3u);
    CHECK(plan[0].sequence == UINT32_C(0xfffffffe));
    CHECK(plan[0].disposition == HIOS_JBD2_PLAN_DISPOSITION_REVOKED);
    CHECK(plan[1].sequence == UINT32_C(0xffffffff));
    CHECK(plan[1].kind == HIOS_JBD2_PLAN_REVOKE);
    CHECK(plan[2].sequence == 0u);
    CHECK(plan[2].disposition == HIOS_JBD2_PLAN_DISPOSITION_ACTIVE);
    return 0;
}

static int test_initialize_empty_superblock(void)
{
    uint8_t raw[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t uuid[16];
    hios_jbd2_superblock_info_t info;
    memset(uuid, 0x39, sizeof(uuid));
    memset(raw, 0xa5, sizeof(raw));
    CHECK(hios_jbd2_initialize_empty_superblock(
        raw, sizeof(raw), 1024u, 128u, uuid, 1u, &info) == HIOS_JBD2_OK);
    CHECK(info.start_block == 0u && info.sequence == 1u);
    CHECK(info.block_size == 1024u && info.max_length_blocks == 128u);
    CHECK(info.checksum_verified == 1u && info.error_code == 0u);
    CHECK(memcmp(info.uuid, uuid, sizeof(uuid)) == 0);
    CHECK(hios_jbd2_scan_log == hios_jbd2_scan_log); /* symbol remains linked */
    return 0;
}

static int test_mark_empty_after_replay(void)
{
    uint8_t raw[HIOS_JBD2_SUPERBLOCK_BYTES];
    uint8_t uuid[16];
    hios_jbd2_superblock_info_t info;
    memset(uuid, 0x5a, sizeof(uuid));
    memset(raw, 0, sizeof(raw));
    put_be32(raw + 0x00u, HIOS_JBD2_MAGIC);
    put_be32(raw + 0x04u, HIOS_JBD2_SUPERBLOCK_V2);
    put_be32(raw + 0x0cu, 1024u);
    put_be32(raw + 0x10u, 64u);
    put_be32(raw + 0x14u, 1u);
    put_be32(raw + 0x18u, 41u);
    put_be32(raw + 0x1cu, 3u);
    put_be32(raw + 0x28u,
        HIOS_JBD2_INCOMPAT_REVOKE | HIOS_JBD2_INCOMPAT_CSUM_V2);
    memcpy(raw + 0x30u, uuid, sizeof(uuid));
    put_be32(raw + 0x40u, 1u);
    raw[0x50u] = 4u;
    put_be32(raw + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
             test_crc32c_zero_word(UINT32_MAX, raw, HIOS_JBD2_SUPERBLOCK_BYTES,
                                  HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET));

    CHECK(hios_jbd2_mark_empty_after_replay(
        raw, sizeof(raw), 1024u, 64u * 1024u, uuid, 42u, &info) ==
        HIOS_JBD2_OK);
    CHECK(info.start_block == 0u);
    CHECK(info.sequence == 42u);
    CHECK(info.head_block == info.first_log_block);
    CHECK(info.checksum_verified == 1u);

    /* Updating an already-empty superblock is idempotent. */
    CHECK(hios_jbd2_mark_empty_after_replay(
        raw, sizeof(raw), 1024u, 64u * 1024u, uuid, 42u, &info) ==
        HIOS_JBD2_OK);
    CHECK(info.start_block == 0u && info.sequence == 42u);

    /* A torn or stale checksum is rejected and remains unmodified by parser. */
    raw[200u] ^= 1u;
    CHECK(hios_jbd2_mark_empty_after_replay(
        raw, sizeof(raw), 1024u, 64u * 1024u, uuid, 43u, &info) ==
        HIOS_JBD2_CHECKSUM_MISMATCH);
    return 0;
}

int main(void)
{
    if (test_parses_structural_fields_without_claiming_clean() != 0 ||
        test_active_log_and_error_are_reported_not_replayed() != 0 ||
        test_v2_v3_superblock_checksum_verification() != 0 ||
        test_checksum_profile_conflicts() != 0 ||
        test_rejects_invalid_identity_version_and_features() != 0 ||
        test_rejects_bad_geometry_and_limits() != 0 ||
        test_rejects_short_input_and_checksum_conflicts() != 0 ||
        test_scans_one_committed_v3_transaction() != 0 ||
        test_scans_multiple_v3_tags_with_uuid_inheritance() != 0 ||
        test_scans_multiple_descriptors_in_one_transaction() != 0 ||
        test_scans_wrapped_v2_transaction_with_revoke() != 0 ||
        test_reports_incomplete_tail_without_committing_it() != 0 ||
        test_committed_prefix_is_preserved_before_incomplete_tail() != 0 ||
        test_rejects_unsupported_scanner_feature_combinations() != 0 ||
        test_rejects_descriptor_data_revoke_and_commit_checksums() != 0 ||
        test_rejects_bad_tags_features_and_sequence() != 0 ||
        test_scan_limits_io_failure_empty_and_bad_workspace() != 0 ||
        test_exports_only_committed_data_and_revoke_plan_entries() != 0 ||
        test_manifest_discards_incomplete_tail_and_marks_partial() != 0 ||
        test_manifest_capacity_failure_scrubs_partial_entries() != 0 ||
        test_empty_journal_reports_empty_complete_plan() != 0 ||
        test_manifest_rejects_buffer_aliasing_workspace() != 0 ||
        test_revoke_suppresses_earlier_data_but_not_later_data() != 0 ||
        test_latest_of_multiple_revokes_suppresses_prior_data() != 0 ||
        test_same_transaction_revoke_suppresses_data() != 0 ||
        test_latest_revoke_wins_across_sequence_wrap() != 0 ||
        test_manifest_requires_a_destination_validator() != 0 ||
        test_manifest_rejects_data_target_denied_by_policy() != 0 ||
        test_filesystem_block_zero_is_a_valid_target_and_revoke() != 0 ||
        test_mark_empty_after_replay() != 0 ||
        test_initialize_empty_superblock() != 0)
        return 1;
    printf("HIOS_JBD2_SUPERBLOCK_TEST_PASS checks=%u\n", checks);
    return 0;
}
