/* HIOS dynamic VFS service session control plane. SPDX-License-Identifier: MIT. */
#include "hios_vfs_service_sessions.h"

#include <string.h>

static int ranges_overlap(const void *left, size_t left_size,
                          const void *right, size_t right_size)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_size == 0u || right_size == 0u) return 0;
    if (left_size > UINTPTR_MAX - a || right_size > UINTPTR_MAX - b)
        return 1;
    return a < b + right_size && b < a + left_size;
}

static int table_valid(const hios_vfs_service_session_table_t *table)
{
    if (table == NULL || table->magic != HIOS_VFS_SERVICE_SESSION_MAGIC ||
        table->initialized != 1u || table->rpc == NULL)
        return 0;
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        const hios_vfs_service_session_record_t *record = &table->records[i];
        if (table->generation[i] == 0u) return 0;
        if (record->active != 0u) {
            if (record->active != 1u || record->client_badge == 0u ||
                record->session == 0u ||
                record->generation != table->generation[i] ||
                record->page_slot >= HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS ||
                record->shared_page == NULL ||
                table->page_slots[record->page_slot] != record->shared_page)
                return 0;
            for (size_t j = i + 1u;
                 j < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++j) {
                if (table->records[j].active != 0u &&
                    (table->records[j].client_badge == record->client_badge ||
                     table->records[j].page_slot == record->page_slot))
                    return 0;
            }
        }
    }
    return 1;
}

static hios_vfs_service_session_record_t *find_record(
    hios_vfs_service_session_table_t *table, uint64_t badge)
{
    if (!table_valid(table) || badge == 0u) return NULL;
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        if (table->records[i].active != 0u &&
            table->records[i].client_badge == badge)
            return &table->records[i];
    }
    return NULL;
}

static const hios_vfs_service_session_record_t *find_record_const(
    const hios_vfs_service_session_table_t *table, uint64_t badge)
{
    if (!table_valid(table) || badge == 0u) return NULL;
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        if (table->records[i].active != 0u &&
            table->records[i].client_badge == badge)
            return &table->records[i];
    }
    return NULL;
}

hios_vfs_service_session_status_t hios_vfs_service_sessions_init(
    hios_vfs_service_session_table_t *table,
    hios_vfs_rpc_server_t *rpc,
    hios_vfs_rpc_shared_page_t *const page_slots[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS])
{
    if (table == NULL || rpc == NULL || page_slots == NULL ||
        ranges_overlap(table, sizeof(*table), rpc, sizeof(*rpc)) ||
        ranges_overlap(table, sizeof(*table), page_slots,
                       sizeof(*page_slots)))
        return HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT;
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        if (page_slots[i] != NULL &&
            (ranges_overlap(table, sizeof(*table), page_slots[i],
                            sizeof(*page_slots[i])) ||
             ranges_overlap(rpc, sizeof(*rpc), page_slots[i],
                            sizeof(*page_slots[i]))))
            return HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT;
        for (size_t j = i + 1u; j < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++j) {
            if (page_slots[i] != NULL && page_slots[i] == page_slots[j])
                return HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT;
        }
    }

    memset(table, 0, sizeof(*table));
    table->rpc = rpc;
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        table->page_slots[i] = page_slots[i];
        table->generation[i] = 1u;
    }
    table->magic = HIOS_VFS_SERVICE_SESSION_MAGIC;
    table->initialized = 1u;
    return HIOS_VFS_SERVICE_SESSION_OK;
}

