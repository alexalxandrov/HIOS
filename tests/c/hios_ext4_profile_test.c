/* HIOS ext4 profile-probe tests. SPDX-License-Identifier: MIT. */
#include "hios_ext4.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define IMAGE_BLOCKS 128u
#define IMAGE_MAX_BLOCK_SIZE 4096u

typedef struct {
    uint8_t *bytes;
    uint64_t block_count;
    uint32_t block_size;
    uint8_t fail_read;
    unsigned read_calls;
} memory_image_t;

static uint8_t image_512[IMAGE_BLOCKS * 512u];
static uint8_t image_4096[IMAGE_BLOCKS * IMAGE_MAX_BLOCK_SIZE];
static uint8_t workspace[IMAGE_MAX_BLOCK_SIZE];
static unsigned checks;

#define CHECK(expression) do { \
    ++checks; \
    if (!(expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression); \
        return 1; \
    } \
} while (0)

static void put_le16(uint8_t *destination, uint16_t value)
{
    destination[0] = (uint8_t)value;
    destination[1] = (uint8_t)(value >> 8);
}

static void put_le32(uint8_t *destination, uint32_t value)
{
    destination[0] = (uint8_t)value;
    destination[1] = (uint8_t)(value >> 8);
    destination[2] = (uint8_t)(value >> 16);
    destination[3] = (uint8_t)(value >> 24);
}

static int memory_read(void *context, uint64_t lba, uint32_t block_count,
                       void *destination, size_t destination_bytes)
{
    memory_image_t *image = context;
    if (image == NULL || image->bytes == NULL || destination == NULL ||
        block_count == 0u || lba >= image->block_count ||
        (uint64_t)block_count > image->block_count - lba ||
        destination_bytes != (size_t)block_count * image->block_size ||
        image->fail_read != 0u)
        return -1;
    ++image->read_calls;
    memcpy(destination, image->bytes + (size_t)lba * image->block_size,
           destination_bytes);
    return 0;
}

static void make_ext4_image(memory_image_t *image, uint32_t device_block_size,
                            uint32_t filesystem_block_size)
{
    const uint32_t log_block_size =
        filesystem_block_size == 1024u ? 0u :
        filesystem_block_size == 2048u ? 1u : 2u;
    uint8_t *superblock;

    memset(image_512, 0, sizeof(image_512));
    memset(image_4096, 0, sizeof(image_4096));
    memset(image, 0, sizeof(*image));
    image->block_size = device_block_size;
    image->block_count = IMAGE_BLOCKS;
    image->bytes = device_block_size == 512u ? image_512 : image_4096;
    superblock = image->bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;

    put_le32(superblock + 0x00u, 128u);   /* s_inodes_count */
    put_le32(superblock + 0x04u, 64u);    /* s_blocks_count_lo */
    put_le32(superblock + 0x08u, 1u);     /* s_r_blocks_count_lo */
    put_le32(superblock + 0x0cu, 32u);    /* s_free_blocks_count_lo */
    put_le32(superblock + 0x10u, 96u);    /* s_free_inodes_count */
    put_le32(superblock + 0x14u, filesystem_block_size == 1024u ? 1u : 0u);
    put_le32(superblock + 0x18u, log_block_size);
    put_le32(superblock + 0x1cu, log_block_size);
    put_le32(superblock + 0x20u, 64u);    /* s_blocks_per_group */
    put_le32(superblock + 0x24u, 64u);    /* s_clusters_per_group */
    put_le32(superblock + 0x28u, 128u);   /* s_inodes_per_group */
    put_le16(superblock + 0x38u, UINT16_C(0xef53));
    put_le16(superblock + 0x3au, 1u);     /* EXT4_VALID_FS */
    put_le32(superblock + 0x4cu, 1u);     /* dynamic revision */
    put_le32(superblock + 0x54u, 11u);
    put_le16(superblock + 0x58u, 128u);
    put_le32(superblock + 0x60u, UINT32_C(0x0042)); /* filetype + extents */
    put_le32(superblock + 0x64u, UINT32_C(0x0001)); /* sparse_super */
    for (size_t i = 0u; i < 16u; ++i)
        superblock[0x68u + i] = (uint8_t)(i + 1u);
}

