/* Host tests for the privileged PM↔VFS session/capability binding ledger. SPDX-License-Identifier: MIT. */
#include "hios_pm_vfs_binding.h"
#include "hios_sha256.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static const uint8_t image_a[] = {0x7fu, 'E', 'L', 'F', 1u, 2u, 3u, 4u};
static const uint8_t image_b[] = {0x7fu, 'E', 'L', 'F', 5u, 6u, 7u, 8u};

static hios_pm_app_manifest_t make_app(
    uint32_t id, const uint8_t *image, uint32_t rights,
    const char *scope)
{
    hios_pm_app_manifest_t app;
    memset(&app, 0, sizeof(app));
    app.app_id = id;
    app.source_component_id = 1000u + id;
    app.flags = HIOS_PM_APP_ENABLED;
    app.max_instances = 2u;
    app.image_bytes = image;
    app.image_size = sizeof(image_a);
    if (hios_sha256_digest(image, app.image_size, app.image_sha256) != 0)
        memset(app.image_sha256, 0, sizeof(app.image_sha256));
    (void)snprintf(app.label, sizeof(app.label), "App%u", id);
    if (scope != NULL)
        (void)snprintf(app.mount_scope, sizeof(app.mount_scope), "%s", scope);
    app.vfs_rights = rights;
    app.resource_quota[HIOS_RESOURCE_TCB] = 1u;
    app.resource_quota[HIOS_RESOURCE_CSPACE_SLOTS] = 16u;
    app.resource_quota[HIOS_RESOURCE_FRAMES] = 4u;
    app.resource_quota[HIOS_RESOURCE_UNTYPED_BYTES] = 65536u;
    app.resource_quota[HIOS_RESOURCE_PAGE_TABLES] = 4u;
    app.resource_quota[HIOS_RESOURCE_ENDPOINTS] = rights != 0u ? 1u : 0u;
    return app;
}

static int construct_instance(
    hios_pm_manager_t *manager, uint32_t app_id,
    uint64_t *instance_id, uint64_t *generation)
{
    if (hios_pm_manager_begin(manager, app_id, instance_id, generation) != HIOS_PM_OK)
        return -1;
    if (hios_pm_manager_transition(manager, *instance_id, *generation,
                                   HIOS_PM_PROCESS_RESERVED, 0) != HIOS_PM_OK)
        return -1;
    if (hios_pm_manager_transition(manager, *instance_id, *generation,
                                   HIOS_PM_PROCESS_CONSTRUCTED, 0) != HIOS_PM_OK)
        return -1;
    return 0;
}

