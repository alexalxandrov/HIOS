/* HIOS fixed-size resident-supervisor metadata ledger. SPDX-License-Identifier: MIT. */
#ifndef HIOS_SUPERVISOR_STATE_H
#define HIOS_SUPERVISOR_STATE_H
#include <stdbool.h>
#include <stdint.h>
#define HIOS_SUPERVISOR_PROTOCOL_VERSION 2u
#define HIOS_SUPERVISOR_MAX_SERVICES 2u
#define HIOS_SUPERVISOR_SERVICE_SERVER_ID 1u
#define HIOS_SUPERVISOR_SERVICE_CLIENT_ID 2u
#define HIOS_SUPERVISOR_OP_PING 1u
#define HIOS_SUPERVISOR_OP_REGISTER 2u
#define HIOS_SUPERVISOR_OP_TRANSITION 3u
#define HIOS_SUPERVISOR_OP_QUERY 4u
#define HIOS_SUPERVISOR_OP_UNREGISTER 5u
#define HIOS_SUPERVISOR_STATUS_OK 0u
#define HIOS_SUPERVISOR_STATUS_BAD_MESSAGE 1u
#define HIOS_SUPERVISOR_STATUS_STALE_GENERATION 2u
#define HIOS_SUPERVISOR_STATUS_BAD_OPERATION 3u
#define HIOS_SUPERVISOR_STATUS_DUPLICATE_SERVICE 4u
#define HIOS_SUPERVISOR_STATUS_BAD_SERVICE 5u
#define HIOS_SUPERVISOR_STATUS_BAD_STATE 6u
#define HIOS_SUPERVISOR_STATUS_ILLEGAL_TRANSITION 7u
#define HIOS_SUPERVISOR_STATUS_NOT_FOUND 8u
#define HIOS_SUPERVISOR_STATE_STOPPED 0u
#define HIOS_SUPERVISOR_STATE_STARTING 1u
#define HIOS_SUPERVISOR_STATE_RUNNING 2u
#define HIOS_SUPERVISOR_STATE_FAULTED 3u
#define HIOS_SUPERVISOR_STATE_STOPPING 4u
typedef struct { uint64_t version, opcode, request_id, service_id, generation, value; } hios_supervisor_request_t;
typedef struct { uint64_t version, opcode, request_id, status, service_id, generation, state; } hios_supervisor_response_t;
typedef struct { uint64_t generation, state; bool registered; } hios_supervisor_service_record_t;
typedef struct { hios_supervisor_service_record_t services[HIOS_SUPERVISOR_MAX_SERVICES]; } hios_supervisor_registry_t;
void hios_supervisor_registry_init(hios_supervisor_registry_t *registry);
bool hios_supervisor_transition_allowed(uint64_t from, uint64_t to);
/* IPC framing, label, extra caps and sender badge must be validated by caller. */
int hios_supervisor_registry_handle(hios_supervisor_registry_t *registry, uint64_t supervisor_generation, const hios_supervisor_request_t *request, hios_supervisor_response_t *response);
#endif