static void make_device(memory_image_t *image, hios_block_device_t *device)
{
    memset(device, 0, sizeof(*device));
    device->context = image;
    device->block_count = image->block_count;
    device->block_size = image->block_size;
    device->max_transfer_blocks = 16u;
    device->read = memory_read;
}

static int test_512_byte_device(void)
{
    memory_image_t image;
    hios_block_device_t device;
    hios_ext4_probe_result_t result;

    make_ext4_image(&image, 512u, 1024u);
    make_device(&image, &device);
    device.max_transfer_blocks = 1u; /* superblock read must split into sectors */
    memset(workspace, 0, sizeof(workspace));
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_OK);
    CHECK(result.block_size == 1024u);
    CHECK(result.filesystem_block_count == 64u);
    CHECK(result.group_count == 1u);
    CHECK(result.inode_size == 128u);
    CHECK(result.uuid[0] == 1u && result.uuid[15] == 16u);
    CHECK(image.read_calls == 2u); /* two 512-byte requests, device max is one */
    return 0;
}

static int test_4096_byte_device(void)
{
    memory_image_t image;
    hios_block_device_t device;
    hios_ext4_probe_result_t result;

    make_ext4_image(&image, 4096u, 4096u);
    make_device(&image, &device);
    memset(workspace, 0, sizeof(workspace));
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          sizeof(workspace), &result) == HIOS_EXT4_OK);
    CHECK(result.block_size == 4096u);
    CHECK(result.filesystem_block_count == 64u);
    CHECK(image.read_calls == 1u);
    return 0;
}

static int test_rejects_untrusted_or_unsupported_features(void)
{
    memory_image_t image;
    hios_block_device_t device;
    hios_ext4_probe_result_t result;
    uint8_t *superblock;

    make_ext4_image(&image, 512u, 1024u);
    make_device(&image, &device);
    superblock = image.bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;

    put_le32(superblock + 0x5cu, UINT32_C(0x0004)); /* journal */
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_UNSUPPORTED);

    put_le32(superblock + 0x5cu, 0u);
    put_le32(superblock + 0x60u, UINT32_C(0x0046)); /* needs recovery */
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_NEEDS_RECOVERY);

    put_le32(superblock + 0x60u, UINT32_C(0x00c2)); /* 64bit is not in profile */
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_UNSUPPORTED);

    put_le32(superblock + 0x60u, UINT32_C(0x0042));
    put_le32(superblock + 0x64u, UINT32_C(0x0401)); /* metadata_csum */
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_UNSUPPORTED);
    return 0;
}

static int test_ext4_journal_binding_fields(void)
{
    memory_image_t image;
    hios_ext4_journal_binding_t binding;
    uint8_t *superblock;

    make_ext4_image(&image, 512u, 1024u);
    superblock = image.bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) == HIOS_EXT4_OK);
    CHECK(binding.kind == HIOS_EXT4_JOURNAL_NONE);
    CHECK(binding.inode_number == 0u && binding.device_number == 0u);

    put_le32(superblock + 0x5cu, UINT32_C(0x0004)); /* HAS_JOURNAL */
    put_le32(superblock + 0xe0u, 8u);              /* internal journal inode */
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) == HIOS_EXT4_OK);
    CHECK(binding.kind == HIOS_EXT4_JOURNAL_INTERNAL_INODE);
    CHECK(binding.inode_number == 8u && binding.device_number == 0u);
    CHECK(binding.external_journal_uuid[0] == 0u &&
          binding.external_journal_uuid[15] == 0u);

    put_le32(superblock + 0xe0u, 0u);
    put_le32(superblock + 0xe4u, UINT32_C(0x00010002));
    for (size_t i = 0u; i < 16u; ++i)
        superblock[0xd0u + i] = (uint8_t)(0x20u + i);
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) == HIOS_EXT4_OK);
    CHECK(binding.kind == HIOS_EXT4_JOURNAL_EXTERNAL_DEVICE);
    CHECK(binding.inode_number == 0u &&
          binding.device_number == UINT32_C(0x00010002));
    CHECK(binding.external_journal_uuid[0] == 0x20u &&
          binding.external_journal_uuid[15] == 0x2fu);

    return 0;
}

