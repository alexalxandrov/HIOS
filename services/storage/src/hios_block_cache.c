/* HIOS bounded read-through block cache. SPDX-License-Identifier: MIT. */
#include "hios_block_cache.h"

#include <stdint.h>
#include <string.h>

static int overlaps(const void *left, size_t left_bytes,
                    const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static void increment_saturated(uint64_t *value)
{
    if (*value != UINT64_MAX) ++*value;
}

static uint8_t *entry_bytes(const hios_block_cache_t *cache, uint32_t index)
{
    return cache->storage + (size_t)index * cache->block_size;
}

/*
 * LRU stamps are strictly increasing during normal operation. On the
 * practically unreachable UINT64_MAX boundary, old entries are assigned one
 * common cold stamp and the current access receives stamp two. The stable
 * lowest-index tie break preserves bounded deterministic behavior without
 * arithmetic wrap or allocation.
 */
static uint64_t next_stamp(hios_block_cache_t *cache)
{
    if (cache->logical_clock == UINT64_MAX) {
        for (uint32_t i = 0u; i < cache->capacity; ++i) {
            if (cache->entries[i].valid != 0u)
                cache->entries[i].last_use = 1u;
        }
        cache->logical_clock = 1u;
    }
    ++cache->logical_clock;
    return cache->logical_clock;
}

static int cache_find(const hios_block_cache_t *cache, uint64_t lba)
{
    for (uint32_t i = 0u; i < cache->capacity; ++i) {
        if (cache->entries[i].valid != 0u &&
            cache->entries[i].lba == lba)
            return (int)i;
    }
    return -1;
}

static uint32_t cache_victim(hios_block_cache_t *cache, int *was_valid)
{
    uint32_t victim = 0u;
    uint64_t oldest = UINT64_MAX;
    *was_valid = 0;

    for (uint32_t i = 0u; i < cache->capacity; ++i) {
        const hios_block_cache_entry_t *entry = &cache->entries[i];
        if (entry->valid == 0u) {
            *was_valid = 0;
            return i;
        }
        if (entry->last_use < oldest) {
            oldest = entry->last_use;
            victim = i;
        }
    }
    *was_valid = 1;
    return victim;
}

static int block_cache_read(void *context, uint64_t lba, uint32_t block_count,
                            void *destination, size_t destination_bytes)
{
    hios_block_cache_t *cache = context;
    if (cache == NULL || cache->active != 1u ||
        cache->entries == NULL || cache->storage == NULL ||
        destination == NULL || block_count == 0u ||
        (size_t)block_count > (size_t)-1 / cache->block_size ||
        destination_bytes != (size_t)block_count * cache->block_size ||
        lba >= cache->backing.block_count ||
        (uint64_t)block_count > cache->backing.block_count - lba ||
        overlaps(cache, sizeof(*cache), destination, destination_bytes) ||
        overlaps(cache->entries,
                 (size_t)cache->capacity * sizeof(*cache->entries),
                 destination, destination_bytes) ||
        overlaps(cache->storage, cache->storage_bytes,
                 destination, destination_bytes))
        return -1;

    uint8_t *output = destination;
    for (uint32_t n = 0u; n < block_count; ++n) {
        const uint64_t current_lba = lba + n;
        int index = cache_find(cache, current_lba);
        if (index >= 0) {
            increment_saturated(&cache->hits);
            cache->entries[(uint32_t)index].last_use = next_stamp(cache);
            memcpy(output + (size_t)n * cache->block_size,
                   entry_bytes(cache, (uint32_t)index), cache->block_size);
            continue;
        }

        increment_saturated(&cache->misses);
        int was_valid = 0;
        const uint32_t victim = cache_victim(cache, &was_valid);
        hios_block_cache_entry_t *entry = &cache->entries[victim];
        entry->valid = 0u;

        increment_saturated(&cache->provider_reads);
        const hios_block_status_t status = hios_block_read(
            &cache->backing, current_lba, 1u, entry_bytes(cache, victim),
            cache->block_size);
        if (status != HIOS_BLOCK_OK) {
            memset(entry_bytes(cache, victim), 0, cache->block_size);
            increment_saturated(&cache->provider_failures);
            return -1;
        }

        if (was_valid) increment_saturated(&cache->evictions);
        entry->lba = current_lba;
        entry->last_use = next_stamp(cache);
        entry->valid = 1u;
        memcpy(output + (size_t)n * cache->block_size,
               entry_bytes(cache, victim), cache->block_size);
    }
    return 0;
}

int hios_block_cache_init(
    hios_block_cache_t *cache,
    const hios_block_device_t *backing,
    uint64_t device_generation,
    hios_block_cache_entry_t *entries,
    uint32_t capacity,
    void *storage,
    size_t storage_bytes)
{
    if (cache == NULL || backing == NULL || entries == NULL ||
        storage == NULL || capacity == 0u ||
        capacity > HIOS_BLOCK_CACHE_MAX_ENTRIES ||
        device_generation == 0u ||
        hios_block_device_validate(backing) != HIOS_BLOCK_OK)
        return -1;

    if ((size_t)capacity > (size_t)-1 / backing->block_size)
        return -1;
    const size_t required = (size_t)capacity * backing->block_size;
    if (storage_bytes < required ||
        overlaps(cache, sizeof(*cache), backing, sizeof(*backing)) ||
        overlaps(cache, sizeof(*cache), entries,
                 (size_t)capacity * sizeof(*entries)) ||
        overlaps(cache, sizeof(*cache), storage, required) ||
        overlaps(backing, sizeof(*backing), entries,
                 (size_t)capacity * sizeof(*entries)) ||
        overlaps(backing, sizeof(*backing), storage, required) ||
        overlaps(entries, (size_t)capacity * sizeof(*entries),
                 storage, required) ||
        (backing->context != NULL &&
         (overlaps(backing->context, 1u, cache, sizeof(*cache)) ||
          overlaps(backing->context, 1u, backing, sizeof(*backing)) ||
          overlaps(backing->context, 1u, entries,
                   (size_t)capacity * sizeof(*entries)) ||
          overlaps(backing->context, 1u, storage, required))))
        return -1;

    memset(cache, 0, sizeof(*cache));
    memset(entries, 0, (size_t)capacity * sizeof(*entries));
    cache->backing = *backing;
    cache->entries = entries;
    cache->storage = storage;
    cache->storage_bytes = required;
    cache->capacity = capacity;
    cache->block_size = backing->block_size;
    cache->device_generation = device_generation;
    cache->active = 1u;
    return 0;
}

int hios_block_cache_make_device(
    hios_block_cache_t *cache,
    hios_block_device_t *device)
{
    if (cache == NULL || device == NULL || cache->active != 1u ||
        cache->capacity == 0u || cache->block_size == 0u)
        return -1;
    if (overlaps(cache, sizeof(*cache), device, sizeof(*device)) ||
        overlaps(&cache->backing, sizeof(cache->backing),
                 device, sizeof(*device)) ||
        overlaps(cache->entries,
                 (size_t)cache->capacity * sizeof(*cache->entries),
                 device, sizeof(*device)) ||
        overlaps(cache->storage, cache->storage_bytes,
                 device, sizeof(*device)))
        return -1;

    device->context = cache;
    device->block_count = cache->backing.block_count;
    device->block_size = cache->block_size;
    device->max_transfer_blocks = cache->backing.max_transfer_blocks;
    device->read = block_cache_read;
    return hios_block_device_validate(device) == HIOS_BLOCK_OK ? 0 : -1;
}

hios_block_status_t hios_block_cache_invalidate(
    hios_block_cache_t *cache,
    uint64_t first_lba,
    uint64_t block_count)
{
    if (cache == NULL || cache->active != 1u || block_count == 0u)
        return HIOS_BLOCK_BAD_ARGUMENT;
    if (first_lba >= cache->backing.block_count ||
        block_count > cache->backing.block_count - first_lba)
        return HIOS_BLOCK_OUT_OF_RANGE;

    const uint64_t end = first_lba + block_count;
    for (uint32_t i = 0u; i < cache->capacity; ++i) {
        hios_block_cache_entry_t *entry = &cache->entries[i];
        if (entry->valid != 0u && entry->lba >= first_lba &&
            entry->lba < end) {
            entry->valid = 0u;
            entry->lba = 0u;
            entry->last_use = 0u;
            memset(entry_bytes(cache, i), 0, cache->block_size);
        }
    }
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_cache_invalidate_all(hios_block_cache_t *cache)
{
    if (cache == NULL || cache->active != 1u)
        return HIOS_BLOCK_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < cache->capacity; ++i) {
        cache->entries[i].valid = 0u;
        cache->entries[i].lba = 0u;
        cache->entries[i].last_use = 0u;
        memset(entry_bytes(cache, i), 0, cache->block_size);
    }
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_cache_shutdown(hios_block_cache_t *cache)
{
    if (cache == NULL || cache->active != 1u)
        return HIOS_BLOCK_BAD_ARGUMENT;
    (void)hios_block_cache_invalidate_all(cache);
    cache->active = 0u;
    cache->backing.context = NULL;
    cache->backing.read = NULL;
    return HIOS_BLOCK_OK;
}
