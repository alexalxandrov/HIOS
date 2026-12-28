/* HIOS capability-bound read/write Block Service client. SPDX-License-Identifier: MIT. */
#ifndef HIOS_BLOCK_SERVICE_RW_CLIENT_H
#define HIOS_BLOCK_SERVICE_RW_CLIENT_H
#include <stddef.h>
#include <stdint.h>
#include "hios_block_service_client.h"

typedef struct {
    hios_block_service_client_call_fn call;
    void *transport_context;
    uint64_t caller_badge, session, volume_id, volume_block_count;
    uint64_t next_sequence, write_epoch, durable_epoch;
    uint32_t volume_generation, block_size, max_transfer_blocks, rights;
    void *staging_buffer;
    size_t staging_bytes;
    uint8_t active;
    uint8_t reserved[7];
    hios_block_service_request_t request;
    hios_block_service_response_t response;
} hios_block_service_rw_client_t;

/* Requires an independent trusted INFO|READ|WRITE|FLUSH session. */
int hios_block_service_rw_client_init(
    hios_block_service_rw_client_t *client,
    hios_block_service_client_call_fn call,
    void *transport_context,
    uint64_t caller_badge,
    uint64_t session,
    uint64_t expected_volume_id,
    uint32_t expected_volume_generation,
    void *staging_buffer,
    size_t staging_bytes);

int hios_block_service_rw_client_read(
    hios_block_service_rw_client_t *client,
    uint64_t relative_lba, uint32_t block_count,
    void *destination, size_t destination_bytes);

int hios_block_service_rw_client_write(
    hios_block_service_rw_client_t *client,
    uint64_t relative_lba, uint32_t block_count,
    const void *source, size_t source_bytes);

/* Success requires provider-confirmed durable_epoch >= last write_epoch. */
int hios_block_service_rw_client_flush(hios_block_service_rw_client_t *client);

#endif
