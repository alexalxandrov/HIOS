/* Fixed-size lifecycle metadata and bounded event queue. SPDX-License-Identifier: MIT. */
#include "hios_supervisor_state.h"

static hios_supervisor_service_record_t *find_service(
    hios_supervisor_registry_t *registry, hios_word_t id)
{
    if (id == HIOS_SUPERVISOR_SERVICE_SERVER_ID) return &registry->services[0];
    if (id == HIOS_SUPERVISOR_SERVICE_CLIENT_ID) return &registry->services[1];
    if (id == HIOS_SUPERVISOR_SERVICE_DISPLAY_ID) return &registry->services[2];
    if (id == HIOS_SUPERVISOR_SERVICE_VFS_ID) return &registry->services[3];
    if (id == HIOS_SUPERVISOR_SERVICE_BLOCK_ID) return &registry->services[4];
    if (id == HIOS_SUPERVISOR_SERVICE_FS_ID) return &registry->services[5];
    return 0;
}

void hios_supervisor_registry_init(hios_supervisor_registry_t *registry)
{
    if (!registry) return;
    for (hios_word_t i = 0; i < HIOS_SUPERVISOR_MAX_SERVICES; ++i) {
        registry->services[i].generation = 0;
        registry->services[i].state = HIOS_SUPERVISOR_STATE_STOPPED;
        registry->services[i].registered = 0u;
    }
    for (hios_word_t i = 0; i < HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY; ++i) {
        registry->events[i].sequence = 0;
        registry->events[i].service_id = 0;
        registry->events[i].generation = 0;
        registry->events[i].type = 0;
    }
    registry->event_head = 0;
    registry->event_count = 0;
    registry->last_event_sequence = 0;
}

hios_bool_t hios_ledger_transition_allowed(hios_word_t from, hios_word_t to)
{
    return (from == HIOS_SUPERVISOR_STATE_STOPPED && to == HIOS_SUPERVISOR_STATE_STARTING) ||
           (from == HIOS_SUPERVISOR_STATE_STARTING && to == HIOS_SUPERVISOR_STATE_RUNNING) ||
           (from == HIOS_SUPERVISOR_STATE_RUNNING &&
               (to == HIOS_SUPERVISOR_STATE_FAULTED || to == HIOS_SUPERVISOR_STATE_STOPPING)) ||
           (from == HIOS_SUPERVISOR_STATE_FAULTED && to == HIOS_SUPERVISOR_STATE_STOPPING) ||
           (from == HIOS_SUPERVISOR_STATE_STOPPING && to == HIOS_SUPERVISOR_STATE_STOPPED);
}

static void response_init(
    const hios_supervisor_request_t *request,
    hios_supervisor_response_t *response)
{
    response->version = HIOS_SUPERVISOR_PROTOCOL_VERSION;
    response->opcode = request->opcode;
    response->request_id = request->request_id;
    response->status = HIOS_SUPERVISOR_STATUS_OK;
    response->service_id = request->service_id;
    response->generation = request->generation;
    response->state = HIOS_SUPERVISOR_STATE_STOPPED;
    response->action = HIOS_SUPERVISOR_ACTION_NONE;
}

static hios_bool_t event_matches_state(hios_word_t state, hios_word_t event_type)
{
    switch (event_type) {
    case HIOS_SUPERVISOR_EVENT_STARTING:
        return state == HIOS_SUPERVISOR_STATE_STARTING;
    case HIOS_SUPERVISOR_EVENT_RUNNING:
    case HIOS_SUPERVISOR_EVENT_HEALTHY:
        return state == HIOS_SUPERVISOR_STATE_RUNNING;
    case HIOS_SUPERVISOR_EVENT_FAULTED:
        return state == HIOS_SUPERVISOR_STATE_FAULTED;
    case HIOS_SUPERVISOR_EVENT_STOPPING:
        return state == HIOS_SUPERVISOR_STATE_STOPPING;
    case HIOS_SUPERVISOR_EVENT_STOPPED:
        return state == HIOS_SUPERVISOR_STATE_STOPPED;
    default:
        return 0u;
    }
}

