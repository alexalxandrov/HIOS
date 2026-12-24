/* SPDX-License-Identifier: MIT */
#ifndef HIOS_TIME_MANAGER_H
#define HIOS_TIME_MANAGER_H

#include "hios_deadline_queue.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A clock provider must return monotonic nanoseconds from one stable epoch. */
typedef int (*hios_clock_now_fn)(void *context, uint64_t *now_ns);
typedef void (*hios_timer_dispatch_fn)(
    void *context, const hios_deadline_event_t *event);

typedef struct {
    hios_deadline_ticket_t ticket;       /* Stable public handle. */
    hios_deadline_ticket_t queue_ticket; /* Current queue entry. */
    uint64_t period_ns;
    uint32_t owner_id;
    uint32_t generation;
    uint8_t active;
} hios_periodic_timer_t;

typedef struct {
    hios_deadline_queue_t *queue;
    hios_clock_now_fn clock_now;
    void *clock_context;
    hios_timer_dispatch_fn dispatch;
    void *dispatch_context;
    hios_periodic_timer_t periodic[HIOS_DEADLINE_QUEUE_CAPACITY];
} hios_time_manager_t;

typedef enum {
    HIOS_TIME_STATUS_OK = 0,
    HIOS_TIME_STATUS_BAD_ARGUMENT,
    HIOS_TIME_STATUS_CLOCK_ERROR,
    HIOS_TIME_STATUS_DEADLINE_IN_PAST,
    HIOS_TIME_STATUS_OVERFLOW,
    HIOS_TIME_STATUS_QUEUE_ERROR,
    HIOS_TIME_STATUS_PERIODIC_TABLE_FULL
} hios_time_status_t;

/*
 * The queue must already be initialized. The manager is allocation-free,
 * single-writer and non-reentrant. Clock values are monotonic nanoseconds.
 */
hios_time_status_t hios_time_manager_init(
    hios_time_manager_t *manager,
    hios_deadline_queue_t *queue,
    hios_clock_now_fn clock_now,
    void *clock_context,
    hios_timer_dispatch_fn dispatch,
    void *dispatch_context);

hios_time_status_t hios_timer_schedule_at(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t deadline_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out);

hios_time_status_t hios_timer_schedule_after(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t delay_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out);

hios_time_status_t hios_timer_schedule_periodic(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t first_deadline_ns,
    uint64_t period_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out);

hios_time_status_t hios_timer_cancel(
    hios_time_manager_t *manager,
    hios_deadline_ticket_t ticket,
    uint32_t owner_id,
    uint32_t generation);

hios_time_status_t hios_timer_cancel_generation(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    size_t *removed_out);

/* Dispatches at most queue capacity events per call; returns count via dispatched_out. */
hios_time_status_t hios_time_manager_poll(
    hios_time_manager_t *manager,
    size_t *dispatched_out);

#ifdef __cplusplus
}
#endif
#endif
