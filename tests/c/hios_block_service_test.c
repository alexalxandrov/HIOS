/* HIOS bounded block-service host tests. SPDX-License-Identifier: MIT. */
#include "hios_block_service.h"

#include <stdio.h>
#include <string.h>

#define IMAGE_BLOCK_SIZE 512u
#define IMAGE_BLOCK_COUNT 8u
#define IMAGE_BYTES (IMAGE_BLOCK_SIZE * IMAGE_BLOCK_COUNT)

typedef struct {
    uint8_t volatile_image[IMAGE_BYTES];
    uint8_t durable_image[IMAGE_BYTES];
    size_t tear_after_bytes;
    hios_block_provider_status_t read_result;
    uint8_t fail_write;
    uint8_t fail_flush;
} image_fixture_t;

static unsigned checks;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        return 1; \
    } \
} while (0)

static hios_block_provider_status_t image_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *buffer, size_t requested_bytes, size_t *completed_bytes)
{
    image_fixture_t *image = context;
    const uint64_t first_byte = lba * IMAGE_BLOCK_SIZE;
    const size_t expected = (size_t)block_count * IMAGE_BLOCK_SIZE;
    *completed_bytes = 0u;
    if (image == NULL || buffer == NULL || requested_bytes != expected ||
        lba >= IMAGE_BLOCK_COUNT || block_count > IMAGE_BLOCK_COUNT - lba)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    if (image->read_result != HIOS_BLOCK_PROVIDER_OK)
        return image->read_result;
    memcpy(buffer, image->volatile_image + (size_t)first_byte, expected);
    *completed_bytes = expected;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t image_write(
    void *context, uint64_t lba, uint32_t block_count,
    const void *buffer, size_t requested_bytes, size_t *completed_bytes)
{
    image_fixture_t *image = context;
    const uint64_t first_byte = lba * IMAGE_BLOCK_SIZE;
    const size_t expected = (size_t)block_count * IMAGE_BLOCK_SIZE;
    *completed_bytes = 0u;
    if (image == NULL || buffer == NULL || requested_bytes != expected ||
        lba >= IMAGE_BLOCK_COUNT || block_count > IMAGE_BLOCK_COUNT - lba)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    if (image->fail_write != 0u) {
        size_t partial = image->tear_after_bytes;
        if (partial > expected) partial = expected;
        memcpy(image->volatile_image + (size_t)first_byte, buffer, partial);
        *completed_bytes = partial;
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    }
    memcpy(image->volatile_image + (size_t)first_byte, buffer, expected);
    *completed_bytes = expected;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t image_flush(void *context)
{
    image_fixture_t *image = context;
    if (image == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    if (image->fail_flush != 0u) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    memcpy(image->durable_image, image->volatile_image, IMAGE_BYTES);
    return HIOS_BLOCK_PROVIDER_OK;
}

static void image_power_loss(image_fixture_t *image)
{
    memcpy(image->volatile_image, image->durable_image, IMAGE_BYTES);
}

static void request_init(hios_block_service_request_t *request,
                         uint32_t opcode, uint64_t sequence,
                         uint64_t session, uint64_t relative_lba,
                         uint32_t block_count, uint32_t data_bytes)
{
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_BLOCK_SERVICE_MAGIC;
    request->version = HIOS_BLOCK_SERVICE_VERSION;
    request->opcode = opcode;
    request->sequence = sequence;
    request->session = session;
    request->relative_lba = relative_lba;
    request->block_count = block_count;
    request->data_bytes = data_bytes;
}

int main(void)
{
    image_fixture_t image;
    hios_block_provider_t provider;
    hios_block_service_t service;
    hios_block_service_response_t response;
    hios_block_service_request_t request;
    uint8_t buffer[IMAGE_BLOCK_SIZE];
    uint64_t writer_session = 0u, reader_session = 0u;

    memset(&image, 0, sizeof(image));
    memset(image.volatile_image, 0x11, sizeof(image.volatile_image));
    memcpy(image.durable_image, image.volatile_image, IMAGE_BYTES);
    memset(&provider, 0, sizeof(provider));
    provider.context = &image;
    provider.context_bytes = sizeof(image);
    provider.device_id = UINT64_C(0x48494f53494d4731);
    provider.block_count = IMAGE_BLOCK_COUNT;
    provider.generation = 1u;
    provider.block_size = IMAGE_BLOCK_SIZE;
    provider.max_transfer_blocks = 4u;
    provider.read = image_read;
    provider.write = image_write;
    provider.flush = image_flush;

    CHECK(hios_block_service_init(&service, &provider, 1u) == HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_service_grant(&service, UINT64_C(0xa11ce),
          UINT64_C(0x1001), 1u, 0u, IMAGE_BLOCK_COUNT,
          HIOS_BLOCK_SERVICE_RIGHT_READ | HIOS_BLOCK_SERVICE_RIGHT_WRITE |
          HIOS_BLOCK_SERVICE_RIGHT_FLUSH | HIOS_BLOCK_SERVICE_RIGHT_INFO,
          &writer_session) == HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_service_grant(&service, UINT64_C(0xb22),
          UINT64_C(0x2002), 1u, 4u, 4u,
          HIOS_BLOCK_SERVICE_RIGHT_READ, &reader_session) == HIOS_BLOCK_SERVICE_OK);
    CHECK(writer_session != 0u && reader_session != 0u &&
          writer_session != reader_session);

    /* INFO reports the granted volume geometry, never parent-device offsets. */
    request_init(&request, HIOS_BLOCK_SERVICE_OP_INFO, 1u,
                 writer_session, 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, NULL, 0u) == HIOS_BLOCK_SERVICE_OK);
    CHECK(response.volume_id == UINT64_C(0x1001) &&
          response.volume_block_count == IMAGE_BLOCK_COUNT &&
          response.volume_generation == 1u &&
          response.block_size == IMAGE_BLOCK_SIZE &&
          response.max_transfer_blocks == 4u &&
          response.supported_rights ==
              (HIOS_BLOCK_SERVICE_RIGHT_READ | HIOS_BLOCK_SERVICE_RIGHT_WRITE |
               HIOS_BLOCK_SERVICE_RIGHT_FLUSH | HIOS_BLOCK_SERVICE_RIGHT_INFO));

    /* Read-only clients without INFO cannot query volume geometry. */
    request_init(&request, HIOS_BLOCK_SERVICE_OP_INFO, 1u,
                 reader_session, 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
          &request, &response, NULL, 0u) ==
          HIOS_BLOCK_SERVICE_PERMISSION_DENIED);
    CHECK(response.volume_id == 0u && response.volume_block_count == 0u);

    /* Session scope maps relative LBA 0 of the second volume to device LBA 4. */
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 2u,
                 reader_session, 0u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    CHECK(response.bytes_transferred == IMAGE_BLOCK_SIZE && buffer[0] == 0x11u);

    /* Kernel-derived badge is out-of-band; a wrong badge cannot consume sequence 2. */
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 2u,
                 writer_session, 0u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_UNAUTHORIZED);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);

    /* Read-only clients cannot write; authenticated denied requests consume sequence. */
    memset(buffer, 0x22, sizeof(buffer));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 3u,
                 reader_session, 0u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
          &request, &response, buffer, sizeof(buffer)) ==
          HIOS_BLOCK_SERVICE_PERMISSION_DENIED);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
          &request, &response, buffer, sizeof(buffer)) ==
          HIOS_BLOCK_SERVICE_REPLAY);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 4u,
                 reader_session, 3u, 2u, IMAGE_BLOCK_SIZE * 2u);
    {
        uint8_t large_buffer[IMAGE_BLOCK_SIZE * 2u];
        CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
              &request, &response, large_buffer, sizeof(large_buffer)) ==
              HIOS_BLOCK_SERVICE_OUT_OF_RANGE);
    }

    /* A completed write is visible in volatile cache, never reported durable. */
    memset(buffer, 0xa5, sizeof(buffer));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 3u,
                 writer_session, 1u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    CHECK(response.bytes_transferred == IMAGE_BLOCK_SIZE &&
          response.write_epoch == 1u && response.durable_epoch == 0u &&
          response.durable == 0u);
    CHECK(image.volatile_image[IMAGE_BLOCK_SIZE] == 0xa5u &&
          image.durable_image[IMAGE_BLOCK_SIZE] == 0x11u);
    image_power_loss(&image);
    CHECK(image.volatile_image[IMAGE_BLOCK_SIZE] == 0x11u);

    /* FLUSH advances the durable epoch; the same write now survives power loss. */
    memset(buffer, 0xb6, sizeof(buffer));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 4u,
                 writer_session, 1u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_FLUSH, 5u,
                 writer_session, 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, NULL, 0u) == HIOS_BLOCK_SERVICE_OK);
    CHECK(response.write_epoch == 2u && response.durable_epoch == 2u &&
          response.durable == 1u);
    image_power_loss(&image);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 6u,
                 writer_session, 1u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    CHECK(buffer[0] == 0xb6u);

    /* Inject a torn write: partial bytes are reported and never marked durable. */
    memset(buffer, 0xc7, sizeof(buffer));
    image.fail_write = 1u;
    image.tear_after_bytes = 100u;
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 7u,
                 writer_session, 2u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_IO_ERROR);
    CHECK(response.bytes_transferred == 100u && response.write_epoch == 3u &&
          response.durable_epoch == 2u && response.durable == 0u);
    image.fail_write = 0u;
    image_power_loss(&image);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 8u,
                 writer_session, 2u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    CHECK(buffer[0] == 0x11u);

    /* Failed FLUSH cannot advance durability; simulated power loss discards it. */
    memset(buffer, 0xd8, sizeof(buffer));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 9u,
                 writer_session, 3u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    image.fail_flush = 1u;
    request_init(&request, HIOS_BLOCK_SERVICE_OP_FLUSH, 10u,
                 writer_session, 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, NULL, 0u) == HIOS_BLOCK_SERVICE_FLUSH_FAILED);
    CHECK(response.write_epoch == 4u && response.durable_epoch == 2u &&
          response.durable == 0u);
    image.fail_flush = 0u;
    image_power_loss(&image);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 11u,
                 writer_session, 3u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    CHECK(buffer[0] == 0x11u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_REPLAY);

    /* A bad shared-window alias is rejected before sequence consumption. */
    {
        union {
            max_align_t alignment;
            uint8_t bytes[IMAGE_BLOCK_SIZE];
        } alias_window;
        hios_block_service_request_t *alias_request =
            (hios_block_service_request_t *)(void *)alias_window.bytes;
        request_init(alias_request, HIOS_BLOCK_SERVICE_OP_READ, 5u,
                     reader_session, 0u, 1u, IMAGE_BLOCK_SIZE);
        CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
              alias_request, &response, alias_window.bytes,
              sizeof(alias_window.bytes)) == HIOS_BLOCK_SERVICE_BAD_ARGUMENT);
        request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 5u,
                     reader_session, 0u, 1u, IMAGE_BLOCK_SIZE);
        CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
              &request, &response, buffer, IMAGE_BLOCK_SIZE - 1u) ==
              HIOS_BLOCK_SERVICE_BUFFER_TOO_SMALL);
        CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
              &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    }

    /* Revocation invalidates the old generation; regrant cannot revive it. */
    CHECK(hios_block_service_revoke(&service, writer_session) ==
          HIOS_BLOCK_SERVICE_OK);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 12u,
                 writer_session, 0u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
          &request, &response, buffer, sizeof(buffer)) ==
          HIOS_BLOCK_SERVICE_STALE_SESSION);
    {
        uint64_t replacement = 0u;
        CHECK(hios_block_service_grant(&service, UINT64_C(0xc33),
              UINT64_C(0x3003), 1u, 0u, 2u,
              HIOS_BLOCK_SERVICE_RIGHT_READ, &replacement) ==
              HIOS_BLOCK_SERVICE_OK);
        CHECK(replacement != writer_session);
        CHECK(hios_block_service_dispatch(&service, UINT64_C(0xa11ce),
              &request, &response, buffer, sizeof(buffer)) ==
              HIOS_BLOCK_SERVICE_STALE_SESSION);
    }

    /* Device removal fails closed and prevents later requests from reaching the provider. */
    image.read_result = HIOS_BLOCK_PROVIDER_DEVICE_GONE;
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 6u,
                 reader_session, 0u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xb22),
          &request, &response, buffer, sizeof(buffer)) ==
          HIOS_BLOCK_SERVICE_DEVICE_GONE);
    image.read_result = HIOS_BLOCK_PROVIDER_OK;
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 7u,
                 reader_session, 0u, 1u, IMAGE_BLOCK_SIZE);
    const hios_block_service_status_t gone_again =
        hios_block_service_dispatch(&service, UINT64_C(0xb22),
                                   &request, &response, buffer, sizeof(buffer));
    if (gone_again != HIOS_BLOCK_SERVICE_DEVICE_GONE) {
        fprintf(stderr,
                "DEVICE_GONE_RETRY status=%d device_state=%u session=%llu seq=%llu response=%d\\n",
                (int)gone_again, (unsigned)service.device_state,
                (unsigned long long)reader_session,
                (unsigned long long)request.sequence, (int)response.status);
    }
    CHECK(gone_again == HIOS_BLOCK_SERVICE_DEVICE_GONE);

    /* Timeout quarantines the provider; it is not interpreted as cancellation. */
    {
        image_fixture_t timeout_image;
        hios_block_provider_t timeout_provider = provider;
        hios_block_service_t timeout_service;
        hios_block_service_response_t timeout_response;
        hios_block_service_request_t timeout_request;
        uint64_t timeout_session = 0u;
        memset(&timeout_image, 0, sizeof(timeout_image));
        timeout_provider.context = &timeout_image;
        timeout_provider.context_bytes = sizeof(timeout_image);
        CHECK(hios_block_service_init(&timeout_service, &timeout_provider, 1u) ==
              HIOS_BLOCK_SERVICE_OK);
        CHECK(hios_block_service_grant(&timeout_service, UINT64_C(0xd44),
              UINT64_C(0x4004), 1u, 0u, IMAGE_BLOCK_COUNT,
              HIOS_BLOCK_SERVICE_RIGHT_READ, &timeout_session) ==
              HIOS_BLOCK_SERVICE_OK);
        timeout_image.read_result = HIOS_BLOCK_PROVIDER_TIMEOUT;
        request_init(&timeout_request, HIOS_BLOCK_SERVICE_OP_READ, 1u,
                     timeout_session, 0u, 1u, IMAGE_BLOCK_SIZE);
        CHECK(hios_block_service_dispatch(&timeout_service, UINT64_C(0xd44),
              &timeout_request, &timeout_response, buffer, sizeof(buffer)) ==
              HIOS_BLOCK_SERVICE_QUARANTINED);
        timeout_image.read_result = HIOS_BLOCK_PROVIDER_OK;
        request_init(&timeout_request, HIOS_BLOCK_SERVICE_OP_READ, 2u,
                     timeout_session, 0u, 1u, IMAGE_BLOCK_SIZE);
        CHECK(hios_block_service_dispatch(&timeout_service, UINT64_C(0xd44),
              &timeout_request, &timeout_response, buffer, sizeof(buffer)) ==
              HIOS_BLOCK_SERVICE_QUARANTINED);
    }

    puts("HIOS_BLOCK_SERVICE_TEST_PASS");
    printf("HIOS_BLOCK_SERVICE_TEST_CHECKS=%u\n", checks);
    return 0;
}