static int test_ordered_binding_lifecycle(void)
{
    const uint32_t rights =
        HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ |
        HIOS_PM_VFS_RIGHT_OPENDIR | HIOS_PM_VFS_RIGHT_READDIR;
    hios_pm_app_manifest_t apps[2] = {
        make_app(20u, image_a, rights, "/applications/editor"),
        make_app(21u, image_b, 0u, NULL)
    };
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    hios_pm_vfs_binding_table_t table;
    hios_pm_vfs_binding_handle_t handle = {UINT32_MAX, 0u, 0u};
    hios_pm_vfs_binding_record_t record;
    uint64_t instance_id = 0u, generation = 0u;

    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    /* Source-registry edits after initialization must not change VFS authority. */
    registry.applications[0].vfs_rights = 0u;
    registry.applications[0].resource_quota[HIOS_RESOURCE_ENDPOINTS] = 0u;
    (void)snprintf(registry.applications[0].mount_scope,
                   sizeof(registry.applications[0].mount_scope), "/outside");
    CHECK(hios_pm_vfs_binding_table_init(&table) == HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, 1u, 1u, 0xA01u, 10u, 6u, 0u, 30u, 31u, &handle) ==
        HIOS_PM_VFS_BINDING_STALE);

    CHECK(hios_pm_manager_begin(&manager, 20u, &instance_id, &generation) == HIOS_PM_OK);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, instance_id, generation, 0xA01u,
        10u, 6u, 0u, 30u, 31u, &handle) == HIOS_PM_VFS_BINDING_NOT_CONSTRUCTED);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
          HIOS_PM_PROCESS_RESERVED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
          HIOS_PM_PROCESS_CONSTRUCTED, 0) == HIOS_PM_OK);

    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, instance_id, generation, 0xA01u,
        10u, 6u, 0u, 30u, 31u, &handle) == HIOS_PM_VFS_BINDING_OK);
    CHECK(handle.slot == 0u && handle.generation == 1u);
    CHECK(hios_pm_vfs_binding_query(&table, handle, &record) == HIOS_PM_VFS_BINDING_OK);
    CHECK(record.state == HIOS_PM_VFS_BINDING_PREPARED);
    CHECK(record.instance_id == instance_id &&
          record.process_generation == generation);
    CHECK(record.endpoint_badge == 0xA01u);
    CHECK(record.endpoint_cnode_slot == 10u);
    CHECK(record.endpoint_cap_slot == 6u);
    CHECK(record.shared_page_owner_slot == 30u);
    CHECK(record.shared_page_service_slot == 31u);
    CHECK(record.shared_page_index == 0u);
    CHECK(record.vfs_rights == rights);
    CHECK(strcmp(record.mount_scope, "/applications/editor") == 0);
    CHECK(record.vfs_session == 0u && record.mount_id == 0u);

    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0u, 0xA01u, 7u, rights, "/applications/editor", sizeof("/applications/editor") - 1u) == HIOS_PM_VFS_BINDING_BAD_GRANT);
    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0x100u, 0xA01u, 7u, rights ^ HIOS_PM_VFS_RIGHT_WRITE, "/applications/editor", sizeof("/applications/editor") - 1u) ==
        HIOS_PM_VFS_BINDING_BAD_GRANT);
    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0x100u, 0xA01u, 0u, rights, "/applications/editor", sizeof("/applications/editor") - 1u) == HIOS_PM_VFS_BINDING_BAD_GRANT);
    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0x100u, 0xA02u, 7u, rights,
        "/applications/editor", sizeof("/applications/editor") - 1u) ==
        HIOS_PM_VFS_BINDING_BAD_GRANT);
    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0x100u, 0xA01u, 7u, rights,
        "/applications/other", sizeof("/applications/other") - 1u) ==
        HIOS_PM_VFS_BINDING_BAD_GRANT);
    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0x100u, 0xA01u, 7u, rights,
        "/applications/editor", sizeof("/applications/editor") - 1u) ==
        HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_session_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_confirm_session_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_page_unmapped(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_release(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_page_unmapped(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_release(&table, handle) == HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_query(&table, handle, &record) ==
          HIOS_PM_VFS_BINDING_STALE);
    CHECK(hios_pm_vfs_binding_release(&table, handle) ==
          HIOS_PM_VFS_BINDING_STALE);

    /* The PM record and the privileged binding slot are independently
       generation-tagged; both may be reused only after completed teardown. */
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
          HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
          HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
          HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
          HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);
    uint64_t next_id = 0u, next_generation = 0u;
    CHECK(construct_instance(&manager, 20u, &next_id, &next_generation) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, next_id, next_generation, 0xA02u,
        10u, 6u, 0u, 32u, 33u, &handle) == HIOS_PM_VFS_BINDING_OK);
    CHECK(handle.slot == 0u && handle.generation == 2u);
    CHECK(hios_pm_vfs_binding_query(
        &table, (hios_pm_vfs_binding_handle_t){0u, 0u, 1u}, &record) ==
        HIOS_PM_VFS_BINDING_STALE);
    return 0;
}

static int test_prepare_failure_cleanup(void)
{
    const uint32_t rights = HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ;
    hios_pm_app_manifest_t app =
        make_app(40u, image_a, rights, "/applications/prepared");
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    hios_pm_vfs_binding_table_t table;
    hios_pm_vfs_binding_handle_t handle;
    uint64_t id = 0u, generation = 0u;

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    CHECK(hios_pm_vfs_binding_table_init(&table) == HIOS_PM_VFS_BINDING_OK);
    CHECK(construct_instance(&manager, 40u, &id, &generation) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id, generation, 0xC01u,
        10u, 6u, 0u, 50u, 51u, &handle) == HIOS_PM_VFS_BINDING_OK);

    /* The child was constructed but never resumed and no VFS session exists. */
    CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_session_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_page_unmapped(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_release(&table, handle) == HIOS_PM_VFS_BINDING_OK);
    return 0;
}

