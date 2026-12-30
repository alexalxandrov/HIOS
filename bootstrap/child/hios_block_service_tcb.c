/* HIOS dedicated Block Service TCB with RAM-only provider. SPDX-License-Identifier: MIT. */
/* The child ELF is freestanding and deliberately does not link libc assert(). */
#ifndef NDEBUG
#define NDEBUG 1
#endif
#include <sel4/sel4.h>
#include <string.h>

#include "hios_block_service_tcb.h"
#include "hios_jbd2.h"

#define HIOS_BLOCK_TCB_ENDPOINT_SLOT 1u
#define HIOS_BLOCK_TCB_SHARED_VADDR ((uintptr_t)0x00720000u)
#define HIOS_BLOCK_TCB_CAP_TAG_ENDPOINT 4u
#define HIOS_BLOCK_TCB_RECOVERY_DATA_DURABLE UINT32_C(0x01)
#define HIOS_BLOCK_TCB_RECOVERY_JOURNAL_EMPTY UINT32_C(0x02)
#define HIOS_BLOCK_TCB_RECOVERY_EXT4_CLEAN UINT32_C(0x04)
#define HIOS_BLOCK_TCB_EXT4_RECOVER UINT32_C(0x0004)

typedef struct {
    uint8_t *volatile_image;
    uint8_t *durable_image;
    uint32_t recovery_volatile_flags;
    uint32_t recovery_durable_flags;
    uint32_t journal_sequence_volatile;
    uint32_t journal_sequence_durable;
} hios_block_tcb_image_t;

/*
 * The service is single-threaded and never returns from its entrypoint.
 * Keep the mutable image, provider descriptor and policy state in the
 * private TCB stack, not in the child ELF's one-page writable data segment.
 */
_Static_assert(sizeof(hios_block_tcb_image_t) +
               sizeof(hios_block_provider_t) +
               sizeof(hios_block_service_t) +
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE +
               sizeof(hios_block_service_request_t) +
               sizeof(hios_block_service_response_t) + 1024u <= 4096u,
               "Block Service working set plus call reserve must fit one private stack page");

static void hios_block_tcb_put_le16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
}

static void hios_block_tcb_put_le32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static void hios_block_tcb_make_inode(
    uint8_t *inode, uint16_t mode, uint32_t size, uint32_t generation)
{
    hios_block_tcb_put_le16(inode, mode);
    hios_block_tcb_put_le32(inode + 4u, size);
    hios_block_tcb_put_le32(inode + 32u, UINT32_C(0x00080000));
    hios_block_tcb_put_le32(inode + 100u, generation);
}

static void hios_block_tcb_make_extent_leaf(
    uint8_t *root, uint32_t logical, uint16_t length, uint32_t physical)
{
    hios_block_tcb_put_le16(root, UINT16_C(0xf30a));
    hios_block_tcb_put_le16(root + 2u, 1u);
    hios_block_tcb_put_le16(root + 4u, 4u);
    hios_block_tcb_put_le16(root + 6u, 0u);
    hios_block_tcb_put_le32(root + 12u, logical);
    hios_block_tcb_put_le16(root + 16u, length);
    hios_block_tcb_put_le16(root + 18u, 0u);
    hios_block_tcb_put_le32(root + 20u, physical);
}

/*
 * Sector-backed disposable ext4/JBD2 fixture:
 * 96 filesystem blocks of 1 KiB, one group, root directory, hello.txt and
 * a bounded internal journal. The provider supports volatile writes and
 * durable flush snapshots only for the isolated FS/VFS runtime experiment;
 * it is not a physical storage device or a production image.
 */
