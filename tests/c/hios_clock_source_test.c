/* Host tests for HIOS clock source API. SPDX-License-Identifier: MIT. */
#include "hios_clock_source.h"
#include "hios_time_manager.h"

#include <stdio.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        (void)fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

typedef struct {
    uint64_t value;
    hios_clock_status_t status;
} scripted_clock_t;

typedef struct {
    size_t count;
    uint64_t last_token;
} dispatch_state_t;

static void record_dispatch(void *context, const hios_deadline_event_t *event)
{
    dispatch_state_t *state = context;
    ++state->count;
    state->last_token = event->token;
}

static hios_clock_status_t scripted_read(void *context, uint64_t *now_ns)
{
    scripted_clock_t *clock = context;
    if (clock == NULL || now_ns == NULL) {
        return HIOS_CLOCK_STATUS_BAD_ARGUMENT;
    }
    if (clock->status != HIOS_CLOCK_STATUS_OK) {
        return clock->status;
    }
    *now_ns = clock->value;
    return HIOS_CLOCK_STATUS_OK;
}

int main(void)
{
    hios_clock_source_t source = {0};
    hios_software_clock_t software = {0};
    uint64_t now = UINT64_C(0xfeedface);
    scripted_clock_t scripted = {
        .value = 100u,
        .status = HIOS_CLOCK_STATUS_OK
    };
    const hios_clock_source_ops_t scripted_ops = {
        .read_ns = scripted_read
    };
    hios_deadline_queue_t queue;
    hios_time_manager_t manager;
    dispatch_state_t dispatch_state = {0};
    size_t dispatched = 0u;
    hios_deadline_ticket_t ticket = 0u;

    CHECK(hios_clock_source_init(NULL, &scripted_ops, &scripted) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_clock_source_init(&source, NULL, &scripted) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_NOT_INITIALIZED);
    CHECK(hios_clock_source_init(&source, &scripted_ops, &scripted) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 100u);
    CHECK(hios_clock_source_now(&source, &now) == 0);
    CHECK(now == 100u);

    scripted.value = 99u;
    now = UINT64_C(0xfeedface);
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_REGRESSION);
    CHECK(now == UINT64_C(0xfeedface));
    scripted.value = 101u;
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 101u);
    scripted.status = HIOS_CLOCK_STATUS_SOURCE_ERROR;
    CHECK(hios_clock_source_read_ns(&source, &now) ==
          HIOS_CLOCK_STATUS_SOURCE_ERROR);

    CHECK(hios_software_clock_init(NULL, 0u) ==
          HIOS_CLOCK_STATUS_BAD_ARGUMENT);
    CHECK(hios_software_clock_advance(&software, 1u) ==
          HIOS_CLOCK_STATUS_NOT_INITIALIZED);
    CHECK(hios_software_clock_source_init(&source, &software, 500u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 500u);
    CHECK(hios_software_clock_advance(&software, 25u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 525u);
    CHECK(hios_software_clock_advance(&software, UINT64_MAX) ==
          HIOS_CLOCK_STATUS_OVERFLOW);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == 525u);
    CHECK(hios_software_clock_advance(&software, UINT64_MAX - 525u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == UINT64_MAX);
    CHECK(hios_software_clock_advance(&software, 1u) ==
          HIOS_CLOCK_STATUS_OVERFLOW);
    CHECK(hios_clock_source_read_ns(&source, &now) == HIOS_CLOCK_STATUS_OK);
    CHECK(now == UINT64_MAX);

    CHECK(hios_clock_source_now(NULL, &now) != 0);
    CHECK(hios_clock_source_now(&source, NULL) != 0);

    /* The source adapter plugs directly into the HIOS Time Manager. */
    CHECK(hios_software_clock_source_init(&source, &software, 1000u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_deadline_queue_init(&queue) == HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_time_manager_init(&manager, &queue, hios_clock_source_now,
                                 &source, record_dispatch, &dispatch_state) ==
          HIOS_TIME_STATUS_OK);
    CHECK(hios_timer_schedule_after(&manager, 3u, 1u, 50u, 0xabcdu, &ticket) ==
          HIOS_TIME_STATUS_OK);
    CHECK(hios_software_clock_advance(&software, 49u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_time_manager_poll(&manager, &dispatched) == HIOS_TIME_STATUS_OK);
    CHECK(dispatched == 0u && dispatch_state.count == 0u);
    CHECK(hios_software_clock_advance(&software, 1u) ==
          HIOS_CLOCK_STATUS_OK);
    CHECK(hios_time_manager_poll(&manager, &dispatched) == HIOS_TIME_STATUS_OK);
    CHECK(dispatched == 1u && dispatch_state.count == 1u);
    CHECK(dispatch_state.last_token == 0xabcdu);
    (void)printf("HIOS clock source: %u checks passed\n", checks);
    return 0;
}
