/*
 * Bounded asynchronous Supervisor IPC transport.
 * SPDX-License-Identifier: MIT
 */
#include "hios_supervisor_ipc.h"

#define HIOS_SUPERVISOR_IPC_MAX_SAFE_INTERVAL (UINT64_MAX >> 1)

static void ipc_memory_barrier(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __asm__ volatile("mfence" ::: "memory");
#else
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
#endif
}

static int valid_ops(const hios_supervisor_ipc_ops_t *ops)
{
    return ops != 0 && ops->signal_request != 0 &&
           ops->poll_response != 0 && ops->read_ticks != 0 &&
           ops->yield != 0;
}

static int valid_deadline(uint64_t timeout_ticks, uint64_t max_polls)
{
    return timeout_ticks != 0 &&
           timeout_ticks <= HIOS_SUPERVISOR_IPC_MAX_SAFE_INTERVAL &&
           max_polls != 0;
}

static int deadline_expired(uint64_t start, uint64_t now, uint64_t timeout_ticks)
{
    return (uint64_t)(now - start) >= timeout_ticks;
}

static hios_supervisor_ipc_status_t wait_for_notification(
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    uint64_t expected_badge,
    uint64_t start_ticks,
    uint64_t timeout_ticks,
    uint64_t max_polls,
    uint64_t *badge_out)
{
    for (uint64_t poll = 0; poll < max_polls; ++poll) {
        if (deadline_expired(start_ticks, ops->read_ticks(ops_context),
                             timeout_ticks)) {
            return HIOS_SUPERVISOR_IPC_TIMEOUT;
        }

        uint64_t badge = 0;
        const int result = ops->poll_response(ops_context, &badge);
        if (result < 0) {
            return HIOS_SUPERVISOR_IPC_POLL_FAILED;
        }
        if (result > 0) {
            if (badge != expected_badge) {
                return HIOS_SUPERVISOR_IPC_BAD_BADGE;
            }
            if (badge_out != 0) {
                *badge_out = badge;
            }
            return HIOS_SUPERVISOR_IPC_OK;
        }
        ops->yield(ops_context);
    }
    return HIOS_SUPERVISOR_IPC_TIMEOUT;
}

void hios_supervisor_ipc_area_init(hios_supervisor_ipc_area_t *area)
{
    if (area == 0) {
        return;
    }
    area->magic = HIOS_SUPERVISOR_IPC_MAGIC;
    area->version = HIOS_SUPERVISOR_IPC_VERSION;
    area->ready_state = 0;
    area->ready_generation = 0;
    area->ready_ticks = 0;
    area->request_sequence = 0;
    area->request_wire = 0;
    area->request_id = 0;
    area->request_generation = 0;
    area->request_value = 0;
    area->response_sequence = 0;
    area->response_wire = 0;
    area->response_id = 0;
    area->response_status_state = 0;
    area->response_generation = 0;
    area->response_ticks = 0;
    ipc_memory_barrier();
}

void hios_supervisor_ipc_area_publish_ready(
    hios_supervisor_ipc_area_t *area,
    uint64_t generation,
    uint64_t completed_ticks)
{
    if (area == 0) {
        return;
    }
    area->ready_generation = generation;
    area->ready_ticks = completed_ticks;
    ipc_memory_barrier();
    area->ready_state = HIOS_SUPERVISOR_IPC_READY;
    ipc_memory_barrier();
}

int hios_supervisor_ipc_area_read_request(
    const hios_supervisor_ipc_area_t *area,
    uint64_t expected_sequence,
    hios_supervisor_ipc_request_t *request_out)
{
    if (area == 0 || request_out == 0 || expected_sequence == 0 ||
        area->magic != HIOS_SUPERVISOR_IPC_MAGIC ||
        area->version != HIOS_SUPERVISOR_IPC_VERSION) {
        return -1;
    }

    ipc_memory_barrier();
    if (area->request_sequence != expected_sequence) {
        return -1;
    }

    request_out->wire = area->request_wire;
    request_out->request_id = area->request_id;
    request_out->generation = area->request_generation;
    request_out->value = area->request_value;
    ipc_memory_barrier();
    return 0;
}

void hios_supervisor_ipc_area_publish_response(
    hios_supervisor_ipc_area_t *area,
    uint64_t sequence,
    const hios_supervisor_ipc_response_t *response,
    uint64_t completed_ticks)
{
    if (area == 0 || response == 0 || sequence == 0) {
        return;
    }
    area->response_wire = response->wire;
    area->response_id = response->request_id;
    area->response_status_state = response->status_state;
    area->response_generation = response->generation;
    area->response_ticks = completed_ticks;
    ipc_memory_barrier();
    area->response_sequence = sequence;
    ipc_memory_barrier();
}