static int test_service_death_fence(void)
{
    const uint32_t rights =
        HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ;
    hios_pm_app_manifest_t app =
        make_app(41u, image_a, rights, "/applications/crash-recovery");
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    hios_pm_vfs_binding_table_t table;
    hios_pm_vfs_binding_handle_t handle;
    hios_pm_vfs_binding_record_t record;
    uint64_t instance_id = 0u, generation = 0u;

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    CHECK(hios_pm_vfs_binding_table_init(&table) == HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_advance_incarnation(
        &table, 1u, &table.service_incarnation) ==
        HIOS_PM_VFS_BINDING_BAD_ARGUMENT);
    CHECK(table.service_incarnation == 1u);
    CHECK(construct_instance(&manager, app.app_id,
        &instance_id, &generation) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, instance_id, generation, 0xD41u,
        10u, 6u, 0u, 50u, 51u, &handle) == HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_activate(
        &table, handle, 0x4142u, 0xD41u, 7u, rights,
        "/applications/crash-recovery",
        sizeof("/applications/crash-recovery") - 1u) ==
        HIOS_PM_VFS_BINDING_OK);

    /* Neither a crash report nor an unquiesced client permits retirement. */
    CHECK(hios_pm_vfs_binding_confirm_service_dead(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_query(&table, handle, &record) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(record.state == HIOS_PM_VFS_BINDING_QUIESCED);
    CHECK(record.vfs_session == 0x4142u);
    CHECK(record.vfs_incarnation == 1u);
    uint64_t next_incarnation = 0u;
    CHECK(hios_pm_vfs_binding_advance_incarnation(
        &table, 1u, &next_incarnation) == HIOS_PM_VFS_BINDING_WRONG_STATE);

    /* This transition is legal only after the caller proves service teardown. */
    CHECK(hios_pm_vfs_binding_confirm_service_dead(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_session_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_query(&table, handle, &record) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(record.state == HIOS_PM_VFS_BINDING_SESSION_REVOKED);
    CHECK(record.vfs_session == 0u);

    /* Endpoint descendants and page mappings remain separate obligations. */
    CHECK(hios_pm_vfs_binding_release(&table, handle) ==
          HIOS_PM_VFS_BINDING_WRONG_STATE);
    CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_page_unmapped(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_release(&table, handle) ==
          HIOS_PM_VFS_BINDING_OK);

    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
        HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
        HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
        HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, instance_id, generation,
        HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);

    /* A replacement VFS incarnation is fenced until every old binding is gone. */
    CHECK(hios_pm_vfs_binding_advance_incarnation(
        &table, 1u, &next_incarnation) == HIOS_PM_VFS_BINDING_OK);
    CHECK(next_incarnation == 2u);
    CHECK(hios_pm_vfs_binding_advance_incarnation(
        &table, 1u, &next_incarnation) == HIOS_PM_VFS_BINDING_STALE);
    uint64_t replacement_id = 0u, replacement_generation = 0u;
    hios_pm_vfs_binding_handle_t replacement;
    CHECK(construct_instance(&manager, app.app_id,
        &replacement_id, &replacement_generation) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, replacement_id, replacement_generation, 0xD42u,
        11u, 6u, 0u, 52u, 53u, &replacement) == HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_query(&table, replacement, &record) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(record.vfs_incarnation == 2u);
    CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, replacement) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_session_revoked(&table, replacement) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(&table, replacement) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_confirm_page_unmapped(&table, replacement) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_release(&table, replacement) ==
          HIOS_PM_VFS_BINDING_OK);
    table.service_incarnation = UINT64_MAX;
    CHECK(hios_pm_vfs_binding_advance_incarnation(
        &table, UINT64_MAX, &next_incarnation) ==
        HIOS_PM_VFS_BINDING_GENERATION_EXHAUSTED);

    puts("HIOS_PM_VFS_SERVICE_DEATH_FENCE_PASS quiescence_required=1 server_ack_alternative=1 endpoint_revoke_required=1 page_unmap_required=1 incarnation_advance_gated=1 stale_incarnation_rejected=1");
    return 0;
}