static void response_from_event(
    const hios_supervisor_event_t *event,
    hios_supervisor_response_t *response)
{
    response->service_id = event->service_id;
    response->generation = event->generation;
    response->state = event->type;
    response->action = HIOS_SUPERVISOR_ACTION_NONE;
}

static void discard_stale_service_events(
    hios_supervisor_registry_t *registry,
    hios_word_t service_id,
    hios_word_t current_generation)
{
    hios_supervisor_event_t retained[HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY];
    hios_word_t retained_count = 0u;

    /*
     * A stopped service may be unregistered while its notifications are
     * still queued. Once a newer generation is registered, those old events
     * cannot authorize work against the new instance and must not block the
     * global FIFO head. Preserve events from every other service in order.
     */
    for (hios_word_t offset = 0u; offset < registry->event_count; ++offset) {
        const hios_word_t index =
            (registry->event_head + offset) %
            HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY;
        const hios_supervisor_event_t event = registry->events[index];
        if (event.service_id == service_id &&
            event.generation != current_generation) {
            continue;
        }
        retained[retained_count++] = event;
    }

    for (hios_word_t i = 0u; i < HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY; ++i) {
        if (i < retained_count) {
            registry->events[i] = retained[i];
        } else {
            registry->events[i].sequence = 0u;
            registry->events[i].service_id = 0u;
            registry->events[i].generation = 0u;
            registry->events[i].type = 0u;
        }
    }
    registry->event_head = 0u;
    registry->event_count = retained_count;
}

static int handle_event_peek(
    const hios_supervisor_registry_t *registry,
    const hios_supervisor_request_t *request,
    hios_supervisor_response_t *response)
{
    if (request->request_id == 0 || request->service_id == 0 ||
        request->generation == 0 || request->value != 0) {
        response->status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE;
        return 0;
    }
    if (registry->event_count == 0) {
        response->status = HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY;
        return 0;
    }
    const hios_supervisor_event_t *head = &registry->events[registry->event_head];
    response_from_event(head, response);
    if (request->request_id != head->sequence ||
        request->service_id != head->service_id ||
        request->generation != head->generation) {
        response->status = HIOS_SUPERVISOR_STATUS_STALE_EVENT;
    }
    return 0;
}

static int handle_event_ack(
    hios_supervisor_registry_t *registry,
    const hios_supervisor_request_t *request,
    hios_supervisor_response_t *response)
{
    if (request->request_id == 0 || request->service_id == 0 ||
        request->generation == 0 || request->value != 0) {
        response->status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE;
        return 0;
    }
    if (registry->event_count == 0) {
        response->status = HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY;
        return 0;
    }
    const hios_supervisor_event_t *head = &registry->events[registry->event_head];
    response_from_event(head, response);
    if (request->request_id != head->sequence ||
        request->service_id != head->service_id ||
        request->generation != head->generation) {
        response->status = HIOS_SUPERVISOR_STATUS_STALE_EVENT;
        return 0;
    }
    registry->event_head =
        (registry->event_head + 1u) % HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY;
    --registry->event_count;
    return 0;
}

static int handle_event_push(
    hios_supervisor_registry_t *registry,
    const hios_supervisor_request_t *request,
    hios_supervisor_response_t *response,
    hios_supervisor_service_record_t *service)
{
    response->generation = service->generation;
    response->state = service->state;
    if (!service->registered) {
        response->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        return 0;
    }
    if (request->generation != service->generation) {
        response->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        return 0;
    }
    if (!event_matches_state(service->state, request->value)) {
        response->status = HIOS_SUPERVISOR_STATUS_BAD_EVENT;
        return 0;
    }
    if (request->request_id == 0 ||
        request->request_id <= registry->last_event_sequence) {
        response->status = HIOS_SUPERVISOR_STATUS_STALE_EVENT;
        return 0;
    }
    if (registry->event_count >= HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY) {
        response->status = HIOS_SUPERVISOR_STATUS_QUEUE_FULL;
        return 0;
    }

    const hios_word_t tail =
        (registry->event_head + registry->event_count) %
        HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY;
    hios_supervisor_event_t *event = &registry->events[tail];
    event->sequence = request->request_id;
    event->service_id = request->service_id;
    event->generation = request->generation;
    event->type = request->value;
    ++registry->event_count;
    registry->last_event_sequence = request->request_id;

    if (request->value == HIOS_SUPERVISOR_EVENT_FAULTED) {
        response->action = HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN;
    }
    return 0;
}

