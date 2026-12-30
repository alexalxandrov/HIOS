/* HIOS Block Service client adapter tests. SPDX-License-Identifier: MIT. */
#include "hios_block_service_client.h"

#include <stdio.h>
#include <string.h>

#define IMAGE_BLOCK_SIZE 512u
#define IMAGE_BLOCK_COUNT 64u
#define IMAGE_BYTES (IMAGE_BLOCK_SIZE * IMAGE_BLOCK_COUNT)

typedef struct {
    uint8_t bytes[IMAGE_BYTES];
} image_t;

static unsigned checks;
#define CHECK(e) do { \
    ++checks; \
    if (!(e)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #e); \
        return 1; \
    } \
} while (0)

static hios_block_provider_status_t image_write_denied(
    void *context, uint64_t lba, uint32_t count, const void *buffer,
    size_t requested, size_t *completed)
{
    (void)context; (void)lba; (void)count; (void)buffer; (void)requested;
    *completed = 0u;
    return HIOS_BLOCK_PROVIDER_IO_ERROR;
}

static hios_block_provider_status_t image_flush_denied(void *context)
{
    (void)context;
    return HIOS_BLOCK_PROVIDER_IO_ERROR;
}

static hios_block_provider_status_t image_read(
    void *context, uint64_t lba, uint32_t count, void *buffer,
    size_t requested, size_t *completed)
{
    image_t *image = context;
    const size_t expected = (size_t)count * IMAGE_BLOCK_SIZE;
    *completed = 0u;
    if (image == NULL || buffer == NULL || count == 0u ||
        lba >= IMAGE_BLOCK_COUNT || count > IMAGE_BLOCK_COUNT - lba ||
        requested != expected)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    memcpy(buffer, image->bytes + (size_t)lba * IMAGE_BLOCK_SIZE, expected);
    *completed = expected;
    return HIOS_BLOCK_PROVIDER_OK;
}

int main(void)
{
    image_t image;
    hios_block_provider_t provider;
    hios_block_service_t service;
    hios_block_service_client_t client;
    hios_block_service_client_t bad_client;
    hios_block_device_t device;
    uint8_t staging[IMAGE_BLOCK_SIZE * 2u];
    uint8_t output[IMAGE_BLOCK_SIZE * 5u];
    uint8_t bad_staging[IMAGE_BLOCK_SIZE];
    uint64_t session = 0u;

    for (size_t i = 0u; i < sizeof(image.bytes); ++i)
        image.bytes[i] = (uint8_t)((i * 17u + 3u) & 0xffu);
    memset(&provider, 0, sizeof(provider));
    provider.context = &image;
    provider.context_bytes = sizeof(image);
    provider.device_id = UINT64_C(0x48494f53434c4e54);
    provider.block_count = IMAGE_BLOCK_COUNT;
    provider.generation = 4u;
    provider.block_size = IMAGE_BLOCK_SIZE;
    provider.max_transfer_blocks = 8u;
    provider.read = image_read;
    /* Required provider hooks exist, but the granted session is READ-only. */
    provider.write = image_write_denied;
    provider.flush = image_flush_denied;

    CHECK(hios_block_service_init(&service, &provider, 9u) ==
          HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_service_grant(
          &service, UINT64_C(0xb22), UINT64_C(0x1001), 2u,
          4u, 16u, HIOS_BLOCK_SERVICE_RIGHT_READ, &session) ==
          HIOS_BLOCK_SERVICE_OK);
    CHECK(session != 0u);

    CHECK(hios_block_service_client_init(
          &client, hios_block_service_client_dispatch_direct, &service,
          UINT64_C(0xb22), session, 16u, IMAGE_BLOCK_SIZE, 8u,
          staging, sizeof(staging)) == 0);
    CHECK(client.max_transfer_blocks == 2u);
    CHECK(hios_block_service_client_make_device(&client, &device) == 0);
    CHECK(hios_block_device_validate(&device) == HIOS_BLOCK_OK);
    CHECK(device.max_transfer_blocks == HIOS_BLOCK_MAX_TRANSFER_BLOCKS);

    memset(output, 0, sizeof(output));
    CHECK(hios_block_read(&device, 1u, 5u, output, sizeof(output)) ==
          HIOS_BLOCK_OK);
    CHECK(memcmp(output, image.bytes + 5u * IMAGE_BLOCK_SIZE,
                 sizeof(output)) == 0);
    CHECK(client.next_sequence == 4u);

    /* Volume bounds are checked locally and do not consume a service sequence. */
    CHECK(hios_block_read(&device, 15u, 2u, output,
          IMAGE_BLOCK_SIZE * 2u) == HIOS_BLOCK_OUT_OF_RANGE);
    CHECK(client.active == 1u && client.next_sequence == 4u);

    /* Wrong kernel-derived badge fails closed and retires this client adapter. */
    CHECK(hios_block_service_client_init(
          &bad_client, hios_block_service_client_dispatch_direct, &service,
          UINT64_C(0xdead), session, 16u, IMAGE_BLOCK_SIZE, 1u,
          bad_staging, sizeof(bad_staging)) == 0);
    hios_block_device_t bad_device;
    CHECK(hios_block_service_client_make_device(&bad_client, &bad_device) == 0);
    CHECK(hios_block_read(&bad_device, 0u, 1u, output,
          IMAGE_BLOCK_SIZE) == HIOS_BLOCK_IO_ERROR);
    CHECK(bad_client.active == 0u);

    CHECK(hios_block_service_revoke(&service, session) ==
          HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_read(&device, 0u, 1u, output,
          IMAGE_BLOCK_SIZE) == HIOS_BLOCK_IO_ERROR);
    CHECK(client.active == 0u);

    printf("HIOS_BLOCK_SERVICE_CLIENT_TEST_PASS checks=%u sequences=3 chunk_blocks=2 badge_bound=1 read_only=1\n",
           checks);
    return 0;
}
