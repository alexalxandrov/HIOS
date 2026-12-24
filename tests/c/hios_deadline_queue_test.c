/* Host tests for the fixed-capacity deadline queue. SPDX-License-Identifier: MIT. */
#include "hios_deadline_queue.h"

#include <inttypes.h>
#include <stdio.h>

static unsigned long checks;
#define CHECK(condition) do { \
    ++checks; \
    if (!(condition)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #condition); \
        return 1; \
    } \
} while (0)

#define MODEL_CAPACITY 128u
#define RANDOM_STEPS 10000u

typedef struct {
    hios_deadline_event_t events[MODEL_CAPACITY];
    size_t count;
    hios_deadline_ticket_t next_ticket;
} model_t;

static uint32_t random_next(uint32_t *state)
{
    *state = (*state * UINT32_C(1664525)) + UINT32_C(1013904223);
    return *state;
}

static int event_equal(
    const hios_deadline_event_t *left,
    const hios_deadline_event_t *right)
{
    return left->deadline_ns == right->deadline_ns &&
           left->ticket == right->ticket &&
           left->token == right->token &&
           left->owner_id == right->owner_id &&
           left->generation == right->generation;
}

static size_t model_first(const model_t *model)
{
    size_t first = 0;
    for (size_t i = 1; i < model->count; ++i) {
        if (model->events[i].deadline_ns <
                model->events[first].deadline_ns ||
            (model->events[i].deadline_ns ==
                 model->events[first].deadline_ns &&
             model->events[i].ticket < model->events[first].ticket)) {
            first = i;
        }
    }
    return first;
}

static void model_remove(model_t *model, size_t index)
{
    for (size_t i = index; i + 1u < model->count; ++i) {
        model->events[i] = model->events[i + 1u];
    }
    --model->count;
}

static void model_add(
    model_t *model,
    uint32_t owner,
    uint32_t generation,
    uint64_t deadline,
    uint64_t token)
{
    model->events[model->count++] = (hios_deadline_event_t) {
        .deadline_ns = deadline,
        .ticket = model->next_ticket++,
        .token = token,
        .owner_id = owner,
        .generation = generation
    };
}

static int check_model(
    const hios_deadline_queue_t *queue,
    const model_t *model)
{
    hios_deadline_event_t actual = {
        .deadline_ns = UINT64_C(0xaaaaaaaaaaaaaaaa),
        .ticket = UINT64_C(0xbbbbbbbbbbbbbbbb),
        .token = UINT64_C(0xcccccccccccccccc),
        .owner_id = UINT32_C(0xdddddddd),
        .generation = UINT32_C(0xeeeeeeee)
    };
    CHECK(queue->count == model->count);
    if (model->count == 0) {
        CHECK(hios_deadline_peek(queue, &actual) ==
              HIOS_DEADLINE_STATUS_NOT_FOUND);
        CHECK(actual.ticket == UINT64_C(0xbbbbbbbbbbbbbbbb));
        return 0;
    }
    CHECK(hios_deadline_peek(queue, &actual) == HIOS_DEADLINE_STATUS_OK);
    CHECK(event_equal(&actual, &model->events[model_first(model)]));
    return 0;
}

