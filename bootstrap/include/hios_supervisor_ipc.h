/*
 * Bounded asynchronous IPC transport for the resident Supervisor.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_SUPERVISOR_IPC_H
#define HIOS_SUPERVISOR_IPC_H

#include <stdint.h>

#define HIOS_SUPERVISOR_IPC_MAGIC UINT64_C(0x48494f5352504349)
#define HIOS_SUPERVISOR_IPC_VERSION 1u
#define HIOS_SUPERVISOR_IPC_READY 1u
#define HIOS_SUPERVISOR_RESPONSE_BADGE UINT64_C(0x48525350)

typedef struct {
    volatile uint64_t magic;
    volatile uint64_t version;
    volatile uint64_t ready_state;
    volatile uint64_t ready_generation;
    volatile uint64_t ready_ticks;
    volatile uint64_t request_sequence;
    volatile uint64_t request_wire;
    volatile uint64_t request_id;
    volatile uint64_t request_generation;
    volatile uint64_t request_value;
    volatile uint64_t response_sequence;
    volatile uint64_t response_wire;
    volatile uint64_t response_id;
    volatile uint64_t response_status_state;
    volatile uint64_t response_generation;
    volatile uint64_t response_ticks;
} hios_supervisor_ipc_area_t;

typedef struct {
    uint64_t wire;
    uint64_t request_id;
    uint64_t generation;
    uint64_t value;
} hios_supervisor_ipc_request_t;

typedef struct {
    uint64_t sequence;
    uint64_t wire;
    uint64_t request_id;
    uint64_t status_state;
    uint64_t generation;
    uint64_t completed_ticks;
    uint64_t notification_badge;
} hios_supervisor_ipc_response_t;

/*
 * signal_request() must be non-blocking. poll_response() returns 1 when the
 * response notification was consumed, 0 when none is pending, and -1 on error.
 * read_ticks() must return a monotonically increasing counter. The timeout
 * value is expressed in that counter's ticks, not in milliseconds.
 */
typedef struct {
    int (*signal_request)(void *context);
    int (*poll_response)(void *context, uint64_t *badge_out);
    uint64_t (*read_ticks)(void *context);
    void (*yield)(void *context);
} hios_supervisor_ipc_ops_t;

typedef enum {
    HIOS_SUPERVISOR_IPC_OK = 0,
    HIOS_SUPERVISOR_IPC_BAD_ARGUMENT = -1,
    HIOS_SUPERVISOR_IPC_BAD_AREA = -2,
    HIOS_SUPERVISOR_IPC_SIGNAL_FAILED = -3,
    HIOS_SUPERVISOR_IPC_POLL_FAILED = -4,
    HIOS_SUPERVISOR_IPC_BAD_BADGE = -5,
    HIOS_SUPERVISOR_IPC_STALE_RESPONSE = -6,
    HIOS_SUPERVISOR_IPC_TIMEOUT = -7,
    HIOS_SUPERVISOR_IPC_BAD_READY = -8,
    HIOS_SUPERVISOR_IPC_SEQUENCE_EXHAUSTED = -9
} hios_supervisor_ipc_status_t;

void hios_supervisor_ipc_area_init(hios_supervisor_ipc_area_t *area);
void hios_supervisor_ipc_area_publish_ready(
    hios_supervisor_ipc_area_t *area,
    uint64_t generation,
    uint64_t completed_ticks);
int hios_supervisor_ipc_area_read_request(
    const hios_supervisor_ipc_area_t *area,
    uint64_t expected_sequence,
    hios_supervisor_ipc_request_t *request_out);
void hios_supervisor_ipc_area_publish_response(
    hios_supervisor_ipc_area_t *area,
    uint64_t sequence,
    const hios_supervisor_ipc_response_t *response,
    uint64_t completed_ticks);

hios_supervisor_ipc_status_t hios_supervisor_ipc_wait_ready(
    const hios_supervisor_ipc_area_t *area,
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    uint64_t expected_badge,
    uint64_t expected_generation,
    uint64_t timeout_ticks,
    uint64_t max_polls);

hios_supervisor_ipc_status_t hios_supervisor_ipc_call(
    hios_supervisor_ipc_area_t *area,
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    uint64_t expected_badge,
    uint64_t timeout_ticks,
    uint64_t max_polls,
    const hios_supervisor_ipc_request_t *request,
    hios_supervisor_ipc_response_t *response_out);

#endif
