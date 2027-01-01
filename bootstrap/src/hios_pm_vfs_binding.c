/* Privileged Process Manager ↔ VFS capability/session binding ledger. SPDX-License-Identifier: MIT. */
#include "hios_pm_vfs_binding.h"

#include <string.h>

static int ranges_overlap(const void *left, size_t left_bytes,
                          const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes == 0u || right_bytes == 0u) return 0;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static int table_valid(const hios_pm_vfs_binding_table_t *table)
{
    if (table == NULL || table->magic != HIOS_PM_VFS_BINDING_MAGIC ||
        table->initialized != 1u || table->service_incarnation == 0u) return 0;
    for (size_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_INSTANCES; ++i) {
        const hios_pm_vfs_binding_record_t *record = &table->records[i];
        if (table->slot_generation[i] == 0u ||
            table->slot_retired[i] > 1u ||
            record->state > HIOS_PM_VFS_BINDING_RETIRED)
            return 0;
        if (record->state != HIOS_PM_VFS_BINDING_EMPTY &&
            record->state != HIOS_PM_VFS_BINDING_RETIRED &&
            (record->vfs_incarnation == 0u ||
             record->vfs_incarnation > table->service_incarnation))
            return 0;
        if (table->slot_retired[i] != 0u) {
            if (record->state != HIOS_PM_VFS_BINDING_RETIRED ||
                record->binding_generation != table->slot_generation[i])
                return 0;
        } else if (record->state == HIOS_PM_VFS_BINDING_RETIRED ||
                   (record->state != HIOS_PM_VFS_BINDING_EMPTY &&
                    record->binding_generation != table->slot_generation[i])) {
            return 0;
        }
    }
    return 1;
}

static hios_pm_vfs_binding_record_t *find_binding(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    if (!table_valid(table) || handle.reserved != 0u ||
        handle.slot >= HIOS_PM_VFS_BINDING_MAX_INSTANCES ||
        handle.generation == 0u) return NULL;
    hios_pm_vfs_binding_record_t *record = &table->records[handle.slot];
    if (record->state == HIOS_PM_VFS_BINDING_EMPTY ||
        record->state == HIOS_PM_VFS_BINDING_RETIRED ||
        record->binding_generation != handle.generation ||
        table->slot_generation[handle.slot] != handle.generation)
        return NULL;
    return record;
}

