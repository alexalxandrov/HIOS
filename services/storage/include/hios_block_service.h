/* HIOS bounded block-service contract v1. SPDX-License-Identifier: MIT. */
#ifndef HIOS_BLOCK_SERVICE_H
#define HIOS_BLOCK_SERVICE_H

#include <stddef.h>
#include <stdint.h>

#include "hios_block.h"

#define HIOS_BLOCK_SERVICE_MAGIC UINT64_C(0x48494f53424c4b31)
#define HIOS_BLOCK_SERVICE_VERSION 1u
#define HIOS_BLOCK_SERVICE_MAX_CLIENTS 8u
#define HIOS_BLOCK_SERVICE_RIGHT_READ  (UINT32_C(1) << 0)
#define HIOS_BLOCK_SERVICE_RIGHT_WRITE (UINT32_C(1) << 1)
#define HIOS_BLOCK_SERVICE_RIGHT_FLUSH (UINT32_C(1) << 2)
#define HIOS_BLOCK_SERVICE_RIGHT_INFO  (UINT32_C(1) << 3)
#define HIOS_BLOCK_SERVICE_RIGHT_ALL (HIOS_BLOCK_SERVICE_RIGHT_READ | \
                                      HIOS_BLOCK_SERVICE_RIGHT_WRITE | \
                                      HIOS_BLOCK_SERVICE_RIGHT_FLUSH | \
                                      HIOS_BLOCK_SERVICE_RIGHT_INFO)

typedef enum {
    HIOS_BLOCK_SERVICE_OK = 0,
    HIOS_BLOCK_SERVICE_BAD_ARGUMENT = -1,
    HIOS_BLOCK_SERVICE_BAD_DEVICE = -2,
    HIOS_BLOCK_SERVICE_BAD_ENVELOPE = -3,
    HIOS_BLOCK_SERVICE_BAD_SESSION = -4,
    HIOS_BLOCK_SERVICE_UNAUTHORIZED = -5,
    HIOS_BLOCK_SERVICE_REPLAY = -6,
    HIOS_BLOCK_SERVICE_SEQUENCE_EXHAUSTED = -7,
    HIOS_BLOCK_SERVICE_NO_CAPACITY = -8,
    HIOS_BLOCK_SERVICE_OUT_OF_RANGE = -9,
    HIOS_BLOCK_SERVICE_REQUEST_TOO_LARGE = -10,
    HIOS_BLOCK_SERVICE_BUFFER_TOO_SMALL = -11,
    HIOS_BLOCK_SERVICE_PERMISSION_DENIED = -12,
    HIOS_BLOCK_SERVICE_IO_ERROR = -13,
    HIOS_BLOCK_SERVICE_SHORT_IO = -14,
    HIOS_BLOCK_SERVICE_DEVICE_GONE = -15,
    HIOS_BLOCK_SERVICE_QUARANTINED = -16,
    HIOS_BLOCK_SERVICE_FLUSH_FAILED = -17,
    HIOS_BLOCK_SERVICE_PROVIDER_PROTOCOL_ERROR = -18,
    HIOS_BLOCK_SERVICE_STALE_SESSION = -19
} hios_block_service_status_t;

typedef enum {
    HIOS_BLOCK_PROVIDER_OK = 0,
    HIOS_BLOCK_PROVIDER_IO_ERROR = -1,
    HIOS_BLOCK_PROVIDER_DEVICE_GONE = -2,
    HIOS_BLOCK_PROVIDER_TIMEOUT = -3,
    HIOS_BLOCK_PROVIDER_RESET = -4
} hios_block_provider_status_t;

typedef enum {
    HIOS_BLOCK_SERVICE_OP_READ = 1,
    HIOS_BLOCK_SERVICE_OP_WRITE = 2,
    HIOS_BLOCK_SERVICE_OP_FLUSH = 3,
    HIOS_BLOCK_SERVICE_OP_INFO = 4
} hios_block_service_opcode_t;

/*
 * Provider callbacks are synchronous and serialized by the service. They
 * report the exact byte prefix completed, including a partial/torn write.
 * A timeout/reset callback must not imply cancellation: the service
 * quarantines itself and the caller must retain the staging buffer until the
 * trusted supervisor establishes that the provider is quiescent.
 */
