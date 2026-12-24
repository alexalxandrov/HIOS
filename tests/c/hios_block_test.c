/*
 * Host tests for the bounded read-only block contract.
 * SPDX-License-Identifier: MIT
 */
#include "hios_block.h"

#include <stdio.h>
#include <string.h>

#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); ++failures; \
} } while (0)

static unsigned checks;
static unsigned failures;
static unsigned provider_calls;

static int failing_provider_read(
    void *context, uint64_t lba, uint32_t count,
    void *destination, size_t destination_size)
{
    (void)context;
    (void)lba;
    (void)count;
    (void)destination;
    (void)destination_size;
    ++provider_calls;
    return -1;
}

static const hios_block_provider_ops_t failing_ops = {
    .read_blocks = failing_provider_read
};

static void test_memory_backend_and_bounds(void)
{
    uint8_t image[16u * 512u];
    uint8_t output[4u * 512u];
    hios_mem_block_provider_t provider = {0};
    hios_block_device_t device = {0};
    hios_block_session_t session = {0};
    memset(image, 0, sizeof(image));
    for (size_t i = 0; i < sizeof(image); ++i) {
        image[i] = (uint8_t)(i * 17u + 3u);
    }
    CHECK(hios_mem_block_device_init(
        &device, &provider, image, sizeof(image), 512u, 4u, 7u) ==
        HIOS_BLOCK_OK);
    CHECK(device.geometry.block_count == 16u);
    CHECK(provider.logical_block_size == 512u);
    CHECK(hios_block_session_open(
        &device, HIOS_BLOCK_RIGHTS_READ_ONLY, 4u, &session) ==
        HIOS_BLOCK_OK);

    size_t bytes_read = 99u;
    memset(output, 0, sizeof(output));
    CHECK(hios_block_read(&session, 12u, 4u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_OK);
    CHECK(bytes_read == sizeof(output));
    CHECK(memcmp(output, image + 12u * 512u, sizeof(output)) == 0);

    memset(output, 0xa5, sizeof(output));
    bytes_read = 99u;
    CHECK(hios_block_read(&session, 15u, 2u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_OUT_OF_RANGE);
    CHECK(bytes_read == 0u);
    CHECK(output[0] == 0xa5u);

    CHECK(hios_block_read(&session, 0u, 0u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_ZERO_LENGTH);
    CHECK(hios_block_read(&session, 0u, 5u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_TRANSFER_TOO_LARGE);
    CHECK(hios_block_read(&session, 0u, 2u, output, 512u,
                          &bytes_read) == HIOS_BLOCK_BUFFER_TOO_SMALL);
    CHECK(hios_block_read(&session, UINT64_MAX, 1u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_OUT_OF_RANGE);

    CHECK(hios_block_device_advance_generation(&device) == HIOS_BLOCK_OK);
    CHECK(hios_block_read(&session, 0u, 1u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_STALE_GENERATION);
    hios_block_session_close(&session);
    CHECK(hios_block_read(&session, 0u, 1u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_BAD_SESSION);
}

static void test_rights_and_geometry(void)
{
    uint8_t image[4096];
    hios_mem_block_provider_t provider = {0};
    hios_block_device_t device = {0};
    hios_block_session_t session = {0};

    CHECK(hios_mem_block_device_init(
        &device, &provider, image, sizeof(image), 4096u, 1u, 1u) ==
        HIOS_BLOCK_OK);
    CHECK(hios_block_session_open(
        &device, HIOS_BLOCK_RIGHT_READ | 2u, 1u, &session) ==
        HIOS_BLOCK_BAD_RIGHTS);
    CHECK(hios_block_session_open(&device, 0u, 1u, &session) ==
          HIOS_BLOCK_BAD_RIGHTS);
    CHECK(hios_block_session_open(
        &device, HIOS_BLOCK_RIGHTS_READ_ONLY, 2u, &session) ==
        HIOS_BLOCK_TRANSFER_TOO_LARGE);
    CHECK(hios_block_session_open(
        &device, HIOS_BLOCK_RIGHTS_READ_ONLY, 1u, &session) ==
        HIOS_BLOCK_OK);
    CHECK(provider.logical_block_size == 4096u);
    hios_block_session_close(&session);

    CHECK(hios_mem_block_device_init(
        &device, &provider, image, sizeof(image) - 1u, 512u, 1u, 1u) ==
        HIOS_BLOCK_BAD_GEOMETRY);
    CHECK(hios_mem_block_device_init(
        &device, &provider, image, sizeof(image), 1024u, 1u, 1u) ==
        HIOS_BLOCK_BAD_GEOMETRY);
    CHECK(hios_mem_block_device_init(
        &device, &provider, image, sizeof(image), 512u, 0u, 1u) ==
        HIOS_BLOCK_BAD_GEOMETRY);
    CHECK(hios_mem_block_device_init(
        &device, &provider, image, sizeof(image), 512u, 1u, 0u) ==
        HIOS_BLOCK_BAD_GEOMETRY);
}

static void test_backend_failure_is_reported(void)
{
    hios_block_device_t device = {0};
    hios_block_session_t session = {0};
    hios_block_geometry_t geometry = {
        .logical_block_size = 512u,
        .max_transfer_blocks = 2u,
        .block_count = 8u,
        .generation = 3u
    };
    uint8_t output[512];
    size_t bytes_read = 99u;
    provider_calls = 0u;
    CHECK(hios_block_device_init(
        &device, &geometry, &failing_ops, &provider_calls) == HIOS_BLOCK_OK);
    CHECK(hios_block_session_open(
        &device, HIOS_BLOCK_RIGHTS_READ_ONLY, 2u, &session) ==
        HIOS_BLOCK_OK);
    CHECK(hios_block_read(&session, 0u, 1u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_IO_ERROR);
    CHECK(provider_calls == 1u);
    CHECK(bytes_read == 0u);
    CHECK(hios_block_read(&session, 8u, 1u, output, sizeof(output),
                          &bytes_read) == HIOS_BLOCK_OUT_OF_RANGE);
    CHECK(provider_calls == 1u);
}

static void test_generation_exhaustion(void)
{
    hios_block_device_t device = {0};
    hios_block_geometry_t geometry = {
        .logical_block_size = 512u,
        .max_transfer_blocks = 1u,
        .block_count = 1u,
        .generation = UINT64_MAX
    };
    hios_mem_block_provider_t provider = {0};
    uint8_t image[512];
    CHECK(hios_block_device_init(
        &device, &geometry, &failing_ops, &provider) == HIOS_BLOCK_OK);
    CHECK(hios_block_device_advance_generation(&device) ==
          HIOS_BLOCK_GENERATION_EXHAUSTED);
    CHECK(!device.initialized);
}

int main(void)
{
    test_memory_backend_and_bounds();
    test_rights_and_geometry();
    test_backend_failure_is_reported();
    test_generation_exhaustion();
    printf("HIOS_BLOCK_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
