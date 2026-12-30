/* HIOS bounded read-through block cache. SPDX-License-Identifier: MIT. */
#ifndef HIOS_BLOCK_CACHE_H
#define HIOS_BLOCK_CACHE_H

#include "hios_block.h"

#define HIOS_BLOCK_CACHE_MAX_ENTRIES 1024u

typedef struct {
    uint64_t lba;
    uint64_t last_use;
    uint8_t valid;
    uint8_t reserved[7];
} hios_block_cache_entry_t;

typedef struct {
    hios_block_device_t backing; /* immutable snapshot of the authorized device */
    hios_block_cache_entry_t *entries; /* caller-owned metadata */
    uint8_t *storage; /* caller-owned, capacity * block_size bytes */
    size_t storage_bytes;
    uint32_t capacity;
    uint32_t hand;
    uint32_t block_size;
    uint64_t device_generation; /* caller-supplied mount/device generation */
    uint64_t logical_clock;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint64_t provider_reads;
    uint64_t provider_failures;
    uint8_t active;
    uint8_t reserved[7];
} hios_block_cache_t;

/*
 * Initialize a fixed-capacity read-through cache over an already-authorized
 * read-only block device. No rights are added. backing, entries and storage
 * are borrowed and must remain valid and unchanged for the cache lifetime.
 * The caller supplies a generation token and must create a new cache (or
 * invalidate all entries) whenever the underlying volume/device generation
 * changes. All calls must be externally serialized.
 *
 * The cache is read-through only: it never stores dirty blocks or writes to
 * the backing device. After any write, recovery/replay, ambiguous I/O result,
 * or external media change, invalidate the affected range (or all entries)
 * before reads resume. A failed provider read is never published as valid.
 */
int hios_block_cache_init(
    hios_block_cache_t *cache,
    const hios_block_device_t *backing,
    uint64_t device_generation,
    hios_block_cache_entry_t *entries,
    uint32_t capacity,
    void *storage,
    size_t storage_bytes);

/* Build an ordinary read-only block device whose callback uses this cache. */
int hios_block_cache_make_device(
    hios_block_cache_t *cache,
    hios_block_device_t *device);

/* Invalidate a half-open LBA range. count must be nonzero and in range. */
hios_block_status_t hios_block_cache_invalidate(
    hios_block_cache_t *cache,
    uint64_t first_lba,
    uint64_t block_count);

/* Invalidate the full cache; safe after writes, recovery, or remount. */
hios_block_status_t hios_block_cache_invalidate_all(
    hios_block_cache_t *cache);

/* Disable the adapter and scrub its metadata. Caller must stop all users first. */
hios_block_status_t hios_block_cache_shutdown(hios_block_cache_t *cache);

#endif
