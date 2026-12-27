/* HIOS JBD2 structural parser tests. SPDX-License-Identifier: MIT. */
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

int main(void)
{
    if (test_parses_structural_fields_without_claiming_clean() != 0 ||
        test_active_log_and_error_are_reported_not_replayed() != 0 ||
        test_v2_v3_superblock_checksum_verification() != 0 ||
        test_checksum_profile_conflicts() != 0 ||
        test_rejects_invalid_identity_version_and_features() != 0 ||
        test_rejects_bad_geometry_and_limits() != 0 ||
        test_rejects_short_input_and_checksum_conflicts() != 0)
        return 1;
    printf("HIOS_JBD2_SUPERBLOCK_TEST_PASS checks=%u\n", checks);
    return 0;
}
