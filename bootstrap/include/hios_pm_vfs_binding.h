/* Privileged Process Manager ↔ VFS capability/session binding ledger. SPDX-License-Identifier: MIT. */
#ifndef HIOS_PM_VFS_BINDING_H
#define HIOS_PM_VFS_BINDING_H

#include <stddef.h>
#include <stdint.h>

#include "hios_process_manager.h"

#define HIOS_PM_VFS_BINDING_MAX_INSTANCES HIOS_PM_MAX_INSTANCES
#define HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS 8u
#define HIOS_PM_VFS_BINDING_MAGIC UINT32_C(0x48504231)

typedef enum {
    HIOS_PM_VFS_BINDING_OK = 0,
    HIOS_PM_VFS_BINDING_BAD_ARGUMENT,
    HIOS_PM_VFS_BINDING_BAD_MANAGER,
    HIOS_PM_VFS_BINDING_NOT_CONSTRUCTED,
    HIOS_PM_VFS_BINDING_NO_VFS_AUTHORITY,
    HIOS_PM_VFS_BINDING_NO_CAPACITY,
    HIOS_PM_VFS_BINDING_CONFLICT,
    HIOS_PM_VFS_BINDING_STALE,
    HIOS_PM_VFS_BINDING_WRONG_STATE,
    HIOS_PM_VFS_BINDING_BAD_GRANT,
    HIOS_PM_VFS_BINDING_GENERATION_EXHAUSTED
} hios_pm_vfs_binding_status_t;

typedef enum {
    HIOS_PM_VFS_BINDING_EMPTY = 0,
    HIOS_PM_VFS_BINDING_PREPARED,
    HIOS_PM_VFS_BINDING_ACTIVE,
    HIOS_PM_VFS_BINDING_QUIESCED,
    HIOS_PM_VFS_BINDING_SESSION_REVOKED,
    HIOS_PM_VFS_BINDING_ENDPOINT_REVOKED,
    HIOS_PM_VFS_BINDING_PAGE_UNMAPPED,
    HIOS_PM_VFS_BINDING_RETIRED
} hios_pm_vfs_binding_state_t;

/*
 * Handle is an opaque slot/generation pair. A stale handle never identifies a
 * later binding after the slot has been retired and reused.
 */
typedef struct {
    uint32_t slot;
    uint32_t reserved;
    uint64_t generation;
} hios_pm_vfs_binding_handle_t;

/*
 * This privileged ledger is deliberately separate from hios_pm_process_record_t:
 * it contains references to root-owned capability slots and server-issued VFS
 * session state. It must remain in trusted Bootstrap memory and must never be
 * copied into an application-visible process listing or RPC response.
 *
 * Slot numbers are bookkeeping references only. This module does not mint,
 * copy, map, delete or revoke seL4 capabilities; the Bootstrap adapter performs
 * those kernel operations and advances this record only after each succeeds.
 */
typedef struct {
    uint64_t instance_id;
    uint64_t process_generation;
    uint64_t endpoint_badge;
    uint64_t vfs_session;
    uint64_t mount_id;
    uint64_t binding_generation;
    uint64_t vfs_incarnation;
    uint32_t app_id;
    uint32_t vfs_rights;
    uint32_t endpoint_cnode_slot;
    uint32_t endpoint_cap_slot;
    uint32_t shared_page_index;
    uint32_t shared_page_owner_slot;
    uint32_t shared_page_service_slot;
    hios_pm_vfs_binding_state_t state;
    char mount_scope[HIOS_PM_MOUNT_SCOPE_BYTES];
} hios_pm_vfs_binding_record_t;

typedef struct {
    uint32_t magic;
    uint32_t initialized;
    uint64_t service_incarnation;
    hios_pm_vfs_binding_record_t records[HIOS_PM_VFS_BINDING_MAX_INSTANCES];
    uint64_t slot_generation[HIOS_PM_VFS_BINDING_MAX_INSTANCES];
    uint8_t slot_retired[HIOS_PM_VFS_BINDING_MAX_INSTANCES];
    uint8_t reserved[HIOS_PM_VFS_BINDING_MAX_INSTANCES];
} hios_pm_vfs_binding_table_t;

/* Derive a nonzero, instance/generation-unique seL4 endpoint badge. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_derive_badge(
    uint64_t instance_id,
    uint64_t process_generation,
    uint64_t *badge_out);

/* Find the lowest page slot not held by a live/prepared binding. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_find_free_page_slot(
    const hios_pm_vfs_binding_table_t *table,
    uint32_t *page_slot_out);

/* Initialize a trusted, fixed-capacity table at VFS incarnation 1. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_table_init(
    hios_pm_vfs_binding_table_t *table);

/*
 * Reserve one binding for an already CONSTRUCTED PM instance.
 * Rights and mount scope are copied from its trusted sealed manifest; they are
 * never accepted as caller-supplied authority. The badge and CSpace slots must
 * have been allocated by trusted Bootstrap code, not by the application.
 */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_prepare(
    hios_pm_vfs_binding_table_t *table,
    const hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t process_generation,
    uint64_t trusted_endpoint_badge,
    uint32_t endpoint_cnode_slot,
    uint32_t endpoint_cap_slot,
    uint32_t shared_page_index,
    uint32_t shared_page_owner_slot,
    uint32_t shared_page_service_slot,
    hios_pm_vfs_binding_handle_t *handle_out);

/* Commit only when the returned session is bound to the expected badge and policy. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_activate(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle,
    uint64_t server_session,
    uint64_t server_bound_badge,
    uint64_t trusted_mount_id,
    uint32_t granted_rights,
    const char *server_bound_scope_path,
    size_t server_bound_scope_path_length);

/* Advance after the client is quiesced, or confirm that a PREPARED child was never resumed. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_quiesced(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle);

/* Advance only after hios_vfs_rpc_revoke_client() succeeds. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_session_revoked(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle);

/*
 * Alternative to a server REVOKE acknowledgement after a VFS crash. Bootstrap
 * may advance only after it has independently deleted the failed VFS TCB and
 * retired every backend/session holder owned by that service incarnation.
 * A fault notification or timeout alone is never sufficient proof.
 */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_service_dead(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle);

/* Advance only after all client/server endpoint descendants are deleted. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_endpoint_revoked(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle);

/* Advance only after every private shared-page mapping is removed. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_page_unmapped(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle);

/*
 * Release the slot only after the full ordered teardown above. Incomplete
 * teardown leaves the record intact and therefore prevents capability-slot
 * or binding-slot reuse.
 */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_release(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle);

/*
 * Advance the VFS incarnation only after every binding from the old service
 * has completed ordered teardown and been released. This is a control-plane
 * fence; the caller must separately prove kernel TCB/Cspace/Vspace destruction.
 */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_advance_incarnation(
    hios_pm_vfs_binding_table_t *table,
    uint64_t expected_incarnation,
    uint64_t *new_incarnation_out);

/* Copy a trusted record for Bootstrap diagnostics; never expose to an app. */
hios_pm_vfs_binding_status_t hios_pm_vfs_binding_query(
    const hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle,
    hios_pm_vfs_binding_record_t *record_out);

const char *hios_pm_vfs_binding_status_string(
    hios_pm_vfs_binding_status_t status);

#endif