static int test_conflicts_and_policy(void)
{
    const uint32_t rights = HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ;
    hios_pm_app_manifest_t apps[3] = {
        make_app(30u, image_a, rights, "/applications/a"),
        make_app(31u, image_b, 0u, NULL),
        make_app(32u, image_b, rights, "/applications/b")
    };
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    hios_pm_vfs_binding_table_t table;
    hios_pm_vfs_binding_handle_t first, second;
    uint64_t id_a = 0u, gen_a = 0u, id_b = 0u, gen_b = 0u;

    CHECK(hios_pm_registry_init(&registry, apps, 3u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    CHECK(hios_pm_vfs_binding_table_init(&table) == HIOS_PM_VFS_BINDING_OK);
    CHECK(construct_instance(&manager, 30u, &id_a, &gen_a) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_a, gen_a, 0xB01u,
        10u, 6u, 0u, 40u, 41u, &first) == HIOS_PM_VFS_BINDING_OK);

    CHECK(construct_instance(&manager, 31u, &id_b, &gen_b) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB02u,
        11u, 6u, 1u, 42u, 43u, &second) == HIOS_PM_VFS_BINDING_NO_VFS_AUTHORITY);

    /* A second VFS-enabled app cannot reuse an active endpoint badge. */
    CHECK(construct_instance(&manager, 32u, &id_b, &gen_b) == 0);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB01u,
        11u, 6u, 1u, 42u, 43u, &second) == HIOS_PM_VFS_BINDING_CONFLICT);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB02u,
        10u, 6u, 1u, 40u, 43u, &second) == HIOS_PM_VFS_BINDING_CONFLICT);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB02u,
        11u, 6u, 1u, 42u, 41u, &second) == HIOS_PM_VFS_BINDING_CONFLICT);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB02u,
        11u, 0u, 1u, 42u, 43u, &second) == HIOS_PM_VFS_BINDING_BAD_ARGUMENT);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB02u,
        11u, 6u, 0u, 42u, 43u, &second) == HIOS_PM_VFS_BINDING_CONFLICT);
    CHECK(hios_pm_vfs_binding_prepare(
        &table, &manager, id_b, gen_b, 0xB02u,
        11u, 6u, 1u, 42u, 43u, &second) == HIOS_PM_VFS_BINDING_OK);
    CHECK(second.slot != first.slot);
    return 0;
}