int hios_supervisor_registry_handle(
    hios_supervisor_registry_t *registry,
    hios_word_t supervisor_generation,
    const hios_supervisor_request_t *request,
    hios_supervisor_response_t *response)
{
    if (!registry || !request || !response) return -1;
    response_init(request, response);
    if (request->version != HIOS_SUPERVISOR_PROTOCOL_VERSION) {
        response->status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE;
        return 0;
    }
    if (request->opcode == HIOS_SUPERVISOR_OP_PING) {
        if (request->service_id != 0 || request->value != 0) {
            response->status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE;
        } else if (request->generation != supervisor_generation) {
            response->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        }
        return 0;
    }
    if (request->opcode == HIOS_SUPERVISOR_OP_EVENT_PEEK) {
        return handle_event_peek(registry, request, response);
    }
    if (request->opcode == HIOS_SUPERVISOR_OP_EVENT_ACK) {
        return handle_event_ack(registry, request, response);
    }

    hios_supervisor_service_record_t *service =
        find_service(registry, request->service_id);
    if (!service) {
        response->status = HIOS_SUPERVISOR_STATUS_BAD_SERVICE;
        return 0;
    }
    response->generation = service->generation;
    response->state = service->state;

    if (request->opcode == HIOS_SUPERVISOR_OP_EVENT_PUSH) {
        return handle_event_push(registry, request, response, service);
    }

    switch (request->opcode) {
    case HIOS_SUPERVISOR_OP_REGISTER:
        if (service->registered) {
            response->status = HIOS_SUPERVISOR_STATUS_DUPLICATE_SERVICE;
        } else if (request->generation == 0 ||
                   request->value != HIOS_SUPERVISOR_STATE_STARTING) {
            response->status = HIOS_SUPERVISOR_STATUS_BAD_STATE;
        } else if (request->generation <= service->generation) {
            response->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        } else {
            discard_stale_service_events(registry, request->service_id,
                                         request->generation);
            service->generation = request->generation;
            service->state = HIOS_SUPERVISOR_STATE_STARTING;
            service->registered = 1u;
        }
        break;
    case HIOS_SUPERVISOR_OP_TRANSITION:
        if (!service->registered) {
            response->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        } else if (request->generation != service->generation) {
            response->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        } else if (request->value > HIOS_SUPERVISOR_STATE_STOPPING) {
            response->status = HIOS_SUPERVISOR_STATUS_BAD_STATE;
        } else if (!hios_ledger_transition_allowed(service->state, request->value)) {
            response->status = HIOS_SUPERVISOR_STATUS_ILLEGAL_TRANSITION;
        } else {
            if (service->state == HIOS_SUPERVISOR_STATE_RUNNING &&
                request->value == HIOS_SUPERVISOR_STATE_FAULTED) {
                response->action = HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN;
            }
            service->state = request->value;
        }
        break;
    case HIOS_SUPERVISOR_OP_QUERY:
        if (!service->registered) {
            response->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        } else if (request->generation != 0 &&
                   request->generation != service->generation) {
            response->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        }
        break;
    case HIOS_SUPERVISOR_OP_UNREGISTER:
        if (!service->registered) {
            response->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        } else if (request->generation != service->generation) {
            response->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        } else if (request->value != 0 ||
                   service->state != HIOS_SUPERVISOR_STATE_STOPPED) {
            response->status = HIOS_SUPERVISOR_STATUS_BAD_STATE;
        } else {
            service->registered = 0u;
        }
        break;
    default:
        response->status = HIOS_SUPERVISOR_STATUS_BAD_OPERATION;
        break;
    }
    response->generation = service->generation;
    response->state = service->state;
    return 0;
}
