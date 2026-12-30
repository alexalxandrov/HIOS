/* HIOS transport-neutral read-only Block Service client. SPDX-License-Identifier: MIT. */
#ifndef HIOS_BLOCK_SERVICE_CLIENT_H
#define HIOS_BLOCK_SERVICE_CLIENT_H

#include <stddef.h>
#include <stdint.h>

#include "hios_block_service.h"

/*
 * A transport callback is owned by the trusted client. Hosted tests can call
 * hios_block_service_dispatch directly; an isolated VFS TCB can later provide
 * a bounded seL4 Call/shared-page transport without changing ext4.
 */
typedef hios_block_service_status_t (*hios_block_service_client_call_fn)(
    void *transport_context,
    uint64_t caller_badge,
    const hios_block_service_request_t *request,
    hios_block_service_response_t *response,
    void *staging_buffer,
    size_t staging_bytes);

typedef struct {
    hios_block_service_client_call_fn call;
    void *transport_context;
    uint64_t caller_badge;
    uint64_t session;
    uint64_t volume_block_count;
    uint64_t next_sequence;
    uint32_t block_size;
    uint32_t max_transfer_blocks;
    void *staging_buffer;
    size_t staging_bytes;
    uint8_t active;
    uint8_t reserved[7];
    hios_block_service_request_t request;
    hios_block_service_response_t response;
} hios_block_service_client_t;

/*
 * Initialize a read-only client from trusted grant metadata. The grant must
 * contain READ rights; INFO/WRITE/FLUSH are not required or exposed here.
 * staging_buffer is private to the caller and serialized with every read.
 */
int hios_block_service_client_init(
    hios_block_service_client_t *client,
    hios_block_service_client_call_fn call,
    void *transport_context,
    uint64_t caller_badge,
    uint64_t session,
    uint64_t volume_block_count,
    uint32_t block_size,
    uint32_t max_transfer_blocks,
    void *staging_buffer,
    size_t staging_bytes);

/* Construct the ordinary read-only block device consumed by ext2/ext4. */
int hios_block_service_client_make_device(
    hios_block_service_client_t *client,
    hios_block_device_t *device);

/* Direct in-process transport for hosted tests and policy integration tests. */
hios_block_service_status_t hios_block_service_client_dispatch_direct(
    void *transport_context,
    uint64_t caller_badge,
    const hios_block_service_request_t *request,
    hios_block_service_response_t *response,
    void *staging_buffer,
    size_t staging_bytes);

#endif