hios_vfs_service_session_status_t hios_vfs_service_sessions_join(
    hios_vfs_service_session_table_t *table,
    uint64_t control_caller_badge,
    uint64_t requested_client_badge,
    uint32_t page_slot,
    uint32_t rights,
    uint64_t mount_id,
    const char *scope_path,
    size_t scope_path_length,
    hios_vfs_service_join_result_t *result_out)
{
    if (!table_valid(table)) return HIOS_VFS_SERVICE_SESSION_BAD_TABLE;
    if (control_caller_badge != HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE)
        return HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED;
    if (requested_client_badge == 0u || page_slot >=
            HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS ||
        table->page_slots[page_slot] == NULL || rights == 0u ||
        scope_path == NULL || scope_path_length == 0u ||
        scope_path_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        result_out == NULL ||
        ranges_overlap(table, sizeof(*table), result_out, sizeof(*result_out)) ||
        ranges_overlap(table->rpc, sizeof(*table->rpc),
                       result_out, sizeof(*result_out)) ||
        ranges_overlap(table->page_slots[page_slot],
                       sizeof(*table->page_slots[page_slot]),
                       result_out, sizeof(*result_out)) ||
        ranges_overlap(scope_path, scope_path_length,
                       result_out, sizeof(*result_out)))
        return HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT;

    size_t free_record = HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS;
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        const hios_vfs_service_session_record_t *record = &table->records[i];
        if (record->active != 0u) {
            if (record->client_badge == requested_client_badge ||
                record->page_slot == page_slot)
                return HIOS_VFS_SERVICE_SESSION_CONFLICT;
        } else if (table->generation[i] != UINT64_MAX &&
                   free_record == HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS) {
            free_record = i;
        }
    }
    if (free_record == HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS)
        return HIOS_VFS_SERVICE_SESSION_NO_CAPACITY;
    if (table->generation[free_record] == UINT64_MAX)
        return HIOS_VFS_SERVICE_SESSION_NO_CAPACITY;

    if (mount_id == 0u &&
        hios_vfs_namespace_default_mount_id(table->rpc->namespace_ref,
                                            &mount_id) != HIOS_VFS_OK)
        return HIOS_VFS_SERVICE_SESSION_RPC_ERROR;
    hios_vfs_rpc_session_t session = 0u;
    const hios_vfs_status_t grant = hios_vfs_rpc_grant_client_path_scoped(
        table->rpc, requested_client_badge, rights, mount_id,
        scope_path, scope_path_length, &session);
    if (grant == HIOS_VFS_BUSY)
        return HIOS_VFS_SERVICE_SESSION_CONFLICT;
    if (grant == HIOS_VFS_NO_CAPACITY)
        return HIOS_VFS_SERVICE_SESSION_NO_CAPACITY;
    if (grant != HIOS_VFS_OK)
        return HIOS_VFS_SERVICE_SESSION_RPC_ERROR;

    hios_vfs_service_session_record_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.client_badge = requested_client_badge;
    candidate.session = session;
    candidate.generation = table->generation[free_record];
    candidate.page_slot = page_slot;
    candidate.rights = rights;
    candidate.mount_id = mount_id;
    candidate.shared_page = table->page_slots[page_slot];
    candidate.active = 1u;
    table->records[free_record] = candidate;

    hios_vfs_rpc_shared_page_t *page = candidate.shared_page;
    memset(&page->request, 0, sizeof(page->request));
    memset(&page->response, 0, sizeof(page->response));
    page->legacy[6] = 0u;
    page->session = session;
    page->peer_session = UINT64_MAX;
    /* Bootstrap initialized the private page cookie before JOIN. */
    page->transport_status = (int32_t)HIOS_VFS_RPC_OK;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    page->reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);

    hios_vfs_service_join_result_t result;
    memset(&result, 0, sizeof(result));
    result.client_badge = requested_client_badge;
    result.session = session;
    result.mount_id = mount_id;
    result.page_slot = page_slot;
    result.rights = rights;
    result.scope_path_length = (uint32_t)scope_path_length;
    memcpy(result.scope_path, scope_path, scope_path_length);
    memcpy(result_out, &result, sizeof(result));
    return HIOS_VFS_SERVICE_SESSION_OK;
}

