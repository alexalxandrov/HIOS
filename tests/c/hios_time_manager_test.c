/* Host tests for HIOS time manager. SPDX-License-Identifier: MIT. */
#include "hios_time_manager.h"
#include <stdio.h>

static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); return 1; } } while (0)

typedef struct { uint64_t now; int fail; } fake_clock_t;
typedef struct { hios_deadline_event_t events[64]; size_t count; } dispatch_log_t;
static int fake_now(void *context, uint64_t *now)
{
    fake_clock_t *clock = context;
    if (clock->fail) return -1;
    *now = clock->now;
    return 0;
}
static void record_event(void *context, const hios_deadline_event_t *event)
{
    dispatch_log_t *log = context;
    if (log->count < 64) log->events[log->count++] = *event;
}

int main(void)
{
    hios_deadline_queue_t queue;
    hios_time_manager_t manager;
    fake_clock_t clock = { .now = 100, .fail = 0 };
    dispatch_log_t log = {0};
    hios_deadline_ticket_t ticket = 0;
    size_t count = 99;

    CHECK(hios_deadline_queue_init(&queue) == HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_time_manager_init(&manager, &queue, fake_now, &clock,
                                 record_event, &log) == HIOS_TIME_STATUS_OK);
    CHECK(hios_time_manager_init(NULL, &queue, fake_now, &clock,
                                 record_event, &log) == HIOS_TIME_STATUS_BAD_ARGUMENT);
    CHECK(hios_timer_schedule_at(&manager, 1, 1, 99, 1, &ticket) == HIOS_TIME_STATUS_DEADLINE_IN_PAST);
    CHECK(ticket == 0 && queue.count == 0);
    CHECK(hios_timer_schedule_after(&manager, 1, 1, UINT64_MAX, 2, &ticket) == HIOS_TIME_STATUS_OVERFLOW);
    CHECK(hios_timer_schedule_after(&manager, 1, 1, 10, 3, &ticket) == HIOS_TIME_STATUS_OK);
    CHECK(ticket == 1 && queue.count == 1);
    clock.fail = 1;
    CHECK(hios_timer_schedule_after(&manager, 1, 1, 1, 4, &ticket) == HIOS_TIME_STATUS_CLOCK_ERROR);
    CHECK(hios_time_manager_poll(&manager, &count) == HIOS_TIME_STATUS_CLOCK_ERROR);
    CHECK(count == 0 && queue.count == 1);
    clock.fail = 0;
    clock.now = 110;
    CHECK(hios_time_manager_poll(&manager, &count) == HIOS_TIME_STATUS_OK);
    CHECK(count == 1 && log.count == 1 && log.events[0].token == 3);
    CHECK(queue.count == 0);

    /* Periodic timer is phase-locked, skips missed intervals, and keeps a stable handle. */
    clock.now = 200;
    CHECK(hios_timer_schedule_periodic(&manager, 7, 2, 210, 10, 77, &ticket) == HIOS_TIME_STATUS_OK);
    CHECK(ticket != 0 && queue.count == 1);
    clock.now = 245;
    CHECK(hios_time_manager_poll(&manager, &count) == HIOS_TIME_STATUS_OK);
    CHECK(count == 1 && log.count == 2 && log.events[1].token == 77);
    CHECK(queue.count == 1);
    hios_deadline_event_t next;
    CHECK(hios_deadline_peek(&queue, &next) == HIOS_DEADLINE_STATUS_OK);
    CHECK(next.deadline_ns == 250);
    CHECK(hios_timer_cancel(&manager, ticket, 7, 2) == HIOS_TIME_STATUS_OK);
    CHECK(queue.count == 0);
    CHECK(hios_timer_cancel(&manager, ticket, 7, 2) == HIOS_TIME_STATUS_QUEUE_ERROR);

    /* Generation cancellation removes periodic bookkeeping and one-shot entries. */
    clock.now = 300;
    CHECK(hios_timer_schedule_periodic(&manager, 8, 4, 310, 5, 88, &ticket) == HIOS_TIME_STATUS_OK);
    CHECK(hios_timer_schedule_at(&manager, 8, 4, 320, 89, &next.ticket) == HIOS_TIME_STATUS_OK);
    CHECK(hios_timer_schedule_at(&manager, 8, 5, 330, 90, &next.ticket) == HIOS_TIME_STATUS_OK);
    CHECK(hios_timer_cancel_generation(&manager, 8, 4, &count) == HIOS_TIME_STATUS_OK);
    CHECK(count == 2 && queue.count == 1);
    clock.now = 330;
    CHECK(hios_time_manager_poll(&manager, &count) == HIOS_TIME_STATUS_OK);
    CHECK(count == 1 && log.events[log.count - 1].token == 90);

    /* Periodic arithmetic overflow terminates the periodic stream after one delivery. */
    clock.now = 0;
    CHECK(hios_timer_schedule_periodic(&manager, 9, 1, 0, 1, 99, &ticket) == HIOS_TIME_STATUS_OK);
    clock.now = UINT64_MAX;
    CHECK(hios_time_manager_poll(&manager, &count) == HIOS_TIME_STATUS_OK);
    CHECK(count == 1 && log.events[log.count - 1].token == 99);
    CHECK(queue.count == 0);

    CHECK(hios_timer_schedule_periodic(&manager, 1, 1, UINT64_MAX, 0, 1, &ticket) == HIOS_TIME_STATUS_BAD_ARGUMENT);
    CHECK(queue.count == 0);
    printf("HIOS time manager: %u checks passed\n", checks);
    return 0;
}
