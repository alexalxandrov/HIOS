/* HIOS dynamic VFS service session control plane. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_SERVICE_SESSIONS_H
#define HIOS_VFS_SERVICE_SESSIONS_H

#include <stddef.h>
#include <stdint.h>

#include "hios_vfs_rpc_transport.h"

#define HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS HIOS_VFS_RPC_MAX_CLIENTS
#define HIOS_VFS_SERVICE_SESSION_MAGIC UINT32_C(0x48565331)
#define HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE UINT64_C(0)

typedef enum {
    HIOS_VFS_SERVICE_SESSION_OK = 0,
    HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT,
    HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED,
    HIOS_VFS_SERVICE_SESSION_NO_CAPACITY,
    HIOS_VFS_SERVICE_SESSION_CONFLICT,
    HIOS_VFS_SERVICE_SESSION_STALE,
    HIOS_VFS_SERVICE_SESSION_NOT_QUIESCED,
    HIOS_VFS_SERVICE_SESSION_RPC_ERROR,
    HIOS_VFS_SERVICE_SESSION_BAD_TABLE
} hios_vfs_service_session_status_t;

typedef struct {
    uint64_t client_badge;
    uint64_t session;
    uint64_t generation;
    uint32_t page_slot;
    uint32_t rights;
    uint64_t mount_id;
    hios_vfs_rpc_shared_page_t *shared_page;
    uint8_t active;
    uint8_t reserved[7];
} hios_vfs_service_session_record_t;

/*
 * Trusted VFS-TCB-owned session table. page_slots[] must contain only mappings
 * installed by Bootstrap into this VFS service VSpace. A client cannot choose
 * or supply a pointer; JOIN names one pre-mapped page slot.
 */
typedef struct {
    uint32_t magic;
    uint32_t initialized;
    hios_vfs_rpc_server_t *rpc;
    hios_vfs_rpc_shared_page_t *page_slots[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_service_session_record_t records[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    uint64_t generation[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
} hios_vfs_service_session_table_t;

typedef struct {
    uint64_t client_badge;
    uint64_t session;
    uint64_t mount_id;
    uint32_t page_slot;
    uint32_t rights;
    char scope_path[HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES];
    uint32_t scope_path_length;
} hios_vfs_service_join_result_t;

/* Root-only initialization. Null page slots remain unavailable until mapped. */
hios_vfs_service_session_status_t hios_vfs_service_sessions_init(
    hios_vfs_service_session_table_t *table,
    hios_vfs_rpc_server_t *rpc,
    hios_vfs_rpc_shared_page_t *const page_slots[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS]);

/*
 * The VFS endpoint receive path must pass the kernel-returned badge. Only the
 * unbadged Bootstrap control cap (badge 0) may join/revoke a client. All join
 * authority comes from this trusted control request, not from client RPC data.
 */
hios_vfs_service_session_status_t hios_vfs_service_sessions_join(
    hios_vfs_service_session_table_t *table,
    uint64_t control_caller_badge,
    uint64_t requested_client_badge,
    uint32_t page_slot,
    uint32_t rights,
    uint64_t mount_id,
    const char *scope_path,
    size_t scope_path_length,
    hios_vfs_service_join_result_t *result_out);

/* Revoke is rejected unless Bootstrap confirms that the exact client TCB is quiesced. */
hios_vfs_service_session_status_t hios_vfs_service_sessions_revoke(
    hios_vfs_service_session_table_t *table,
    uint64_t control_caller_badge,
    uint64_t client_badge,
    uint64_t session,
    int client_tcb_quiesced);

/* Dispatch by kernel badge and the private page assigned during JOIN. */
hios_vfs_service_session_status_t hios_vfs_service_sessions_dispatch(
    hios_vfs_service_session_table_t *table,
    uint64_t caller_badge);

hios_vfs_service_session_status_t hios_vfs_service_sessions_query(
    const hios_vfs_service_session_table_t *table,
    uint64_t client_badge,
    hios_vfs_service_session_record_t *record_out);

const char *hios_vfs_service_session_status_string(
    hios_vfs_service_session_status_t status);

#endif
