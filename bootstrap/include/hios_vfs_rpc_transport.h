/* HIOS shared-page transport layout for the seL4 VFS RPC prototype. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RPC_TRANSPORT_H
#define HIOS_VFS_RPC_TRANSPORT_H

#include <stdint.h>
#include "hios_vfs_rpc.h"

#define HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL UINT64_C(0x48565251)
#define HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL   UINT64_C(0x48565253)
#define HIOS_VFS_RPC_ENDPOINT_REQUESTS 20u
#define HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL UINT64_C(0x48565244)
#define HIOS_VFS_RPC_REQUEST_BADGE_CLIENT_1 UINT64_C(1)
#define HIOS_VFS_RPC_REQUEST_BADGE_CLIENT_2 UINT64_C(2)
#define HIOS_VFS_RPC_REPLY_BADGE_CLIENT_1 UINT64_C(0xb221)
#define HIOS_VFS_RPC_REPLY_BADGE_CLIENT_2 UINT64_C(0xc441)
#define HIOS_VFS_RPC_TIMEOUT_TICKS UINT64_C(250000000)
#define HIOS_VFS_RPC_MAX_POLLS UINT64_C(1000000)
/* Client-writable deadlines must not extend service work beyond this bound.
 * Unsigned subtraction handles TSC wrap; zero, expired, and excessive future
 * deadlines are all rejected. */
static inline int hios_vfs_rpc_deadline_is_within_window(
    uint64_t now_ticks, uint64_t deadline_ticks)
{
    const uint64_t remaining_ticks = deadline_ticks - now_ticks;
    return remaining_ticks != 0u &&
           remaining_ticks <= HIOS_VFS_RPC_TIMEOUT_TICKS;
}

#define HIOS_VFS_RPC_REQUEST_IDLE 0u
#define HIOS_VFS_RPC_REQUEST_PUBLISHED 1u
#define HIOS_VFS_RPC_REQUEST_TIMED_OUT 2u
#define HIOS_VFS_RPC_REQUEST_COMPLETE 3u
#define HIOS_VFS_RPC_SERVER_STARTING_MARKER UINT32_C(0x56524630)
#define HIOS_VFS_RPC_SERVER_READY_MARKER UINT32_C(0x56524631)
#define HIOS_VFS_RPC_SERVER_ACTIVE_MARKER UINT32_C(0x56524633)
#define HIOS_VFS_RPC_SERVER_DONE_MARKER UINT32_C(0x56524632)
#define HIOS_VFS_RPC_SERVER_FAILED_MARKER UINT32_C(0x565246ff)
#define HIOS_VFS_RPC_SERVICE_STATUS_LEGACY_SLOT 6u
/* Mapped only in the isolated VFS service VSpace, never in a client. */
#define HIOS_VFS_SERVICE_PRIVATE_SNAPSHOT_VADDR ((uintptr_t)0x00640000u)
#define HIOS_VFS_RPC_PRIVATE_STORE_PROBE_MARKER UINT64_C(0x5650534d)
#define HIOS_VFS_RPC_EXT4_RUNTIME_MOUNT_READ_PASS_MARKER UINT64_C(0x5646534558543452)
#define HIOS_VFS_RPC_EXT4_RECOVERY_REPLAY_PASS_MARKER UINT64_C(0x5646535245434f56)

typedef struct {
    /* Preserve the existing service ping/fault test's first seven words. */
    uint64_t legacy[8];
    uint64_t session;
    uint64_t peer_session;
    uint64_t page_cookie;
    uint64_t block_service_marker;
    int32_t transport_status;
    uint32_t reserved;
    uint64_t service_generation;
    uint64_t request_sequence;
    uint64_t request_generation;
    uint64_t request_deadline_ticks;
    uint64_t response_sequence;
    uint64_t response_generation;
    uint64_t response_reserved;
    uint32_t request_state;
    uint32_t quarantined;
    uint32_t quarantine_reason;
    uint32_t transport_reserved;
    hios_vfs_rpc_request_t request;
    hios_vfs_rpc_response_t response;
} hios_vfs_rpc_shared_page_t;

_Static_assert(sizeof(hios_vfs_rpc_shared_page_t) <= 4096u,
               "VFS RPC shared transport must fit one 4 KiB frame");

#endif
