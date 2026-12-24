/* SPDX-License-Identifier: MIT */
#include "hios_time_manager.h"

#include <string.h>

static hios_time_status_t map_queue_status(hios_deadline_status_t status)
{
    return status == HIOS_DEADLINE_STATUS_OK ? HIOS_TIME_STATUS_OK :
           status == HIOS_DEADLINE_STATUS_OVERFLOW ? HIOS_TIME_STATUS_OVERFLOW :
           HIOS_TIME_STATUS_QUEUE_ERROR;
}

static hios_periodic_timer_t *find_periodic_queue_ticket(
    hios_time_manager_t *manager, hios_deadline_ticket_t ticket)
{
    for (size_t i = 0; i < HIOS_DEADLINE_QUEUE_CAPACITY; ++i) {
        if (manager->periodic[i].active &&
            manager->periodic[i].queue_ticket == ticket) {
            return &manager->periodic[i];
        }
    }
    return NULL;
}

static hios_periodic_timer_t *find_periodic_public_ticket(
    hios_time_manager_t *manager, hios_deadline_ticket_t ticket)
{
    for (size_t i = 0; i < HIOS_DEADLINE_QUEUE_CAPACITY; ++i) {
        if (manager->periodic[i].active &&
            manager->periodic[i].ticket == ticket) {
            return &manager->periodic[i];
        }
    }
    return NULL;
}

static hios_periodic_timer_t *free_periodic(hios_time_manager_t *manager)
{
    for (size_t i = 0; i < HIOS_DEADLINE_QUEUE_CAPACITY; ++i) {
        if (!manager->periodic[i].active) {
            return &manager->periodic[i];
        }
    }
    return NULL;
}

hios_time_status_t hios_time_manager_init(
    hios_time_manager_t *manager,
    hios_deadline_queue_t *queue,
    hios_clock_now_fn clock_now,
    void *clock_context,
    hios_timer_dispatch_fn dispatch,
    void *dispatch_context)
{
    if (manager == NULL || queue == NULL || clock_now == NULL || dispatch == NULL) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    manager->queue = queue;
    manager->clock_now = clock_now;
    manager->clock_context = clock_context;
    manager->dispatch = dispatch;
    manager->dispatch_context = dispatch_context;
    memset(manager->periodic, 0, sizeof(manager->periodic));
    return HIOS_TIME_STATUS_OK;
}

hios_time_status_t hios_timer_schedule_at(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t deadline_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out)
{
    uint64_t now;
    if (manager == NULL || manager->queue == NULL || manager->clock_now == NULL ||
        ticket_out == NULL || owner_id == 0 || generation == 0) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    if (manager->clock_now(manager->clock_context, &now) != 0) {
        return HIOS_TIME_STATUS_CLOCK_ERROR;
    }
    if (deadline_ns < now) {
        return HIOS_TIME_STATUS_DEADLINE_IN_PAST;
    }
    return map_queue_status(hios_deadline_schedule(
        manager->queue, owner_id, generation, deadline_ns, token, ticket_out));
}

hios_time_status_t hios_timer_schedule_after(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t delay_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out)
{
    uint64_t now;
    if (manager == NULL || manager->queue == NULL || manager->clock_now == NULL ||
        ticket_out == NULL || owner_id == 0 || generation == 0) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    if (manager->clock_now(manager->clock_context, &now) != 0) {
        return HIOS_TIME_STATUS_CLOCK_ERROR;
    }
    if (delay_ns > UINT64_MAX - now) {
        return HIOS_TIME_STATUS_OVERFLOW;
    }
    return map_queue_status(hios_deadline_schedule(
        manager->queue, owner_id, generation, now + delay_ns, token, ticket_out));
}

hios_time_status_t hios_timer_schedule_periodic(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    uint64_t first_deadline_ns,
    uint64_t period_ns,
    uint64_t token,
    hios_deadline_ticket_t *ticket_out)
{
    hios_periodic_timer_t *slot;
    hios_deadline_ticket_t ticket;
    hios_time_status_t status;
    if (manager == NULL || manager->queue == NULL || manager->clock_now == NULL ||
        ticket_out == NULL || owner_id == 0 || generation == 0 || period_ns == 0) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    slot = free_periodic(manager);
    if (slot == NULL) {
        return HIOS_TIME_STATUS_PERIODIC_TABLE_FULL;
    }
    status = hios_timer_schedule_at(manager, owner_id, generation,
                                    first_deadline_ns, token, &ticket);
    if (status != HIOS_TIME_STATUS_OK) {
        return status;
    }
    slot->ticket = ticket;
    slot->queue_ticket = ticket;
    slot->period_ns = period_ns;
    slot->owner_id = owner_id;
    slot->generation = generation;
    slot->active = 1;
    *ticket_out = ticket;
    return HIOS_TIME_STATUS_OK;
}

