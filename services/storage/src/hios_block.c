/* HIOS bounded read-only block contract. SPDX-License-Identifier: MIT. */
#include "hios_block.h"

static int ranges_overlap(const void *a_ptr, size_t a_bytes, const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr, b = (uintptr_t)b_ptr;
    if (a_bytes == 0u || b_bytes == 0u) return 0;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

hios_block_status_t hios_block_device_validate(const hios_block_device_t *device)
{
    if (device == 0 || device->read == 0) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    if ((device->block_size != 512u && device->block_size != 4096u) ||
        device->block_count == 0u ||
        device->max_transfer_blocks == 0u ||
        device->max_transfer_blocks > HIOS_BLOCK_MAX_TRANSFER_BLOCKS) {
        return HIOS_BLOCK_BAD_GEOMETRY;
    }
    return HIOS_BLOCK_OK;
}

hios_block_status_t hios_block_read(const hios_block_device_t *device,
                                    uint64_t lba,
                                    uint32_t block_count,
                                    void *destination,
                                    size_t destination_bytes)
{
    hios_block_status_t status = hios_block_device_validate(device);
    if (status != HIOS_BLOCK_OK) {
        return status;
    }
    if (destination == 0 || block_count == 0u) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }
    if (block_count > device->max_transfer_blocks) {
        return HIOS_BLOCK_REQUEST_TOO_LARGE;
    }
    if (lba >= device->block_count ||
        (uint64_t)block_count > device->block_count - lba) {
        return HIOS_BLOCK_OUT_OF_RANGE;
    }

    const uint64_t required64 = (uint64_t)block_count * device->block_size;
    if (required64 > (uint64_t)(size_t)-1) {
        return HIOS_BLOCK_BUFFER_TOO_SMALL;
    }
    const size_t required = (size_t)required64;
    if (destination_bytes < required) {
        return HIOS_BLOCK_BUFFER_TOO_SMALL;
    }
    if (ranges_overlap(device, sizeof(*device), destination, required)) {
        return HIOS_BLOCK_BAD_ARGUMENT;
    }

    return device->read(device->context, lba, block_count,
                        destination, required) == 0
               ? HIOS_BLOCK_OK
               : HIOS_BLOCK_IO_ERROR;
}
