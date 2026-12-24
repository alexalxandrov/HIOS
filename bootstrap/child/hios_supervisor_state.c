/* Fixed-size, capability-free lifecycle metadata. SPDX-License-Identifier: MIT. */
#include "hios_supervisor_state.h"
static hios_supervisor_service_record_t *find_service(hios_supervisor_registry_t *r, hios_word_t id) {
    if (id == HIOS_SUPERVISOR_SERVICE_SERVER_ID) return &r->services[0];
    if (id == HIOS_SUPERVISOR_SERVICE_CLIENT_ID) return &r->services[1];
    return 0;
}
void hios_supervisor_registry_init(hios_supervisor_registry_t *r) {
    if (!r) return;
    for (hios_word_t i = 0; i < HIOS_SUPERVISOR_MAX_SERVICES; ++i) {
        r->services[i].generation = 0; r->services[i].state = HIOS_SUPERVISOR_STATE_STOPPED; r->services[i].registered = 0u;
    }
}
hios_bool_t hios_ledger_transition_allowed(hios_word_t from, hios_word_t to) {
    return (from == HIOS_SUPERVISOR_STATE_STOPPED && to == HIOS_SUPERVISOR_STATE_STARTING) ||
           (from == HIOS_SUPERVISOR_STATE_STARTING && to == HIOS_SUPERVISOR_STATE_RUNNING) ||
           (from == HIOS_SUPERVISOR_STATE_RUNNING && (to == HIOS_SUPERVISOR_STATE_FAULTED || to == HIOS_SUPERVISOR_STATE_STOPPING)) ||
           (from == HIOS_SUPERVISOR_STATE_FAULTED && to == HIOS_SUPERVISOR_STATE_STOPPING) ||
           (from == HIOS_SUPERVISOR_STATE_STOPPING && to == HIOS_SUPERVISOR_STATE_STOPPED);
}
static void response_init(const hios_supervisor_request_t *q, hios_supervisor_response_t *p) {
    p->version = HIOS_SUPERVISOR_PROTOCOL_VERSION; p->opcode = q->opcode; p->request_id = q->request_id;
    p->status = HIOS_SUPERVISOR_STATUS_OK; p->service_id = q->service_id; p->generation = q->generation; p->state = HIOS_SUPERVISOR_STATE_STOPPED; p->action = HIOS_SUPERVISOR_ACTION_NONE;
}
int hios_supervisor_registry_handle(hios_supervisor_registry_t *r, hios_word_t supervisor_generation, const hios_supervisor_request_t *q, hios_supervisor_response_t *p) {
    if (!r || !q || !p) return -1;
    response_init(q, p);
    if (q->version != HIOS_SUPERVISOR_PROTOCOL_VERSION) { p->status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE; return 0; }
    if (q->opcode == HIOS_SUPERVISOR_OP_PING) {
        if (q->service_id != 0 || q->value != 0) p->status = HIOS_SUPERVISOR_STATUS_BAD_MESSAGE;
        else if (q->generation != supervisor_generation) p->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        return 0;
    }
    hios_supervisor_service_record_t *s = find_service(r, q->service_id);
    if (!s) { p->status = HIOS_SUPERVISOR_STATUS_BAD_SERVICE; return 0; }
    p->generation = s->generation; p->state = s->state;
    switch (q->opcode) {
    case HIOS_SUPERVISOR_OP_REGISTER:
        if (s->registered) p->status = HIOS_SUPERVISOR_STATUS_DUPLICATE_SERVICE;
        else if (q->generation == 0 || q->value != HIOS_SUPERVISOR_STATE_STARTING) p->status = HIOS_SUPERVISOR_STATUS_BAD_STATE;
        else if (q->generation <= s->generation) p->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        else { s->generation = q->generation; s->state = HIOS_SUPERVISOR_STATE_STARTING; s->registered = 1u; }
        break;
    case HIOS_SUPERVISOR_OP_TRANSITION:
        if (!s->registered) p->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        else if (q->generation != s->generation) p->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        else if (q->value > HIOS_SUPERVISOR_STATE_STOPPING) p->status = HIOS_SUPERVISOR_STATUS_BAD_STATE;
        else if (!hios_ledger_transition_allowed(s->state, q->value)) p->status = HIOS_SUPERVISOR_STATUS_ILLEGAL_TRANSITION;
        else {
            if (s->state == HIOS_SUPERVISOR_STATE_RUNNING && q->value == HIOS_SUPERVISOR_STATE_FAULTED) {
                p->action = HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN;
            }
            s->state = q->value;
        }
        break;
    case HIOS_SUPERVISOR_OP_QUERY:
        if (!s->registered) p->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        else if (q->generation != 0 && q->generation != s->generation) p->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        break;
    case HIOS_SUPERVISOR_OP_UNREGISTER:
        if (!s->registered) p->status = HIOS_SUPERVISOR_STATUS_NOT_FOUND;
        else if (q->generation != s->generation) p->status = HIOS_SUPERVISOR_STATUS_STALE_GENERATION;
        else if (q->value != 0 || s->state != HIOS_SUPERVISOR_STATE_STOPPED) p->status = HIOS_SUPERVISOR_STATUS_BAD_STATE;
        else s->registered = 0u;
        break;
    default: p->status = HIOS_SUPERVISOR_STATUS_BAD_OPERATION; break;
    }
    p->generation = s->generation; p->state = s->state;
    return 0;
}