static void hios_block_tcb_put_be16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static void hios_block_tcb_put_be32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static uint32_t hios_block_tcb_crc32c_seeded(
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

static uint32_t hios_block_tcb_crc32c(const uint8_t *bytes, size_t length)
{
    return hios_block_tcb_crc32c_seeded(UINT32_MAX, bytes, length);
}

static void hios_block_tcb_make_journal_superblock(
    const hios_block_tcb_image_t *image, uint8_t *superblock)
{
    memset(superblock, 0, 1024u);
    hios_block_tcb_put_be32(superblock, HIOS_JBD2_MAGIC);
    hios_block_tcb_put_be32(superblock + 0x04u, HIOS_JBD2_SUPERBLOCK_V2);
    hios_block_tcb_put_be32(superblock + 0x0cu, 1024u);
    hios_block_tcb_put_be32(superblock + 0x10u, 10u);
    hios_block_tcb_put_be32(superblock + 0x14u, 1u);
    const int empty =
        (image->recovery_durable_flags &
         HIOS_BLOCK_TCB_RECOVERY_JOURNAL_EMPTY) != 0u;
    hios_block_tcb_put_be32(superblock + 0x18u,
        empty ? image->journal_sequence_durable : 7u);
    hios_block_tcb_put_be32(superblock + 0x1cu, empty ? 0u : 2u);
    hios_block_tcb_put_be32(superblock + 0x28u,
        HIOS_JBD2_INCOMPAT_REVOKE | HIOS_JBD2_INCOMPAT_CSUM_V2);
    for (size_t i = 0u; i < 16u; ++i)
        superblock[0x30u + i] = (uint8_t)(0x10u + i);
    hios_block_tcb_put_be32(superblock + 0x40u, 1u);
    superblock[0x50u] = 4u;
    hios_block_tcb_put_be32(superblock + 0x58u, empty ? 1u : 0u);
    hios_block_tcb_put_be32(superblock + HIOS_JBD2_SUPERBLOCK_CHECKSUM_OFFSET,
        hios_block_tcb_crc32c(superblock, 1024u));
}

static void hios_block_tcb_make_journal_descriptor(uint8_t *descriptor)
{
    static const uint8_t payload[] = "hello world!";
    static const uint8_t zero_chunk[64] = {0u};
    const uint8_t sequence_bytes[4] = {0u, 0u, 0u, 7u};
    const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    uint8_t uuid[16];
    for (size_t i = 0u; i < 16u; ++i) uuid[i] = (uint8_t)(0x10u + i);
    const uint32_t checksum_seed = hios_block_tcb_crc32c(uuid, sizeof(uuid));
    memset(descriptor, 0, 1024u);
    hios_block_tcb_put_be32(descriptor, HIOS_JBD2_MAGIC);
    hios_block_tcb_put_be32(descriptor + 4u, HIOS_JBD2_DESCRIPTOR_BLOCK);
    hios_block_tcb_put_be32(descriptor + 8u, 7u);
    hios_block_tcb_put_be32(descriptor + 12u, 9u);
    uint32_t tag_checksum = hios_block_tcb_crc32c_seeded(
        checksum_seed, sequence_bytes, sizeof(sequence_bytes));
    tag_checksum = hios_block_tcb_crc32c_seeded(
        tag_checksum, payload, sizeof(payload) - 1u);
    for (size_t remaining = 1024u - (sizeof(payload) - 1u);
         remaining != 0u;) {
        const size_t chunk = remaining < sizeof(zero_chunk)
            ? remaining : sizeof(zero_chunk);
        tag_checksum = hios_block_tcb_crc32c_seeded(
            tag_checksum, zero_chunk, chunk);
        remaining -= chunk;
    }
    /* JBD2 checksum-v2 tags use 16-bit checksum and flags, then UUID. */
    hios_block_tcb_put_be16(descriptor + 16u, (uint16_t)tag_checksum);
    hios_block_tcb_put_be16(descriptor + 18u, UINT16_C(0x0008));
    memcpy(descriptor + 20u, uuid, sizeof(uuid));
    uint32_t descriptor_checksum = hios_block_tcb_crc32c_seeded(
        checksum_seed, descriptor, 1020u);
    descriptor_checksum = hios_block_tcb_crc32c_seeded(
        descriptor_checksum, zeros, sizeof(zeros));
    hios_block_tcb_put_be32(descriptor + 1020u, descriptor_checksum);
}

static void hios_block_tcb_make_journal_revoke(uint8_t *revoke)
{
    const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    uint8_t uuid[16];
    for (size_t i = 0u; i < 16u; ++i) uuid[i] = (uint8_t)(0x10u + i);
    const uint32_t seed = hios_block_tcb_crc32c(uuid, sizeof(uuid));
    memset(revoke, 0, 1024u);
    hios_block_tcb_put_be32(revoke, HIOS_JBD2_MAGIC);
    hios_block_tcb_put_be32(revoke + 4u, HIOS_JBD2_REVOKE_BLOCK);
    hios_block_tcb_put_be32(revoke + 8u, 7u);
    hios_block_tcb_put_be32(revoke + 12u, 20u);
    hios_block_tcb_put_be32(revoke + 16u, 10u);
    uint32_t checksum = hios_block_tcb_crc32c_seeded(seed, revoke, 1020u);
    checksum = hios_block_tcb_crc32c_seeded(checksum, zeros, sizeof(zeros));
    hios_block_tcb_put_be32(revoke + 1020u, checksum);
}

static void hios_block_tcb_make_journal_commit(uint8_t *commit)
{
    const uint8_t zeros[4] = {0u, 0u, 0u, 0u};
    uint8_t uuid[16];
    for (size_t i = 0u; i < 16u; ++i) uuid[i] = (uint8_t)(0x10u + i);
    const uint32_t seed = hios_block_tcb_crc32c(uuid, sizeof(uuid));
    memset(commit, 0, 1024u);
    hios_block_tcb_put_be32(commit, HIOS_JBD2_MAGIC);
    hios_block_tcb_put_be32(commit + 4u, HIOS_JBD2_COMMIT_BLOCK);
    hios_block_tcb_put_be32(commit + 8u, 7u);
    uint32_t checksum = hios_block_tcb_crc32c_seeded(seed, commit, 0x10u);
    checksum = hios_block_tcb_crc32c_seeded(checksum, zeros, sizeof(zeros));
    checksum = hios_block_tcb_crc32c_seeded(checksum, commit + 0x14u,
                                             1024u - 0x14u);
    hios_block_tcb_put_be32(commit + 0x10u, checksum);
}

static void hios_block_tcb_make_ext4_sector(
    const hios_block_tcb_image_t *image, uint64_t lba, uint8_t *sector)
{
    uint8_t fs_block_bytes[1024];
    memset(sector, 0, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    const uint32_t fs_block = (uint32_t)(lba / 2u);
    const uint32_t half = (uint32_t)(lba & 1u);

    if (fs_block == 1u) {
        uint8_t *super = fs_block_bytes;
        memset(super, 0, sizeof(fs_block_bytes));
        hios_block_tcb_put_le32(super + 0x00u, 16u);
        hios_block_tcb_put_le32(super + 0x04u, 96u);
        hios_block_tcb_put_le32(super + 0x0cu, 77u);
        hios_block_tcb_put_le32(super + 0x10u, 6u);
        hios_block_tcb_put_le32(super + 0x14u, 1u);
        hios_block_tcb_put_le32(super + 0x18u, 0u);
        hios_block_tcb_put_le32(super + 0x1cu, 0u);
        hios_block_tcb_put_le32(super + 0x20u, 95u);
        hios_block_tcb_put_le32(super + 0x24u, 95u);
        hios_block_tcb_put_le32(super + 0x28u, 16u);
        hios_block_tcb_put_le16(super + 0x38u, UINT16_C(0xef53));
        hios_block_tcb_put_le16(super + 0x3au, 1u);
        hios_block_tcb_put_le32(super + 0x4cu, 1u);
        hios_block_tcb_put_le32(super + 0x54u, 11u);
        hios_block_tcb_put_le32(super + 0x54u, 11u);
        hios_block_tcb_put_le16(super + 0x58u, 128u);
        hios_block_tcb_put_le32(super + 0x5cu, UINT32_C(0x0004));
        hios_block_tcb_put_le32(super + 0x60u,
            UINT32_C(0x0042) |
            ((image->recovery_durable_flags &
              HIOS_BLOCK_TCB_RECOVERY_EXT4_CLEAN) == 0u
                ? HIOS_BLOCK_TCB_EXT4_RECOVER : 0u));
        hios_block_tcb_put_le32(super + 0x64u, UINT32_C(0x0001));
        for (size_t i = 0u; i < 16u; ++i)
            super[0x68u + i] = (uint8_t)(0x10u + i);
        hios_block_tcb_put_le32(super + 0xe0u, 8u);
        hios_block_tcb_put_le32(super + 0xe4u, 0u);
        hios_block_tcb_put_le16(super + 0xfeu, 32u);
        memcpy(sector, super + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 2u && half == 0u) {
        hios_block_tcb_put_le32(sector + 0u, 3u);
        hios_block_tcb_put_le32(sector + 4u, 4u);
        hios_block_tcb_put_le32(sector + 8u, 5u);
        hios_block_tcb_put_le16(sector + 12u, 77u);
        hios_block_tcb_put_le16(sector + 14u, 6u);
        hios_block_tcb_put_le16(sector + 16u, 1u);
    } else if (fs_block == 3u) {
        memset(sector, 0xff, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
        if (half == 0u) {
            /* Allocated: metadata blocks 1-6, root dir 7, file data 9,
             * and the internal journal 15-24. Everything else is free. */
            static const uint32_t free_ranges[][2] = {
                {7u, 8u}, {9u, 14u}, {24u, 95u}
            };
            for (size_t range = 0u;
                 range < sizeof(free_ranges) / sizeof(free_ranges[0]); ++range)
                for (uint32_t bit = free_ranges[range][0];
                     bit < free_ranges[range][1]; ++bit)
                    sector[bit / 8u] &=
                        (uint8_t)~(1u << (bit % 8u));
        }
    } else if (fs_block == 4u) {
        memset(sector, 0xff, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
        if (half == 0u) {
            for (uint32_t bit = 10u; bit < 16u; ++bit)
                sector[bit / 8u] &= (uint8_t)~(1u << (bit % 8u));
        }
    } else if (fs_block == 5u) {
        uint8_t *table = fs_block_bytes;
        memset(table, 0, sizeof(fs_block_bytes));
        hios_block_tcb_make_inode(
            table + 128u, UINT16_C(0x41ed), 1024u, 1u);
        hios_block_tcb_put_le16(table + 128u + 26u, 2u);
        hios_block_tcb_put_le32(table + 128u + 28u, 2u);
        hios_block_tcb_make_extent_leaf(table + 128u + 40u, 0u, 1u, 7u);
        hios_block_tcb_make_inode(
            table + 256u, UINT16_C(0x81a4), 12u, 2u);
        hios_block_tcb_put_le16(table + 256u + 26u, 1u);
        hios_block_tcb_put_le32(table + 256u + 28u, 2u);
        hios_block_tcb_make_extent_leaf(table + 256u + 40u, 0u, 1u, 9u);
        hios_block_tcb_make_inode(
            table + 384u, UINT16_C(0x81a4), 3u * 1024u + 4u, 3u);
        hios_block_tcb_put_le16(table + 384u + 26u, 1u);
        hios_block_tcb_put_le32(table + 384u + 28u, 6u);
        hios_block_tcb_make_extent_leaf(table + 384u + 40u, 0u, 2u, 10u);
        hios_block_tcb_make_inode(
            table + 512u, UINT16_C(0x81a4), 12u, 4u);
        hios_block_tcb_put_le16(table + 512u + 26u, 1u);
        hios_block_tcb_put_le32(table + 512u + 28u, 2u);
        hios_block_tcb_make_extent_leaf(table + 512u + 40u, 0u, 1u, 12u);
        hios_block_tcb_make_inode(
            table + 7u * 128u, UINT16_C(0x81a0), 10u * 1024u, 5u);
        hios_block_tcb_put_le16(table + 7u * 128u + 26u, 1u);
        hios_block_tcb_put_le32(table + 7u * 128u + 28u, 20u);
        hios_block_tcb_make_extent_leaf(
            table + 7u * 128u + 40u, 0u, 10u, 15u);
        memcpy(sector, table + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 7u && half == 0u) {
        hios_block_tcb_put_le32(sector + 0u, 2u);
        hios_block_tcb_put_le16(sector + 4u, 12u);
        sector[6] = 1u; sector[7] = 2u;
        sector[8] = '.';
        hios_block_tcb_put_le32(sector + 12u, 2u);
        hios_block_tcb_put_le16(sector + 16u, 12u);
        sector[18] = 2u; sector[19] = 2u;
        sector[20] = '.'; sector[21] = '.';
        hios_block_tcb_put_le32(sector + 24u, 3u);
        hios_block_tcb_put_le16(sector + 28u, 1000u);
        sector[30] = 9u; sector[31] = 1u;
        memcpy(sector + 32u, "hello.txt", 9u);
    } else if (fs_block == 9u && half == 0u) {
        if ((image->recovery_durable_flags &
             HIOS_BLOCK_TCB_RECOVERY_DATA_DURABLE) != 0u) {
            memcpy(sector, image->durable_image, 16u);
        } else {
            memcpy(sector, "stale bytes!!", 12u);
        }
    } else if (fs_block == 10u && half == 0u) {
        memset(sector, 0x33, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 11u && half == 0u) {
        memset(sector, 0x33, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 12u && half == 0u) {
        memcpy(sector, "TREE DATA", 9u);
    } else if (fs_block == 15u) {
        hios_block_tcb_make_journal_superblock(image, fs_block_bytes);
        memcpy(sector, fs_block_bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 17u) {
        hios_block_tcb_make_journal_descriptor(fs_block_bytes);
        memcpy(sector, fs_block_bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 18u) {
        memset(fs_block_bytes, 0, sizeof(fs_block_bytes));
        memcpy(fs_block_bytes, "hello world!", 12u);
        memcpy(sector, fs_block_bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 19u) {
        hios_block_tcb_make_journal_revoke(fs_block_bytes);
        memcpy(sector, fs_block_bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    } else if (fs_block == 20u) {
        hios_block_tcb_make_journal_commit(fs_block_bytes);
        memcpy(sector, fs_block_bytes + (size_t)half * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE,
               HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    }
}


static hios_block_provider_status_t hios_block_tcb_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *buffer, size_t requested_bytes, size_t *completed_bytes)
{
    hios_block_tcb_image_t *image = context;
    if (completed_bytes == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    *completed_bytes = 0u;
    if (image == NULL || buffer == NULL || block_count != 1u ||
        lba >= HIOS_BLOCK_TCB_VOLUME_BLOCKS ||
        requested_bytes != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    const size_t offset =
        (size_t)lba * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE;
    memcpy(buffer, image->volatile_image + offset, requested_bytes);
    *completed_bytes = requested_bytes;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t hios_block_tcb_write(
    void *context, uint64_t lba, uint32_t block_count,
    const void *buffer, size_t requested_bytes, size_t *completed_bytes)
{
    hios_block_tcb_image_t *image = context;
    if (completed_bytes == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    *completed_bytes = 0u;
    if (image == NULL || buffer == NULL || block_count != 1u ||
        requested_bytes != HIOS_BLOCK_TCB_TEST_BLOCK_SIZE ||
        lba >= HIOS_BLOCK_TCB_VOLUME_BLOCKS)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;

    const size_t offset =
        (size_t)lba * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE;
    memcpy(image->volatile_image + offset, buffer, requested_bytes);
    *completed_bytes = requested_bytes;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t hios_block_tcb_flush(void *context)
{
    hios_block_tcb_image_t *image = context;
    if (image == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    memcpy(image->durable_image, image->volatile_image,
           HIOS_BLOCK_TCB_VOLUME_BYTES);
    image->recovery_durable_flags = image->recovery_volatile_flags;
    image->journal_sequence_durable = image->journal_sequence_volatile;
    __asm__ volatile("mfence" ::: "memory");
    return HIOS_BLOCK_PROVIDER_OK;
}

static int hios_block_tcb_cspace_valid(void)
{
    for (seL4_Word slot = 0u; slot < 16u; ++slot) {
        const seL4_Uint32 actual =
            seL4_DebugCapIdentify((seL4_CPtr)slot);
        const seL4_Uint32 expected =
            slot == HIOS_BLOCK_TCB_ENDPOINT_SLOT
                ? HIOS_BLOCK_TCB_CAP_TAG_ENDPOINT : 0u;
        if (actual != expected) return 0;
    }
    return 1;
}

static void hios_block_tcb_debug_u32(uint32_t value)
{
    char digits[10];
    size_t count = 0u;
    do {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    } while (value != 0u && count < sizeof(digits));
    while (count != 0u) seL4_DebugPutChar(digits[--count]);
}

static __attribute__((noreturn)) void hios_block_tcb_fail(
    hios_block_tcb_shared_page_t *shared, uint32_t status)
{
    static const char prefix[] = "HIOS_BLOCK_TCB_FAIL code=";
    for (size_t i = 0u; i < sizeof(prefix) - 1u; ++i)
        seL4_DebugPutChar(prefix[i]);
    hios_block_tcb_debug_u32(status);
    seL4_DebugPutChar('\n');
    if (shared != NULL) {
        shared->transport_status = status;
        __asm__ volatile("mfence" ::: "memory");
        shared->marker = HIOS_BLOCK_TCB_FAILED_MARKER;
        __asm__ volatile("mfence" ::: "memory");
    }
    for (;;) seL4_Yield();
}

static void hios_block_tcb_reply(uintptr_t status)
{
    seL4_Word mr0 = status;
    seL4_ReplyWithMRs(
        seL4_MessageInfo_new(HIOS_BLOCK_TCB_REPLY_LABEL, 0u, 0u, 1u),
        &mr0, seL4_Null, seL4_Null, seL4_Null);
}

__attribute__((noreturn, no_stack_protector, noinline))
void hios_block_service_tcb_loop(uintptr_t generation, uintptr_t flags)
{
    (void)flags;
    hios_block_tcb_shared_page_t *shared =
        (hios_block_tcb_shared_page_t *)HIOS_BLOCK_TCB_SHARED_VADDR;
    shared->transport_status = 0u;
    __asm__ volatile("mfence" ::: "memory");
    shared->marker = HIOS_BLOCK_TCB_STARTING_MARKER;
    __asm__ volatile("mfence" ::: "memory");

    if (generation == 0u || !hios_block_tcb_cspace_valid())
        hios_block_tcb_fail(shared, 1u);

    hios_block_tcb_image_t image;
    hios_block_provider_t provider;
    hios_block_service_t service;
    image.volatile_image =
        (uint8_t *)(uintptr_t)HIOS_BLOCK_TCB_VOLUME_VOLATILE_VADDR;
    image.durable_image =
        (uint8_t *)(uintptr_t)HIOS_BLOCK_TCB_VOLUME_DURABLE_VADDR;
    image.recovery_volatile_flags = 0u;
    image.recovery_durable_flags = 0u;
    image.journal_sequence_volatile = 0u;
    image.journal_sequence_durable = 0u;
    memset(image.volatile_image, 0, HIOS_BLOCK_TCB_VOLUME_BYTES);
    memset(image.volatile_image, 0x31, HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    for (uint64_t lba = 1u; lba < HIOS_BLOCK_TCB_VOLUME_BLOCKS; ++lba) {
        hios_block_tcb_make_ext4_sector(
            &image, lba,
            image.volatile_image +
                (size_t)lba * HIOS_BLOCK_TCB_TEST_BLOCK_SIZE);
    }
    memcpy(image.durable_image, image.volatile_image,
           HIOS_BLOCK_TCB_VOLUME_BYTES);

    memset(&provider, 0, sizeof(provider));
    provider.context = &image;
    provider.context_bytes = sizeof(image);
    provider.device_id = UINT64_C(0x48494f53424c4b31);
    provider.block_count = HIOS_BLOCK_TCB_VOLUME_BLOCKS;
    provider.generation = (uint32_t)generation;
    provider.block_size = HIOS_BLOCK_TCB_TEST_BLOCK_SIZE;
    provider.max_transfer_blocks = 1u;
    provider.read = hios_block_tcb_read;
    provider.write = hios_block_tcb_write;
    provider.flush = hios_block_tcb_flush;

    if (hios_block_service_init(
            &service, &provider, (uint32_t)generation) !=
        HIOS_BLOCK_SERVICE_OK)
        hios_block_tcb_fail(shared, 2u);

    uint64_t session = 0u;
    uint64_t read_session = 0u;
    uint64_t vfs_read_session = 0u;
    uint64_t vfs_recovery_session = 0u;
    uint64_t vfs_write_session = 0u;
    const uint32_t rights = HIOS_BLOCK_SERVICE_RIGHT_INFO |
                            HIOS_BLOCK_SERVICE_RIGHT_READ |
                            HIOS_BLOCK_SERVICE_RIGHT_WRITE |
                            HIOS_BLOCK_SERVICE_RIGHT_FLUSH;
    if (hios_block_service_grant(
            &service, HIOS_BLOCK_TCB_CLIENT_BADGE,
            UINT64_C(0x48494f53564f4c31), 1u, 0u,
            HIOS_BLOCK_TCB_VOLUME_BLOCKS, rights, &session) !=
        HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_grant(
            &service, HIOS_BLOCK_TCB_READ_CLIENT_BADGE,
            UINT64_C(0x48494f53564f4c31), 1u, 0u,
            HIOS_BLOCK_TCB_VOLUME_BLOCKS,
            HIOS_BLOCK_SERVICE_RIGHT_READ, &read_session) !=
        HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_grant(
            &service, HIOS_BLOCK_TCB_VFS_READ_CLIENT_BADGE,
            UINT64_C(0x48494f53564f4c31), 1u, 0u,
            HIOS_BLOCK_TCB_VOLUME_BLOCKS,
            HIOS_BLOCK_SERVICE_RIGHT_READ | HIOS_BLOCK_SERVICE_RIGHT_INFO,
            &vfs_read_session) !=
        HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_grant(
            &service, HIOS_BLOCK_TCB_VFS_RECOVERY_CLIENT_BADGE,
            UINT64_C(0x48494f53564f4c31), 1u, 0u,
            HIOS_BLOCK_TCB_VOLUME_BLOCKS, rights,
            &vfs_recovery_session) !=
        HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_grant(
            &service, HIOS_BLOCK_TCB_VFS_WRITE_CLIENT_BADGE,
            UINT64_C(0x48494f53564f4c31), 1u, 0u,
            HIOS_BLOCK_TCB_VOLUME_BLOCKS, rights,
            &vfs_write_session) != HIOS_BLOCK_SERVICE_OK)
        hios_block_tcb_fail(shared, 3u);

    shared->magic = HIOS_BLOCK_TCB_PAGE_MAGIC;
    shared->version = HIOS_BLOCK_TCB_PROTOCOL_VERSION;
    shared->session = session;
    shared->read_session = read_session;
    shared->vfs_read_session = vfs_read_session;
    shared->vfs_recovery_session = vfs_recovery_session;
    shared->vfs_write_session = vfs_write_session;
    shared->vfs_recovery_sealed = 0u;
    shared->sequence = 0u;
    shared->data_bytes = HIOS_BLOCK_TCB_TEST_BLOCK_SIZE;
    shared->transport_status = 0u;
    __asm__ volatile("mfence" ::: "memory");
    shared->marker = HIOS_BLOCK_TCB_READY_MARKER;
    __asm__ volatile("mfence" ::: "memory");

    uint8_t staging[HIOS_BLOCK_TCB_TEST_BLOCK_SIZE];
    uint64_t full_sequence = 0u;
    uint64_t read_sequence = 0u;
    uint64_t vfs_read_sequence = 0u;
    uint64_t vfs_recovery_sequence = 0u;
    uint64_t vfs_write_sequence = 0u;
    uint8_t vfs_info_seen = 0u;
    uint8_t vfs_recovery_info_seen = 0u;
    uint8_t vfs_write_info_seen = 0u;
    uint8_t vfs_recovery_sealed = 0u;
    for (;;) {
        seL4_Word badge = 0u;
        seL4_Word mr0 = 0u, mr1 = 0u, mr2 = 0u, mr3 = 0u;
        const seL4_MessageInfo_t message = seL4_RecvWithMRs(
            HIOS_BLOCK_TCB_ENDPOINT_SLOT, &badge, &mr0, &mr1, &mr2, &mr3);
        (void)mr1;
        (void)mr2;
        (void)mr3;
        const seL4_Word label = seL4_MessageInfo_get_label(message);
        if (label == HIOS_BLOCK_TCB_STOP_LABEL) {
            if (badge != HIOS_BLOCK_TCB_CLIENT_BADGE ||
                seL4_MessageInfo_get_length(message) != 0u ||
                seL4_MessageInfo_get_extraCaps(message) != 0u ||
                vfs_recovery_sealed == 0u ||
                shared->vfs_recovery_session != 0u ||
                shared->vfs_write_session != vfs_write_session ||
                vfs_write_info_seen == 0u ||
                vfs_write_sequence == 0u)
                hios_block_tcb_fail(shared, 11u);
            break;
        }
        if (label == HIOS_BLOCK_TCB_RECOVERY_SEAL_LABEL) {
            if (badge != HIOS_BLOCK_TCB_VFS_RECOVERY_CLIENT_BADGE ||
                seL4_MessageInfo_get_length(message) != 0u ||
                seL4_MessageInfo_get_extraCaps(message) != 0u ||
                vfs_recovery_sealed != 0u ||
                vfs_recovery_info_seen == 0u ||
                vfs_recovery_sequence < 2u ||
                shared->vfs_recovery_session != vfs_recovery_session ||
                hios_block_service_revoke(
                    &service, vfs_recovery_session) != HIOS_BLOCK_SERVICE_OK)
                hios_block_tcb_fail(shared, 16u);
            vfs_recovery_sealed = 1u;
            shared->vfs_recovery_session = 0u;
            shared->vfs_recovery_sealed = 1u;
            __asm__ volatile("mfence" ::: "memory");
            hios_block_tcb_reply(0u);
            continue;
        }
        if ((badge != HIOS_BLOCK_TCB_CLIENT_BADGE &&
             badge != HIOS_BLOCK_TCB_READ_CLIENT_BADGE &&
             badge != HIOS_BLOCK_TCB_VFS_READ_CLIENT_BADGE &&
             badge != HIOS_BLOCK_TCB_VFS_RECOVERY_CLIENT_BADGE &&
             badge != HIOS_BLOCK_TCB_VFS_WRITE_CLIENT_BADGE) ||
            label != HIOS_BLOCK_TCB_REQUEST_LABEL ||
            seL4_MessageInfo_get_length(message) != 1u ||
            seL4_MessageInfo_get_extraCaps(message) != 0u)
            hios_block_tcb_fail(shared, 4u);
        __asm__ volatile("mfence" ::: "memory");

        hios_block_service_request_t request;
        hios_block_service_response_t response;
        memcpy(&request, &shared->request, sizeof(request));
        if (request.sequence != (uint64_t)mr0)
            hios_block_tcb_fail(shared, 5u);
        if (badge == HIOS_BLOCK_TCB_READ_CLIENT_BADGE) {
            if (request.session != read_session ||
                request.opcode != HIOS_BLOCK_SERVICE_OP_READ ||
                request.sequence != read_sequence + 1u ||
                read_sequence >= HIOS_BLOCK_TCB_READ_REQUEST_COUNT)
                hios_block_tcb_fail(shared, 8u);
            ++read_sequence;
        } else if (badge == HIOS_BLOCK_TCB_VFS_READ_CLIENT_BADGE) {
            if (request.session != vfs_read_session ||
                vfs_recovery_sealed == 0u)
                hios_block_tcb_fail(shared, 10u);
            if (request.opcode == HIOS_BLOCK_SERVICE_OP_INFO) {
                if (vfs_info_seen != 0u || request.sequence != 1u)
                    hios_block_tcb_fail(shared, 13u);
                vfs_info_seen = 1u;
            } else if (request.opcode == HIOS_BLOCK_SERVICE_OP_READ) {
                if (vfs_info_seen == 0u ||
                    request.sequence != vfs_read_sequence + 2u ||
                    vfs_read_sequence >= HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS) {
                    static const char prefix[] = "HIOS_BLOCK_TCB_READ_SEQ request=";
                    for (size_t i = 0u; i < sizeof(prefix) - 1u; ++i)
                        seL4_DebugPutChar(prefix[i]);
                    hios_block_tcb_debug_u32((uint32_t)request.sequence);
                    static const char middle[] = " completed=";
                    for (size_t i = 0u; i < sizeof(middle) - 1u; ++i)
                        seL4_DebugPutChar(middle[i]);
                    hios_block_tcb_debug_u32((uint32_t)vfs_read_sequence);
                    static const char suffix[] = " max=";
                    for (size_t i = 0u; i < sizeof(suffix) - 1u; ++i)
                        seL4_DebugPutChar(suffix[i]);
                    hios_block_tcb_debug_u32(HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS);
                    seL4_DebugPutChar('\\n');
                    hios_block_tcb_fail(shared, 14u);
                }
                ++vfs_read_sequence;
            } else {
                hios_block_tcb_fail(shared, 15u);
            }
        } else if (badge == HIOS_BLOCK_TCB_VFS_WRITE_CLIENT_BADGE) {
            if (request.session != vfs_write_session ||
                vfs_recovery_sealed == 0u ||
                request.sequence != vfs_write_sequence + 1u ||
                vfs_write_sequence >= HIOS_BLOCK_TCB_VFS_WRITE_MAX_REQUESTS)
                hios_block_tcb_fail(shared, 21u);
            if (request.opcode == HIOS_BLOCK_SERVICE_OP_INFO) {
                if (vfs_write_info_seen != 0u || request.sequence != 1u)
                    hios_block_tcb_fail(shared, 22u);
                vfs_write_info_seen = 1u;
            } else if (request.opcode == HIOS_BLOCK_SERVICE_OP_READ ||
                       request.opcode == HIOS_BLOCK_SERVICE_OP_WRITE ||
                       request.opcode == HIOS_BLOCK_SERVICE_OP_FLUSH) {
                if (vfs_write_info_seen == 0u)
                    hios_block_tcb_fail(shared, 23u);
            } else {
                hios_block_tcb_fail(shared, 24u);
            }
            ++vfs_write_sequence;
        } else if (badge == HIOS_BLOCK_TCB_VFS_RECOVERY_CLIENT_BADGE) {
            if (request.session != vfs_recovery_session ||
                vfs_recovery_sealed != 0u ||
                request.sequence != vfs_recovery_sequence + 1u ||
                vfs_recovery_sequence >= HIOS_BLOCK_TCB_VFS_RECOVERY_MAX_REQUESTS)
                hios_block_tcb_fail(shared, 17u);
            if (request.opcode == HIOS_BLOCK_SERVICE_OP_INFO) {
                if (vfs_recovery_info_seen != 0u || request.sequence != 1u)
                    hios_block_tcb_fail(shared, 18u);
                vfs_recovery_info_seen = 1u;
            } else if (request.opcode == HIOS_BLOCK_SERVICE_OP_READ ||
                       request.opcode == HIOS_BLOCK_SERVICE_OP_WRITE ||
                       request.opcode == HIOS_BLOCK_SERVICE_OP_FLUSH) {
                if (vfs_recovery_info_seen == 0u)
                    hios_block_tcb_fail(shared, 19u);
            } else {
                hios_block_tcb_fail(shared, 20u);
            }
            ++vfs_recovery_sequence;
        } else {
            if (request.session != session ||
                request.sequence != full_sequence + 1u ||
                full_sequence >= HIOS_BLOCK_TCB_FULL_REQUEST_COUNT)
                hios_block_tcb_fail(shared, 9u);
            ++full_sequence;
        }

        const void *input = NULL;
        void *output = NULL;
        size_t buffer_bytes = 0u;
        if (request.opcode == HIOS_BLOCK_SERVICE_OP_WRITE) {
            if (request.data_bytes > sizeof(staging))
                hios_block_tcb_fail(shared, 6u);
            memcpy(staging, shared->data, request.data_bytes);
            input = staging;
            buffer_bytes = sizeof(staging);
        } else if (request.opcode == HIOS_BLOCK_SERVICE_OP_READ) {
            output = staging;
            buffer_bytes = sizeof(staging);
        }

        const hios_block_service_status_t status =
            hios_block_service_dispatch(
                &service, (uint64_t)badge,
                &request, &response,
                request.opcode == HIOS_BLOCK_SERVICE_OP_WRITE
                    ? (void *)input : output,
                buffer_bytes);
        if ((request.opcode == HIOS_BLOCK_SERVICE_OP_READ ||
             request.opcode == HIOS_BLOCK_SERVICE_OP_WRITE) &&
            status == HIOS_BLOCK_SERVICE_OK) {
            if (request.opcode == HIOS_BLOCK_SERVICE_OP_READ)
                memcpy(shared->data, staging, response.bytes_transferred);
            shared->data_bytes = response.bytes_transferred;
        } else if (request.opcode != HIOS_BLOCK_SERVICE_OP_READ) {
            shared->data_bytes = 0u;
        }
        memcpy(&shared->response, &response, sizeof(response));
        shared->transport_status = (uint32_t)(int32_t)status;
        if (badge == HIOS_BLOCK_TCB_VFS_READ_CLIENT_BADGE) {
            /* Publish post-seal READs; the STOP path checks the final count. */
            shared->sequence = vfs_read_sequence;
        } else if (badge == HIOS_BLOCK_TCB_VFS_WRITE_CLIENT_BADGE) {
            shared->sequence = vfs_write_sequence;
        }
        __asm__ volatile("mfence" ::: "memory");
        hios_block_tcb_reply((uintptr_t)(intptr_t)status);
    }

    if (full_sequence != HIOS_BLOCK_TCB_FULL_REQUEST_COUNT ||
        read_sequence != HIOS_BLOCK_TCB_READ_REQUEST_COUNT ||
        vfs_info_seen != 1u ||
        vfs_recovery_info_seen != 1u ||
        vfs_recovery_sealed == 0u ||
        vfs_recovery_sequence == 0u ||
        shared->vfs_recovery_sealed != 1u ||
        vfs_read_sequence == 0u ||
        vfs_read_sequence > HIOS_BLOCK_TCB_VFS_READ_MAX_REQUESTS ||
        vfs_write_info_seen != 1u ||
        vfs_write_sequence == 0u ||
        vfs_write_sequence > HIOS_BLOCK_TCB_VFS_WRITE_MAX_REQUESTS)
        hios_block_tcb_fail(shared, 12u);
    shared->sequence = vfs_read_sequence;
    __asm__ volatile("mfence" ::: "memory");
    if (hios_block_service_revoke(
            &service, read_session) != HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_revoke(
            &service, vfs_read_session) != HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_revoke(
            &service, vfs_write_session) != HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_revoke(
            &service, session) != HIOS_BLOCK_SERVICE_OK)
        hios_block_tcb_fail(shared, 7u);
    shared->vfs_write_session = 0u;

    shared->transport_status = 0u;
    __asm__ volatile("mfence" ::: "memory");
    shared->marker = HIOS_BLOCK_TCB_DONE_MARKER;
    __asm__ volatile("mfence" ::: "memory");
    hios_block_tcb_reply(0u);
    for (;;) seL4_Yield();
}