hios_supervisor_ipc_status_t hios_supervisor_ipc_wait_ready(
    const hios_supervisor_ipc_area_t *area,
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    uint64_t expected_badge,
    uint64_t expected_generation,
    uint64_t timeout_ticks,
    uint64_t max_polls)
{
    if (area == 0 || !valid_ops(ops) ||
        !valid_deadline(timeout_ticks, max_polls) ||
        expected_generation == 0) {
        return HIOS_SUPERVISOR_IPC_BAD_ARGUMENT;
    }
    if (area->magic != HIOS_SUPERVISOR_IPC_MAGIC ||
        area->version != HIOS_SUPERVISOR_IPC_VERSION) {
        return HIOS_SUPERVISOR_IPC_BAD_AREA;
    }

    const uint64_t start = ops->read_ticks(ops_context);
    uint64_t badge = 0;
    const hios_supervisor_ipc_status_t waited = wait_for_notification(
        ops, ops_context, expected_badge, start, timeout_ticks,
        max_polls, &badge);
    if (waited != HIOS_SUPERVISOR_IPC_OK) {
        return waited;
    }

    ipc_memory_barrier();
    const uint64_t completed = ops->read_ticks(ops_context);
    if (area->ready_state != HIOS_SUPERVISOR_IPC_READY ||
        area->ready_generation != expected_generation ||
        area->ready_ticks == 0 ||
        (uint64_t)(completed - area->ready_ticks) >= timeout_ticks) {
        return HIOS_SUPERVISOR_IPC_BAD_READY;
    }
    return HIOS_SUPERVISOR_IPC_OK;
}

hios_supervisor_ipc_status_t hios_supervisor_ipc_call(
    hios_supervisor_ipc_area_t *area,
    const hios_supervisor_ipc_ops_t *ops,
    void *ops_context,
    uint64_t expected_badge,
    uint64_t timeout_ticks,
    uint64_t max_polls,
    const hios_supervisor_ipc_request_t *request,
    hios_supervisor_ipc_response_t *response_out)
{
    if (area == 0 || request == 0 || response_out == 0 ||
        !valid_ops(ops) || !valid_deadline(timeout_ticks, max_polls)) {
        return HIOS_SUPERVISOR_IPC_BAD_ARGUMENT;
    }
    if (area->magic != HIOS_SUPERVISOR_IPC_MAGIC ||
        area->version != HIOS_SUPERVISOR_IPC_VERSION) {
        return HIOS_SUPERVISOR_IPC_BAD_AREA;
    }

    const uint64_t previous_sequence = area->request_sequence;
    if (previous_sequence == UINT64_MAX) {
        return HIOS_SUPERVISOR_IPC_SEQUENCE_EXHAUSTED;
    }
    const uint64_t sequence = previous_sequence + 1u;
    if (sequence == 0) {
        return HIOS_SUPERVISOR_IPC_SEQUENCE_EXHAUSTED;
    }

    const uint64_t start = ops->read_ticks(ops_context);
    area->request_wire = request->wire;
    area->request_id = request->request_id;
    area->request_generation = request->generation;
    area->request_value = request->value;
    ipc_memory_barrier();
    area->request_sequence = sequence;
    ipc_memory_barrier();

    if (ops->signal_request(ops_context) != 0) {
        return HIOS_SUPERVISOR_IPC_SIGNAL_FAILED;
    }

    for (uint64_t poll = 0; poll < max_polls; ++poll) {
        if (deadline_expired(start, ops->read_ticks(ops_context), timeout_ticks)) {
            return HIOS_SUPERVISOR_IPC_TIMEOUT;
        }

        uint64_t badge = 0;
        const int polled = ops->poll_response(ops_context, &badge);
        if (polled < 0) {
            return HIOS_SUPERVISOR_IPC_POLL_FAILED;
        }
        if (polled > 0) {
            if (badge != expected_badge) {
                return HIOS_SUPERVISOR_IPC_BAD_BADGE;
            }
            ipc_memory_barrier();
            if (area->response_sequence != sequence) {
                return HIOS_SUPERVISOR_IPC_STALE_RESPONSE;
            }
            if ((uint64_t)(area->response_ticks - start) >= timeout_ticks) {
                return HIOS_SUPERVISOR_IPC_TIMEOUT;
            }
            response_out->sequence = area->response_sequence;
            response_out->wire = area->response_wire;
            response_out->request_id = area->response_id;
            response_out->status_state = area->response_status_state;
            response_out->generation = area->response_generation;
            response_out->completed_ticks = area->response_ticks;
            response_out->notification_badge = badge;
            return HIOS_SUPERVISOR_IPC_OK;
        }
        ops->yield(ops_context);
    }
    return HIOS_SUPERVISOR_IPC_TIMEOUT;
}
