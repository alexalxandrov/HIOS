/* Trusted static native-app catalog and bounded process-instance ledger. SPDX-License-Identifier: MIT. */
#include "hios_process_manager.h"
#include "hios_sha256.h"

#include <string.h>

static void manager_lock(const hios_pm_manager_t *manager)
{
    volatile uint8_t *lock = (volatile uint8_t *)&manager->access_lock;
    while (__atomic_test_and_set(lock, __ATOMIC_ACQUIRE)) {
        /* Process Manager critical sections are bounded and do not block. */
    }
}

static void manager_unlock(const hios_pm_manager_t *manager)
{
    volatile uint8_t *lock = (volatile uint8_t *)&manager->access_lock;
    __atomic_clear(lock, __ATOMIC_RELEASE);
}

static int ranges_overlap(const void *a_ptr, size_t a_bytes,
                          const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr;
    const uintptr_t b = (uintptr_t)b_ptr;
    if (a_bytes == 0u || b_bytes == 0u) return 0;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static size_t bounded_text_length(const char *text, size_t capacity)
{
    if (text == NULL) return capacity;
    for (size_t i = 0u; i < capacity; ++i) {
        if (text[i] == '\0') return i;
        const unsigned char c = (unsigned char)text[i];
        if (c < 0x20u || c > 0x7eu) return capacity;
    }
    return capacity;
}

static int mount_scope_valid(const char scope[HIOS_PM_MOUNT_SCOPE_BYTES])
{
    const size_t length =
        bounded_text_length(scope, HIOS_PM_MOUNT_SCOPE_BYTES);
    if (length == HIOS_PM_MOUNT_SCOPE_BYTES || length == 0u ||
        scope[0] != '/') return 0;
    if (length == 1u) return 1;
    if (scope[length - 1u] == '/') return 0;

    size_t segment_start = 1u;
    for (size_t i = 1u; i <= length; ++i) {
        if (i != length && scope[i] != '/') continue;
        const size_t segment_length = i - segment_start;
        if (segment_length == 0u ||
            (segment_length == 1u && scope[segment_start] == '.') ||
            (segment_length == 2u && scope[segment_start] == '.' &&
             scope[segment_start + 1u] == '.')) return 0;
        for (size_t j = segment_start; j < i; ++j) {
            const unsigned char c = (unsigned char)scope[j];
            if (!((c >= 'a' && c <= 'z') ||
                  (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') ||
                  c == '_' || c == '-' || c == '.')) return 0;
        }
        segment_start = i + 1u;
    }
    return 1;
}

static int manifest_shape_valid(const hios_pm_app_manifest_t *app)
{
    if (app == NULL || app->app_id == 0u ||
        app->source_component_id == 0u ||
        app->image_bytes == NULL || app->image_size == 0u ||
        app->image_size > UINTPTR_MAX - (uintptr_t)app->image_bytes ||
        (app->flags & ~HIOS_PM_APP_FLAGS_MASK) != 0u ||
        app->max_instances == 0u ||
        app->max_instances > HIOS_PM_MAX_INSTANCES ||
        bounded_text_length(app->label, sizeof(app->label)) == 0u ||
        bounded_text_length(app->label, sizeof(app->label)) ==
            sizeof(app->label)) return 0;

    if ((app->flags & HIOS_PM_APP_SINGLE_INSTANCE) != 0u &&
        app->max_instances != 1u) return 0;

    if (app->vfs_rights & ~HIOS_PM_VFS_RIGHT_MASK) return 0;
    if (app->resource_quota[HIOS_RESOURCE_TCB] != 1u ||
        app->resource_quota[HIOS_RESOURCE_CSPACE_SLOTS] < 16u ||
        app->resource_quota[HIOS_RESOURCE_FRAMES] < 3u ||
        app->resource_quota[HIOS_RESOURCE_PAGE_TABLES] < 4u) return 0;

    if (app->vfs_rights != 0u) {
        if ((app->vfs_rights & HIOS_PM_VFS_RIGHTS_BASE) !=
                HIOS_PM_VFS_RIGHTS_BASE ||
            app->resource_quota[HIOS_RESOURCE_ENDPOINTS] == 0u ||
            !mount_scope_valid(app->mount_scope)) return 0;
    } else {
        if (app->resource_quota[HIOS_RESOURCE_ENDPOINTS] != 0u ||
            app->mount_scope[0] != '\0' ||
            bounded_text_length(app->mount_scope,
                                sizeof(app->mount_scope)) != 0u) return 0;
    }
    return 1;
}

static int manifest_valid(const hios_pm_app_manifest_t *app)
{
    if (!manifest_shape_valid(app)) return 0;
    uint8_t actual_digest[HIOS_SHA256_DIGEST_BYTES];
    if (hios_sha256_digest(app->image_bytes, app->image_size,
                           actual_digest) != 0)
        return 0;
    uint8_t difference = 0u;
    for (size_t i = 0u; i < HIOS_PM_IMAGE_SHA256_BYTES; ++i)
        difference |= (uint8_t)(actual_digest[i] ^ app->image_sha256[i]);
    memset(actual_digest, 0, sizeof(actual_digest));
    return difference == 0u;
}

static const hios_pm_app_manifest_t *find_app(
    const hios_pm_registry_t *registry, uint32_t app_id,
    size_t *index_out)
{
    if (registry == NULL || registry->sealed != 1u ||
        registry->application_count == 0u ||
        registry->application_count > HIOS_PM_MAX_APPLICATIONS)
        return NULL;
    for (size_t i = 0u; i < registry->application_count; ++i) {
        if (registry->applications[i].app_id == app_id) {
            if (index_out != NULL) *index_out = i;
            return &registry->applications[i];
        }
    }
    return NULL;
}

static const hios_pm_app_manifest_t *find_manager_app(
    const hios_pm_manager_t *manager, uint32_t app_id,
    size_t *index_out)
{
    if (manager == NULL || app_id == 0u ||
        manager->application_count == 0u ||
        manager->application_count > HIOS_PM_MAX_APPLICATIONS)
        return NULL;
    for (size_t i = 0u; i < manager->application_count; ++i) {
        if (manager->applications[i].app_id == app_id) {
            if (index_out != NULL) *index_out = i;
            return &manager->applications[i];
        }
    }
    return NULL;
}

static int manager_valid(const hios_pm_manager_t *manager)
{
    if (manager == NULL || manager->initialized != 1u ||
        manager->application_count == 0u ||
        manager->application_count > HIOS_PM_MAX_APPLICATIONS)
        return 0;
    for (size_t i = 0u; i < manager->application_count; ++i) {
        if (!manifest_shape_valid(&manager->applications[i])) return 0;
        for (size_t j = 0u; j < i; ++j) {
            if (manager->applications[j].app_id ==
                manager->applications[i].app_id) return 0;
        }
    }
    return 1;
}

static int overlaps_registered_image(
    const hios_pm_app_manifest_t *applications,
    size_t application_count,
    const void *candidate,
    size_t candidate_bytes)
{
    if (applications == NULL || candidate == NULL || candidate_bytes == 0u)
        return 0;
    for (size_t i = 0u; i < application_count; ++i) {
        const hios_pm_app_manifest_t *app = &applications[i];
        if (ranges_overlap(candidate, candidate_bytes,
                           app->image_bytes, app->image_size))
            return 1;
    }
    return 0;
}

hios_pm_status_t hios_pm_registry_init(
    hios_pm_registry_t *registry,
    const hios_pm_app_manifest_t *compiled_catalog,
    size_t application_count)
{
    if (registry == NULL || compiled_catalog == NULL ||
        application_count == 0u ||
        application_count > HIOS_PM_MAX_APPLICATIONS ||
        application_count > SIZE_MAX / sizeof(*compiled_catalog))
        return HIOS_PM_BAD_ARGUMENT;

    const size_t catalog_bytes = application_count * sizeof(*compiled_catalog);
    if (ranges_overlap(registry, sizeof(*registry),
                       compiled_catalog, catalog_bytes))
        return HIOS_PM_BAD_ARGUMENT;

    for (size_t i = 0u; i < application_count; ++i) {
        if (!manifest_valid(&compiled_catalog[i]))
            return HIOS_PM_BAD_CATALOG;
        for (size_t j = 0u; j < i; ++j) {
            if (compiled_catalog[j].app_id == compiled_catalog[i].app_id)
                return HIOS_PM_DUPLICATE_APP_ID;
        }
    }

    hios_pm_registry_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    memcpy(candidate.applications, compiled_catalog, catalog_bytes);
    candidate.application_count = application_count;
    candidate.sealed = 1u;
    memcpy(registry, &candidate, sizeof(candidate));
    return HIOS_PM_OK;
}

const hios_pm_app_manifest_t *hios_pm_registry_find(
    const hios_pm_registry_t *registry, uint32_t app_id)
{
    if (app_id == 0u) return NULL;
    return find_app(registry, app_id, NULL);
}

hios_pm_status_t hios_pm_manager_init(
    hios_pm_manager_t *manager,
    const hios_pm_registry_t *sealed_registry)
{
    if (manager == NULL || sealed_registry == NULL ||
        ranges_overlap(manager, sizeof(*manager),
                       sealed_registry, sizeof(*sealed_registry)) ||
        sealed_registry->sealed != 1u ||
        sealed_registry->application_count == 0u ||
        sealed_registry->application_count > HIOS_PM_MAX_APPLICATIONS)
        return HIOS_PM_BAD_ARGUMENT;

    for (size_t i = 0u; i < sealed_registry->application_count; ++i) {
        if (!manifest_valid(&sealed_registry->applications[i]))
            return HIOS_PM_BAD_CATALOG;
        for (size_t j = 0u; j < i; ++j) {
            if (sealed_registry->applications[j].app_id ==
                sealed_registry->applications[i].app_id)
                return HIOS_PM_DUPLICATE_APP_ID;
        }
    }

    hios_pm_manager_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.application_count = sealed_registry->application_count;
    memcpy(candidate.applications, sealed_registry->applications,
           sealed_registry->application_count *
               sizeof(sealed_registry->applications[0]));
    candidate.next_instance_id = 1u;
    candidate.initialized = 1u;
    memcpy(manager, &candidate, sizeof(candidate));
    return HIOS_PM_OK;
}

static hios_pm_status_t pm_manager_begin_locked(
    hios_pm_manager_t *manager,
    uint32_t app_id,
    uint64_t *instance_id_out,
    uint64_t *generation_out)
{
    if (!manager_valid(manager) || instance_id_out == NULL ||
        generation_out == NULL) return HIOS_PM_BAD_ARGUMENT;
    if (ranges_overlap(manager, sizeof(*manager),
                       instance_id_out, sizeof(*instance_id_out)) ||
        ranges_overlap(manager, sizeof(*manager),
                       generation_out, sizeof(*generation_out)) ||
        ranges_overlap(instance_id_out, sizeof(*instance_id_out),
                       generation_out, sizeof(*generation_out)) ||
        overlaps_registered_image(manager->applications, manager->application_count,
                                  instance_id_out, sizeof(*instance_id_out)) ||
        overlaps_registered_image(manager->applications, manager->application_count,
                                  generation_out, sizeof(*generation_out)))
        return HIOS_PM_BAD_ARGUMENT;

    size_t manifest_index = 0u;
    const hios_pm_app_manifest_t *app =
        find_manager_app(manager, app_id, &manifest_index);
    if (app == NULL) return HIOS_PM_APP_NOT_FOUND;
    if ((app->flags & HIOS_PM_APP_ENABLED) == 0u)
        return HIOS_PM_APP_DISABLED;
    /* Re-hash immediately before each launch, not on every manager query. */
    if (!manifest_valid(app))
        return HIOS_PM_BAD_CATALOG;
    if (manager->next_instance_id == 0u)
        return HIOS_PM_ID_EXHAUSTED;

    size_t active_for_app = 0u;
    size_t free_slot = HIOS_PM_MAX_INSTANCES;
    for (size_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
        const hios_pm_process_record_t *record = &manager->instances[i];
        if (record->state == HIOS_PM_PROCESS_EMPTY ||
            record->state == HIOS_PM_PROCESS_RECLAIMED) {
            if (free_slot == HIOS_PM_MAX_INSTANCES) free_slot = i;
            continue;
        }
        if (record->app_id == app_id) ++active_for_app;
    }

    if (active_for_app >= app->max_instances)
        return HIOS_PM_INSTANCE_LIMIT;
    if (free_slot == HIOS_PM_MAX_INSTANCES)
        return HIOS_PM_INSTANCE_TABLE_FULL;
    if (manager->slot_generation[free_slot] == UINT64_MAX)
        return HIOS_PM_GENERATION_EXHAUSTED;

    const uint64_t generation = manager->slot_generation[free_slot] + 1u;
    const uint64_t instance_id = manager->next_instance_id;
    if (instance_id == UINT64_MAX)
        manager->next_instance_id = 0u;
    else
        manager->next_instance_id = instance_id + 1u;

    hios_pm_process_record_t record;
    memset(&record, 0, sizeof(record));
    record.instance_id = instance_id;
    record.generation = generation;
    record.app_id = app_id;
    record.manifest_index = (uint32_t)manifest_index;
    record.state = HIOS_PM_PROCESS_VALIDATED;

    manager->instances[free_slot] = record;
    manager->slot_generation[free_slot] = generation;
    *instance_id_out = instance_id;
    *generation_out = generation;
    return HIOS_PM_OK;
}

const hios_pm_app_manifest_t *hios_pm_manager_find_app(
    const hios_pm_manager_t *manager, uint32_t app_id)
{
    if (manager == NULL || app_id == 0u) return NULL;
    manager_lock(manager);
    const hios_pm_app_manifest_t *app =
        manager_valid(manager) ? find_manager_app(manager, app_id, NULL) : NULL;
    manager_unlock(manager);
    return app;
}

static hios_pm_process_record_t *find_instance(
    hios_pm_manager_t *manager, uint64_t instance_id,
    uint64_t generation)
{
    if (!manager_valid(manager) || instance_id == 0u || generation == 0u)
        return NULL;
    for (size_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
        hios_pm_process_record_t *record = &manager->instances[i];
        if (record->instance_id != instance_id) continue;
        if (record->generation != generation ||
            record->state == HIOS_PM_PROCESS_EMPTY ||
            record->state == HIOS_PM_PROCESS_RECLAIMED)
            return NULL;
        return record;
    }
    return NULL;
}

static hios_pm_status_t pm_manager_reserve_resource_locked(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    size_t resource_kind,
    hios_resource_word_t amount)
{
    if (!manager_valid(manager) || instance_id == 0u || generation == 0u ||
        resource_kind >= HIOS_RESOURCE_KIND_COUNT || amount == 0u)
        return HIOS_PM_BAD_ARGUMENT;

    hios_pm_process_record_t *record =
        find_instance(manager, instance_id, generation);
    if (record == NULL) return HIOS_PM_STALE_INSTANCE;
    if (record->state != HIOS_PM_PROCESS_VALIDATED &&
        record->state != HIOS_PM_PROCESS_RESERVED)
        return HIOS_PM_ILLEGAL_TRANSITION;
    if (record->manifest_index >= manager->application_count)
        return HIOS_PM_BAD_CATALOG;

    const hios_pm_app_manifest_t *app =
        &manager->applications[record->manifest_index];
    const hios_resource_word_t quota = app->resource_quota[resource_kind];
    const hios_resource_word_t used = record->resource_used[resource_kind];
    if (used > quota || amount > quota - used)
        return HIOS_PM_RESOURCE_QUOTA_EXCEEDED;

    record->resource_used[resource_kind] = used + amount;
    return HIOS_PM_OK;
}

static hios_pm_status_t pm_manager_release_resource_locked(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    size_t resource_kind,
    hios_resource_word_t amount)
{
    if (!manager_valid(manager) || instance_id == 0u || generation == 0u ||
        resource_kind >= HIOS_RESOURCE_KIND_COUNT || amount == 0u)
        return HIOS_PM_BAD_ARGUMENT;

    hios_pm_process_record_t *record =
        find_instance(manager, instance_id, generation);
    if (record == NULL) return HIOS_PM_STALE_INSTANCE;
    if (amount > record->resource_used[resource_kind])
        return HIOS_PM_RESOURCE_UNDERFLOW;

    record->resource_used[resource_kind] -= amount;
    return HIOS_PM_OK;
}

static int transition_allowed(
    const hios_pm_process_record_t *record,
    const hios_pm_app_manifest_t *app,
    hios_pm_process_state_t next)
{
    if (record == NULL || app == NULL) return 0;
    switch (record->state) {
    case HIOS_PM_PROCESS_VALIDATED:
        return next == HIOS_PM_PROCESS_RESERVED ||
               next == HIOS_PM_PROCESS_FAULTED ||
               next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_RESERVED:
        return next == HIOS_PM_PROCESS_CONSTRUCTED ||
               next == HIOS_PM_PROCESS_FAULTED ||
               next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_CONSTRUCTED:
        if (next == HIOS_PM_PROCESS_VFS_GRANTED)
            return app->vfs_rights != 0u;
        if (next == HIOS_PM_PROCESS_STARTED)
            return app->vfs_rights == 0u;
        return next == HIOS_PM_PROCESS_FAULTED ||
               next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_VFS_GRANTED:
        return next == HIOS_PM_PROCESS_STARTED ||
               next == HIOS_PM_PROCESS_FAULTED ||
               next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_STARTED:
        return next == HIOS_PM_PROCESS_RUNNING ||
               next == HIOS_PM_PROCESS_FAULTED ||
               next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_RUNNING:
        return next == HIOS_PM_PROCESS_FAULTED ||
               next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_FAULTED:
        return next == HIOS_PM_PROCESS_STOPPING;
    case HIOS_PM_PROCESS_STOPPING:
        return next == HIOS_PM_PROCESS_QUIESCED;
    case HIOS_PM_PROCESS_QUIESCED:
        return next == HIOS_PM_PROCESS_REVOKED;
    case HIOS_PM_PROCESS_REVOKED:
        return next == HIOS_PM_PROCESS_RECLAIMED;
    case HIOS_PM_PROCESS_EMPTY:
    case HIOS_PM_PROCESS_RECLAIMED:
    default:
        return 0;
    }
}

static hios_pm_status_t pm_manager_transition_locked(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    hios_pm_process_state_t next_state,
    int32_t failure_reason)
{
    if (!manager_valid(manager) || instance_id == 0u || generation == 0u)
        return HIOS_PM_BAD_ARGUMENT;
    if ((next_state == HIOS_PM_PROCESS_FAULTED && failure_reason == 0) ||
        (next_state != HIOS_PM_PROCESS_FAULTED && failure_reason != 0))
        return HIOS_PM_BAD_ARGUMENT;

    for (size_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
        hios_pm_process_record_t *record = &manager->instances[i];
        if (record->instance_id != instance_id) continue;
        if (record->generation != generation ||
            record->state == HIOS_PM_PROCESS_EMPTY ||
            record->state == HIOS_PM_PROCESS_RECLAIMED)
            return HIOS_PM_STALE_INSTANCE;
        if (record->manifest_index >= manager->application_count)
            return HIOS_PM_BAD_CATALOG;
        const hios_pm_app_manifest_t *app =
            &manager->applications[record->manifest_index];
        if (!transition_allowed(record, app, next_state))
            return next_state == HIOS_PM_PROCESS_VFS_GRANTED &&
                   app->vfs_rights == 0u
                ? HIOS_PM_VFS_GRANT_NOT_ALLOWED
                : HIOS_PM_ILLEGAL_TRANSITION;
        if (next_state == HIOS_PM_PROCESS_RECLAIMED) {
            for (size_t kind = 0u; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
                if (record->resource_used[kind] != 0u)
                    return HIOS_PM_RESOURCES_STILL_RESERVED;
            }
        }
        record->state = next_state;
        if (next_state == HIOS_PM_PROCESS_FAULTED)
            record->failure_reason = failure_reason;
        return HIOS_PM_OK;
    }
    return HIOS_PM_STALE_INSTANCE;
}

static hios_pm_status_t pm_manager_query_locked(
    const hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    hios_pm_process_record_t *record_out)
{
    if (!manager_valid(manager) || instance_id == 0u ||
        generation == 0u || record_out == NULL ||
        ranges_overlap(manager, sizeof(*manager),
                       record_out, sizeof(*record_out)) ||
        overlaps_registered_image(manager->applications, manager->application_count,
                                  record_out, sizeof(*record_out)))
        return HIOS_PM_BAD_ARGUMENT;

    for (size_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
        const hios_pm_process_record_t *record = &manager->instances[i];
        if (record->instance_id != instance_id) continue;
        if (record->generation != generation ||
            record->state == HIOS_PM_PROCESS_EMPTY ||
            record->state == HIOS_PM_PROCESS_RECLAIMED)
            return HIOS_PM_STALE_INSTANCE;
        hios_pm_process_record_t snapshot = *record;
        memcpy(record_out, &snapshot, sizeof(snapshot));
        return HIOS_PM_OK;
    }
    return HIOS_PM_STALE_INSTANCE;
}


/*
 * Manager state and instance IDs are protected as one bounded critical
 * section. Initialization remains an exclusive, pre-publication operation.
 */
hios_pm_status_t hios_pm_manager_begin(
    hios_pm_manager_t *manager,
    uint32_t app_id,
    uint64_t *instance_id_out,
    uint64_t *generation_out)
{
    if (manager == NULL) return HIOS_PM_BAD_ARGUMENT;
    manager_lock(manager);
    const hios_pm_status_t status = pm_manager_begin_locked(
        manager, app_id, instance_id_out, generation_out);
    manager_unlock(manager);
    return status;
}

hios_pm_status_t hios_pm_manager_reserve_resource(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    size_t resource_kind,
    hios_resource_word_t amount)
{
    if (manager == NULL) return HIOS_PM_BAD_ARGUMENT;
    manager_lock(manager);
    const hios_pm_status_t status = pm_manager_reserve_resource_locked(
        manager, instance_id, generation, resource_kind, amount);
    manager_unlock(manager);
    return status;
}

hios_pm_status_t hios_pm_manager_release_resource(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    size_t resource_kind,
    hios_resource_word_t amount)
{
    if (manager == NULL) return HIOS_PM_BAD_ARGUMENT;
    manager_lock(manager);
    const hios_pm_status_t status = pm_manager_release_resource_locked(
        manager, instance_id, generation, resource_kind, amount);
    manager_unlock(manager);
    return status;
}

hios_pm_status_t hios_pm_manager_transition(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    hios_pm_process_state_t next_state,
    int32_t failure_reason)
{
    if (manager == NULL) return HIOS_PM_BAD_ARGUMENT;
    manager_lock(manager);
    const hios_pm_status_t status = pm_manager_transition_locked(
        manager, instance_id, generation, next_state, failure_reason);
    manager_unlock(manager);
    return status;
}

hios_pm_status_t hios_pm_manager_query(
    const hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    hios_pm_process_record_t *record_out)
{
    if (manager == NULL) return HIOS_PM_BAD_ARGUMENT;
    manager_lock(manager);
    const hios_pm_status_t status = pm_manager_query_locked(
        manager, instance_id, generation, record_out);
    manager_unlock(manager);
    return status;
}


const char *hios_pm_status_string(hios_pm_status_t status)
{
    switch (status) {
    case HIOS_PM_OK: return "ok";
    case HIOS_PM_BAD_ARGUMENT: return "bad_argument";
    case HIOS_PM_BAD_CATALOG: return "bad_catalog";
    case HIOS_PM_CATALOG_NOT_SEALED: return "catalog_not_sealed";
    case HIOS_PM_DUPLICATE_APP_ID: return "duplicate_app_id";
    case HIOS_PM_CATALOG_FULL: return "catalog_full";
    case HIOS_PM_APP_NOT_FOUND: return "app_not_found";
    case HIOS_PM_APP_DISABLED: return "app_disabled";
    case HIOS_PM_INSTANCE_LIMIT: return "instance_limit";
    case HIOS_PM_INSTANCE_TABLE_FULL: return "instance_table_full";
    case HIOS_PM_ID_EXHAUSTED: return "id_exhausted";
    case HIOS_PM_GENERATION_EXHAUSTED: return "generation_exhausted";
    case HIOS_PM_STALE_INSTANCE: return "stale_instance";
    case HIOS_PM_ILLEGAL_TRANSITION: return "illegal_transition";
    case HIOS_PM_VFS_GRANT_NOT_ALLOWED: return "vfs_grant_not_allowed";
    case HIOS_PM_RESOURCE_QUOTA_EXCEEDED: return "resource_quota_exceeded";
    case HIOS_PM_RESOURCE_UNDERFLOW: return "resource_underflow";
    case HIOS_PM_RESOURCES_STILL_RESERVED: return "resources_still_reserved";
    default: return "unknown";
    }
}
