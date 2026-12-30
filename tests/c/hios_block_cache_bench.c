/* HIOS bounded block-cache benchmark through Block Service dispatch. SPDX-License-Identifier: MIT. */
#include "hios_block_cache.h"
#include "hios_block_service_client.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define BLOCK_SIZE 512u
#define BLOCK_COUNT 256u
#define HOT_BLOCKS 8u
#define BATCHES 31u
#define OPERATIONS_PER_BATCH 10000u
#define CLIENT_BADGE UINT64_C(0xb28)
#define VOLUME_ID UINT64_C(0x48494f5342434845)

typedef struct {
    uint8_t bytes[BLOCK_SIZE * BLOCK_COUNT];
    uint64_t reads;
} image_t;

static hios_block_provider_status_t image_read(
    void *context, uint64_t lba, uint32_t count, void *destination,
    size_t requested, size_t *completed)
{
    image_t *image = context;
    *completed = 0u;
    if (image == NULL || destination == NULL || count == 0u ||
        lba >= BLOCK_COUNT || (uint64_t)count > BLOCK_COUNT - lba ||
        requested != (size_t)count * BLOCK_SIZE)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    ++image->reads;
    memcpy(destination, image->bytes + (size_t)lba * BLOCK_SIZE, requested);
    *completed = requested;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t image_write_denied(
    void *context, uint64_t lba, uint32_t count, const void *source,
    size_t requested, size_t *completed)
{
    (void)context; (void)lba; (void)count; (void)source; (void)requested;
    *completed = 0u;
    return HIOS_BLOCK_PROVIDER_IO_ERROR;
}

static hios_block_provider_status_t image_flush_denied(void *context)
{
    (void)context;
    return HIOS_BLOCK_PROVIDER_IO_ERROR;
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
    hios_block_provider_t provider;
    hios_block_service_t service;
    hios_block_service_client_t client;
    hios_block_device_t backing;
    hios_block_device_t cached_device;
    hios_block_cache_t cache;
    hios_block_cache_entry_t entries[HOT_BLOCKS];
    uint8_t staging[BLOCK_SIZE];
    uint8_t cache_storage[HOT_BLOCKS * BLOCK_SIZE];
    double baseline[BATCHES], cached[BATCHES];
    uint64_t baseline_checksum = 0u, cached_checksum = 0u;
    uint64_t session = 0u;

    memset(&image, 0, sizeof(image));
    for (size_t i = 0u; i < sizeof(image.bytes); ++i)
        image.bytes[i] = (uint8_t)((i * 31u + 11u) & 0xffu);
    memset(&provider, 0, sizeof(provider));
    provider.context = &image;
    provider.context_bytes = sizeof(image);
    provider.device_id = VOLUME_ID;
    provider.block_count = BLOCK_COUNT;
    provider.generation = 7u;
    provider.block_size = BLOCK_SIZE;
    provider.max_transfer_blocks = 1u;
    provider.read = image_read;
    provider.write = image_write_denied;
    provider.flush = image_flush_denied;

    if (hios_block_service_init(&service, &provider, 3u) !=
        HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_grant(&service, CLIENT_BADGE, VOLUME_ID, 7u,
            0u, BLOCK_COUNT, HIOS_BLOCK_SERVICE_RIGHT_READ, &session) !=
        HIOS_BLOCK_SERVICE_OK ||
        hios_block_service_client_init(
            &client, hios_block_service_client_dispatch_direct, &service,
            CLIENT_BADGE, session, BLOCK_COUNT, BLOCK_SIZE, 1u,
            staging, sizeof(staging)) != 0 ||
        hios_block_service_client_make_device(&client, &backing) != 0)
        return 1;

    if (workload(&backing, baseline, &baseline_checksum) != 0)
        return 2;
    const uint64_t baseline_provider_reads = image.reads;

    if (hios_block_cache_init(&cache, &backing, 7u, entries, HOT_BLOCKS,
                              cache_storage, sizeof(cache_storage)) != 0 ||
        hios_block_cache_make_device(&cache, &cached_device) != 0 ||
        workload(&cached_device, cached, &cached_checksum) != 0)
        return 3;
    const uint64_t cached_provider_reads = image.reads - baseline_provider_reads;
    if (baseline_checksum != cached_checksum ||
        cached_provider_reads != HOT_BLOCKS ||
        cache.provider_reads != HOT_BLOCKS ||
        cache.hits != (uint64_t)BATCHES * OPERATIONS_PER_BATCH - HOT_BLOCKS ||
        cache.provider_failures != 0u)
        return 4;

    sort(baseline);
    sort(cached);
    printf("HIOS_BLOCK_CACHE_BENCH workload=8-hot-metadata-lbas via=block-service-direct-dispatch batches=%u ops_per_batch=%u\n",
           BATCHES, OPERATIONS_PER_BATCH);
    printf("baseline_provider_reads=%llu cached_provider_reads=%llu provider_read_reduction=%.5f\n",
           (unsigned long long)baseline_provider_reads,
           (unsigned long long)cached_provider_reads,
           1.0 - (double)cached_provider_reads /
                     (double)baseline_provider_reads);
    printf("cache_hits=%llu cache_misses=%llu cache_evictions=%llu\n",
           (unsigned long long)cache.hits,
           (unsigned long long)cache.misses,
           (unsigned long long)cache.evictions);
    printf("cpu_clock_ticks_per_op median_baseline=%.6f p95_baseline=%.6f median_cached=%.6f p95_cached=%.6f\n",
           baseline[BATCHES / 2u], baseline[29u],
           cached[BATCHES / 2u], cached[29u]);
    printf("checksums_equal=1 device_generation=%llu cache_bytes=%zu provider_model=hosted_block_service_dispatch_not_seL4_IPC\n",
           (unsigned long long)cache.device_generation,
           sizeof(cache_storage) + sizeof(entries));
    return hios_block_cache_shutdown(&cache) == HIOS_BLOCK_OK ? 0 : 5;
}
