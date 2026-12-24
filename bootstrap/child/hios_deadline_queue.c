/* SPDX-License-Identifier: MIT */
#include "hios_deadline_queue.h"

static void remove_at(hios_deadline_queue_t *queue, size_t index)
{
    size_t i;
    for (i = index; i + 1u < queue->count; ++i) {
        queue->events[i] = queue->events[i + 1u];
    }
    --queue->count;
    queue->events[queue->count] = (hios_deadline_event_t){0};
}

hios_deadline_status_t hios_deadline_queue_init(hios_deadline_queue_t *queue)
{
    if (queue == 0) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    queue->count = 0;
    queue->next_ticket = 1;
    return HIOS_DEADLINE_STATUS_OK;
}

hios_deadline_status_t hios_deadline_schedule(
    hios_deadline_queue_t *queue,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t deadline_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out)
{
    size_t index;

    if (queue == 0 || ticket_out == 0) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (owner_id == 0) {
        return HIOS_DEADLINE_STATUS_BAD_OWNER;
    }
    if (generation == 0) {
        return HIOS_DEADLINE_STATUS_BAD_GENERATION;
    }
    if (queue->count > HIOS_DEADLINE_QUEUE_CAPACITY) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (queue->count == HIOS_DEADLINE_QUEUE_CAPACITY) {
        return HIOS_DEADLINE_STATUS_FULL;
    }
    if (queue->next_ticket == 0 || queue->next_ticket == UINT64_MAX) {
        return HIOS_DEADLINE_STATUS_OVERFLOW;
    }

    /* Insert after existing equal-deadline entries to preserve FIFO order. */
    index = 0;
    while (index < queue->count &&
           queue->events[index].deadline_ns <= deadline_ns) {
        ++index;
    }
    for (size_t i = queue->count; i > index; --i) {
        queue->events[i] = queue->events[i - 1u];
    }

    queue->events[index] = (hios_deadline_event_t) {
        .deadline_ns = deadline_ns,
        .ticket = queue->next_ticket,
        .token = token,
        .owner_id = owner_id,
        .generation = generation
    };
    *ticket_out = queue->next_ticket;
    ++queue->next_ticket;
    ++queue->count;
    return HIOS_DEADLINE_STATUS_OK;
}

hios_deadline_status_t hios_deadline_cancel(
    hios_deadline_queue_t *queue,
    hios_deadline_ticket_t ticket,
    uint32_t owner_id,
    uint32_t generation)
{
    if (queue == 0 || ticket == 0) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (owner_id == 0) {
        return HIOS_DEADLINE_STATUS_BAD_OWNER;
    }
    if (generation == 0) {
        return HIOS_DEADLINE_STATUS_BAD_GENERATION;
    }
    if (queue->count > HIOS_DEADLINE_QUEUE_CAPACITY) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }

    for (size_t i = 0; i < queue->count; ++i) {
        const hios_deadline_event_t *event = &queue->events[i];
        if (event->ticket == ticket) {
            if (event->owner_id != owner_id) {
                return HIOS_DEADLINE_STATUS_BAD_OWNER;
            }
            if (event->generation != generation) {
                return HIOS_DEADLINE_STATUS_STALE_GENERATION;
            }
            remove_at(queue, i);
            return HIOS_DEADLINE_STATUS_OK;
        }
    }
    return HIOS_DEADLINE_STATUS_NOT_FOUND;
}

hios_deadline_status_t hios_deadline_cancel_generation(
    hios_deadline_queue_t *queue,
    uint32_t owner_id,
    uint32_t generation,
    size_t *removed_out)
{
    size_t removed = 0;
    size_t index = 0;

    if (queue == 0 || removed_out == 0) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (owner_id == 0) {
        return HIOS_DEADLINE_STATUS_BAD_OWNER;
    }
    if (generation == 0) {
        return HIOS_DEADLINE_STATUS_BAD_GENERATION;
    }
    if (queue->count > HIOS_DEADLINE_QUEUE_CAPACITY) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }

    while (index < queue->count) {
        const hios_deadline_event_t *event = &queue->events[index];
        if (event->owner_id == owner_id && event->generation == generation) {
            remove_at(queue, index);
            ++removed;
        } else {
            ++index;
        }
    }
    *removed_out = removed;
    return HIOS_DEADLINE_STATUS_OK;
}

hios_deadline_status_t hios_deadline_peek(
    const hios_deadline_queue_t *queue,
    hios_deadline_event_t *event_out)
{
    if (queue == 0 || event_out == 0) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (queue->count > HIOS_DEADLINE_QUEUE_CAPACITY) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (queue->count == 0) {
        return HIOS_DEADLINE_STATUS_NOT_FOUND;
    }
    *event_out = queue->events[0];
    return HIOS_DEADLINE_STATUS_OK;
}

hios_deadline_status_t hios_deadline_pop_due(
    hios_deadline_queue_t *queue,
    uint64_t now_ns,
    hios_deadline_event_t *event_out)
{
    if (queue == 0 || event_out == 0) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (queue->count > HIOS_DEADLINE_QUEUE_CAPACITY) {
        return HIOS_DEADLINE_STATUS_BAD_ARGUMENT;
    }
    if (queue->count == 0 || queue->events[0].deadline_ns > now_ns) {
        return HIOS_DEADLINE_STATUS_NOT_DUE;
    }
    *event_out = queue->events[0];
    remove_at(queue, 0);
    return HIOS_DEADLINE_STATUS_OK;
}
