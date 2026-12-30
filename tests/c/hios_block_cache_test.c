/* HIOS bounded read-through block cache tests. SPDX-License-Identifier: MIT. */
#include "hios_block_cache.h"

#include <stdio.h>
#include <string.h>

#define BLOCK_SIZE 512u
#define BLOCK_COUNT 32u
#define IMAGE_BYTES (BLOCK_SIZE * BLOCK_COUNT)

typedef struct {
    uint8_t bytes[IMAGE_BYTES];
    uint32_t reads;
    uint64_t fail_lba;
    uint8_t fail_enabled;
} image_t;

static unsigned checks;
#define CHECK(e) do { \
    ++checks; \
    if (!(e)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #e); \
        return 1; \
    } \
} while (0)

static int image_read(void *context, uint64_t lba, uint32_t count,
                      void *destination, size_t bytes)
{
    image_t *image = context;
    if (image == NULL || destination == NULL || count == 0u ||
        lba >= BLOCK_COUNT || count > BLOCK_COUNT - lba ||
        bytes != (size_t)count * BLOCK_SIZE)
        return -1;
    ++image->reads;
    if (image->fail_enabled != 0u && image->fail_lba >= lba &&
        image->fail_lba < lba + count)
        return -1;
    memcpy(destination, image->bytes + (size_t)lba * BLOCK_SIZE, bytes);
    return 0;
}

int main(void)
{
    image_t image;
    hios_block_device_t backing;
    hios_block_device_t cached_device;
    hios_block_cache_t cache;
    hios_block_cache_entry_t entries[3];
    uint8_t storage[3u * BLOCK_SIZE];
    uint8_t output[4u * BLOCK_SIZE];
    uint8_t expected[4u * BLOCK_SIZE];

    memset(&image, 0, sizeof(image));
    for (size_t i = 0u; i < sizeof(image.bytes); ++i)
        image.bytes[i] = (uint8_t)((i * 29u + 7u) & 0xffu);
    backing.context = &image;
    backing.block_count = BLOCK_COUNT;
    backing.block_size = BLOCK_SIZE;
    backing.max_transfer_blocks = 8u;
    backing.read = image_read;

    CHECK(hios_block_cache_init(&cache, &backing, 1u, entries, 3u,
                                storage, sizeof(storage)) == 0);
    CHECK(hios_block_cache_make_device(&cache, &cached_device) == 0);
    CHECK(hios_block_device_validate(&cached_device) == HIOS_BLOCK_OK);
    CHECK(cached_device.block_count == backing.block_count);
    CHECK(cached_device.block_size == backing.block_size);
    CHECK(cache.device_generation == 1u);
    CHECK(hios_block_read(&cached_device, 0u, 1u, storage, BLOCK_SIZE) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(hios_block_read(&cached_device, 0u, 1u, entries, BLOCK_SIZE) ==
          HIOS_BLOCK_IO_ERROR);

    /* Cold read fetches provider data once; caller gets exact bytes. */
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    memcpy(expected, image.bytes + 2u * BLOCK_SIZE, BLOCK_SIZE);
    CHECK(memcmp(output, expected, BLOCK_SIZE) == 0);
    CHECK(image.reads == 1u && cache.misses == 1u &&
          cache.provider_reads == 1u && cache.hits == 0u);

    /* Hot read is byte-identical and must not reach the provider again. */
    memset(output, 0, BLOCK_SIZE);
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(memcmp(output, expected, BLOCK_SIZE) == 0);
    CHECK(image.reads == 1u && cache.hits == 1u);

    /* Multi-block requests preserve order and populate each missed block. */
    CHECK(hios_block_read(&cached_device, 3u, 2u, output, 2u * BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(memcmp(output, image.bytes + 3u * BLOCK_SIZE,
                 2u * BLOCK_SIZE) == 0);
    CHECK(cache.provider_reads == 3u);

    /* LRU hit on block 2 means block 3 is the first deterministic victim. */
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(hios_block_read(&cached_device, 5u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(cache.evictions == 1u);
    CHECK(hios_block_read(&cached_device, 3u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(cache.evictions == 2u);

    /* Without invalidation the cache serves old bytes after an external write. */
    const uint8_t old_byte = image.bytes[2u * BLOCK_SIZE];
    image.bytes[2u * BLOCK_SIZE] ^= UINT8_C(0xff);
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(output[0] == old_byte);

    /* Invalidation forces the changed LBA to be fetched from the provider. */
    CHECK(hios_block_cache_invalidate(&cache, 2u, 1u) == HIOS_BLOCK_OK);
    const uint32_t reads_before = image.reads;
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(image.reads == reads_before + 1u);
    CHECK(output[0] == image.bytes[2u * BLOCK_SIZE]);
    CHECK(hios_block_cache_invalidate(&cache, 0u, BLOCK_COUNT + 1u) ==
          HIOS_BLOCK_OUT_OF_RANGE);
    CHECK(hios_block_cache_invalidate(&cache, 0u, 0u) ==
          HIOS_BLOCK_BAD_ARGUMENT);

    /* Provider failure never creates a valid cache entry and is retriable. */
    image.fail_enabled = 1u;
    image.fail_lba = 9u;
    CHECK(hios_block_read(&cached_device, 9u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(cache.provider_failures == 1u);
    image.fail_enabled = 0u;
    CHECK(hios_block_read(&cached_device, 9u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(memcmp(output, image.bytes + 9u * BLOCK_SIZE, BLOCK_SIZE) == 0);

    /* Whole-cache invalidation, then one fresh provider read. */
    CHECK(hios_block_cache_invalidate_all(&cache) == HIOS_BLOCK_OK);
    const uint32_t all_reads_before = image.reads;
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(image.reads == all_reads_before + 1u);

    /* LRU timestamps never wrap into a falsely-hot or uninitialized state. */
    cache.logical_clock = UINT64_MAX;
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_OK);
    CHECK(cache.logical_clock == 2u);
    CHECK(cache.entries[0].last_use != 0u ||
          cache.entries[1].last_use != 0u ||
          cache.entries[2].last_use != 0u);

    /* Initialization rejects overlapping/undersized/unbounded storage. */
    hios_block_cache_t bad_cache;
    hios_block_cache_entry_t bad_entries[2];
    uint8_t bad_storage[BLOCK_SIZE];
    CHECK(hios_block_cache_init(&bad_cache, &backing, 1u, bad_entries, 2u,
                                bad_storage, sizeof(bad_storage)) != 0);
    CHECK(hios_block_cache_init(&bad_cache, &backing, 0u, bad_entries, 1u,
                                bad_storage, sizeof(bad_storage)) != 0);
    CHECK(hios_block_cache_init(&bad_cache, &backing, 1u, bad_entries,
                                HIOS_BLOCK_CACHE_MAX_ENTRIES + 1u,
                                bad_storage, sizeof(bad_storage)) != 0);
    CHECK(hios_block_cache_init(&bad_cache, &backing, 1u, bad_entries, 1u,
                                &bad_cache, sizeof(bad_cache)) != 0);

    CHECK(hios_block_cache_shutdown(&cache) == HIOS_BLOCK_OK);
    CHECK(hios_block_read(&cached_device, 2u, 1u, output, BLOCK_SIZE) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(hios_block_cache_shutdown(&cache) == HIOS_BLOCK_BAD_ARGUMENT);

    printf("HIOS_BLOCK_CACHE_TEST_PASS checks=%u capacity=3 read_through=1 lru=1 invalidation=1 fail_closed=1\n",
           checks);
    return 0;
}
