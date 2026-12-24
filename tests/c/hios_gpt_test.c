/*
 * Host tests for the read-only GPT parser using deterministic image fixtures.
 * SPDX-License-Identifier: MIT
 */
#include "hios_block.h"
#include "hios_gpt.h"

#include <stdio.h>
#include <string.h>

#define TEST_BLOCK_SIZE 512u
#define TEST_BLOCK_COUNT 100u
#define TEST_ARRAY_LBA_PRIMARY 2u
#define TEST_ARRAY_LBA_BACKUP 67u
#define TEST_ENTRY_COUNT 128u
#define TEST_ENTRY_SIZE 128u
#define TEST_ARRAY_BYTES (TEST_ENTRY_COUNT * TEST_ENTRY_SIZE)
#define TEST_IMAGE_BYTES (TEST_BLOCK_SIZE * TEST_BLOCK_COUNT)
#define TEST_WORKSPACE_BYTES (3u * TEST_BLOCK_SIZE + 2u * HIOS_GPT_MAX_ARRAY_BYTES)

#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); ++failures; \
} } while (0)

static unsigned checks;
static unsigned failures;
static uint8_t image[TEST_IMAGE_BYTES];
static uint8_t workspace[TEST_WORKSPACE_BYTES];
static hios_gpt_partition_t partitions[HIOS_GPT_MAX_PARTITIONS];

static void put_le32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static void put_le64(uint8_t *p, uint64_t value)
{
    put_le32(p, (uint32_t)value);
    put_le32(p + 4u, (uint32_t)(value >> 32));
}

static uint32_t fixture_crc32(const uint8_t *data, size_t length)
{
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            const uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & mask);
        }
    }
    return ~crc;
}

static uint8_t *header_at(uint64_t lba)
{
    return image + (size_t)lba * TEST_BLOCK_SIZE;
}

static uint8_t *array_at(uint64_t lba)
{
    return image + (size_t)lba * TEST_BLOCK_SIZE;
}

static void finish_header_crc(uint8_t *header)
{
    put_le32(header + 16u, 0u);
    put_le32(header + 16u, fixture_crc32(header, 92u));
}

static void refresh_array_and_header_crcs(void)
{
    const uint32_t array_crc = fixture_crc32(
        array_at(TEST_ARRAY_LBA_PRIMARY), TEST_ARRAY_BYTES);
    put_le32(header_at(1u) + 88u, array_crc);
    put_le32(header_at(TEST_BLOCK_COUNT - 1u) + 88u, array_crc);
    finish_header_crc(header_at(1u));
    finish_header_crc(header_at(TEST_BLOCK_COUNT - 1u));
}

static void write_header(
    uint64_t current_lba, uint64_t backup_lba, uint64_t entries_lba)
{
    uint8_t *header = header_at(current_lba);
    memcpy(header, "EFI PART", 8u);
    put_le32(header + 8u, 0x00010000u);
    put_le32(header + 12u, 92u);
    put_le32(header + 20u, 0u);
    put_le64(header + 24u, current_lba);
    put_le64(header + 32u, backup_lba);
    put_le64(header + 40u, 34u);
    put_le64(header + 48u, 66u);
    for (size_t i = 0; i < 16u; ++i) {
        header[56u + i] = (uint8_t)(0xa0u + i);
    }
    put_le64(header + 72u, entries_lba);
    put_le32(header + 80u, TEST_ENTRY_COUNT);
    put_le32(header + 84u, TEST_ENTRY_SIZE);
    put_le32(header + 88u, 0u);
    finish_header_crc(header);
}

