/* HIOS shared-page transport layout for the seL4 VFS RPC prototype. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RPC_TRANSPORT_H
#define HIOS_VFS_RPC_TRANSPORT_H

#include <stdint.h>
#include "hios_vfs_rpc.h"

#define HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL UINT64_C(0x48565251)
#define HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL   UINT64_C(0x48565253)
#define HIOS_VFS_RPC_ENDPOINT_REQUESTS 20u
#define HIOS_VFS_RPC_ENDPOINT_CLIENT_READY_LABEL UINT64_C(0x48565244)
#define HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_LABEL UINT64_C(0x4856444e)
#define HIOS_VFS_RPC_ENDPOINT_CLIENT_DONE_REPLY_LABEL UINT64_C(0x48564452)
#define HIOS_VFS_RPC_SERVICE_MAX_REQUESTS_PER_CLIENT 128u
#define HIOS_VFS_RPC_ENDPOINT_ROOT_JOIN_LABEL UINT64_C(0x48564a4e)
#define HIOS_VFS_RPC_ENDPOINT_ROOT_REVOKE_LABEL UINT64_C(0x48565256)
#define HIOS_VFS_RPC_ENDPOINT_ROOT_STOP_LABEL UINT64_C(0x48565354)
#define HIOS_VFS_RPC_ENDPOINT_ROOT_CRASH_LABEL UINT64_C(0x48564352)
#define HIOS_VFS_RPC_ENDPOINT_FAULT_SLOT 4u
#define HIOS_VFS_RPC_ENDPOINT_CONTROL_REPLY_LABEL UINT64_C(0x48565243)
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
    hios_vfs_rpc_request_t request;
    hios_vfs_rpc_response_t response;
} hios_vfs_rpc_shared_page_t;

_Static_assert(sizeof(hios_vfs_rpc_shared_page_t) <= 4096u,
               "VFS RPC shared transport must fit one 4 KiB frame");

#endif
