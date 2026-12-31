/* HIOS bounded read-only block contract. SPDX-License-Identifier: MIT. */
#ifndef HIOS_BLOCK_H
#define HIOS_BLOCK_H

#include <stddef.h>
#include <stdint.h>

#define HIOS_BLOCK_MIN_SIZE 512u
#define HIOS_BLOCK_MAX_SIZE 4096u
#define HIOS_BLOCK_MAX_TRANSFER_BLOCKS 128u

typedef enum {
    HIOS_BLOCK_OK = 0,
    HIOS_BLOCK_BAD_ARGUMENT = -1,
    HIOS_BLOCK_BAD_GEOMETRY = -2,
    HIOS_BLOCK_OUT_OF_RANGE = -3,
    HIOS_BLOCK_REQUEST_TOO_LARGE = -4,
    HIOS_BLOCK_BUFFER_TOO_SMALL = -5,
    HIOS_BLOCK_IO_ERROR = -6
} hios_block_status_t;

typedef int (*hios_block_read_fn)(void *context,
                                  uint64_t lba,
                                  uint32_t block_count,
                                  void *destination,
                                  size_t destination_bytes);

typedef struct {
    void *context;
    uint64_t block_count;
    uint32_t block_size;
    uint32_t max_transfer_blocks;
    hios_block_read_fn read;
} hios_block_device_t;

/*
 * There is deliberately no write, flush, discard, or admin operation here.
 * hios_block_read destination must not overlap the block-device descriptor.
 */
hios_block_status_t hios_block_device_validate(const hios_block_device_t *device);
hios_block_status_t hios_block_read(const hios_block_device_t *device,
                                    uint64_t lba,
                                    uint32_t block_count,
                                    void *destination,
                                    size_t destination_bytes);

#endif
