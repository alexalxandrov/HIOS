/* Host tests for Supervisor v4 PEEK framing. SPDX-License-Identifier: MIT. */
#include "hios_supervisor_wire.h"
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

static unsigned long long checks;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); return 1; \
} } while (0)

static uint64_t rng_next(uint64_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 7;
    *state ^= *state << 17;
    return *state;
}

static hios_supervisor_reply_frame_t valid_frame(hios_word_t sequence)
{
    const hios_supervisor_reply_frame_t frame = {
        HIOS_SUPERVISOR_REPLY_LABEL_VALUE,
        4u,
        0u,
        0u,
        HIOS_SUPERVISOR_WIRE_HEADER(
            HIOS_SUPERVISOR_PROTOCOL_VERSION,
            HIOS_SUPERVISOR_OP_EVENT_PEEK,
            HIOS_SUPERVISOR_SERVICE_CLIENT_ID),
        sequence,
        HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(
            HIOS_SUPERVISOR_STATUS_OK,
            HIOS_SUPERVISOR_EVENT_FAULTED,
            HIOS_SUPERVISOR_ACTION_NONE),
        9u
    };
    return frame;
}

static int same_event(
    const hios_supervisor_event_t *a,
    const hios_supervisor_event_t *b)
{
    return a->sequence == b->sequence &&
           a->service_id == b->service_id &&
           a->generation == b->generation &&
           a->type == b->type;
}

/* Independent expected-result oracle for one frame. */
static hios_supervisor_wire_decode_status_t expected_status(
    hios_word_t expected_sequence,
    const hios_supervisor_reply_frame_t *f)
{
    if (expected_sequence == 0u || f == 0)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_ARGUMENT;
    if (f->label != HIOS_SUPERVISOR_REPLY_LABEL_VALUE ||
        f->length != 4u || f->extra_caps != 0u || f->badge != 0u)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_ENVELOPE;
    if ((f->wire & ~((hios_word_t)0xffffffffu)) != 0u ||
        (f->status_state & ~((hios_word_t)0x00ffffffu)) != 0u)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_RESERVED_BITS;
    if (HIOS_SUPERVISOR_WIRE_VERSION(f->wire) != HIOS_SUPERVISOR_PROTOCOL_VERSION)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_VERSION;
    if (HIOS_SUPERVISOR_WIRE_OPCODE(f->wire) != HIOS_SUPERVISOR_OP_EVENT_PEEK)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_OPCODE;
    if (f->request_id != expected_sequence)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_SEQUENCE;
    if (HIOS_SUPERVISOR_WIRE_STATUS(f->status_state) != HIOS_SUPERVISOR_STATUS_OK)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_STATUS;
    if (HIOS_SUPERVISOR_WIRE_ACTION(f->status_state) != HIOS_SUPERVISOR_ACTION_NONE)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_ACTION;
    if (HIOS_SUPERVISOR_WIRE_SERVICE_ID(f->wire) == 0u || f->generation == 0u)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_IDENTITY;
    if (HIOS_SUPERVISOR_WIRE_STATE(f->status_state) < HIOS_SUPERVISOR_EVENT_STARTING ||
        HIOS_SUPERVISOR_WIRE_STATE(f->status_state) > HIOS_SUPERVISOR_EVENT_STOPPED)
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_EVENT_TYPE;
    return HIOS_SUPERVISOR_WIRE_DECODE_OK;
}

static int check_one(hios_word_t sequence, const hios_supervisor_reply_frame_t *frame)
{
    hios_supervisor_event_t out = {
        UINT64_C(0x1111111111111111),
        UINT64_C(0x2222222222222222),
        UINT64_C(0x3333333333333333),
        UINT64_C(0x4444444444444444)
    };
    const hios_supervisor_event_t before = out;
    const hios_supervisor_wire_decode_status_t expected =
        expected_status(sequence, frame);
    const hios_supervisor_wire_decode_status_t actual =
        hios_supervisor_decode_event_peek_reply(sequence, frame, &out);

    CHECK(actual == expected);
    if (actual == HIOS_SUPERVISOR_WIRE_DECODE_OK) {
        CHECK(out.sequence == frame->request_id);
        CHECK(out.service_id == HIOS_SUPERVISOR_WIRE_SERVICE_ID(frame->wire));
        CHECK(out.generation == frame->generation);
        CHECK(out.type == HIOS_SUPERVISOR_WIRE_STATE(frame->status_state));
    } else {
        CHECK(same_event(&out, &before));
    }
    return 0;
}