static int test_rejects_inconsistent_ext4_journal_binding(void)
{
    memory_image_t image;
    hios_ext4_journal_binding_t binding;
    uint8_t *superblock;

    make_ext4_image(&image, 512u, 1024u);
    superblock = image.bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;
    put_le32(superblock + 0x5cu, UINT32_C(0x0004));
    /* HAS_JOURNAL with neither an inode nor an external device. */
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) ==
          HIOS_EXT4_CORRUPT_METADATA);

    put_le32(superblock + 0xe0u, 8u);
    put_le32(superblock + 0xe4u, UINT32_C(0x00010002));
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) ==
          HIOS_EXT4_CORRUPT_METADATA);

    put_le32(superblock + 0xe0u, 129u); /* inode_count is 128 */
    put_le32(superblock + 0xe4u, 0u);
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) ==
          HIOS_EXT4_CORRUPT_METADATA);

    put_le32(superblock + 0xe0u, 0u);
    put_le32(superblock + 0xe4u, UINT32_C(0x00010002));
    memset(superblock + 0xd0u, 0, 16u); /* external journal needs UUID */
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) ==
          HIOS_EXT4_CORRUPT_METADATA);

    put_le32(superblock + 0x5cu, 0u);
    put_le32(superblock + 0xe4u, 0u);
    put_le32(superblock + 0xe0u, 8u); /* stale locator without HAS_JOURNAL */
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) ==
          HIOS_EXT4_CORRUPT_METADATA);

    put_le32(superblock + 0xe0u, 0u);
    put_le16(superblock + 0x38u, 0u);
    CHECK(hios_ext4_journal_binding_parse(
          superblock, HIOS_EXT4_SUPERBLOCK_BYTES, &binding) ==
          HIOS_EXT4_BAD_SUPERBLOCK);
    return 0;
}

static int test_rejects_bad_geometry_and_bounds(void)
{
    memory_image_t image;
    hios_block_device_t device;
    hios_ext4_probe_result_t result;
    uint8_t *superblock;

    make_ext4_image(&image, 512u, 1024u);
    make_device(&image, &device);
    superblock = image.bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;

    put_le32(superblock + 0x18u, 3u);
    put_le32(superblock + 0x1cu, 3u);
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_BAD_GEOMETRY);

    make_ext4_image(&image, 512u, 1024u);
    make_device(&image, &device);
    superblock = image.bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;
    put_le32(superblock + 0x20u, 9000u);
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_CORRUPT_METADATA);

    make_ext4_image(&image, 512u, 1024u);
    make_device(&image, &device);
    CHECK(hios_ext4_probe(&device, 120u, 16u, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_BAD_ARGUMENT);
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace, 64u,
          &result) == HIOS_EXT4_BUFFER_TOO_SMALL);
    return 0;
}

static int test_block_error_and_bad_magic(void)
{
    memory_image_t image;
    hios_block_device_t device;
    hios_ext4_probe_result_t result;
    uint8_t *superblock;

    make_ext4_image(&image, 512u, 1024u);
    make_device(&image, &device);
    image.fail_read = 1u;
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_BLOCK_ERROR);

    image.fail_read = 0u;
    superblock = image.bytes + HIOS_EXT4_SUPERBLOCK_OFFSET;
    put_le16(superblock + 0x38u, 0u);
    CHECK(hios_ext4_probe(&device, 0u, IMAGE_BLOCKS, workspace,
          HIOS_EXT4_SUPERBLOCK_BYTES, &result) == HIOS_EXT4_BAD_SUPERBLOCK);
    return 0;
}

int main(void)
{
    if (test_512_byte_device() != 0 ||
        test_4096_byte_device() != 0 ||
        test_rejects_untrusted_or_unsupported_features() != 0 ||
        test_ext4_journal_binding_fields() != 0 ||
        test_rejects_inconsistent_ext4_journal_binding() != 0 ||
        test_rejects_bad_geometry_and_bounds() != 0 ||
        test_block_error_and_bad_magic() != 0)
        return 1;

    printf("HIOS_EXT4_PROFILE_TEST_PASS checks=%u\n", checks);
    return 0;
}
