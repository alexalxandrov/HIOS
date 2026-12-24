/*
 * HIOS read-only block I/O prototype.
 * Host/image-backed development layer only; not a stable IPC ABI.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_BLOCK_H
#define HIOS_BLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HIOS_BLOCK_SIZE_MIN 512u
#define HIOS_BLOCK_SIZE_MAX 4096u
#define HIOS_BLOCK_MAX_TRANSFER_BLOCKS 128u
#define HIOS_BLOCK_RIGHT_READ 0x00000001u
#define HIOS_BLOCK_RIGHTS_READ_ONLY HIOS_BLOCK_RIGHT_READ

typedef enum {
    HIOS_BLOCK_OK = 0,
    HIOS_BLOCK_BAD_ARGUMENT,
    HIOS_BLOCK_BAD_GEOMETRY,
    HIOS_BLOCK_BAD_RIGHTS,
    HIOS_BLOCK_BAD_SESSION,
    HIOS_BLOCK_STALE_GENERATION,
    HIOS_BLOCK_ZERO_LENGTH,
    HIOS_BLOCK_OUT_OF_RANGE,
    HIOS_BLOCK_TRANSFER_TOO_LARGE,
    HIOS_BLOCK_BUFFER_TOO_SMALL,
    HIOS_BLOCK_SIZE_OVERFLOW,
    HIOS_BLOCK_IO_ERROR,
    HIOS_BLOCK_GENERATION_EXHAUSTED
} hios_block_status_t;

typedef struct {
    uint32_t logical_block_size;
    uint32_t max_transfer_blocks;
    uint64_t block_count;
    uint64_t generation;
} hios_block_geometry_t;

/*
 * The provider is called only after session, generation, range, transfer and
 * destination-size checks succeed. It must return zero only after completing
 * the entire read. The first implementation exposes no write callback.
 */
typedef struct {
    int (*read_blocks)(void *context, uint64_t lba, uint32_t block_count,
                       void *destination, size_t destination_size);
} hios_block_provider_ops_t;

typedef struct hios_block_device {
    hios_block_geometry_t geometry;
    const hios_block_provider_ops_t *ops;
    void *provider_context;
    bool initialized;
} hios_block_device_t;

typedef struct {
    hios_block_device_t *device;
    uint64_t generation;
    uint32_t max_transfer_blocks;
    uint32_t rights;
    bool active;
} hios_block_session_t;

/* Deterministic host fixture provider. The image is borrowed, never modified. */
typedef struct {
    const uint8_t *image;
    size_t image_size;
    uint32_t logical_block_size;
} hios_mem_block_provider_t;

hios_block_status_t hios_block_device_init(
    hios_block_device_t *device,
    const hios_block_geometry_t *geometry,
    const hios_block_provider_ops_t *ops,
    void *provider_context);

hios_block_status_t hios_block_device_advance_generation(
    hios_block_device_t *device);

hios_block_status_t hios_block_session_open(
    hios_block_device_t *device,
    uint32_t rights,
    uint32_t max_transfer_blocks,
    hios_block_session_t *session);

void hios_block_session_close(hios_block_session_t *session);

hios_block_status_t hios_block_read(
    const hios_block_session_t *session,
    uint64_t lba,
    uint32_t block_count,
    void *destination,
    size_t destination_size,
    size_t *bytes_read_out);

hios_block_status_t hios_mem_block_device_init(
    hios_block_device_t *device,
    hios_mem_block_provider_t *provider,
    const void *image,
    size_t image_size,
    uint32_t logical_block_size,
    uint32_t max_transfer_blocks,
    uint64_t generation);

const char *hios_block_status_string(hios_block_status_t status);

#endif
