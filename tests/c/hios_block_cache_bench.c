/* HIOS bounded block-cache deterministic microbenchmark. SPDX-License-Identifier: MIT. */
#include "hios_block_cache.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define BLOCK_SIZE 512u
#define BLOCK_COUNT 256u
#define HOT_BLOCKS 8u
#define BATCHES 31u
#define OPERATIONS_PER_BATCH 10000u

typedef struct {
    uint8_t bytes[BLOCK_SIZE * BLOCK_COUNT];
    uint64_t reads;
} image_t;

static int image_read(void *context, uint64_t lba, uint32_t count,
                      void *destination, size_t bytes)
{
    image_t *image = context;
    if (image == NULL || destination == NULL || count == 0u ||
        lba >= BLOCK_COUNT || (uint64_t)count > BLOCK_COUNT - lba ||
        bytes != (size_t)count * BLOCK_SIZE)
        return -1;
    ++image->reads;
    memcpy(destination, image->bytes + (size_t)lba * BLOCK_SIZE, bytes);
    return 0;
}

static void sort(double values[BATCHES])
{
    for (size_t i = 1u; i < BATCHES; ++i) {
        const double value = values[i];
        size_t j = i;
        while (j > 0u && values[j - 1u] > value) {
            values[j] = values[j - 1u];
            --j;
        }
        values[j] = value;
    }
}

static int workload(const hios_block_device_t *device,
                    double samples[BATCHES], uint64_t *checksum)
{
    uint8_t block[BLOCK_SIZE];
    uint64_t sum = 0u;
    for (size_t batch = 0u; batch < BATCHES; ++batch) {
        const clock_t start = clock();
        if (start == (clock_t)-1) return -1;
        for (uint32_t operation = 0u;
             operation < OPERATIONS_PER_BATCH; ++operation) {
            const uint64_t lba = (uint64_t)(operation % HOT_BLOCKS);
            if (hios_block_read(device, lba, 1u, block, sizeof(block)) !=
                HIOS_BLOCK_OK)
                return -1;
            sum += block[(operation * 13u) % BLOCK_SIZE];
        }
        const clock_t end = clock();
        if (end == (clock_t)-1 || end < start) return -1;
        samples[batch] = (double)(end - start) /
                         (double)OPERATIONS_PER_BATCH;
    }
    *checksum = sum;
    return 0;
}

int main(void)
{
    image_t image;
    hios_block_device_t backing;
    hios_block_device_t cached_device;
    hios_block_cache_t cache;
    hios_block_cache_entry_t entries[HOT_BLOCKS];
    uint8_t cache_storage[HOT_BLOCKS * BLOCK_SIZE];
    double baseline[BATCHES], cached[BATCHES];
    uint64_t baseline_checksum = 0u, cached_checksum = 0u;

    memset(&image, 0, sizeof(image));
    for (size_t i = 0u; i < sizeof(image.bytes); ++i)
        image.bytes[i] = (uint8_t)((i * 31u + 11u) & 0xffu);
    backing.context = &image;
    backing.block_count = BLOCK_COUNT;
    backing.block_size = BLOCK_SIZE;
    backing.max_transfer_blocks = 1u;
    backing.read = image_read;

    if (workload(&backing, baseline, &baseline_checksum) != 0)
        return 1;
    const uint64_t baseline_provider_reads = image.reads;

    if (hios_block_cache_init(&cache, &backing, 7u, entries, HOT_BLOCKS,
                              cache_storage, sizeof(cache_storage)) != 0 ||
        hios_block_cache_make_device(&cache, &cached_device) != 0 ||
        workload(&cached_device, cached, &cached_checksum) != 0)
        return 2;
    if (baseline_checksum != cached_checksum ||
        cache.provider_reads != HOT_BLOCKS ||
        cache.hits != (uint64_t)BATCHES * OPERATIONS_PER_BATCH - HOT_BLOCKS ||
        cache.provider_failures != 0u)
        return 3;

    sort(baseline);
    sort(cached);
    printf("HIOS_BLOCK_CACHE_BENCH workload=8-hot-metadata-lbas batches=%u ops_per_batch=%u\n",
           BATCHES, OPERATIONS_PER_BATCH);
    printf("baseline_provider_reads=%llu cached_provider_reads=%llu provider_read_reduction=%.5f\n",
           (unsigned long long)baseline_provider_reads,
           (unsigned long long)cache.provider_reads,
           1.0 - (double)cache.provider_reads /
                     (double)baseline_provider_reads);
    printf("cache_hits=%llu cache_misses=%llu cache_evictions=%llu\n",
           (unsigned long long)cache.hits,
           (unsigned long long)cache.misses,
           (unsigned long long)cache.evictions);
    printf("cpu_clock_ticks_per_op median_baseline=%.6f p95_baseline=%.6f median_cached=%.6f p95_cached=%.6f\n",
           baseline[BATCHES / 2u], baseline[29u],
           cached[BATCHES / 2u], cached[29u]);
    printf("checksums_equal=1 device_generation=%llu cache_bytes=%zu\n",
           (unsigned long long)cache.device_generation,
           sizeof(cache_storage) + sizeof(entries));
    return hios_block_cache_shutdown(&cache) == HIOS_BLOCK_OK ? 0 : 4;
}