static const hios_pm_vfs_binding_record_t *find_binding_const(
    const hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    if (!table_valid(table) || handle.reserved != 0u ||
        handle.slot >= HIOS_PM_VFS_BINDING_MAX_INSTANCES ||
        handle.generation == 0u) return NULL;
    const hios_pm_vfs_binding_record_t *record = &table->records[handle.slot];
    if (record->state == HIOS_PM_VFS_BINDING_EMPTY ||
        record->state == HIOS_PM_VFS_BINDING_RETIRED ||
        record->binding_generation != handle.generation ||
        table->slot_generation[handle.slot] != handle.generation)
        return NULL;
    return record;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_derive_badge(
    uint64_t instance_id,
    uint64_t process_generation,
    uint64_t *badge_out)
{
    if (instance_id == 0u || process_generation == 0u || badge_out == NULL)
        return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;
    if (instance_id > UINT32_MAX || process_generation > UINT32_MAX)
        return HIOS_PM_VFS_BINDING_GENERATION_EXHAUSTED;
    const uint64_t badge = (instance_id << 32) | process_generation;
    if (badge == 0u) return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;
    *badge_out = badge;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_find_free_page_slot(
    const hios_pm_vfs_binding_table_t *table,
    uint32_t *page_slot_out)
{
    if (!table_valid(table) || page_slot_out == NULL ||
        ranges_overlap(table, sizeof(*table),
                       page_slot_out, sizeof(*page_slot_out)))
        return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;

    uint8_t used[HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS] = {0u};
    for (size_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_INSTANCES; ++i) {
        const hios_pm_vfs_binding_record_t *record = &table->records[i];
        if (record->state == HIOS_PM_VFS_BINDING_EMPTY ||
            record->state == HIOS_PM_VFS_BINDING_RETIRED)
            continue;
        if (record->shared_page_index >= HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS)
            return HIOS_PM_VFS_BINDING_BAD_MANAGER;
        used[record->shared_page_index] = 1u;
    }
    for (uint32_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS; ++i) {
        if (used[i] == 0u) {
            *page_slot_out = i;
            return HIOS_PM_VFS_BINDING_OK;
        }
    }
    return HIOS_PM_VFS_BINDING_NO_CAPACITY;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_table_init(
    hios_pm_vfs_binding_table_t *table)
{
    if (table == NULL) return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;
    memset(table, 0, sizeof(*table));
    table->magic = HIOS_PM_VFS_BINDING_MAGIC;
    table->initialized = 1u;
    table->service_incarnation = 1u;
    for (size_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_INSTANCES; ++i)
        table->slot_generation[i] = 1u;
    return HIOS_PM_VFS_BINDING_OK;
}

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
    hios_pm_vfs_binding_handle_t *handle_out)
{
    if (!table_valid(table) || manager == NULL ||
        instance_id == 0u || process_generation == 0u ||
        trusted_endpoint_badge == 0u || endpoint_cnode_slot == 0u ||
        endpoint_cap_slot == 0u ||
        shared_page_index >= HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS ||
        shared_page_owner_slot == 0u || shared_page_service_slot == 0u ||
        handle_out == NULL ||
        ranges_overlap(table, sizeof(*table), manager, sizeof(*manager)) ||
        ranges_overlap(table, sizeof(*table), handle_out, sizeof(*handle_out)) ||
        ranges_overlap(manager, sizeof(*manager), handle_out, sizeof(*handle_out)))
        return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;

    hios_pm_process_record_t process;
    const hios_pm_status_t query_status = hios_pm_manager_query(
        manager, instance_id, process_generation, &process);
    if (query_status != HIOS_PM_OK)
        return query_status == HIOS_PM_STALE_INSTANCE
            ? HIOS_PM_VFS_BINDING_STALE : HIOS_PM_VFS_BINDING_BAD_MANAGER;
    if (process.state != HIOS_PM_PROCESS_CONSTRUCTED)
        return HIOS_PM_VFS_BINDING_NOT_CONSTRUCTED;

    const hios_pm_app_manifest_t *app =
        hios_pm_manager_find_app(manager, process.app_id);
    if (app == NULL || process.manifest_index >= manager->application_count ||
        &manager->applications[process.manifest_index] != app)
        return HIOS_PM_VFS_BINDING_BAD_MANAGER;
    if (app->vfs_rights == 0u ||
        app->resource_quota[HIOS_RESOURCE_ENDPOINTS] == 0u)
        return HIOS_PM_VFS_BINDING_NO_VFS_AUTHORITY;
    for (size_t i = 0u; i < manager->application_count; ++i) {
        const hios_pm_app_manifest_t *registered =
            &manager->applications[i];
        if (ranges_overlap(registered->image_bytes, registered->image_size,
                           handle_out, sizeof(*handle_out)))
            return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;
    }

    size_t free_slot = HIOS_PM_VFS_BINDING_MAX_INSTANCES;
    for (size_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_INSTANCES; ++i) {
        const hios_pm_vfs_binding_record_t *existing = &table->records[i];
        if (existing->state == HIOS_PM_VFS_BINDING_EMPTY) {
            if (table->slot_retired[i] == 0u &&
                table->slot_generation[i] == UINT64_MAX) {
                table->slot_retired[i] = 1u;
                table->records[i].state = HIOS_PM_VFS_BINDING_RETIRED;
                table->records[i].binding_generation = UINT64_MAX;
                continue;
            }
            if (table->slot_retired[i] == 0u &&
                free_slot == HIOS_PM_VFS_BINDING_MAX_INSTANCES)
                free_slot = i;
            continue;
        }
        if (existing->state == HIOS_PM_VFS_BINDING_RETIRED) continue;
        if (existing->instance_id == instance_id ||
            existing->endpoint_badge == trusted_endpoint_badge ||
            (existing->endpoint_cnode_slot == endpoint_cnode_slot &&
             existing->endpoint_cap_slot == endpoint_cap_slot) ||
            existing->shared_page_index == shared_page_index ||
            existing->shared_page_owner_slot == shared_page_owner_slot ||
            existing->shared_page_service_slot == shared_page_service_slot)
            return HIOS_PM_VFS_BINDING_CONFLICT;
    }
    if (free_slot == HIOS_PM_VFS_BINDING_MAX_INSTANCES)
        return HIOS_PM_VFS_BINDING_NO_CAPACITY;
    hios_pm_vfs_binding_record_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.instance_id = instance_id;
    candidate.process_generation = process_generation;
    candidate.endpoint_badge = trusted_endpoint_badge;
    candidate.binding_generation = table->slot_generation[free_slot];
    candidate.vfs_incarnation = table->service_incarnation;
    candidate.app_id = app->app_id;
    candidate.vfs_rights = app->vfs_rights;
    candidate.endpoint_cnode_slot = endpoint_cnode_slot;
    candidate.endpoint_cap_slot = endpoint_cap_slot;
    candidate.shared_page_index = shared_page_index;
    candidate.shared_page_owner_slot = shared_page_owner_slot;
    candidate.shared_page_service_slot = shared_page_service_slot;
    candidate.state = HIOS_PM_VFS_BINDING_PREPARED;
    memcpy(candidate.mount_scope, app->mount_scope,
           sizeof(candidate.mount_scope));

    table->records[free_slot] = candidate;
    const hios_pm_vfs_binding_handle_t result = {
        .slot = (uint32_t)free_slot,
        .reserved = 0u,
        .generation = candidate.binding_generation
    };
    *handle_out = result;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_activate(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle,
    uint64_t server_session,
    uint64_t server_bound_badge,
    uint64_t trusted_mount_id,
    uint32_t granted_rights,
    const char *server_bound_scope_path,
    size_t server_bound_scope_path_length)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_PREPARED)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;
    size_t expected_scope_length = 0u;
    while (expected_scope_length < sizeof(record->mount_scope) &&
           record->mount_scope[expected_scope_length] != 0)
        ++expected_scope_length;
    if (server_session == 0u ||
        server_bound_badge != record->endpoint_badge ||
        trusted_mount_id == 0u ||
        granted_rights != record->vfs_rights ||
        server_bound_scope_path == NULL ||
        server_bound_scope_path_length != expected_scope_length ||
        memcmp(server_bound_scope_path, record->mount_scope,
               expected_scope_length) != 0)
        return HIOS_PM_VFS_BINDING_BAD_GRANT;
    record->vfs_session = server_session;
    record->mount_id = trusted_mount_id;
    record->state = HIOS_PM_VFS_BINDING_ACTIVE;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_quiesced(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_PREPARED &&
        record->state != HIOS_PM_VFS_BINDING_ACTIVE)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;
    record->state = HIOS_PM_VFS_BINDING_QUIESCED;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_session_revoked(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_QUIESCED)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;
    record->vfs_session = 0u;
    record->state = HIOS_PM_VFS_BINDING_SESSION_REVOKED;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_service_dead(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_QUIESCED)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;

    /* The caller's kernel teardown proof replaces the lost server ACK. */
    record->vfs_session = 0u;
    record->state = HIOS_PM_VFS_BINDING_SESSION_REVOKED;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_endpoint_revoked(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_SESSION_REVOKED)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;
    record->state = HIOS_PM_VFS_BINDING_ENDPOINT_REVOKED;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_confirm_page_unmapped(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_ENDPOINT_REVOKED)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;
    record->state = HIOS_PM_VFS_BINDING_PAGE_UNMAPPED;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_release(
    hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle)
{
    hios_pm_vfs_binding_record_t *record = find_binding(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    if (record->state != HIOS_PM_VFS_BINDING_PAGE_UNMAPPED)
        return HIOS_PM_VFS_BINDING_WRONG_STATE;

    const size_t slot = handle.slot;
    memset(record, 0, sizeof(*record));
    if (table->slot_generation[slot] == UINT64_MAX) {
        table->slot_retired[slot] = 1u;
        record->state = HIOS_PM_VFS_BINDING_RETIRED;
        record->binding_generation = UINT64_MAX;
        return HIOS_PM_VFS_BINDING_OK;
    }
    ++table->slot_generation[slot];
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_advance_incarnation(
    hios_pm_vfs_binding_table_t *table,
    uint64_t expected_incarnation,
    uint64_t *new_incarnation_out)
{
    if (!table_valid(table) || expected_incarnation == 0u ||
        new_incarnation_out == NULL ||
        ranges_overlap(table, sizeof(*table), new_incarnation_out,
                       sizeof(*new_incarnation_out)))
        return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;
    if (table->service_incarnation != expected_incarnation)
        return HIOS_PM_VFS_BINDING_STALE;
    if (expected_incarnation == UINT64_MAX)
        return HIOS_PM_VFS_BINDING_GENERATION_EXHAUSTED;

    for (size_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_INSTANCES; ++i) {
        const hios_pm_vfs_binding_state_t state = table->records[i].state;
        if (state != HIOS_PM_VFS_BINDING_EMPTY &&
            state != HIOS_PM_VFS_BINDING_RETIRED)
            return HIOS_PM_VFS_BINDING_WRONG_STATE;
    }

    table->service_incarnation = expected_incarnation + 1u;
    *new_incarnation_out = table->service_incarnation;
    return HIOS_PM_VFS_BINDING_OK;
}

hios_pm_vfs_binding_status_t hios_pm_vfs_binding_query(
    const hios_pm_vfs_binding_table_t *table,
    hios_pm_vfs_binding_handle_t handle,
    hios_pm_vfs_binding_record_t *record_out)
{
    if (!table_valid(table) || record_out == NULL ||
        ranges_overlap(table, sizeof(*table), record_out, sizeof(*record_out)))
        return HIOS_PM_VFS_BINDING_BAD_ARGUMENT;
    const hios_pm_vfs_binding_record_t *record =
        find_binding_const(table, handle);
    if (record == NULL) return HIOS_PM_VFS_BINDING_STALE;
    memcpy(record_out, record, sizeof(*record_out));
    return HIOS_PM_VFS_BINDING_OK;
}

const char *hios_pm_vfs_binding_status_string(
    hios_pm_vfs_binding_status_t status)
{
    switch (status) {
    case HIOS_PM_VFS_BINDING_OK: return "ok";
    case HIOS_PM_VFS_BINDING_BAD_ARGUMENT: return "bad_argument";
    case HIOS_PM_VFS_BINDING_BAD_MANAGER: return "bad_manager";
    case HIOS_PM_VFS_BINDING_NOT_CONSTRUCTED: return "not_constructed";
    case HIOS_PM_VFS_BINDING_NO_VFS_AUTHORITY: return "no_vfs_authority";
    case HIOS_PM_VFS_BINDING_NO_CAPACITY: return "no_capacity";
    case HIOS_PM_VFS_BINDING_CONFLICT: return "conflict";
    case HIOS_PM_VFS_BINDING_STALE: return "stale";
    case HIOS_PM_VFS_BINDING_WRONG_STATE: return "wrong_state";
    case HIOS_PM_VFS_BINDING_BAD_GRANT: return "bad_grant";
    case HIOS_PM_VFS_BINDING_GENERATION_EXHAUSTED: return "generation_exhausted";
    }
    return "unknown";
}