typedef hios_block_provider_status_t (*hios_block_provider_transfer_fn)(
    void *context, uint64_t lba, uint32_t block_count,
    void *buffer, size_t requested_bytes, size_t *completed_bytes);

typedef hios_block_provider_status_t (*hios_block_provider_write_fn)(
    void *context, uint64_t lba, uint32_t block_count,
    const void *buffer, size_t requested_bytes, size_t *completed_bytes);

typedef hios_block_provider_status_t (*hios_block_provider_flush_fn)(
    void *context);

typedef struct {
    void *context;
    size_t context_bytes;
    uint64_t device_id;
    uint64_t block_count;
    uint32_t generation;
    uint32_t block_size;
    uint32_t max_transfer_blocks;
    hios_block_provider_transfer_fn read;
    hios_block_provider_write_fn write;
    hios_block_provider_flush_fn flush;
} hios_block_provider_t;

/* No client-supplied pointer, physical address or device name is in this packet. */
typedef struct {
    uint64_t magic;
    uint32_t version;
    uint32_t opcode;
    uint64_t sequence;
    uint64_t session;
    uint64_t relative_lba;
    uint32_t block_count;
    uint32_t data_bytes;
    uint32_t flags;
    uint32_t reserved;
} hios_block_service_request_t;

typedef struct {
    uint64_t magic;
    uint32_t version;
    int32_t status;
    uint64_t sequence;
    uint64_t write_epoch;
    uint64_t durable_epoch;
    uint32_t bytes_transferred;
    uint32_t durable;
    uint64_t volume_id;
    uint64_t volume_block_count;
    uint32_t volume_generation;
    uint32_t block_size;
    uint32_t max_transfer_blocks;
    uint32_t supported_rights;
    uint32_t reserved[2];
} hios_block_service_response_t;

typedef struct {
    uint64_t badge;
    uint64_t volume_id;
    uint64_t first_lba;
    uint64_t block_count;
    uint64_t last_sequence;
    uint32_t generation;
    uint32_t volume_generation;
    uint32_t rights;
    uint8_t active;
    uint8_t retired;
} hios_block_service_session_t;

typedef struct {
    uint32_t magic;
    uint32_t device_state;
    uint16_t service_generation;
    uint16_t reserved;
    uint64_t device_id;
    uint32_t device_generation;
    uint32_t reserved2;
    const hios_block_provider_t *provider;
    uint64_t write_epoch;
    uint64_t durable_epoch;
    hios_block_service_session_t sessions[HIOS_BLOCK_SERVICE_MAX_CLIENTS];
} hios_block_service_t;

/*
 * device_id, provider generation, context_bytes and service_generation must
 * be nonzero. service_generation is supplied by the trusted lifecycle owner
 * and must strictly increase across service restarts; the token binds it to
 * the slot generation so an old session cannot revive after reinitialization.
 * Provider descriptor and context storage are borrowed for the service life.
 */
hios_block_service_status_t hios_block_service_init(
    hios_block_service_t *service, const hios_block_provider_t *provider,
    uint32_t service_generation);

/*
 * Trusted control-plane operation, not an RPC. The session is bound to a
 * kernel-derived nonzero badge and a bounded partition/volume range.
 * WRITE requires FLUSH authority as well.
 */
hios_block_service_status_t hios_block_service_grant(
    hios_block_service_t *service, uint64_t trusted_badge,
    uint64_t volume_id, uint32_t volume_generation,
    uint64_t first_lba, uint64_t block_count, uint32_t rights,
    uint64_t *session_out);

/* Trusted control-plane operation. Revocation invalidates the slot generation. */
hios_block_service_status_t hios_block_service_revoke(
    hios_block_service_t *service, uint64_t session);

/*
 * Serialized request dispatch. caller_badge is out-of-band kernel metadata.
 * buffer is a service-owned staging window, not a client physical address.
 * READ/WRITE require exactly block_count * block_size bytes. FLUSH requires
 * an empty window. Packet, response, service, provider descriptor, provider
 * context and staging ranges must be disjoint.
 */
hios_block_service_status_t hios_block_service_dispatch(
    hios_block_service_t *service, uint64_t caller_badge,
    const hios_block_service_request_t *request,
    hios_block_service_response_t *response,
    void *buffer, size_t buffer_bytes);

#endif
