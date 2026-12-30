/* HIOS disposable file-backed block image provider tests. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L

#include "hios_block_service.h"

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define IMAGE_BLOCK_SIZE 512u
#define IMAGE_BLOCK_COUNT 8u
#define IMAGE_BYTES (IMAGE_BLOCK_SIZE * IMAGE_BLOCK_COUNT)

typedef struct {
    int fd;
    char path[64];
    uint8_t volatile_image[IMAGE_BYTES];
    size_t tear_after_bytes;
    unsigned read_calls;
    unsigned write_calls;
    unsigned flush_calls;
    uint8_t fail_read;
    uint8_t fail_write;
    uint8_t fail_flush;
} file_image_t;

static unsigned checks;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s (errno=%d)\n", \
                __FILE__, __LINE__, #condition, errno); \
        result = 1; \
        goto cleanup; \
    } \
} while (0)

static int pread_exact(int fd, void *buffer, size_t bytes, off_t offset)
{
    uint8_t *out = buffer;
    size_t completed = 0u;
    while (completed < bytes) {
        const ssize_t result = pread(fd, out + completed, bytes - completed,
                                     offset + (off_t)completed);
        if (result < 0 && errno == EINTR) continue;
        if (result <= 0) return -1;
        completed += (size_t)result;
    }
    return 0;
}

static int pwrite_exact(int fd, const void *buffer, size_t bytes, off_t offset)
{
    const uint8_t *input = buffer;
    size_t completed = 0u;
    while (completed < bytes) {
        const ssize_t result = pwrite(fd, input + completed, bytes - completed,
                                      offset + (off_t)completed);
        if (result < 0 && errno == EINTR) continue;
        if (result <= 0) return -1;
        completed += (size_t)result;
    }
    return 0;
}

static int file_image_create(file_image_t *image)
{
    if (image == NULL) return -1;
    memset(image, 0, sizeof(*image));
    image->fd = -1;
    memcpy(image->path, "/tmp/hios-block-image-XXXXXX",
           sizeof("/tmp/hios-block-image-XXXXXX"));
    image->fd = mkstemp(image->path);
    if (image->fd < 0) return -1;
    if (ftruncate(image->fd, (off_t)IMAGE_BYTES) != 0) return -1;

    memset(image->volatile_image, 0x11, sizeof(image->volatile_image));
    if (pwrite_exact(image->fd, image->volatile_image,
                     sizeof(image->volatile_image), 0) != 0 ||
        fdatasync(image->fd) != 0)
        return -1;
    return 0;
}

static int file_image_reopen_after_power_loss(file_image_t *image)
{
    if (image == NULL || image->path[0] == '\0') return -1;
    if (image->fd >= 0) {
        if (close(image->fd) != 0) {
            image->fd = -1;
            return -1;
        }
        image->fd = -1;
    }
    image->fd = open(image->path, O_RDWR);
    if (image->fd < 0) return -1;
    return pread_exact(image->fd, image->volatile_image,
                       sizeof(image->volatile_image), 0);
}

static hios_block_provider_status_t file_image_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *buffer, size_t requested_bytes, size_t *completed_bytes)
{
    file_image_t *image = context;
    if (completed_bytes == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    *completed_bytes = 0u;
    if (image == NULL || image->fd < 0 || buffer == NULL ||
        block_count == 0u || lba >= IMAGE_BLOCK_COUNT ||
        (uint64_t)block_count > IMAGE_BLOCK_COUNT - lba ||
        requested_bytes != (size_t)block_count * IMAGE_BLOCK_SIZE)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    ++image->read_calls;
    if (image->fail_read != 0u) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    memcpy(buffer, image->volatile_image +
           (size_t)lba * IMAGE_BLOCK_SIZE, requested_bytes);
    *completed_bytes = requested_bytes;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t file_image_write(
    void *context, uint64_t lba, uint32_t block_count,
    const void *buffer, size_t requested_bytes, size_t *completed_bytes)
{
    file_image_t *image = context;
    if (completed_bytes == NULL) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    *completed_bytes = 0u;
    if (image == NULL || image->fd < 0 || buffer == NULL ||
        block_count == 0u || lba >= IMAGE_BLOCK_COUNT ||
        (uint64_t)block_count > IMAGE_BLOCK_COUNT - lba ||
        requested_bytes != (size_t)block_count * IMAGE_BLOCK_SIZE)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    ++image->write_calls;
    if (image->fail_write != 0u) {
        size_t partial = image->tear_after_bytes;
        if (partial > requested_bytes) partial = requested_bytes;
        if (partial != 0u) {
            memcpy(image->volatile_image + (size_t)lba * IMAGE_BLOCK_SIZE,
                   buffer, partial);
            *completed_bytes = partial;
        }
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    }
    memcpy(image->volatile_image + (size_t)lba * IMAGE_BLOCK_SIZE,
           buffer, requested_bytes);
    *completed_bytes = requested_bytes;
    return HIOS_BLOCK_PROVIDER_OK;
}

static hios_block_provider_status_t file_image_flush(void *context)
{
    file_image_t *image = context;
    if (image == NULL || image->fd < 0)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    ++image->flush_calls;
    if (image->fail_flush != 0u) return HIOS_BLOCK_PROVIDER_IO_ERROR;
    if (pwrite_exact(image->fd, image->volatile_image,
                     sizeof(image->volatile_image), 0) != 0 ||
        fdatasync(image->fd) != 0)
        return HIOS_BLOCK_PROVIDER_IO_ERROR;
    return HIOS_BLOCK_PROVIDER_OK;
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
    file_image_t image;
    hios_block_provider_t provider;
    hios_block_service_t service;
    hios_block_service_response_t response;
    hios_block_service_request_t request;
    uint8_t buffer[IMAGE_BLOCK_SIZE];
    uint8_t write_data[IMAGE_BLOCK_SIZE];
    uint64_t session = 0u;
    int result = 0;
    memset(&image, 0, sizeof(image));
    image.fd = -1;
    memset(&provider, 0, sizeof(provider));
    memset(&service, 0, sizeof(service));

    CHECK(file_image_create(&image) == 0);
    provider.context = &image;
    provider.context_bytes = sizeof(image);
    provider.device_id = UINT64_C(0x48494f5346494c45);
    provider.block_count = IMAGE_BLOCK_COUNT;
    provider.generation = 1u;
    provider.block_size = IMAGE_BLOCK_SIZE;
    provider.max_transfer_blocks = 4u;
    provider.read = file_image_read;
    provider.write = file_image_write;
    provider.flush = file_image_flush;
    CHECK(hios_block_service_init(&service, &provider, 11u) ==
          HIOS_BLOCK_SERVICE_OK);
    CHECK(hios_block_service_grant(&service, UINT64_C(0xf11e),
          UINT64_C(0x46494c45494d4731), 1u, 0u, IMAGE_BLOCK_COUNT,
          HIOS_BLOCK_SERVICE_RIGHT_READ | HIOS_BLOCK_SERVICE_RIGHT_WRITE |
          HIOS_BLOCK_SERVICE_RIGHT_FLUSH | HIOS_BLOCK_SERVICE_RIGHT_INFO, &session) == HIOS_BLOCK_SERVICE_OK);

    /* INFO is volume-scoped and exposes only the rights granted to this session. */
    request_init(&request, HIOS_BLOCK_SERVICE_OP_INFO, 1u, session,
                 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, NULL, 0u) == HIOS_BLOCK_SERVICE_OK);
    CHECK(response.volume_id == UINT64_C(0x46494c45494d4731) &&
          response.volume_block_count == IMAGE_BLOCK_COUNT &&
          response.volume_generation == 1u &&
          response.block_size == IMAGE_BLOCK_SIZE &&
          response.max_transfer_blocks == 4u &&
          (response.supported_rights & HIOS_BLOCK_SERVICE_RIGHT_INFO) != 0u);

    /* READ uses the volatile image view, initially loaded from the disposable file. */
    request_init(&request, HIOS_BLOCK_SERVICE_OP_READ, 2u, session,
                 0u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, buffer, sizeof(buffer)) == HIOS_BLOCK_SERVICE_OK);
    CHECK(buffer[0] == 0x11u && image.read_calls == 1u);

    /* A completed WRITE updates volatile state but not the backing image. */
    memset(write_data, 0xa5, sizeof(write_data));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 3u, session,
                 1u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, write_data, sizeof(write_data)) ==
          HIOS_BLOCK_SERVICE_OK);
    CHECK(response.write_epoch == 1u && response.durable_epoch == 0u &&
          response.durable == 0u && response.bytes_transferred == IMAGE_BLOCK_SIZE);
    CHECK(image.volatile_image[IMAGE_BLOCK_SIZE] == 0xa5u);
    CHECK(pread_exact(image.fd, buffer, sizeof(buffer), IMAGE_BLOCK_SIZE) == 0);
    CHECK(buffer[0] == 0x11u);

    /* Simulated power loss discards unflushed volatile state after a real reopen. */
    CHECK(file_image_reopen_after_power_loss(&image) == 0);
    CHECK(image.volatile_image[IMAGE_BLOCK_SIZE] == 0x11u);

    /* A successful FLUSH writes the image and calls fdatasync before acknowledging durability. */
    memset(write_data, 0xb6, sizeof(write_data));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 4u, session,
                 1u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, write_data, sizeof(write_data)) ==
          HIOS_BLOCK_SERVICE_OK);
    request_init(&request, HIOS_BLOCK_SERVICE_OP_FLUSH, 5u, session,
                 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, NULL, 0u) == HIOS_BLOCK_SERVICE_OK);
    CHECK(response.write_epoch == 2u && response.durable_epoch == 2u &&
          response.durable == 1u && image.flush_calls == 1u);
    CHECK(file_image_reopen_after_power_loss(&image) == 0);
    CHECK(image.volatile_image[IMAGE_BLOCK_SIZE] == 0xb6u);

    /* A torn logical-block write reports its exact prefix and is not persisted. */
    memset(write_data, 0xc7, sizeof(write_data));
    image.fail_write = 1u;
    image.tear_after_bytes = 100u;
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 6u, session,
                 2u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, write_data, sizeof(write_data)) ==
          HIOS_BLOCK_SERVICE_IO_ERROR);
    CHECK(response.bytes_transferred == 100u && response.write_epoch == 3u &&
          response.durable_epoch == 2u && response.durable == 0u);
    image.fail_write = 0u;
    CHECK(file_image_reopen_after_power_loss(&image) == 0);
    CHECK(image.volatile_image[2u * IMAGE_BLOCK_SIZE] == 0x11u);

    /* Failed FLUSH leaves a successful WRITE volatile; reopening loses it. */
    memset(write_data, 0xd8, sizeof(write_data));
    request_init(&request, HIOS_BLOCK_SERVICE_OP_WRITE, 7u, session,
                 3u, 1u, IMAGE_BLOCK_SIZE);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, write_data, sizeof(write_data)) ==
          HIOS_BLOCK_SERVICE_OK);
    image.fail_flush = 1u;
    request_init(&request, HIOS_BLOCK_SERVICE_OP_FLUSH, 8u, session,
                 0u, 0u, 0u);
    CHECK(hios_block_service_dispatch(&service, UINT64_C(0xf11e),
          &request, &response, NULL, 0u) == HIOS_BLOCK_SERVICE_FLUSH_FAILED);
    CHECK(response.write_epoch == 4u && response.durable_epoch == 2u &&
          response.durable == 0u && image.flush_calls == 2u);
    image.fail_flush = 0u;
    CHECK(file_image_reopen_after_power_loss(&image) == 0);
    CHECK(image.volatile_image[3u * IMAGE_BLOCK_SIZE] == 0x11u);

    CHECK(hios_block_service_revoke(&service, session) == HIOS_BLOCK_SERVICE_OK);
    CHECK(image.write_calls == 4u && image.flush_calls == 2u);
    printf("HIOS_BLOCK_FILE_IMAGE_TEST_PASS checks=%u blocks=%u bytes=%u "
           "fdatasync=1 reopen=1 power_loss=simulated torn_write_bytes=100 "
           "failed_flush=1 physical_device_access=0\n",
           checks, IMAGE_BLOCK_COUNT, IMAGE_BYTES);
    goto cleanup;

cleanup:
    if (image.fd >= 0) {
        (void)close(image.fd);
        image.fd = -1;
    }
    if (image.path[0] != '\0') (void)unlink(image.path);
    if (checks == 0u) result = 1;
    return result;
}