hios_vfs_service_session_status_t hios_vfs_service_sessions_revoke(
    hios_vfs_service_session_table_t *table,
    uint64_t control_caller_badge,
    uint64_t client_badge,
    uint64_t session,
    int client_tcb_quiesced)
{
    if (!table_valid(table)) return HIOS_VFS_SERVICE_SESSION_BAD_TABLE;
    if (control_caller_badge != HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE)
        return HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED;
    if (client_badge == 0u || session == 0u)
        return HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT;
    if (client_tcb_quiesced == 0)
        return HIOS_VFS_SERVICE_SESSION_NOT_QUIESCED;

    hios_vfs_service_session_record_t *record =
        find_record(table, client_badge);
    if (record == NULL || record->session != session)
        return HIOS_VFS_SERVICE_SESSION_STALE;

    if (hios_vfs_rpc_revoke_client(table->rpc, session) != HIOS_VFS_OK)
        return HIOS_VFS_SERVICE_SESSION_RPC_ERROR;

    hios_vfs_rpc_shared_page_t *page = record->shared_page;
    memset(&page->request, 0, sizeof(page->request));
    memset(&page->response, 0, sizeof(page->response));
    page->legacy[6] = 0u;
    page->peer_session = UINT64_MAX;
    page->transport_status = (int32_t)HIOS_VFS_RPC_UNAUTHORIZED;
    page->session = 0u;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    page->reserved = HIOS_VFS_RPC_SERVER_DONE_MARKER;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);

    const size_t record_index =
        (size_t)(record - table->records);
    memset(record, 0, sizeof(*record));
    if (table->generation[record_index] == UINT64_MAX) {
        return HIOS_VFS_SERVICE_SESSION_OK;
    }
    ++table->generation[record_index];
    return HIOS_VFS_SERVICE_SESSION_OK;
}

hios_vfs_service_session_status_t hios_vfs_service_sessions_dispatch(
    hios_vfs_service_session_table_t *table,
    uint64_t caller_badge)
{
    if (!table_valid(table)) return HIOS_VFS_SERVICE_SESSION_BAD_TABLE;
    hios_vfs_service_session_record_t *record =
        find_record(table, caller_badge);
    if (record == NULL) return HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED;

    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    hios_vfs_rpc_status_t status = hios_vfs_rpc_dispatch(
        table->rpc, caller_badge, &record->shared_page->request,
        &record->shared_page->response);
    record->shared_page->transport_status = (int32_t)status;
    __atomic_thread_fence(__ATOMIC_RELEASE);
    return HIOS_VFS_SERVICE_SESSION_OK;
}

hios_vfs_service_session_status_t hios_vfs_service_sessions_query(
    const hios_vfs_service_session_table_t *table,
    uint64_t client_badge,
    hios_vfs_service_session_record_t *record_out)
{
    if (!table_valid(table) || record_out == NULL ||
        client_badge == 0u ||
        ranges_overlap(table, sizeof(*table), record_out, sizeof(*record_out)))
        return HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT;
    const hios_vfs_service_session_record_t *record =
        find_record_const(table, client_badge);
    if (record == NULL) return HIOS_VFS_SERVICE_SESSION_STALE;
    memcpy(record_out, record, sizeof(*record_out));
    return HIOS_VFS_SERVICE_SESSION_OK;
}

const char *hios_vfs_service_session_status_string(
    hios_vfs_service_session_status_t status)
{
    switch (status) {
    case HIOS_VFS_SERVICE_SESSION_OK: return "ok";
    case HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT: return "bad_argument";
    case HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED: return "unauthorized";
    case HIOS_VFS_SERVICE_SESSION_NO_CAPACITY: return "no_capacity";
    case HIOS_VFS_SERVICE_SESSION_CONFLICT: return "conflict";
    case HIOS_VFS_SERVICE_SESSION_STALE: return "stale";
    case HIOS_VFS_SERVICE_SESSION_NOT_QUIESCED: return "not_quiesced";
    case HIOS_VFS_SERVICE_SESSION_RPC_ERROR: return "rpc_error";
    case HIOS_VFS_SERVICE_SESSION_BAD_TABLE: return "bad_table";
    }
    return "unknown";
}
