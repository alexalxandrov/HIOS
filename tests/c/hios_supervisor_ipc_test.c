/*
 * Host tests for bounded asynchronous Supervisor IPC.
 * SPDX-License-Identifier: MIT
 */
#include "hios_supervisor_ipc.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static unsigned checks;
static unsigned failures;

#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #condition); \
        ++failures; \
    } \
} while (0)

typedef struct {
    hios_supervisor_ipc_area_t *area;
    uint64_t tick;
    uint64_t response_badge;
    uint64_t response_tick_offset;
    uint64_t response_sequence_delta;
    uint64_t ready_generation;
    uint32_t polls_before_response;
    uint32_t polls;
    int poll_error;
    int publish_ready;
    int response_published;
    int increment_on_read;
    int increment_on_yield;
} mock_transport_t;


static int mock_poll_response(void *opaque, hios_supervisor_ipc_u64_t *badge_out)
{
    mock_transport_t *mock = opaque;
    if (mock == NULL || badge_out == NULL) {
        return -1;
    }
    ++mock->polls;
    if (mock->poll_error) {
        return -1;
    }

    if (mock->polls <= mock->polls_before_response) {
        return 0;
    }

    if (!mock->response_published) {
        if (mock->publish_ready) {
            hios_supervisor_ipc_area_publish_ready(
                mock->area, mock->ready_generation, mock->tick);
        } else {
            const uint64_t sequence = mock->area->request_sequence;
            hios_supervisor_ipc_response_t response = {
                .sequence = sequence,
                .wire = mock->area->request_wire ^ UINT64_C(0x100),
                .request_id = mock->area->request_id,
                .status_state = UINT64_C(0x12345678),
                .generation = mock->area->request_generation,
                .completed_ticks = 0,
                .notification_badge = mock->response_badge
            };
            hios_supervisor_ipc_area_publish_response(
                mock->area,
                (uint64_t)(sequence + mock->response_sequence_delta),
                &response,
                mock->tick + mock->response_tick_offset);
        }
        mock->response_published = 1;
    }
    *badge_out = mock->response_badge;
    return 1;
}

static hios_supervisor_ipc_u64_t mock_read_ticks(void *opaque)
{
    mock_transport_t *mock = opaque;
    const uint64_t result = mock->tick;
    if (mock->increment_on_read) {
        ++mock->tick;
    }
    return result;
}

static void mock_yield(void *opaque)
{
    mock_transport_t *mock = opaque;
    if (mock->increment_on_yield) {
        ++mock->tick;
    }
}

static hios_supervisor_ipc_ops_t mock_ops(void)
{
    return (hios_supervisor_ipc_ops_t) {
        .poll_response = mock_poll_response,
        .read_ticks = mock_read_ticks,
        .yield = mock_yield
    };
}

static void init_mock(mock_transport_t *mock, hios_supervisor_ipc_area_t *area)
{
    memset(mock, 0, sizeof(*mock));
    mock->area = area;
    mock->response_badge = UINT64_C(0x48525350);
    mock->increment_on_read = 1;
    mock->increment_on_yield = 1;
    hios_supervisor_ipc_area_init(area);
}

static hios_supervisor_ipc_request_t sample_request(void)
{
    return (hios_supervisor_ipc_request_t) {
        .wire = UINT64_C(0x04020301),
        .request_id = 77,
        .generation = 9,
        .value = 0xfeed
    };
}

static void test_request_response_round_trip(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    mock.polls_before_response = 3;
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};
    const hios_supervisor_ipc_ops_t ops = mock_ops();

    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 100, 20,
        &request, &response) == HIOS_SUPERVISOR_IPC_OK);
    CHECK(mock.polls == 4);
    CHECK(area.request_sequence == 1);
    CHECK(area.request_wire == request.wire);
    CHECK(area.request_id == request.request_id);
    CHECK(area.request_generation == request.generation);
    CHECK(area.request_value == request.value);
    CHECK(response.sequence == 1);
    CHECK(response.wire == (request.wire ^ UINT64_C(0x100)));
    CHECK(response.request_id == request.request_id);
    CHECK(response.generation == request.generation);
    CHECK(response.status_state == UINT64_C(0x12345678));
    CHECK(response.notification_badge == mock.response_badge);

    hios_supervisor_ipc_request_t decoded = {0};
    CHECK(hios_supervisor_ipc_area_read_request(&area, 1, &decoded) == 0);
    CHECK(decoded.wire == request.wire);
    CHECK(decoded.request_id == request.request_id);
    CHECK(decoded.generation == request.generation);
    CHECK(decoded.value == request.value);
}

static void test_multiple_calls_use_monotonic_transport_sequence(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 100, 20,
        &request, &response) == HIOS_SUPERVISOR_IPC_OK);
    mock.response_published = 0;
    mock.polls = 0;
    mock.tick += 2;
    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 100, 20,
        &request, &response) == HIOS_SUPERVISOR_IPC_OK);
    CHECK(area.request_sequence == 2);
    CHECK(response.sequence == 2);
}

static void test_timeout_by_monotonic_ticks(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    mock.polls_before_response = UINT32_MAX;
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 5, 100,
        &request, &response) == HIOS_SUPERVISOR_IPC_TIMEOUT);
    CHECK(mock.polls <= 5);
    CHECK(area.request_sequence == 1);
}