hios_time_status_t hios_timer_cancel(
    hios_time_manager_t *manager,
    hios_deadline_ticket_t ticket,
    uint32_t owner_id,
    uint32_t generation)
{
    hios_deadline_ticket_t queue_ticket = ticket;
    if (manager == NULL || manager->queue == NULL || ticket == 0 ||
        owner_id == 0 || generation == 0) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    hios_periodic_timer_t *slot = find_periodic_public_ticket(manager, ticket);
    if (slot != NULL) {
        queue_ticket = slot->queue_ticket;
    }
    hios_deadline_status_t status = hios_deadline_cancel(
        manager->queue, queue_ticket, owner_id, generation);
    if (status != HIOS_DEADLINE_STATUS_OK) {
        return map_queue_status(status);
    }
    if (slot != NULL) {
        memset(slot, 0, sizeof(*slot));
    }
    return HIOS_TIME_STATUS_OK;
}

hios_time_status_t hios_timer_cancel_generation(
    hios_time_manager_t *manager,
    uint32_t owner_id,
    uint32_t generation,
    size_t *removed_out)
{
    if (manager == NULL || manager->queue == NULL || removed_out == NULL ||
        owner_id == 0 || generation == 0) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    hios_deadline_status_t status = hios_deadline_cancel_generation(
        manager->queue, owner_id, generation, removed_out);
    if (status != HIOS_DEADLINE_STATUS_OK) {
        return map_queue_status(status);
    }
    for (size_t i = 0; i < HIOS_DEADLINE_QUEUE_CAPACITY; ++i) {
        hios_periodic_timer_t *slot = &manager->periodic[i];
        if (slot->active && slot->owner_id == owner_id &&
            slot->generation == generation) {
            memset(slot, 0, sizeof(*slot));
        }
    }
    return HIOS_TIME_STATUS_OK;
}

hios_time_status_t hios_time_manager_poll(
    hios_time_manager_t *manager,
    size_t *dispatched_out)
{
    uint64_t now;
    size_t dispatched = 0;
    if (manager == NULL || manager->queue == NULL || manager->clock_now == NULL ||
        manager->dispatch == NULL || dispatched_out == NULL) {
        return HIOS_TIME_STATUS_BAD_ARGUMENT;
    }
    *dispatched_out = 0;
    if (manager->clock_now(manager->clock_context, &now) != 0) {
        return HIOS_TIME_STATUS_CLOCK_ERROR;
    }
    while (dispatched < HIOS_DEADLINE_QUEUE_CAPACITY) {
        hios_deadline_event_t event;
        hios_deadline_status_t pop_status = hios_deadline_pop_due(
            manager->queue, now, &event);
        if (pop_status == HIOS_DEADLINE_STATUS_NOT_DUE) {
            break;
        }
        if (pop_status != HIOS_DEADLINE_STATUS_OK) {
            *dispatched_out = dispatched;
            return map_queue_status(pop_status);
        }
        hios_periodic_timer_t *slot = find_periodic_queue_ticket(manager, event.ticket);
        if (slot != NULL) {
            uint64_t elapsed = (now - event.deadline_ns) / slot->period_ns;
            if (elapsed == UINT64_MAX) {
                memset(slot, 0, sizeof(*slot));
            } else {
                uint64_t elapsed_periods = elapsed + 1u;
                if (elapsed_periods > (UINT64_MAX - event.deadline_ns) / slot->period_ns) {
                    memset(slot, 0, sizeof(*slot));
                } else {
                    uint64_t next_deadline =
                        event.deadline_ns + elapsed_periods * slot->period_ns;
                    hios_deadline_ticket_t next_ticket;
                    hios_deadline_status_t schedule_status = hios_deadline_schedule(
                        manager->queue, event.owner_id, event.generation,
                        next_deadline, event.token, &next_ticket);
                    if (schedule_status != HIOS_DEADLINE_STATUS_OK) {
                        memset(slot, 0, sizeof(*slot));
                        *dispatched_out = dispatched;
                        return map_queue_status(schedule_status);
                    }
                    slot->queue_ticket = next_ticket;
                }
            }
        }
        manager->dispatch(manager->dispatch_context, &event);
        ++dispatched;
    }
    *dispatched_out = dispatched;
    return HIOS_TIME_STATUS_OK;
}
