/* HIOS fixed-size resident-supervisor registry and event queue. SPDX-License-Identifier: MIT. */
#ifndef HIOS_SUPERVISOR_STATE_H
#define HIOS_SUPERVISOR_STATE_H
typedef unsigned long hios_word_t;
typedef unsigned char hios_bool_t;
_Static_assert(sizeof(hios_word_t) == 8, "HIOS state ledger requires the x86_64 word size");
#define HIOS_SUPERVISOR_PROTOCOL_VERSION 4u
#define HIOS_SUPERVISOR_MAX_SERVICES 6u
#define HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY 4u
#define HIOS_SUPERVISOR_SERVICE_SERVER_ID 1u
#define HIOS_SUPERVISOR_SERVICE_CLIENT_ID 2u
#define HIOS_SUPERVISOR_SERVICE_DISPLAY_ID 3u
#define HIOS_SUPERVISOR_SERVICE_VFS_ID 4u
#define HIOS_SUPERVISOR_SERVICE_BLOCK_ID 5u
#define HIOS_SUPERVISOR_SERVICE_FS_ID 6u
#define HIOS_SUPERVISOR_OP_PING 1u
#define HIOS_SUPERVISOR_OP_REGISTER 2u
#define HIOS_SUPERVISOR_OP_TRANSITION 3u
#define HIOS_SUPERVISOR_OP_QUERY 4u
#define HIOS_SUPERVISOR_OP_UNREGISTER 5u
#define HIOS_SUPERVISOR_OP_EVENT_PUSH 6u
#define HIOS_SUPERVISOR_OP_EVENT_PEEK 7u
#define HIOS_SUPERVISOR_OP_EVENT_ACK 8u
#define HIOS_SUPERVISOR_STATUS_OK 0u
#define HIOS_SUPERVISOR_STATUS_BAD_MESSAGE 1u
#define HIOS_SUPERVISOR_STATUS_STALE_GENERATION 2u
#define HIOS_SUPERVISOR_STATUS_BAD_OPERATION 3u
#define HIOS_SUPERVISOR_STATUS_DUPLICATE_SERVICE 4u
#define HIOS_SUPERVISOR_STATUS_BAD_SERVICE 5u
#define HIOS_SUPERVISOR_STATUS_BAD_STATE 6u
#define HIOS_SUPERVISOR_STATUS_ILLEGAL_TRANSITION 7u
#define HIOS_SUPERVISOR_STATUS_NOT_FOUND 8u
#define HIOS_SUPERVISOR_STATUS_QUEUE_FULL 9u
#define HIOS_SUPERVISOR_STATUS_QUEUE_EMPTY 10u
#define HIOS_SUPERVISOR_STATUS_STALE_EVENT 11u
#define HIOS_SUPERVISOR_STATUS_BAD_EVENT 12u
#define HIOS_SUPERVISOR_ACTION_NONE 0u
#define HIOS_SUPERVISOR_ACTION_ESCALATE_FAULT_TO_GUARDIAN 1u
#define HIOS_SUPERVISOR_STATE_STOPPED 0u
#define HIOS_SUPERVISOR_STATE_STARTING 1u
#define HIOS_SUPERVISOR_STATE_RUNNING 2u
#define HIOS_SUPERVISOR_STATE_FAULTED 3u
#define HIOS_SUPERVISOR_STATE_STOPPING 4u
#define HIOS_SUPERVISOR_EVENT_STARTING 1u
#define HIOS_SUPERVISOR_EVENT_RUNNING 2u
#define HIOS_SUPERVISOR_EVENT_HEALTHY 3u
#define HIOS_SUPERVISOR_EVENT_FAULTED 4u
#define HIOS_SUPERVISOR_EVENT_STOPPING 5u
#define HIOS_SUPERVISOR_EVENT_STOPPED 6u

typedef struct {
    hios_word_t version, opcode, request_id, service_id, generation, value;
} hios_supervisor_request_t;
typedef struct {
    hios_word_t version, opcode, request_id, status, service_id, generation, state, action;
} hios_supervisor_response_t;
typedef struct {
    hios_word_t generation, state;
    hios_bool_t registered;
} hios_supervisor_service_record_t;
typedef struct {
    hios_word_t sequence, service_id, generation, type;
} hios_supervisor_event_t;
typedef struct {
    hios_supervisor_service_record_t services[HIOS_SUPERVISOR_MAX_SERVICES];
    hios_supervisor_event_t events[HIOS_SUPERVISOR_EVENT_QUEUE_CAPACITY];
    hios_word_t event_head, event_count, last_event_sequence;
} hios_supervisor_registry_t;

void hios_supervisor_registry_init(hios_supervisor_registry_t *registry);
hios_bool_t hios_ledger_transition_allowed(hios_word_t from, hios_word_t to);
/* IPC framing, label, extra caps and sender badge must be validated by caller. */
int hios_supervisor_registry_handle(
    hios_supervisor_registry_t *registry,
    hios_word_t supervisor_generation,
    const hios_supervisor_request_t *request,
    hios_supervisor_response_t *response);
#endif
