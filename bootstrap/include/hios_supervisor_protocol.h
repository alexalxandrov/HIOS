/* Private resident-supervisor IPC labels; not a public ABI. SPDX-License-Identifier: MIT. */
#ifndef HIOS_SUPERVISOR_PROTOCOL_H
#define HIOS_SUPERVISOR_PROTOCOL_H
#include <sel4/sel4.h>
#include "hios_supervisor_state.h"
#define HIOS_SERVICE_SUPERVISOR_ROLE ((seL4_Word)3u)
#define HIOS_SERVICE_ROLE_SUPERVISOR HIOS_SERVICE_SUPERVISOR_ROLE
#define HIOS_SUPERVISOR_READY_LABEL ((seL4_Word)0x48535244u)
#define HIOS_SUPERVISOR_REQUEST_LABEL ((seL4_Word)0x48535251u)
#define HIOS_SUPERVISOR_REPLY_LABEL ((seL4_Word)0x48535250u)

/* Request MRs: header, request ID/event sequence, generation, value/event type. */
/* Reply MR2 packs status/state/action; PEEK/ACK use state for the event type. */
#define HIOS_SUPERVISOR_WIRE_HEADER(version, opcode, service_id) \
    (((seL4_Word)(version) & 0xffu) | (((seL4_Word)(opcode) & 0xffu) << 8) | \
     (((seL4_Word)(service_id) & 0xffffu) << 16))
#define HIOS_SUPERVISOR_WIRE_VERSION(word) ((seL4_Word)(word) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_OPCODE(word) (((seL4_Word)(word) >> 8) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_SERVICE_ID(word) (((seL4_Word)(word) >> 16) & 0xffffu)
#define HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(status, state, action) \
    (((seL4_Word)(status) & 0xffu) | (((seL4_Word)(state) & 0xffu) << 8) | \
     (((seL4_Word)(action) & 0xffu) << 16))
#define HIOS_SUPERVISOR_WIRE_STATUS(word) ((seL4_Word)(word) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_STATE(word) (((seL4_Word)(word) >> 8) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_ACTION(word) (((seL4_Word)(word) >> 16) & 0xffu)
#endif