static void test_timeout_by_poll_budget(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    mock.polls_before_response = UINT32_MAX;
    mock.increment_on_read = 0;
    mock.increment_on_yield = 0;
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 1000, 3,
        &request, &response) == HIOS_SUPERVISOR_IPC_TIMEOUT);
    CHECK(mock.polls == 3);
}

static void test_tsc_wraparound_timeout(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    mock.tick = UINT64_MAX - 2u;
    mock.polls_before_response = UINT32_MAX;
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 5, 100,
        &request, &response) == HIOS_SUPERVISOR_IPC_TIMEOUT);
    CHECK(mock.polls < 100);
}

static void test_ready_timeout_bad_badge_and_bad_area(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    const hios_supervisor_ipc_ops_t ops = mock_ops();

    init_mock(&mock, &area);
    mock.polls_before_response = UINT32_MAX;
    CHECK(hios_supervisor_ipc_wait_ready(
        &area, &ops, &mock, mock.response_badge, 5, 5, 100) ==
        HIOS_SUPERVISOR_IPC_TIMEOUT);

    init_mock(&mock, &area);
    const uint64_t expected_badge = mock.response_badge;
    mock.response_badge ^= 1u;
    mock.publish_ready = 1;
    mock.ready_generation = 5;
    CHECK(hios_supervisor_ipc_wait_ready(
        &area, &ops, &mock, expected_badge, 5, 100, 10) ==
        HIOS_SUPERVISOR_IPC_BAD_BADGE);

    init_mock(&mock, &area);
    area.magic = 0;
    CHECK(hios_supervisor_ipc_wait_ready(
        &area, &ops, &mock, mock.response_badge, 5, 100, 10) ==
        HIOS_SUPERVISOR_IPC_BAD_AREA);
}

static void test_late_response_is_rejected(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    mock.response_tick_offset = 20;
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 10, 20,
        &request, &response) == HIOS_SUPERVISOR_IPC_TIMEOUT);
}

static void test_bad_badge_and_stale_response_rejected(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    hios_supervisor_ipc_response_t response = {0};
    hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_ops_t ops = mock_ops();

    init_mock(&mock, &area);
    const uint64_t expected_badge = mock.response_badge;
    mock.response_badge ^= 0x10;
    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, expected_badge, 100, 10,
        &request, &response) == HIOS_SUPERVISOR_IPC_BAD_BADGE);

    init_mock(&mock, &area);
    mock.response_sequence_delta = 1;
    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 100, 10,
        &request, &response) == HIOS_SUPERVISOR_IPC_STALE_RESPONSE);
}

static void test_poll_errors(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    init_mock(&mock, &area);
    mock.poll_error = 1;
    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 100, 10,
        &request, &response) == HIOS_SUPERVISOR_IPC_POLL_FAILED);
    CHECK(area.request_sequence == 1);
    CHECK(mock.polls == 1);
}

static void test_ready_handshake(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    mock.publish_ready = 1;
    mock.ready_generation = 5;
    const hios_supervisor_ipc_ops_t ops = mock_ops();

    CHECK(hios_supervisor_ipc_wait_ready(
        &area, &ops, &mock, mock.response_badge, 5, 100, 10) ==
        HIOS_SUPERVISOR_IPC_OK);

    mock.response_published = 0;
    mock.polls = 0;
    mock.ready_generation = 6;
    CHECK(hios_supervisor_ipc_wait_ready(
        &area, &ops, &mock, mock.response_badge, 5, 100, 10) ==
        HIOS_SUPERVISOR_IPC_BAD_READY);
}

static void test_bad_arguments_and_sequence_exhaustion(void)
{
    hios_supervisor_ipc_area_t area;
    mock_transport_t mock;
    init_mock(&mock, &area);
    const hios_supervisor_ipc_ops_t ops = mock_ops();
    const hios_supervisor_ipc_request_t request = sample_request();
    hios_supervisor_ipc_response_t response = {0};

    CHECK(hios_supervisor_ipc_call(
        &area, NULL, &mock, mock.response_badge, 100, 10,
        &request, &response) == HIOS_SUPERVISOR_IPC_BAD_ARGUMENT);
    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 0, 10,
        &request, &response) == HIOS_SUPERVISOR_IPC_BAD_ARGUMENT);
    CHECK(hios_supervisor_ipc_wait_ready(
        NULL, &ops, &mock, mock.response_badge, 1, 100, 10) ==
        HIOS_SUPERVISOR_IPC_BAD_ARGUMENT);

    area.request_sequence = UINT64_MAX;
    CHECK(hios_supervisor_ipc_call(
        &area, &ops, &mock, mock.response_badge, 100, 10,
        &request, &response) == HIOS_SUPERVISOR_IPC_SEQUENCE_EXHAUSTED);
}

int main(void)
{
    test_request_response_round_trip();
    test_multiple_calls_use_monotonic_transport_sequence();
    test_timeout_by_monotonic_ticks();
    test_timeout_by_poll_budget();
    test_tsc_wraparound_timeout();
    test_ready_timeout_bad_badge_and_bad_area();
    test_late_response_is_rejected();
    test_bad_badge_and_stale_response_rejected();
    test_poll_errors();
    test_ready_handshake();
    test_bad_arguments_and_sequence_exhaustion();
    printf("HIOS_SUPERVISOR_IPC_TEST checks=%u failures=%u\n",
           checks, failures);
    return failures == 0 ? 0 : 1;
}
