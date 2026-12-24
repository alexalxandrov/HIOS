/* Private resident-supervisor IPC labels; not a public ABI. SPDX-License-Identifier: MIT. */
#ifndef HIOS_SUPERVISOR_PROTOCOL_H
#define HIOS_SUPERVISOR_PROTOCOL_H
#include <sel4/sel4.h>
#include "hios_supervisor_state.h"
#include "hios_supervisor_wire.h"

#define HIOS_SERVICE_SUPERVISOR_ROLE ((seL4_Word)3u)
#define HIOS_SERVICE_ROLE_SUPERVISOR HIOS_SERVICE_SUPERVISOR_ROLE
#define HIOS_SUPERVISOR_READY_LABEL ((seL4_Word)HIOS_SUPERVISOR_READY_LABEL_VALUE)
#define HIOS_SUPERVISOR_REQUEST_LABEL ((seL4_Word)HIOS_SUPERVISOR_REQUEST_LABEL_VALUE)
#define HIOS_SUPERVISOR_REPLY_LABEL ((seL4_Word)HIOS_SUPERVISOR_REPLY_LABEL_VALUE)

/* Request MRs: header, request ID/event sequence, generation, value/event type. */
/* Reply MR2 packs status/state/action; PEEK/ACK use state for the event type. */
#endif
