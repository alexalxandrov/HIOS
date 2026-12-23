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
#endif
