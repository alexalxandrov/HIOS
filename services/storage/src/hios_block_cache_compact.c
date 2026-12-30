/* HIOS single-line freestanding read-through block cache. SPDX-License-Identifier: MIT. */
#include "hios_block_cache.h"
#include <stdint.h>
#include <string.h>

static int overlaps(const void *a, size_t an, const void *b, size_t bn)
{
    const uintptr_t x = (uintptr_t)a;
    const uintptr_t y = (uintptr_t)b;
    if (an > UINTPTR_MAX - x || bn > UINTPTR_MAX - y) return 1;
    return x < y + bn && y < x + an;
}

static int read_one(void *context, uint64_t lba, uint32_t count,
                    void *destination, size_t bytes)
{
    hios_block_cache_t *c = context;
    if (c == NULL || c->active != 1u || c->capacity != 1u ||
        c->entries == NULL || c->storage == NULL || c->block_size == 0u ||
        destination == NULL || count == 0u ||
        (size_t)count > (size_t)-1 / c->block_size ||
        bytes != (size_t)count * c->block_size ||
        lba >= c->backing.block_count ||
        (uint64_t)count > c->backing.block_count - lba ||
        overlaps(c, sizeof(*c), destination, bytes) ||
        overlaps(&c->backing, sizeof(c->backing), destination, bytes) ||
        overlaps(c->entries, sizeof(*c->entries), destination, bytes) ||
        overlaps(c->storage, c->storage_bytes, destination, bytes))
        return -1;

    uint8_t *out = destination;
    for (uint32_t n = 0u; n < count; ++n) {
        const uint64_t key = lba + n;
        if (c->entries[0].valid == 0u || c->entries[0].lba != key) {
            const int was_valid = c->entries[0].valid == 1u;
            c->entries[0].valid = 0u;
            if (c->misses != UINT64_MAX) ++c->misses;
            if (c->provider_reads != UINT64_MAX) ++c->provider_reads;
            if (hios_block_read(&c->backing, key, 1u,
                                c->storage, c->block_size) != HIOS_BLOCK_OK) {
                memset(c->storage, 0, c->block_size);
                if (c->provider_failures != UINT64_MAX)
                    ++c->provider_failures;
                return -1;
            }
            if (was_valid && c->evictions != UINT64_MAX) ++c->evictions;
            c->entries[0].lba = key;
            c->entries[0].valid = 1u;
        } else if (c->hits != UINT64_MAX) {
            ++c->hits;
        }
        memcpy(out + (size_t)n * c->block_size, c->storage, c->block_size);
    }
    return 0;
}

int hios_block_cache_init(hios_block_cache_t *c,
    const hios_block_device_t *backing, uint64_t generation,
    hios_block_cache_entry_t *entries, uint32_t capacity,
    void *storage, size_t storage_bytes)
{
    if (c == NULL || backing == NULL || entries == NULL || storage == NULL ||
        capacity != 1u || generation == 0u ||
        hios_block_device_validate(backing) != HIOS_BLOCK_OK ||
        storage_bytes < backing->block_size)
        return -1;
    const size_t required = backing->block_size;
    if (overlaps(c, sizeof(*c), backing, sizeof(*backing)) ||
        overlaps(c, sizeof(*c), entries, sizeof(*entries)) ||
        overlaps(c, sizeof(*c), storage, required) ||
        overlaps(backing, sizeof(*backing), entries, sizeof(*entries)) ||
        overlaps(backing, sizeof(*backing), storage, required) ||
        overlaps(entries, sizeof(*entries), storage, required) ||
        (backing->context != NULL &&
         (overlaps(backing->context, 1u, c, sizeof(*c)) ||
          overlaps(backing->context, 1u, backing, sizeof(*backing)) ||
          overlaps(backing->context, 1u, entries, sizeof(*entries)) ||
          overlaps(backing->context, 1u, storage, required))))
        return -1;

    memset(c, 0, sizeof(*c));
    memset(entries, 0, sizeof(*entries));
    c->backing = *backing;
    c->entries = entries;
    c->storage = storage;
    c->storage_bytes = required;
    c->capacity = 1u;
    c->block_size = backing->block_size;
    c->device_generation = generation;
    c->active = 1u;
    return 0;
}

int hios_block_cache_make_device(hios_block_cache_t *c,
                                 hios_block_device_t *device)
{
    if (c == NULL || device == NULL || c->active != 1u ||
        c->capacity != 1u || c->block_size == 0u ||
        c->entries == NULL || c->storage == NULL)
        return -1;
    if (overlaps(c, sizeof(*c), device, sizeof(*device)) ||
        overlaps(&c->backing, sizeof(c->backing), device, sizeof(*device)) ||
        overlaps(c->entries, sizeof(*c->entries), device, sizeof(*device)) ||
        overlaps(c->storage, c->storage_bytes, device, sizeof(*device)))
        return -1;

    device->context = c;
    device->block_count = c->backing.block_count;
    device->block_size = c->block_size;
    device->max_transfer_blocks = c->backing.max_transfer_blocks;
    device->read = read_one;
    return hios_block_device_validate(device) == HIOS_BLOCK_OK ? 0 : -1;
}

hios_block_status_t hios_block_cache_invalidate(
    hios_block_cache_t *c, uint64_t first, uint64_t count)
{
    if (c == NULL || c->active != 1u || c->entries == NULL ||
        c->storage == NULL || count == 0u)
        return HIOS_BLOCK_BAD_ARGUMENT;
    if (first >= c->backing.block_count ||
        count > c->backing.block_count - first)
        return HIOS_BLOCK_OUT_OF_RANGE;
    if (c->entries[0].valid != 0u && c->entries[0].lba >= first &&
        c->entries[0].lba - first < count) {
        c->entries[0].valid = 0u;
        c->entries[0].lba = 0u;
        c->entries[0].last_use = 0u;
        memset(c->storage, 0, c->block_size);
    }
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_cache_invalidate_all(hios_block_cache_t *c)
{
    if (c == NULL || c->active != 1u || c->entries == NULL ||
        c->storage == NULL)
        return HIOS_BLOCK_BAD_ARGUMENT;
    c->entries[0].valid = 0u;
    c->entries[0].lba = 0u;
    c->entries[0].last_use = 0u;
    memset(c->storage, 0, c->block_size);
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_cache_shutdown(hios_block_cache_t *c)
{
    if (c == NULL || c->active != 1u) return HIOS_BLOCK_BAD_ARGUMENT;
    (void)hios_block_cache_invalidate_all(c);
    c->active = 0u;
    c->backing.context = NULL;
    c->backing.read = NULL;
    return HIOS_BLOCK_OK;
}
