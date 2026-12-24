/*
 * HIOS read-only block I/O prototype.
 * SPDX-License-Identifier: MIT
 */
#include "hios_block.h"

#include <string.h>

static bool valid_block_size(uint32_t block_size)
{
    return block_size == 512u || block_size == 4096u;
}

static bool valid_geometry(const hios_block_geometry_t *geometry)
{
    return geometry != NULL &&
           valid_block_size(geometry->logical_block_size) &&
           geometry->max_transfer_blocks != 0u &&
           geometry->max_transfer_blocks <= HIOS_BLOCK_MAX_TRANSFER_BLOCKS &&
           geometry->block_count != 0u &&
           geometry->generation != 0u;
}

hios_block_status_t hios_block_device_init(
    hios_block_device_t *device,
    const hios_block_geometry_t *geometry,
    const hios_block_provider_ops_t *ops,
    void *provider_context)
{
    if (device == NULL || geometry == NULL || ops == NULL ||
        ops->read_blocks == NULL || provider_context == NULL) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    memset(device, 0, sizeof(*device));
    if (!valid_geometry(geometry)) {
        return HIOS_BLOCK_BAD_GEOMETRY;
    }
    device->geometry = *geometry;
    device->ops = ops;
    device->provider_context = provider_context;
    device->initialized = true;
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_device_advance_generation(
    hios_block_device_t *device)
{
    if (device == NULL || !device->initialized) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    if (device->geometry.generation == UINT64_MAX) {
        device->initialized = false;
        return HIOS_BLOCK_GENERATION_EXHAUSTED;
    }
    device->geometry.generation++;
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_session_open(
    hios_block_device_t *device,
    uint32_t rights,
    uint32_t max_transfer_blocks,
    hios_block_session_t *session)
{
    if (device == NULL || session == NULL) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    memset(session, 0, sizeof(*session));
    if (!device->initialized || !valid_geometry(&device->geometry) ||
        device->ops == NULL || device->ops->read_blocks == NULL) {
        return HIOS_BLOCK_BAD_SESSION;
    }
    if (rights != HIOS_BLOCK_RIGHTS_READ_ONLY) {
        return HIOS_BLOCK_BAD_RIGHTS;
    }
    if (max_transfer_blocks == 0u ||
        max_transfer_blocks > device->geometry.max_transfer_blocks ||
        max_transfer_blocks > HIOS_BLOCK_MAX_TRANSFER_BLOCKS) {
        return HIOS_BLOCK_TRANSFER_TOO_LARGE;
    }
    session->device = device;
    session->generation = device->geometry.generation;
    session->max_transfer_blocks = max_transfer_blocks;
    session->rights = rights;
    session->active = true;
    return HIOS_BLOCK_OK;
}

void hios_block_session_close(hios_block_session_t *session)
{
    if (session != NULL) {
        memset(session, 0, sizeof(*session));
    }
}

hios_block_status_t hios_block_read(
    const hios_block_session_t *session,
    uint64_t lba,
    uint32_t block_count,
    void *destination,
    size_t destination_size,
    size_t *bytes_read_out)
{
    if (bytes_read_out != NULL) {
        *bytes_read_out = 0u;
    }
    if (session == NULL || destination == NULL || bytes_read_out == NULL) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    if (!session->active || session->device == NULL ||
        session->device->ops == NULL ||
        session->device->ops->read_blocks == NULL ||
        !session->device->initialized) {
        return HIOS_BLOCK_BAD_SESSION;
    }
    if (session->rights != HIOS_BLOCK_RIGHTS_READ_ONLY) {
        return HIOS_BLOCK_BAD_RIGHTS;
    }
    if (session->generation != session->device->geometry.generation) {
        return HIOS_BLOCK_STALE_GENERATION;
    }
    if (block_count == 0u) {
        return HIOS_BLOCK_ZERO_LENGTH;
    }
    const hios_block_geometry_t *geometry = &session->device->geometry;
    if (!valid_geometry(geometry)) {
        return HIOS_BLOCK_BAD_GEOMETRY;
    }
    if (block_count > session->max_transfer_blocks ||
        block_count > geometry->max_transfer_blocks) {
        return HIOS_BLOCK_TRANSFER_TOO_LARGE;
    }
    if (lba >= geometry->block_count ||
        (uint64_t)block_count > geometry->block_count - lba) {
        return HIOS_BLOCK_OUT_OF_RANGE;
    }
    if ((size_t)block_count > SIZE_MAX / (size_t)geometry->logical_block_size) {
        return HIOS_BLOCK_SIZE_OVERFLOW;
    }
    const size_t byte_count =
        (size_t)block_count * (size_t)geometry->logical_block_size;
    if (destination_size < byte_count) {
        return HIOS_BLOCK_BUFFER_TOO_SMALL;
    }
    if (session->device->ops->read_blocks(
            session->device->provider_context, lba, block_count,
            destination, byte_count) != 0) {
        return HIOS_BLOCK_IO_ERROR;
    }
    *bytes_read_out = byte_count;
    return HIOS_BLOCK_OK;
}

static int mem_provider_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *destination, size_t destination_size)
{
    hios_mem_block_provider_t *provider = context;
    if (provider == NULL || provider->image == NULL || destination == NULL ||
        block_count == 0u) {
        return -1;
    }
    /* Geometry checks are repeated at the provider boundary. */
    if (lba > (uint64_t)(SIZE_MAX / HIOS_BLOCK_SIZE_MIN)) {
        return -1;
    }
    const uint32_t block_size = provider->logical_block_size;
    if (block_size != 512u && block_size != 4096u) {
        return -1;
    }
    if ((size_t)block_count > SIZE_MAX / (size_t)block_size) {
        return -1;
    }
    const size_t bytes = (size_t)block_count * (size_t)block_size;
    if (destination_size != bytes) {
        return -1;
    }
    const uint64_t offset64 = lba * (uint64_t)block_size;
    if (offset64 > (uint64_t)provider->image_size ||
        bytes > provider->image_size - (size_t)offset64) {
        return -1;
    }
    memcpy(destination, provider->image + (size_t)offset64, bytes);
    return 0;
}

static const hios_block_provider_ops_t mem_provider_ops = {
    .read_blocks = mem_provider_read
};

hios_block_status_t hios_mem_block_device_init(
    hios_block_device_t *device,
    hios_mem_block_provider_t *provider,
    const void *image,
    size_t image_size,
    uint32_t logical_block_size,
    uint32_t max_transfer_blocks,
    uint64_t generation)
{
    if (device == NULL || provider == NULL || image == NULL) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    memset(device, 0, sizeof(*device));
    memset(provider, 0, sizeof(*provider));
    if (!valid_block_size(logical_block_size) || image_size == 0u ||
        image_size % (size_t)logical_block_size != 0u ||
        image_size / (size_t)logical_block_size == 0u) {
        return HIOS_BLOCK_BAD_GEOMETRY;
    }
    provider->image = image;
    provider->image_size = image_size;
    provider->logical_block_size = logical_block_size;
    const hios_block_geometry_t geometry = {
        .logical_block_size = logical_block_size,
        .max_transfer_blocks = max_transfer_blocks,
        .block_count = (uint64_t)(image_size / (size_t)logical_block_size),
        .generation = generation
    };
    const hios_block_status_t status = hios_block_device_init(
        device, &geometry, &mem_provider_ops, provider);
    if (status != HIOS_BLOCK_OK) {
        memset(provider, 0, sizeof(*provider));
    }
    return status;
}

const char *hios_block_status_string(hios_block_status_t status)
{
    static const char *const names[] = {
        "ok", "bad_argument", "bad_geometry", "bad_rights", "bad_session",
        "stale_generation", "zero_length", "out_of_range",
        "transfer_too_large", "buffer_too_small", "size_overflow",
        "io_error", "generation_exhausted"
    };
    const size_t count = sizeof(names) / sizeof(names[0]);
    return (unsigned)status < count ? names[status] : "unknown";
}