static int test_badge_derivation(void)
{
    uint64_t first = 0u, second = 0u;
    CHECK(hios_pm_vfs_binding_derive_badge(1u, 1u, &first) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(hios_pm_vfs_binding_derive_badge(2u, 1u, &second) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(first == UINT64_C(0x0000000100000001));
    CHECK(second == UINT64_C(0x0000000200000001));
    CHECK(first != second && first != 0u);
    CHECK(hios_pm_vfs_binding_derive_badge(0u, 1u, &second) ==
          HIOS_PM_VFS_BINDING_BAD_ARGUMENT);
    CHECK(hios_pm_vfs_binding_derive_badge(1u, 0u, &second) ==
          HIOS_PM_VFS_BINDING_BAD_ARGUMENT);
    CHECK(hios_pm_vfs_binding_derive_badge(
        (uint64_t)UINT32_MAX + 1u, 1u, &second) ==
        HIOS_PM_VFS_BINDING_GENERATION_EXHAUSTED);
    return 0;
}

static int test_eight_page_slot_bindings(void)
{
    const uint32_t rights =
        HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ |
        HIOS_PM_VFS_RIGHT_OPENDIR | HIOS_PM_VFS_RIGHT_READDIR;
    hios_pm_app_manifest_t app =
        make_app(80u, image_a, rights, "/applications/eight");
    app.max_instances = HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS;
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    hios_pm_vfs_binding_table_t table;
    hios_pm_vfs_binding_handle_t handles[HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS];
    uint64_t instance_ids[HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS] = {0u};
    uint64_t process_generations[HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS] = {0u};
    uint64_t badges[HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS] = {0u};

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    CHECK(hios_pm_vfs_binding_table_init(&table) == HIOS_PM_VFS_BINDING_OK);
    uint32_t free_page_slot = UINT32_MAX;
    CHECK(hios_pm_vfs_binding_find_free_page_slot(&table, &free_page_slot) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(free_page_slot == 0u);

    for (uint32_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS; ++i) {
        CHECK(hios_pm_manager_begin(&manager, app.app_id,
            &instance_ids[i], &process_generations[i]) == HIOS_PM_OK);
        CHECK(hios_pm_manager_transition(&manager, instance_ids[i],
            process_generations[i], HIOS_PM_PROCESS_RESERVED, 0) == HIOS_PM_OK);
        CHECK(hios_pm_manager_transition(&manager, instance_ids[i],
            process_generations[i], HIOS_PM_PROCESS_CONSTRUCTED, 0) == HIOS_PM_OK);
        CHECK(hios_pm_vfs_binding_derive_badge(
            instance_ids[i], process_generations[i], &badges[i]) ==
            HIOS_PM_VFS_BINDING_OK);
        CHECK(badges[i] != 0u);
        for (uint32_t prior = 0u; prior < i; ++prior)
            CHECK(badges[i] != badges[prior]);
        CHECK(hios_pm_vfs_binding_prepare(
            &table, &manager, instance_ids[i], process_generations[i],
            badges[i], 10u + i, 6u, i, 100u + i, 200u + i,
            &handles[i]) == HIOS_PM_VFS_BINDING_OK);
        if (i + 1u < HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS) {
            CHECK(hios_pm_vfs_binding_find_free_page_slot(
                &table, &free_page_slot) == HIOS_PM_VFS_BINDING_OK);
            CHECK(free_page_slot == i + 1u);
        } else {
            CHECK(hios_pm_vfs_binding_find_free_page_slot(
                &table, &free_page_slot) == HIOS_PM_VFS_BINDING_NO_CAPACITY);
        }
    }

    hios_pm_vfs_binding_record_t record;
    for (uint32_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS; ++i) {
        CHECK(hios_pm_vfs_binding_query(&table, handles[i], &record) ==
              HIOS_PM_VFS_BINDING_OK);
        CHECK(record.shared_page_index == i);
        CHECK(record.endpoint_badge == badges[i]);
        CHECK(record.instance_id == instance_ids[i]);
        CHECK(record.process_generation == process_generations[i]);
        CHECK(record.vfs_rights == rights);
        CHECK(hios_pm_vfs_binding_activate(
            &table, handles[i], 0x1000u + i, badges[i], 7u,
            rights, "/applications/eight",
            sizeof("/applications/eight") - 1u) == HIOS_PM_VFS_BINDING_OK);
    }

    for (uint32_t i = 0u; i < HIOS_PM_VFS_BINDING_MAX_PAGE_SLOTS; ++i) {
        CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, handles[i]) ==
              HIOS_PM_VFS_BINDING_OK);
        CHECK(hios_pm_vfs_binding_confirm_session_revoked(&table, handles[i]) ==
              HIOS_PM_VFS_BINDING_OK);
        CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(&table, handles[i]) ==
              HIOS_PM_VFS_BINDING_OK);
        CHECK(hios_pm_vfs_binding_confirm_page_unmapped(&table, handles[i]) ==
              HIOS_PM_VFS_BINDING_OK);
        CHECK(hios_pm_vfs_binding_release(&table, handles[i]) ==
              HIOS_PM_VFS_BINDING_OK);
    }
    CHECK(hios_pm_vfs_binding_find_free_page_slot(&table, &free_page_slot) ==
          HIOS_PM_VFS_BINDING_OK);
    CHECK(free_page_slot == 0u);
    return 0;
}


