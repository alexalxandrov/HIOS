/* SPDX-License-Identifier: MIT */
#ifndef HIOS_DEADLINE_QUEUE_H
#define HIOS_DEADLINE_QUEUE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_DEADLINE_QUEUE_CAPACITY 32u

typedef uint64_t hios_deadline_ticket_t;

typedef struct {
    uint64_t deadline_ns;
    hios_deadline_ticket_t ticket;
    uint64_t token;
    uint32_t owner_id;
    uint32_t generation;
} hios_deadline_event_t;

typedef struct {
    hios_deadline_event_t events[HIOS_DEADLINE_QUEUE_CAPACITY];
    size_t count;
    hios_deadline_ticket_t next_ticket;
} hios_deadline_queue_t;

typedef enum {
    HIOS_DEADLINE_STATUS_OK = 0,
    HIOS_DEADLINE_STATUS_BAD_ARGUMENT,
    HIOS_DEADLINE_STATUS_BAD_OWNER,
    HIOS_DEADLINE_STATUS_BAD_GENERATION,
    HIOS_DEADLINE_STATUS_FULL,
    HIOS_DEADLINE_STATUS_NOT_FOUND,
    HIOS_DEADLINE_STATUS_STALE_GENERATION,
    HIOS_DEADLINE_STATUS_NOT_DUE,
    HIOS_DEADLINE_STATUS_OVERFLOW
} hios_deadline_status_t;

/*
 * The queue is fixed-capacity, allocation-free and single-writer.
 * It never reads a clock: deadline_ns and now_ns must use the same
 * caller-supplied monotonically increasing nanosecond time domain.
 */
hios_deadline_status_t hios_deadline_queue_init(hios_deadline_queue_t *queue);

/* Insert by absolute monotonic deadline; equal deadlines preserve FIFO order. */
hios_deadline_status_t hios_deadline_schedule(
    hios_deadline_queue_t *queue,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t deadline_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out);

/* Remove an event only when both its owner and generation match. */
hios_deadline_status_t hios_deadline_cancel(
    hios_deadline_queue_t *queue,
    hios_deadline_ticket_t ticket,
    uint32_t owner_id,
    uint32_t generation);

/* Cancel every event owned by one exact service generation. */
hios_deadline_status_t hios_deadline_cancel_generation(
    hios_deadline_queue_t *queue,
    uint32_t owner_id,
    uint32_t generation,
    size_t *removed_out);

/* Observe the earliest event without removing it. */
hios_deadline_status_t hios_deadline_peek(
    const hios_deadline_queue_t *queue,
    hios_deadline_event_t *event_out);

/* Remove the earliest event only when deadline_ns <= now_ns. */
hios_deadline_status_t hios_deadline_pop_due(
    hios_deadline_queue_t *queue,
    uint64_t now_ns,
    hios_deadline_event_t *event_out);

#ifdef __cplusplus
}
#endif

#endif