int main(void)
{
    hios_deadline_queue_t queue;
    hios_deadline_ticket_t ticket = UINT64_C(0x12345678);
    hios_deadline_event_t event = {
        .deadline_ns = 111,
        .ticket = 222,
        .token = 333,
        .owner_id = 444,
        .generation = 555
    };

    CHECK(hios_deadline_queue_init(NULL) ==
          HIOS_DEADLINE_STATUS_BAD_ARGUMENT);
    CHECK(hios_deadline_queue_init(&queue) == HIOS_DEADLINE_STATUS_OK);
    CHECK(queue.count == 0 && queue.next_ticket == 1);
    CHECK(hios_deadline_peek(&queue, &event) ==
          HIOS_DEADLINE_STATUS_NOT_FOUND);
    CHECK(event.ticket == 222);
    CHECK(hios_deadline_pop_due(&queue, 999, &event) ==
          HIOS_DEADLINE_STATUS_NOT_DUE);
    CHECK(event.ticket == 222);

    CHECK(hios_deadline_schedule(NULL, 1, 1, 0, 0, &ticket) ==
          HIOS_DEADLINE_STATUS_BAD_ARGUMENT);
    CHECK(hios_deadline_schedule(&queue, 1, 1, 0, 0, NULL) ==
          HIOS_DEADLINE_STATUS_BAD_ARGUMENT);
    CHECK(hios_deadline_schedule(&queue, 0, 1, 0, 0, &ticket) ==
          HIOS_DEADLINE_STATUS_BAD_OWNER);
    CHECK(hios_deadline_schedule(&queue, 1, 0, 0, 0, &ticket) ==
          HIOS_DEADLINE_STATUS_BAD_GENERATION);
    CHECK(ticket == UINT64_C(0x12345678));
    CHECK(queue.count == 0 && queue.next_ticket == 1);

    /* Earliest deadline first; equal deadlines retain insertion order. */
    hios_deadline_ticket_t t20a, t10, t20b, t5;
    CHECK(hios_deadline_schedule(&queue, 1, 3, 20, 201, &t20a) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_schedule(&queue, 2, 4, 10, 101, &t10) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_schedule(&queue, 1, 3, 20, 202, &t20b) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_schedule(&queue, 2, 4, 5, 51, &t5) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(t20a < t10 && t10 < t20b && t20b < t5);
    CHECK(hios_deadline_peek(&queue, &event) == HIOS_DEADLINE_STATUS_OK);
    CHECK(event.deadline_ns == 5 && event.ticket == t5);
    CHECK(hios_deadline_pop_due(&queue, 4, &event) ==
          HIOS_DEADLINE_STATUS_NOT_DUE);
    CHECK(event.ticket == t5);
    CHECK(hios_deadline_pop_due(&queue, 5, &event) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(event.ticket == t5 && event.token == 51);
    CHECK(hios_deadline_pop_due(&queue, 10, &event) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(event.ticket == t10 && event.token == 101);
    CHECK(hios_deadline_pop_due(&queue, 20, &event) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(event.ticket == t20a && event.token == 201);
    CHECK(hios_deadline_pop_due(&queue, 20, &event) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(event.ticket == t20b && event.token == 202);
    CHECK(queue.count == 0);

    /* A ticket cannot be cancelled by another service or an old generation. */
    CHECK(hios_deadline_schedule(&queue, 7, 9, 100, 700, &ticket) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_cancel(&queue, ticket, 8, 9) ==
          HIOS_DEADLINE_STATUS_BAD_OWNER);
    CHECK(hios_deadline_cancel(&queue, ticket, 7, 8) ==
          HIOS_DEADLINE_STATUS_STALE_GENERATION);
    CHECK(queue.count == 1);
    CHECK(hios_deadline_cancel(&queue, ticket, 7, 9) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_cancel(&queue, ticket, 7, 9) ==
          HIOS_DEADLINE_STATUS_NOT_FOUND);
    CHECK(hios_deadline_cancel(&queue, 0, 7, 9) ==
          HIOS_DEADLINE_STATUS_BAD_ARGUMENT);
    CHECK(hios_deadline_cancel(&queue, 1, 0, 9) ==
          HIOS_DEADLINE_STATUS_BAD_OWNER);
    CHECK(hios_deadline_cancel(&queue, 1, 7, 0) ==
          HIOS_DEADLINE_STATUS_BAD_GENERATION);

    /* Generation cleanup must preserve the next generation and other owners. */
    hios_deadline_ticket_t ignored;
    CHECK(hios_deadline_schedule(&queue, 1, 3, 30, 1, &ignored) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_schedule(&queue, 1, 4, 20, 2, &ignored) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_schedule(&queue, 2, 3, 10, 3, &ignored) ==
          HIOS_DEADLINE_STATUS_OK);
    size_t removed = 999;
    CHECK(hios_deadline_cancel_generation(&queue, 1, 3, &removed) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(removed == 1 && queue.count == 2);
    CHECK(hios_deadline_cancel_generation(&queue, 0, 3, &removed) ==
          HIOS_DEADLINE_STATUS_BAD_OWNER);
    CHECK(hios_deadline_cancel_generation(&queue, 1, 0, &removed) ==
          HIOS_DEADLINE_STATUS_BAD_GENERATION);
    CHECK(hios_deadline_cancel_generation(&queue, 1, 4, NULL) ==
          HIOS_DEADLINE_STATUS_BAD_ARGUMENT);
    CHECK(hios_deadline_cancel_generation(&queue, 1, 4, &removed) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(removed == 1 && queue.count == 1);
    CHECK(hios_deadline_peek(&queue, &event) == HIOS_DEADLINE_STATUS_OK);
    CHECK(event.owner_id == 2 && event.generation == 3);
    CHECK(hios_deadline_cancel_generation(&queue, 2, 3, &removed) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(removed == 1 && queue.count == 0);
    CHECK(hios_deadline_cancel_generation(&queue, 2, 3, &removed) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(removed == 0);

    /* Capacity is fixed and a failed insertion does not consume a ticket. */
    hios_deadline_ticket_t capacity_tickets[HIOS_DEADLINE_QUEUE_CAPACITY];
    for (size_t i = 0; i < HIOS_DEADLINE_QUEUE_CAPACITY; ++i) {
        CHECK(hios_deadline_schedule(&queue, 9, 2,
                  (uint64_t)(HIOS_DEADLINE_QUEUE_CAPACITY - i),
                  (uint64_t)i, &capacity_tickets[i]) ==
              HIOS_DEADLINE_STATUS_OK);
    }
    CHECK(queue.count == HIOS_DEADLINE_QUEUE_CAPACITY);
    const hios_deadline_ticket_t next_before_full = queue.next_ticket;
    ticket = UINT64_C(0xabcdef);
    CHECK(hios_deadline_schedule(&queue, 9, 2, 1, 999, &ticket) ==
          HIOS_DEADLINE_STATUS_FULL);
    CHECK(ticket == UINT64_C(0xabcdef));
    CHECK(queue.count == HIOS_DEADLINE_QUEUE_CAPACITY);
    CHECK(queue.next_ticket == next_before_full);
    CHECK(hios_deadline_cancel(&queue, capacity_tickets[3], 9, 2) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(hios_deadline_schedule(&queue, 9, 2, 1, 999, &ticket) ==
          HIOS_DEADLINE_STATUS_OK);
    CHECK(queue.count == HIOS_DEADLINE_QUEUE_CAPACITY);
    CHECK(ticket == next_before_full);

    /* Ticket exhaustion fails closed without modifying queue state. */
    CHECK(hios_deadline_queue_init(&queue) == HIOS_DEADLINE_STATUS_OK);
    queue.next_ticket = UINT64_MAX;
    ticket = UINT64_C(0xabcdef);
    CHECK(hios_deadline_schedule(&queue, 1, 1, 1, 1, &ticket) ==
          HIOS_DEADLINE_STATUS_OVERFLOW);
    CHECK(ticket == UINT64_C(0xabcdef) && queue.count == 0);
    queue.next_ticket = 0;
    CHECK(hios_deadline_schedule(&queue, 1, 1, 1, 1, &ticket) ==
          HIOS_DEADLINE_STATUS_OVERFLOW);
    CHECK(queue.count == 0);

    /* Deterministic differential model: mixed schedule/cancel/cleanup/pop/peek. */
    CHECK(hios_deadline_queue_init(&queue) == HIOS_DEADLINE_STATUS_OK);
    model_t model = { .count = 0, .next_ticket = 1 };
    uint32_t rng = UINT32_C(0x48494f53);
    uint64_t now = 1000;

    for (size_t step = 0; step < RANDOM_STEPS; ++step) {
        const uint32_t choice = random_next(&rng) % 5u;
        now += random_next(&rng) % 4u;

        if (choice <= 1u) {
            const uint32_t owner = 1u + (random_next(&rng) % 3u);
            const uint32_t generation = 1u + (random_next(&rng) % 5u);
            const uint64_t deadline = now + (random_next(&rng) % 80u);
            const uint64_t token = (uint64_t)step;
            hios_deadline_ticket_t inserted = UINT64_C(0xfeed);
            const hios_deadline_status_t result = hios_deadline_schedule(
                &queue, owner, generation, deadline, token, &inserted);
            if (model.count == HIOS_DEADLINE_QUEUE_CAPACITY) {
                CHECK(result == HIOS_DEADLINE_STATUS_FULL);
                CHECK(inserted == UINT64_C(0xfeed));
            } else {
                CHECK(result == HIOS_DEADLINE_STATUS_OK);
                model_add(&model, owner, generation, deadline, token);
                CHECK(inserted == model.next_ticket - 1u);
            }
        } else if (choice == 2u) {
            hios_deadline_ticket_t target = 0;
            uint32_t owner = 1u, generation = 1u;
            int found = 0;
            if (model.count != 0 && (random_next(&rng) & 1u) != 0) {
                const size_t selected =
                    random_next(&rng) % (uint32_t)model.count;
                target = model.events[selected].ticket;
                owner = model.events[selected].owner_id;
                generation = model.events[selected].generation;
                found = 1;
                const uint32_t wrong = random_next(&rng) % 4u;
                if (wrong == 1u) owner = owner == 1u ? 2u : 1u;
                if (wrong == 2u) generation = generation + 1u;
            } else {
                target = UINT64_C(0xf000000000000000) | step;
            }

            const hios_deadline_status_t result =
                hios_deadline_cancel(&queue, target, owner, generation);
            if (!found) {
                CHECK(result == HIOS_DEADLINE_STATUS_NOT_FOUND);
            } else {
                size_t selected = 0;
                while (selected < model.count &&
                       model.events[selected].ticket != target) {
                    ++selected;
                }
                CHECK(selected < model.count);
                if (owner != model.events[selected].owner_id) {
                    CHECK(result == HIOS_DEADLINE_STATUS_BAD_OWNER);
                } else if (generation != model.events[selected].generation) {
                    CHECK(result == HIOS_DEADLINE_STATUS_STALE_GENERATION);
                } else {
                    CHECK(result == HIOS_DEADLINE_STATUS_OK);
                    model_remove(&model, selected);
                }
            }
        } else if (choice == 3u) {
            const uint32_t owner = 1u + (random_next(&rng) % 3u);
            const uint32_t generation = 1u + (random_next(&rng) % 5u);
            size_t expected_removed = 0;
            for (size_t i = 0; i < model.count;) {
                if (model.events[i].owner_id == owner &&
                    model.events[i].generation == generation) {
                    model_remove(&model, i);
                    ++expected_removed;
                } else {
                    ++i;
                }
            }
            removed = SIZE_MAX;
            CHECK(hios_deadline_cancel_generation(
                      &queue, owner, generation, &removed) ==
                  HIOS_DEADLINE_STATUS_OK);
            CHECK(removed == expected_removed);
        } else {
            hios_deadline_event_t actual = {0};
            if (model.count == 0) {
                CHECK(hios_deadline_pop_due(&queue, now, &actual) ==
                      HIOS_DEADLINE_STATUS_NOT_DUE);
            } else {
                const size_t first = model_first(&model);
                if (model.events[first].deadline_ns <= now) {
                    CHECK(hios_deadline_pop_due(&queue, now, &actual) ==
                          HIOS_DEADLINE_STATUS_OK);
                    CHECK(event_equal(&actual, &model.events[first]));
                    model_remove(&model, first);
                } else {
                    CHECK(hios_deadline_pop_due(&queue, now, &actual) ==
                          HIOS_DEADLINE_STATUS_NOT_DUE);
                }
            }
        }
        CHECK(check_model(&queue, &model) == 0);
    }

    /* Drain the remaining model in sorted order and compare every event. */
    while (model.count != 0) {
        const size_t first = model_first(&model);
        event = (hios_deadline_event_t){0};
        CHECK(hios_deadline_pop_due(&queue, UINT64_MAX, &event) ==
              HIOS_DEADLINE_STATUS_OK);
        CHECK(event_equal(&event, &model.events[first]));
        model_remove(&model, first);
    }
    CHECK(queue.count == 0);

    printf("HIOS_DEADLINE_QUEUE_TEST_PASS checks=%lu model_steps=%u\n",
           checks, RANDOM_STEPS);
    return 0;
}
