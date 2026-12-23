/*
 * HIOS persistent-supervisor prototype wire constants.
 *
 * Shared by the bootstrap task and the independently linked supervisor image
 * so their test protocol cannot silently drift.
 *
 * This is prototype-only and is not a frozen public HIOS ABI.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef HIOS_SUPERVISOR_PROTOCOL_H
#define HIOS_SUPERVISOR_PROTOCOL_H

#include <sel4/sel4.h>

#define HIOS_SERVICE_SUPERVISOR_ROLE ((seL4_Word)3u)
#define HIOS_SERVICE_ROLE_SUPERVISOR HIOS_SERVICE_SUPERVISOR_ROLE

#define HIOS_SUPERVISOR_READY_LABEL ((seL4_Word)0x48535244u)
#define HIOS_SUPERVISOR_REQUEST_LABEL ((seL4_Word)0x48535251u)
#define HIOS_SUPERVISOR_REPLY_LABEL ((seL4_Word)0x48535250u)
#define HIOS_SUPERVISOR_PROTOCOL_VERSION ((seL4_Word)1u)
#define HIOS_SUPERVISOR_OP_PING ((seL4_Word)1u)
#define HIOS_SUPERVISOR_STATUS_OK ((seL4_Word)0u)
#define HIOS_SUPERVISOR_STATUS_BAD_MESSAGE ((seL4_Word)1u)
#define HIOS_SUPERVISOR_STATUS_STALE_GENERATION ((seL4_Word)2u)
#define HIOS_SUPERVISOR_STATUS_BAD_OPERATION ((seL4_Word)3u)

#endif /* HIOS_SUPERVISOR_PROTOCOL_H */