static void build_gpt_image(unsigned partition_count)
{
    memset(image, 0, sizeof(image));
    uint8_t *mbr = image;
    uint8_t *protective = mbr + 446u;
    protective[0] = 0u;
    protective[4] = 0xeeu;
    put_le32(protective + 8u, 1u);
    put_le32(protective + 12u, TEST_BLOCK_COUNT - 1u);
    mbr[510] = 0x55u;
    mbr[511] = 0xaau;

    uint8_t *primary_entries = array_at(TEST_ARRAY_LBA_PRIMARY);
    uint8_t *backup_entries = array_at(TEST_ARRAY_LBA_BACKUP);
    for (size_t i = 0; i < 16u; ++i) {
        primary_entries[i] = (uint8_t)(i + 1u);
        primary_entries[16u + i] = (uint8_t)(0x21u + i);
    }
    put_le64(primary_entries + 32u, 34u);
    put_le64(primary_entries + 40u, 40u);
    put_le64(primary_entries + 48u, UINT64_C(0x1000000000000001));
    memcpy(primary_entries + 56u, "HIOS-ROOT", 9u);

    if (partition_count > 1u) {
        uint8_t *second = primary_entries + TEST_ENTRY_SIZE;
        for (size_t i = 0; i < 16u; ++i) {
            second[i] = (uint8_t)(0x41u + i);
            second[16u + i] = (uint8_t)(0x61u + i);
        }
        put_le64(second + 32u, 45u);
        put_le64(second + 40u, 50u);
    }
    memcpy(backup_entries, primary_entries, TEST_ARRAY_BYTES);
    write_header(1u, TEST_BLOCK_COUNT - 1u, TEST_ARRAY_LBA_PRIMARY);
    write_header(TEST_BLOCK_COUNT - 1u, 1u, TEST_ARRAY_LBA_BACKUP);
    refresh_array_and_header_crcs();
}

static hios_gpt_status_t scan_image(
    size_t workspace_size, size_t partition_capacity,
    hios_gpt_disk_info_t *info)
{
    hios_mem_block_provider_t provider = {0};
    hios_block_device_t device = {0};
    hios_block_session_t session = {0};
    const hios_block_status_t block_init = hios_mem_block_device_init(
        &device, &provider, image, sizeof(image),
        TEST_BLOCK_SIZE, HIOS_BLOCK_MAX_TRANSFER_BLOCKS, 1u);
    if (block_init != HIOS_BLOCK_OK) {
        return HIOS_GPT_BAD_DEVICE;
    }
    const hios_block_status_t open_status = hios_block_session_open(
        &device, HIOS_BLOCK_RIGHTS_READ_ONLY,
        HIOS_BLOCK_MAX_TRANSFER_BLOCKS, &session);
    if (open_status != HIOS_BLOCK_OK) {
        return HIOS_GPT_BAD_DEVICE;
    }
    return hios_gpt_scan_read_only(
        &session, workspace, workspace_size, partitions,
        partition_capacity, info);
}

static void test_valid_primary_backup_and_read_only_result(void)
{
    build_gpt_image(1u);
    hios_gpt_disk_info_t info = {0};
    memset(partitions, 0, sizeof(partitions));
    CHECK(hios_gpt_workspace_required(TEST_BLOCK_SIZE) ==
          TEST_WORKSPACE_BYTES);
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_OK);
    CHECK(info.block_count == TEST_BLOCK_COUNT);
    CHECK(info.logical_block_size == TEST_BLOCK_SIZE);
    CHECK(info.entry_count == TEST_ENTRY_COUNT);
    CHECK(info.entry_size == TEST_ENTRY_SIZE);
    CHECK(info.partition_count == 1u);
    CHECK(info.first_usable_lba == 34u && info.last_usable_lba == 66u);
    CHECK(partitions[0].first_lba == 34u);
    CHECK(partitions[0].last_lba == 40u);
    CHECK(memcmp(partitions[0].type_guid, array_at(TEST_ARRAY_LBA_PRIMARY),
                 16u) == 0);
}

static void test_workspace_and_output_bounds(void)
{
    build_gpt_image(1u);
    hios_gpt_disk_info_t info = {0};
    CHECK(scan_image(sizeof(workspace) - 1u,
                     HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_WORKSPACE_TOO_SMALL);

    build_gpt_image(2u);
    memset(partitions, 0x5a, sizeof(partitions));
    CHECK(scan_image(sizeof(workspace), 1u, &info) ==
          HIOS_GPT_OUTPUT_TOO_SMALL);
    CHECK(partitions[0].type_guid[0] == 0x5au);
    CHECK(info.partition_count == 0u);
}

static void test_mbr_signature_and_hybrid_rejected(void)
{
    hios_gpt_disk_info_t info = {0};
    build_gpt_image(1u);
    image[511] = 0u;
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_PROTECTIVE_MBR);

    build_gpt_image(1u);
    image[446u + 16u + 4u] = 0x83u;
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_PROTECTIVE_MBR);
}