static int boundary_cases(void)
{
    hios_supervisor_reply_frame_t f = valid_frame(17u);
    hios_supervisor_event_t event = {0};

    CHECK(hios_supervisor_decode_event_peek_reply(17u, &f, &event) ==
          HIOS_SUPERVISOR_WIRE_DECODE_OK);
    CHECK(event.sequence == 17u && event.service_id == HIOS_SUPERVISOR_SERVICE_CLIENT_ID);
    CHECK(event.generation == 9u && event.type == HIOS_SUPERVISOR_EVENT_FAULTED);
    CHECK(hios_supervisor_decode_event_peek_reply(0u, &f, &event) ==
          HIOS_SUPERVISOR_WIRE_DECODE_BAD_ARGUMENT);
    CHECK(hios_supervisor_decode_event_peek_reply(17u, 0, &event) ==
          HIOS_SUPERVISOR_WIRE_DECODE_BAD_ARGUMENT);
    CHECK(hios_supervisor_decode_event_peek_reply(17u, &f, 0) ==
          HIOS_SUPERVISOR_WIRE_DECODE_BAD_ARGUMENT);

    for (hios_word_t v = 0u; v <= 5u; ++v) {
        f = valid_frame(17u); f.label = v; CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u); f.length = v; CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u); f.extra_caps = v; CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u); f.badge = v; CHECK(check_one(17u, &f) == 0);
    }
    for (hios_word_t v = 0u; v <= 7u; ++v) {
        f = valid_frame(17u);
        f.wire = HIOS_SUPERVISOR_WIRE_HEADER(v, HIOS_SUPERVISOR_OP_EVENT_PEEK,
                                              HIOS_SUPERVISOR_SERVICE_CLIENT_ID);
        CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u);
        f.wire = HIOS_SUPERVISOR_WIRE_HEADER(HIOS_SUPERVISOR_PROTOCOL_VERSION, v,
                                              HIOS_SUPERVISOR_SERVICE_CLIENT_ID);
        CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u);
        f.status_state = HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(
            v, HIOS_SUPERVISOR_EVENT_FAULTED, HIOS_SUPERVISOR_ACTION_NONE);
        CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u);
        f.status_state = HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(
            HIOS_SUPERVISOR_STATUS_OK, HIOS_SUPERVISOR_EVENT_FAULTED, v);
        CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u);
        f.status_state = HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(
            HIOS_SUPERVISOR_STATUS_OK, v, HIOS_SUPERVISOR_ACTION_NONE);
        CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u); f.request_id = v; CHECK(check_one(17u, &f) == 0);
        f = valid_frame(17u); f.generation = v; CHECK(check_one(17u, &f) == 0);
    }

    f = valid_frame(17u); f.wire |= ((hios_word_t)1u << 32);
    CHECK(check_one(17u, &f) == 0);
    f = valid_frame(17u); f.status_state |= ((hios_word_t)1u << 24);
    CHECK(check_one(17u, &f) == 0);
    f = valid_frame(17u); f.wire = HIOS_SUPERVISOR_WIRE_HEADER(
        HIOS_SUPERVISOR_PROTOCOL_VERSION, HIOS_SUPERVISOR_OP_EVENT_PEEK, 0u);
    CHECK(check_one(17u, &f) == 0);
    f = valid_frame(17u); f.request_id = 18u; CHECK(check_one(17u, &f) == 0);
    return 0;
}

static int deterministic_mutations(void)
{
    uint64_t seed = UINT64_C(0x6f4a7c15d3b92e01);
    for (unsigned long i = 0; i < 50000u; ++i) {
        const hios_word_t sequence = 1u + (hios_word_t)(rng_next(&seed) & 0xffffu);
        hios_supervisor_reply_frame_t f = valid_frame(sequence);
        const hios_word_t v = (hios_word_t)rng_next(&seed);
        switch (rng_next(&seed) % 8u) {
        case 0: f.label = v; break;
        case 1: f.length = v; break;
        case 2: f.extra_caps = v; break;
        case 3: f.badge = v; break;
        case 4: f.wire = v; break;
        case 5: f.request_id = v; break;
        case 6: f.status_state = v; break;
        default: f.generation = v; break;
        }
        CHECK(check_one(sequence, &f) == 0);
    }
    return 0;
}

int main(void)
{
    CHECK(boundary_cases() == 0);
    CHECK(deterministic_mutations() == 0);
    CHECK(check_one(0u, 0) == 0);
    printf("HIOS_SUPERVISOR_WIRE_TEST_PASS checks=%llu mutated_frames=50000\n", checks);
    return 0;
}
