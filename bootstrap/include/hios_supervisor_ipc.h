/*
 * Bounded asynchronous IPC transport for the resident Supervisor.
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_SUPERVISOR_IPC_H
#define HIOS_SUPERVISOR_IPC_H

typedef unsigned long long hios_supervisor_ipc_u64_t;

#define HIOS_SUPERVISOR_IPC_MAGIC 0x48494f5352504349ULL
#define HIOS_SUPERVISOR_IPC_VERSION 1u
#define HIOS_SUPERVISOR_IPC_READY 1u
#define HIOS_SUPERVISOR_RESPONSE_BADGE 0x48525350ULL

typedef struct {
    volatile hios_supervisor_ipc_u64_t magic;
    volatile hios_supervisor_ipc_u64_t version;
    volatile hios_supervisor_ipc_u64_t ready_state;
    volatile hios_supervisor_ipc_u64_t ready_generation;
    volatile hios_supervisor_ipc_u64_t ready_ticks;
    volatile hios_supervisor_ipc_u64_t request_sequence;
    volatile hios_supervisor_ipc_u64_t request_wire;
    volatile hios_supervisor_ipc_u64_t request_id;
    volatile hios_supervisor_ipc_u64_t request_generation;
    volatile hios_supervisor_ipc_u64_t request_value;
    volatile hios_supervisor_ipc_u64_t response_sequence;
    volatile hios_supervisor_ipc_u64_t response_wire;
    volatile hios_supervisor_ipc_u64_t response_id;
    volatile hios_supervisor_ipc_u64_t response_status_state;
    volatile hios_supervisor_ipc_u64_t response_generation;
    volatile hios_supervisor_ipc_u64_t response_ticks;
} hios_supervisor_ipc_area_t;

typedef struct {
    hios_supervisor_ipc_u64_t wire;
    hios_supervisor_ipc_u64_t request_id;
    hios_supervisor_ipc_u64_t generation;
    hios_supervisor_ipc_u64_t value;
} hios_supervisor_ipc_request_t;

typedef struct {
    hios_supervisor_ipc_u64_t sequence;
    hios_supervisor_ipc_u64_t wire;
    hios_supervisor_ipc_u64_t request_id;
    hios_supervisor_ipc_u64_t status_state;
    hios_supervisor_ipc_u64_t generation;
    hios_supervisor_ipc_u64_t completed_ticks;
    hios_supervisor_ipc_u64_t notification_badge;
} hios_supervisor_ipc_response_t;

/*
 * Requests are published to the shared page before the caller yields.
 * poll_response() returns 1 when the response notification was consumed,
 * 0 when none is pending, and -1 on error. read_ticks() must return a
 * monotonically increasing counter. Timeout is expressed in counter ticks.
 */
typedef struct {
    int (*request_published)(void *context);
    int (*poll_response)(void *context, hios_supervisor_ipc_u64_t *badge_out);
    hios_supervisor_ipc_u64_t (*read_ticks)(void *context);
    void (*yield)(void *context);
} hios_supervisor_ipc_ops_t;

typedef enum {
    HIOS_SUPERVISOR_IPC_OK = 0,
    HIOS_SUPERVISOR_IPC_BAD_ARGUMENT = -1,
    HIOS_SUPERVISOR_IPC_BAD_AREA = -2,
    HIOS_SUPERVISOR_IPC_REQUEST_PUBLISH_FAILED = -3,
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
    hios_supervisor_ipc_u64_t generation,
    hios_supervisor_ipc_u64_t completed_ticks);
int hios_supervisor_ipc_area_read_request(
    const hios_supervisor_ipc_area_t *area,
    hios_supervisor_ipc_u64_t expected_sequence,
    hios_supervisor_ipc_request_t *request_out);
void hios_supervisor_ipc_area_publish_response(
    hios_supervisor_ipc_area_t *area,
    hios_supervisor_ipc_u64_t sequence,
    const hios_supervisor_ipc_response_t *response,
    hios_supervisor_ipc_u64_t completed_ticks);

hios_supervisor_ipc_status_t hios_supervisor_ipc_wait_ready(
    const hios_supervisor_ipc_area_t *area,
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    hios_supervisor_ipc_u64_t expected_badge,
    hios_supervisor_ipc_u64_t expected_generation,
    hios_supervisor_ipc_u64_t timeout_ticks,
    hios_supervisor_ipc_u64_t max_polls);

hios_supervisor_ipc_status_t hios_supervisor_ipc_call(
    hios_supervisor_ipc_area_t *area,
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    hios_supervisor_ipc_u64_t expected_badge,
    hios_supervisor_ipc_u64_t timeout_ticks,
    hios_supervisor_ipc_u64_t max_polls,
    const hios_supervisor_ipc_request_t *request,
    hios_supervisor_ipc_response_t *response_out);

#endif
