/* HIOS compact single-line cache tests. SPDX-License-Identifier: MIT. */
#include "hios_block_cache.h"

#include <stdio.h>
#include <string.h>

#define BS 512u
#define BC 8u

typedef struct { uint8_t image[BS * BC]; uint32_t reads; uint64_t fail; } fixture_t;
static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

static int read_block(void *context, uint64_t lba, uint32_t count,
                      void *out, size_t bytes)
{
    fixture_t *f = context;
    if (f == NULL || out == NULL || count != 1u || lba >= BC || bytes != BS)
        return -1;
    ++f->reads;
    if (lba == f->fail) return -1;
    memcpy(out, f->image + (size_t)lba * BS, bytes);
    return 0;
}

int main(void)
{
    fixture_t f;
    hios_block_device_t raw = {0}, cached = {0};
    hios_block_cache_t cache;
    hios_block_cache_entry_t entry;
    uint8_t storage[BS], out[BS];

    memset(&f, 0, sizeof(f));
    for (size_t i = 0u; i < sizeof(f.image); ++i)
        f.image[i] = (uint8_t)(i * 17u + 9u);
    raw.context = &f; raw.block_count = BC; raw.block_size = BS;
    raw.max_transfer_blocks = 1u; raw.read = read_block;

    CHECK(hios_block_cache_init(&cache, &raw, 5u, &entry, 1u,
                                storage, sizeof(storage)) == 0);
    CHECK(hios_block_cache_make_device(&cache, &cached) == 0);
    CHECK(cached.block_count == BC && cached.block_size == BS);
    CHECK(hios_block_read(&cached, 2u, 1u, out, BS) == HIOS_BLOCK_OK);
    CHECK(memcmp(out, f.image + 2u * BS, BS) == 0);
    CHECK(f.reads == 1u && cache.misses == 1u);
    CHECK(hios_block_read(&cached, 2u, 1u, storage, BS) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(hios_block_read(&cached, 2u, 1u, &entry, BS) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(hios_block_read(&cached, 2u, 1u, &cache, BS) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(hios_block_read(&cached, 2u, 1u, out, BS) == HIOS_BLOCK_OK);
    CHECK(f.reads == 1u && cache.hits == 1u);
    CHECK(hios_block_read(&cached, 3u, 1u, out, BS) == HIOS_BLOCK_OK);
    CHECK(f.reads == 2u && cache.evictions == 1u);
    CHECK(hios_block_cache_invalidate(&cache, 3u, 1u) == HIOS_BLOCK_OK);
    CHECK(hios_block_read(&cached, 3u, 1u, out, BS) == HIOS_BLOCK_OK);
    CHECK(f.reads == 3u);
    CHECK(hios_block_cache_invalidate(&cache, BC, 1u) ==
          HIOS_BLOCK_OUT_OF_RANGE);
    CHECK(hios_block_cache_invalidate(&cache, 0u, 0u) ==
          HIOS_BLOCK_BAD_ARGUMENT);
    f.fail = 4u;
    CHECK(hios_block_read(&cached, 4u, 1u, out, BS) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(cache.provider_failures == 1u);
    CHECK(hios_block_cache_invalidate_all(&cache) == HIOS_BLOCK_OK);
    CHECK(hios_block_cache_shutdown(&cache) == HIOS_BLOCK_OK);
    CHECK(hios_block_read(&cached, 2u, 1u, out, BS) ==
          HIOS_BLOCK_IO_ERROR);
    CHECK(hios_block_cache_shutdown(&cache) == HIOS_BLOCK_BAD_ARGUMENT);
    CHECK(hios_block_cache_init(&cache, &raw, 5u, &entry, 2u,
                                storage, sizeof(storage)) != 0);
    CHECK(hios_block_cache_init(&cache, &raw, 5u, &entry, 1u,
                                &cache, sizeof(cache)) != 0);
    CHECK(hios_block_cache_init(&cache, &raw, 5u,
                                (hios_block_cache_entry_t *)(void *)&cache,
                                1u, storage, sizeof(storage)) != 0);
    printf("HIOS_BLOCK_CACHE_COMPACT_TEST_PASS checks=%u capacity=1 invalidation=1 fail_closed=1\n",
           checks);
    return 0;
}