static void test_header_signature_revision_and_crc(void)
{
    hios_gpt_disk_info_t info = {0};
    build_gpt_image(1u);
    header_at(1u)[0] = 'X';
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_SIGNATURE);

    build_gpt_image(1u);
    put_le32(header_at(1u) + 8u, 0x00020000u);
    finish_header_crc(header_at(1u));
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_UNSUPPORTED_REVISION);

    build_gpt_image(1u);
    header_at(1u)[40u] ^= 0x01u;
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_HEADER_CRC);
}

static void test_entry_geometry_and_array_range(void)
{
    hios_gpt_disk_info_t info = {0};
    build_gpt_image(1u);
    put_le32(header_at(1u) + 80u, 0u);
    finish_header_crc(header_at(1u));
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_ENTRY_GEOMETRY);

    build_gpt_image(1u);
    put_le64(header_at(1u) + 72u, UINT64_MAX - 1u);
    finish_header_crc(header_at(1u));
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_ENTRY_ARRAY_RANGE);
}

static void test_array_crc_and_primary_backup_mismatch(void)
{
    hios_gpt_disk_info_t info = {0};
    build_gpt_image(1u);
    array_at(TEST_ARRAY_LBA_PRIMARY)[500u] ^= 0x80u;
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_ENTRY_ARRAY_CRC);

    build_gpt_image(1u);
    header_at(TEST_BLOCK_COUNT - 1u)[56u] ^= 1u;
    finish_header_crc(header_at(TEST_BLOCK_COUNT - 1u));
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_PRIMARY_BACKUP_MISMATCH);
}

static void test_duplicate_guid_overlap_and_bad_extent(void)
{
    hios_gpt_disk_info_t info = {0};
    build_gpt_image(2u);
    uint8_t *entries = array_at(TEST_ARRAY_LBA_PRIMARY);
    memcpy(entries + TEST_ENTRY_SIZE + 16u, entries + 16u, 16u);
    memcpy(array_at(TEST_ARRAY_LBA_BACKUP), entries, TEST_ARRAY_BYTES);
    refresh_array_and_header_crcs();
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_DUPLICATE_PARTITION_GUID);

    build_gpt_image(2u);
    entries = array_at(TEST_ARRAY_LBA_PRIMARY);
    put_le64(entries + TEST_ENTRY_SIZE + 32u, 39u);
    put_le64(entries + TEST_ENTRY_SIZE + 40u, 45u);
    memcpy(array_at(TEST_ARRAY_LBA_BACKUP), entries, TEST_ARRAY_BYTES);
    refresh_array_and_header_crcs();
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_OVERLAPPING_PARTITIONS);

    build_gpt_image(1u);
    entries = array_at(TEST_ARRAY_LBA_PRIMARY);
    put_le64(entries + 40u, 67u);
    memcpy(array_at(TEST_ARRAY_LBA_BACKUP), entries, TEST_ARRAY_BYTES);
    refresh_array_and_header_crcs();
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_PARTITION);
}

static void test_backup_array_crc_rejects_changed_copy(void)
{
    hios_gpt_disk_info_t info = {0};
    build_gpt_image(1u);
    array_at(TEST_ARRAY_LBA_BACKUP)[500u] ^= 0x40u;
    CHECK(scan_image(sizeof(workspace), HIOS_GPT_MAX_PARTITIONS, &info) ==
          HIOS_GPT_BAD_ENTRY_ARRAY_CRC);
}

int main(void)
{
    test_valid_primary_backup_and_read_only_result();
    test_workspace_and_output_bounds();
    test_mbr_signature_and_hybrid_rejected();
    test_header_signature_revision_and_crc();
    test_entry_geometry_and_array_range();
    test_array_crc_and_primary_backup_mismatch();
    test_duplicate_guid_overlap_and_bad_extent();
    test_primary_backup_array_bytes_must_match();
    printf("HIOS_GPT_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