static int test_multi_client_restart_rejoin_cycles(void)
{
    const uint32_t rights =
        HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ |
        HIOS_PM_VFS_RIGHT_OPENDIR | HIOS_PM_VFS_RIGHT_READDIR;
    hios_pm_app_manifest_t app =
        make_app(90u, image_a, rights, "/applications/restart");
    app.max_instances = HIOS_PM_MAX_INSTANCES;
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    hios_pm_vfs_binding_table_t table;
    hios_pm_vfs_binding_handle_t handles[HIOS_PM_MAX_INSTANCES];
    uint64_t ids[HIOS_PM_MAX_INSTANCES] = {0u};
    uint64_t generations[HIOS_PM_MAX_INSTANCES] = {0u};
    uint64_t badges[HIOS_PM_MAX_INSTANCES] = {0u};
    uint64_t old_ids[HIOS_PM_MAX_INSTANCES] = {0u};
    uint64_t old_generations[HIOS_PM_MAX_INSTANCES] = {0u};
    hios_pm_process_record_t process;
    hios_pm_vfs_binding_record_t binding;

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    CHECK(hios_pm_vfs_binding_table_init(&table) == HIOS_PM_VFS_BINDING_OK);

    /*
     * Exercise the full eight-client bank through repeated stop/restart cycles.
     * A simulated VFS outage is represented by withholding the server's
     * REVOKE acknowledgement: endpoint/page reclamation must remain blocked
     * until that exact-session acknowledgement is supplied.
     */
    for (uint32_t cycle = 0u; cycle < 3u; ++cycle) {
        for (uint32_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
            CHECK(hios_pm_manager_begin(&manager, app.app_id,
                &ids[i], &generations[i]) == HIOS_PM_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_RESERVED, 0) == HIOS_PM_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_CONSTRUCTED, 0) == HIOS_PM_OK);
            CHECK(hios_pm_vfs_binding_derive_badge(
                ids[i], generations[i], &badges[i]) ==
                HIOS_PM_VFS_BINDING_OK);
            CHECK(hios_pm_vfs_binding_prepare(
                &table, &manager, ids[i], generations[i], badges[i],
                20u + i, 6u, i, 100u + i, 200u + i,
                &handles[i]) == HIOS_PM_VFS_BINDING_OK);
            CHECK(hios_pm_vfs_binding_activate(
                &table, handles[i], UINT64_C(0x900000) +
                    ((uint64_t)cycle << 8) + i,
                badges[i], 9u, rights, "/applications/restart",
                sizeof("/applications/restart") - 1u) ==
                HIOS_PM_VFS_BINDING_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_VFS_GRANTED, 0) == HIOS_PM_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_STARTED, 0) == HIOS_PM_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_RUNNING, 0) == HIOS_PM_OK);
            for (uint32_t prior = 0u; prior < i; ++prior) {
                CHECK(ids[i] != ids[prior]);
                CHECK(badges[i] != badges[prior]);
                CHECK(handles[i].slot != handles[prior].slot);
            }
        }

        /* All slots are occupied: the ninth instance must fail closed. */
        {
            uint64_t extra_id = 0u, extra_generation = 0u;
            CHECK(hios_pm_manager_begin(&manager, app.app_id,
                &extra_id, &extra_generation) == HIOS_PM_INSTANCE_LIMIT);
            CHECK(extra_id == 0u && extra_generation == 0u);
        }

        for (uint32_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
            CHECK(hios_pm_vfs_binding_confirm_quiesced(&table, handles[i]) ==
                HIOS_PM_VFS_BINDING_OK);

            if (cycle == 0u && i == 0u) {
                /* A dead/unresponsive VFS cannot be treated as revoked. */
                CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(
                    &table, handles[i]) == HIOS_PM_VFS_BINDING_WRONG_STATE);
                CHECK(hios_pm_vfs_binding_confirm_page_unmapped(
                    &table, handles[i]) == HIOS_PM_VFS_BINDING_WRONG_STATE);
                CHECK(hios_pm_vfs_binding_release(
                    &table, handles[i]) == HIOS_PM_VFS_BINDING_WRONG_STATE);
                CHECK(hios_pm_vfs_binding_query(
                    &table, handles[i], &binding) == HIOS_PM_VFS_BINDING_OK);
                CHECK(binding.state == HIOS_PM_VFS_BINDING_QUIESCED);
                CHECK(binding.vfs_session != 0u);
            }

            if (cycle == 0u && i == 0u) {
                /*
                 * Model the alternate crash path only after the owner has
                 * proved that the VFS TCB and its incarnation-owned backend
                 * session holders are retired. A timeout alone is not proof.
                 */
                CHECK(hios_pm_vfs_binding_confirm_service_dead(
                    &table, handles[i]) == HIOS_PM_VFS_BINDING_OK);
            } else {
                /* Normal path requires the exact server REVOKE acknowledgement. */
                CHECK(hios_pm_vfs_binding_confirm_session_revoked(
                    &table, handles[i]) == HIOS_PM_VFS_BINDING_OK);
            }
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
            CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(
                &table, handles[i]) == HIOS_PM_VFS_BINDING_OK);
            CHECK(hios_pm_vfs_binding_confirm_page_unmapped(
                &table, handles[i]) == HIOS_PM_VFS_BINDING_OK);
            CHECK(hios_pm_vfs_binding_release(
                &table, handles[i]) == HIOS_PM_VFS_BINDING_OK);
            CHECK(hios_pm_manager_transition(&manager, ids[i], generations[i],
                HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);

            CHECK(hios_pm_vfs_binding_query(
                &table, handles[i], &binding) == HIOS_PM_VFS_BINDING_STALE);
            CHECK(hios_pm_manager_query(
                &manager, ids[i], generations[i], &process) ==
                HIOS_PM_STALE_INSTANCE);
            old_ids[i] = ids[i];
            old_generations[i] = generations[i];
        }

        /* Rejoin all eight clients before tearing any of them down. */
        if (cycle + 1u < 3u) {
            hios_pm_vfs_binding_handle_t next_handles[HIOS_PM_MAX_INSTANCES];
            uint64_t next_ids[HIOS_PM_MAX_INSTANCES] = {0u};
            uint64_t next_generations[HIOS_PM_MAX_INSTANCES] = {0u};
            uint64_t next_badges[HIOS_PM_MAX_INSTANCES] = {0u};

            for (uint32_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
                CHECK(hios_pm_manager_begin(&manager, app.app_id,
                    &next_ids[i], &next_generations[i]) == HIOS_PM_OK);
                CHECK(next_ids[i] != old_ids[i]);
                CHECK(next_generations[i] > old_generations[i]);
                CHECK(hios_pm_manager_transition(&manager, next_ids[i],
                    next_generations[i], HIOS_PM_PROCESS_RESERVED, 0) == HIOS_PM_OK);
                CHECK(hios_pm_manager_transition(&manager, next_ids[i],
                    next_generations[i], HIOS_PM_PROCESS_CONSTRUCTED, 0) == HIOS_PM_OK);
                CHECK(hios_pm_vfs_binding_derive_badge(
                    next_ids[i], next_generations[i], &next_badges[i]) ==
                    HIOS_PM_VFS_BINDING_OK);
                CHECK(next_badges[i] != badges[i]);
                CHECK(hios_pm_vfs_binding_prepare(
                    &table, &manager, next_ids[i], next_generations[i],
                    next_badges[i], 20u + i, 6u, i, 100u + i, 200u + i,
                    &next_handles[i]) == HIOS_PM_VFS_BINDING_OK);
                CHECK(next_handles[i].slot == handles[i].slot);
                CHECK(next_handles[i].generation > handles[i].generation);
                CHECK(hios_pm_vfs_binding_query(
                    &table, handles[i], &binding) == HIOS_PM_VFS_BINDING_STALE);
            }

            /* All replacement instances coexist before their rollback. */
            for (uint32_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
                CHECK(hios_pm_vfs_binding_confirm_quiesced(
                    &table, next_handles[i]) == HIOS_PM_VFS_BINDING_OK);
                CHECK(hios_pm_vfs_binding_confirm_session_revoked(
                    &table, next_handles[i]) == HIOS_PM_VFS_BINDING_OK);
                CHECK(hios_pm_vfs_binding_confirm_endpoint_revoked(
                    &table, next_handles[i]) == HIOS_PM_VFS_BINDING_OK);
                CHECK(hios_pm_vfs_binding_confirm_page_unmapped(
                    &table, next_handles[i]) == HIOS_PM_VFS_BINDING_OK);
                CHECK(hios_pm_vfs_binding_release(
                    &table, next_handles[i]) == HIOS_PM_VFS_BINDING_OK);
                CHECK(hios_pm_manager_transition(&manager, next_ids[i],
                    next_generations[i], HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
                CHECK(hios_pm_manager_transition(&manager, next_ids[i],
                    next_generations[i], HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
                CHECK(hios_pm_manager_transition(&manager, next_ids[i],
                    next_generations[i], HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
                CHECK(hios_pm_manager_transition(&manager, next_ids[i],
                    next_generations[i], HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);
            }
        }
    }

    puts("HIOS_PM_MULTI_CLIENT_RESTART_REJOIN_PASS clients=8 cycles=3 stale_generation=1 vfs_ack_gated_cleanup=1 service_death_path=1");
    return 0;
}


int main(void)
{
    CHECK(test_badge_derivation() == 0);
    CHECK(test_eight_page_slot_bindings() == 0);
    CHECK(test_multi_client_restart_rejoin_cycles() == 0);
    CHECK(test_service_death_fence() == 0);
    CHECK(test_ordered_binding_lifecycle() == 0);
    CHECK(test_prepare_failure_cleanup() == 0);
    CHECK(test_conflicts_and_policy() == 0);
    printf("HIOS_PM_VFS_BINDING_TEST_PASS checks=%u max_bindings=%u metadata_separated=1 ordered_revoke=1 service_death_fence=1\n",
           checks, HIOS_PM_VFS_BINDING_MAX_INSTANCES);
    return 0;
}
