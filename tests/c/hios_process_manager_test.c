/* Host tests for the trusted static app catalog and process metadata ledger. SPDX-License-Identifier: MIT. */
#include "hios_process_manager.h"
#include "hios_sha256.h"

#include <pthread.h>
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

_Alignas(uint64_t) static uint8_t image_a[] = {
    0x7fu, 'E', 'L', 'F', 1u, 2u, 3u, 4u
};
static const uint8_t image_b[] = {0x7fu, 'E', 'L', 'F', 5u, 6u, 7u, 8u};

static hios_pm_app_manifest_t make_app(
    uint32_t id, const uint8_t *image, const char *label,
    uint32_t flags, uint32_t max_instances, uint32_t rights,
    const char *mount_scope)
{
    hios_pm_app_manifest_t app;
    memset(&app, 0, sizeof(app));
    app.app_id = id;
    app.source_component_id = 1000u + id;
    app.flags = flags;
    app.max_instances = max_instances;
    app.image_bytes = image;
    app.image_size = image == image_a ? sizeof(image_a) : sizeof(image_b);
    if (hios_sha256_digest(image, app.image_size, app.image_sha256) != 0)
        memset(app.image_sha256, 0, sizeof(app.image_sha256));
    (void)snprintf(app.label, sizeof(app.label), "%s", label);
    if (mount_scope != NULL)
        (void)snprintf(app.mount_scope, sizeof(app.mount_scope), "%s", mount_scope);
    app.vfs_rights = rights;
    app.resource_quota[HIOS_RESOURCE_TCB] = 1u;
    app.resource_quota[HIOS_RESOURCE_CSPACE_SLOTS] = 16u;
    app.resource_quota[HIOS_RESOURCE_FRAMES] = 4u;
    app.resource_quota[HIOS_RESOURCE_UNTYPED_BYTES] = 65536u;
    app.resource_quota[HIOS_RESOURCE_PAGE_TABLES] = 4u;
    app.resource_quota[HIOS_RESOURCE_ENDPOINTS] = rights != 0u ? 1u : 0u;
    app.resource_quota[HIOS_RESOURCE_NOTIFICATIONS] = 0u;
    return app;
}

static int test_catalog_validation(void)
{
    hios_pm_registry_t registry;
    hios_pm_app_manifest_t apps[2] = {
        make_app(10u, image_a, "FileManager", HIOS_PM_APP_ENABLED,
                 2u, HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ,
                 "/apps/file-manager"),
        make_app(11u, image_b,  "Diagnostic", 0u,
                 1u, 0u, NULL)
    };

    CHECK(hios_pm_registry_init(NULL, apps, 2u) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_registry_init(&registry, NULL, 2u) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_registry_init(&registry, apps, 0u) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_registry_init(&registry, apps,
          HIOS_PM_MAX_APPLICATIONS + 1u) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_OK);
    CHECK(registry.sealed == 1u);
    CHECK(registry.application_count == 2u);
    CHECK(hios_pm_registry_find(&registry, 10u) != NULL);
    CHECK(hios_pm_registry_find(&registry, 11u) != NULL);
    CHECK(hios_pm_registry_find(&registry, 99u) == NULL);
    CHECK(hios_pm_registry_find(&registry, 0u) == NULL);

    apps[1].app_id = apps[0].app_id;
    CHECK(hios_pm_registry_init(&registry, apps, 2u) ==
          HIOS_PM_DUPLICATE_APP_ID);
    apps[1].app_id = 11u;

    uint8_t valid_digest[HIOS_PM_IMAGE_SHA256_BYTES];
    memcpy(valid_digest, apps[0].image_sha256, sizeof(valid_digest));
    memset(apps[0].image_sha256, 0, sizeof(apps[0].image_sha256));
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    memcpy(apps[0].image_sha256, valid_digest, sizeof(valid_digest));
    apps[0].image_sha256[0] ^= 0x80u;
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    memcpy(apps[0].image_sha256, valid_digest, sizeof(valid_digest));

    (void)snprintf(apps[0].mount_scope, sizeof(apps[0].mount_scope),
                   "/apps/../outside");
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    (void)snprintf(apps[0].mount_scope, sizeof(apps[0].mount_scope),
                   "/apps/file-manager");

    (void)snprintf(apps[0].mount_scope, sizeof(apps[0].mount_scope),
                   "/apps//nested");
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    (void)snprintf(apps[0].mount_scope, sizeof(apps[0].mount_scope),
                   "/apps/file-manager");

    apps[0].vfs_rights |= (1u << 30);
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    apps[0].vfs_rights &= HIOS_PM_VFS_RIGHT_MASK;

    apps[0].resource_quota[HIOS_RESOURCE_TCB] = 2u;
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    apps[0].resource_quota[HIOS_RESOURCE_TCB] = 1u;

    apps[0].max_instances = 2u;
    apps[0].flags |= HIOS_PM_APP_SINGLE_INSTANCE;
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    apps[0].flags &= ~HIOS_PM_APP_SINGLE_INSTANCE;

    apps[0].label[0] = 'X';
    memset(apps[0].label, 'X', sizeof(apps[0].label));
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    (void)snprintf(apps[0].label, sizeof(apps[0].label), "FileManager");

    apps[0].image_bytes = NULL;
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_BAD_CATALOG);
    apps[0].image_bytes = image_a;

    CHECK(hios_pm_registry_init(
              &registry, (const hios_pm_app_manifest_t *)(const void *)&registry,
              1u) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_OK);
    CHECK(hios_pm_registry_find(&registry, 10u)->app_id == 10u);

    puts("HIOS_PM_CATALOG_TEST_PASS sealed=1 duplicate=1 disabled=1 provenance=1 scope=1 quota=1 overlap=1");
    return 0;
}

static int test_process_lifecycle(void)
{
    hios_pm_registry_t registry;
    hios_pm_app_manifest_t apps[2] = {
        make_app(20u, image_a, "Editor", HIOS_PM_APP_ENABLED,
                 2u, HIOS_PM_VFS_RIGHTS_BASE | HIOS_PM_VFS_RIGHT_READ,
                 "/apps/editor"),
        make_app(21u, image_b, "Disabled", 0u,
                 1u, 0u, NULL)
    };
    hios_pm_manager_t manager;
    hios_pm_process_record_t record;
    uint64_t id1 = 0u, generation1 = 0u;
    uint64_t id2 = 0u, generation2 = 0u;
    uint64_t id3 = 0u, generation3 = 0u;

    CHECK(hios_pm_registry_init(&registry, apps, 2u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(NULL, &registry) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_init(&manager, NULL) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    const uint32_t original_rights = HIOS_PM_VFS_RIGHTS_BASE |
                                     HIOS_PM_VFS_RIGHT_READ;
    registry.applications[0].vfs_rights = 0u;
    registry.applications[0].resource_quota[HIOS_RESOURCE_TCB] = 0u;
    CHECK(hios_pm_registry_find(&registry, 20u)->vfs_rights == 0u);
    const hios_pm_app_manifest_t *manager_app =
        hios_pm_manager_find_app(&manager, 20u);
    CHECK(manager_app != NULL);
    CHECK(manager_app->vfs_rights == original_rights);
    CHECK(manager_app->resource_quota[HIOS_RESOURCE_TCB] == 1u);
    CHECK(strcmp(manager_app->mount_scope, "/apps/editor") == 0);
    CHECK(hios_pm_manager_begin(&manager, 20u,
          (uint64_t *)(void *)image_a, &generation1) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_begin(&manager, 99u, &id1, &generation1) ==
          HIOS_PM_APP_NOT_FOUND);
    CHECK(hios_pm_manager_begin(&manager, 20u, NULL, &generation1) ==
          HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_begin(&manager, 20u, &id1, &id1) ==
          HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_begin(&manager, 20u,
          (uint64_t *)(void *)&manager, &generation1) ==
          HIOS_PM_BAD_ARGUMENT);

    /* Both configured editor instances may be reserved, the third may not. */
    CHECK(hios_pm_manager_begin(&manager, 20u, &id1, &generation1) == HIOS_PM_OK);
    CHECK(hios_pm_manager_begin(&manager, 20u, &id2, &generation2) == HIOS_PM_OK);
    CHECK(id1 != id2 && generation1 == 1u && generation2 == 1u);

    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_TCB, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_TCB, 1u) == HIOS_PM_RESOURCE_QUOTA_EXCEEDED);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_KIND_COUNT, 1u) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_TCB, 2u) == HIOS_PM_RESOURCE_UNDERFLOW);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_CSPACE_SLOTS, 16u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_FRAMES, 4u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_UNTYPED_BYTES, 65536u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_PAGE_TABLES, 4u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_reserve_resource(&manager, id1, generation1,
          HIOS_RESOURCE_ENDPOINTS, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_begin(&manager, 20u, &id3, &generation3) ==
          HIOS_PM_INSTANCE_LIMIT);
    CHECK(hios_pm_manager_query(&manager, id1, generation1, &record) == HIOS_PM_OK);
    CHECK(hios_pm_manager_query(&manager, id1, generation1,
          (hios_pm_process_record_t *)(void *)image_a) == HIOS_PM_BAD_ARGUMENT);
    CHECK(record.state == HIOS_PM_PROCESS_VALIDATED);
    CHECK(record.app_id == 20u && record.manifest_index == 0u);
    CHECK(hios_pm_manager_query(&manager, id1, generation1,
          (hios_pm_process_record_t *)(void *)&manager) == HIOS_PM_BAD_ARGUMENT);

    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_STARTED, 0) == HIOS_PM_ILLEGAL_TRANSITION);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_RESERVED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_CONSTRUCTED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_STARTED, 0) == HIOS_PM_ILLEGAL_TRANSITION);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_VFS_GRANTED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_VFS_GRANTED, 0) == HIOS_PM_ILLEGAL_TRANSITION);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_STARTED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_RUNNING, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_FAULTED, 0) == HIOS_PM_BAD_ARGUMENT);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_FAULTED, -13) == HIOS_PM_OK);
    CHECK(hios_pm_manager_query(&manager, id1, generation1, &record) == HIOS_PM_OK);
    CHECK(record.state == HIOS_PM_PROCESS_FAULTED && record.failure_reason == -13);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_ILLEGAL_TRANSITION);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_RESOURCES_STILL_RESERVED);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_TCB, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_CSPACE_SLOTS, 16u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_FRAMES, 4u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_UNTYPED_BYTES, 65536u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_PAGE_TABLES, 4u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_release_resource(&manager, id1, generation1,
          HIOS_RESOURCE_ENDPOINTS, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_query(&manager, id1, generation1, &record) ==
          HIOS_PM_STALE_INSTANCE);
    CHECK(hios_pm_manager_transition(&manager, id1, generation1,
          HIOS_PM_PROCESS_RUNNING, 0) == HIOS_PM_STALE_INSTANCE);

    /* Reuse is permitted only after RECLAIMED and advances the slot generation. */
    CHECK(hios_pm_manager_begin(&manager, 20u, &id3, &generation3) == HIOS_PM_OK);
    CHECK(id3 != id1 && generation3 == generation1 + 1u);
    CHECK(hios_pm_manager_query(&manager, id1, generation1, &record) ==
          HIOS_PM_STALE_INSTANCE);
    CHECK(hios_pm_manager_begin(&manager, 21u, &id1, &generation1) ==
          HIOS_PM_APP_DISABLED);
    return 0;
}


static int test_image_digest_rechecked_before_launch(void)
{
    uint8_t image[] = {0x7fu, 'E', 'L', 'F', 0x02u, 0x01u, 0x01u, 0x00u};
    hios_pm_app_manifest_t app = make_app(
        80u, image, "DigestProbe", HIOS_PM_APP_ENABLED, 1u, 0u, NULL);
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    uint64_t instance_id = 0u, generation = 0u;

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    image[0] ^= 0x01u;
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_BAD_CATALOG);
    image[0] ^= 0x01u;
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);

    image[7] ^= 0x01u;
    CHECK(hios_pm_manager_begin(&manager, 80u, &instance_id, &generation) ==
          HIOS_PM_BAD_CATALOG);
    CHECK(instance_id == 0u && generation == 0u);
    image[7] ^= 0x01u;
    CHECK(hios_pm_manager_begin(&manager, 80u, &instance_id, &generation) ==
          HIOS_PM_OK);
    return 0;
}


static int test_no_vfs_and_capacity(void)
{
    hios_pm_registry_t registry;
    hios_pm_app_manifest_t apps[HIOS_PM_MAX_APPLICATIONS];
    hios_pm_manager_t manager;
    uint64_t id[HIOS_PM_MAX_INSTANCES] = {0u};
    uint64_t generation[HIOS_PM_MAX_INSTANCES] = {0u};

    for (uint32_t i = 0u; i < HIOS_PM_MAX_APPLICATIONS; ++i) {
        apps[i] = make_app(100u + i, image_a, "Worker",
                           HIOS_PM_APP_ENABLED, HIOS_PM_MAX_INSTANCES, 0u, NULL);
    }
    CHECK(hios_pm_registry_init(&registry, apps, HIOS_PM_MAX_APPLICATIONS) ==
          HIOS_PM_OK);
    CHECK(hios_pm_registry_init(&registry, apps, HIOS_PM_MAX_APPLICATIONS) ==
          HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);

    /* Fill the global table with one instance from each distinct app. */
    for (size_t i = 0u; i < HIOS_PM_MAX_INSTANCES; ++i) {
        CHECK(hios_pm_manager_begin(&manager, 100u + (uint32_t)i,
              &id[i], &generation[i]) == HIOS_PM_OK);
    }
    {
        uint64_t extra_id = 0u, extra_generation = 0u;
        CHECK(hios_pm_manager_begin(&manager, 100u, &extra_id,
              &extra_generation) == HIOS_PM_INSTANCE_TABLE_FULL);
    }

    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_RESERVED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_CONSTRUCTED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_VFS_GRANTED, 0) == HIOS_PM_VFS_GRANT_NOT_ALLOWED);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_STARTED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
    CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
          HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);

    CHECK(hios_pm_manager_begin(&manager, 100u, &id[0], &generation[0]) ==
          HIOS_PM_OK);
    CHECK(generation[0] == 2u);

    /* Generation exhaustion is checked before consuming an ID or output. */
    {
        hios_pm_manager_t exhausted_generation;
        CHECK(hios_pm_manager_init(&exhausted_generation, &registry) == HIOS_PM_OK);
        exhausted_generation.slot_generation[0] = UINT64_MAX;
        uint64_t extra_id = 55u, extra_generation = 66u;
        CHECK(hios_pm_manager_begin(&exhausted_generation, 101u,
              &extra_id, &extra_generation) == HIOS_PM_GENERATION_EXHAUSTED);
        CHECK(extra_id == 55u && extra_generation == 66u);
    }
    manager.next_instance_id = 0u;
    {
        hios_pm_process_record_t existing;
        uint64_t extra_id = 77u, extra_generation = 88u;
        CHECK(hios_pm_manager_begin(&manager, 100u, &extra_id,
              &extra_generation) == HIOS_PM_ID_EXHAUSTED);
        CHECK(extra_id == 77u && extra_generation == 88u);
        CHECK(hios_pm_manager_query(&manager, id[0], generation[0],
              &existing) == HIOS_PM_OK);
        CHECK(existing.state == HIOS_PM_PROCESS_VALIDATED);
        CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
              HIOS_PM_PROCESS_STOPPING, 0) == HIOS_PM_OK);
        CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
              HIOS_PM_PROCESS_QUIESCED, 0) == HIOS_PM_OK);
        CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
              HIOS_PM_PROCESS_REVOKED, 0) == HIOS_PM_OK);
        CHECK(hios_pm_manager_transition(&manager, id[0], generation[0],
              HIOS_PM_PROCESS_RECLAIMED, 0) == HIOS_PM_OK);
    }
    return 0;
}



static int test_sha256_vectors(void)
{
    static const uint8_t abc[] = {'a', 'b', 'c'};
    static const uint8_t long_message[] =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    static const uint8_t expected_abc[HIOS_SHA256_DIGEST_BYTES] = {
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,
        0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,
        0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad
    };
    static const uint8_t expected_long[HIOS_SHA256_DIGEST_BYTES] = {
        0x24,0x8d,0x6a,0x61,0xd2,0x06,0x38,0xb8,
        0xe5,0xc0,0x26,0x93,0x0c,0x3e,0x60,0x39,
        0xa3,0x3c,0xe4,0x59,0x64,0xff,0x21,0x67,
        0xf6,0xec,0xed,0xd4,0x19,0xdb,0x06,0xc1
    };
    static const uint8_t multi_block_message[] =
        "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
        "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";
    static const uint8_t expected_multi_block[HIOS_SHA256_DIGEST_BYTES] = {
        0xcf,0x5b,0x16,0xa7,0x78,0xaf,0x83,0x80,
        0x03,0x6c,0xe5,0x9e,0x7b,0x04,0x92,0x37,
        0x0b,0x24,0x9b,0x11,0xe8,0xf0,0x7a,0x51,
        0xaf,0xac,0x45,0x03,0x7a,0xfe,0xe9,0xd1
    };
    static const uint8_t expected_empty[HIOS_SHA256_DIGEST_BYTES] = {
        0xe3,0xb0,0xc4,0x42,0x98,0xfc,0x1c,0x14,
        0x9a,0xfb,0xf4,0xc8,0x99,0x6f,0xb9,0x24,
        0x27,0xae,0x41,0xe4,0x64,0x9b,0x93,0x4c,
        0xa4,0x95,0x99,0x1b,0x78,0x52,0xb8,0x55
    };
    uint8_t actual[HIOS_SHA256_DIGEST_BYTES];
    CHECK(hios_sha256_digest(abc, sizeof(abc), actual) == 0);
    CHECK(memcmp(actual, expected_abc, sizeof(actual)) == 0);
    CHECK(hios_sha256_digest(long_message, sizeof(long_message) - 1u,
                             actual) == 0);
    CHECK(memcmp(actual, expected_long, sizeof(actual)) == 0);
    CHECK(hios_sha256_digest(multi_block_message,
                             sizeof(multi_block_message) - 1u,
                             actual) == 0);
    CHECK(memcmp(actual, expected_multi_block, sizeof(actual)) == 0);
    CHECK(hios_sha256_digest(NULL, 0u, actual) == 0);
    CHECK(memcmp(actual, expected_empty, sizeof(actual)) == 0);
    CHECK(hios_sha256_digest(NULL, 1u, actual) != 0);
    CHECK(hios_sha256_digest(abc, sizeof(abc), NULL) != 0);
    return 0;
}


#define PM_CONCURRENT_CALLERS 8u

typedef struct {
    hios_pm_manager_t *manager;
    volatile unsigned *ready_count;
    volatile unsigned *start_flag;
    hios_pm_status_t status;
    uint64_t instance_id;
    uint64_t generation;
} pm_concurrent_begin_t;

static void *pm_concurrent_begin_worker(void *opaque)
{
    pm_concurrent_begin_t *argument = (pm_concurrent_begin_t *)opaque;
    (void)__atomic_add_fetch(argument->ready_count, 1u, __ATOMIC_RELEASE);
    while (__atomic_load_n(argument->start_flag, __ATOMIC_ACQUIRE) == 0u) {
        /* Test barrier: release every worker at the same point. */
    }
    argument->status = hios_pm_manager_begin(
        argument->manager, 70u, &argument->instance_id,
        &argument->generation);
    return NULL;
}

static int test_concurrent_manager_begin(void)
{
    hios_pm_registry_t registry;
    hios_pm_app_manifest_t app = make_app(
        70u, image_a, "Concurrent", HIOS_PM_APP_ENABLED,
        PM_CONCURRENT_CALLERS, 0u, NULL);
    hios_pm_manager_t manager;
    pthread_t threads[PM_CONCURRENT_CALLERS];
    pm_concurrent_begin_t arguments[PM_CONCURRENT_CALLERS];
    volatile unsigned ready_count = 0u;
    volatile unsigned start_flag = 0u;

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    memset(arguments, 0, sizeof(arguments));
    for (size_t i = 0u; i < PM_CONCURRENT_CALLERS; ++i) {
        arguments[i].manager = &manager;
        arguments[i].ready_count = &ready_count;
        arguments[i].start_flag = &start_flag;
        CHECK(pthread_create(&threads[i], NULL,
              pm_concurrent_begin_worker, &arguments[i]) == 0);
    }
    while (__atomic_load_n(&ready_count, __ATOMIC_ACQUIRE) !=
           PM_CONCURRENT_CALLERS) {
        /* Wait until all callers are ready before releasing the barrier. */
    }
    __atomic_store_n(&start_flag, 1u, __ATOMIC_RELEASE);
    for (size_t i = 0u; i < PM_CONCURRENT_CALLERS; ++i)
        CHECK(pthread_join(threads[i], NULL) == 0);

    for (size_t i = 0u; i < PM_CONCURRENT_CALLERS; ++i) {
        CHECK(arguments[i].status == HIOS_PM_OK);
        CHECK(arguments[i].instance_id != 0u);
        CHECK(arguments[i].generation == 1u);
        for (size_t j = 0u; j < i; ++j)
            CHECK(arguments[i].instance_id != arguments[j].instance_id);
    }
    return 0;
}



#define PM_RESOURCE_WORKERS 8u
#define PM_RESOURCE_ITERATIONS 2000u

typedef struct {
    hios_pm_manager_t *manager;
    uint64_t instance_id;
    uint64_t generation;
    volatile unsigned *ready_count;
    volatile unsigned *start_flag;
    volatile unsigned *failure_flag;
} pm_resource_worker_t;

static void *pm_concurrent_resource_worker(void *opaque)
{
    pm_resource_worker_t *argument = (pm_resource_worker_t *)opaque;
    (void)__atomic_add_fetch(argument->ready_count, 1u, __ATOMIC_RELEASE);
    while (__atomic_load_n(argument->start_flag, __ATOMIC_ACQUIRE) == 0u) {
        /* Release all workers together to maximize lock contention. */
    }

    for (unsigned i = 0u; i < PM_RESOURCE_ITERATIONS; ++i) {
        if (hios_pm_manager_reserve_resource(
                argument->manager, argument->instance_id,
                argument->generation, HIOS_RESOURCE_CSPACE_SLOTS, 1u) !=
            HIOS_PM_OK) {
            __atomic_store_n(argument->failure_flag, 1u, __ATOMIC_RELEASE);
            return NULL;
        }
        if (hios_pm_manager_release_resource(
                argument->manager, argument->instance_id,
                argument->generation, HIOS_RESOURCE_CSPACE_SLOTS, 1u) !=
            HIOS_PM_OK) {
            __atomic_store_n(argument->failure_flag, 1u, __ATOMIC_RELEASE);
            return NULL;
        }
    }
    return NULL;
}

static int test_concurrent_resource_accounting(void)
{
    hios_pm_app_manifest_t app = make_app(
        71u, image_a, "ConcurrentResources", HIOS_PM_APP_ENABLED,
        1u, 0u, NULL);
    hios_pm_registry_t registry;
    hios_pm_manager_t manager;
    pthread_t threads[PM_RESOURCE_WORKERS];
    pm_resource_worker_t arguments[PM_RESOURCE_WORKERS];
    volatile unsigned ready_count = 0u;
    volatile unsigned start_flag = 0u;
    volatile unsigned failure_flag = 0u;
    uint64_t instance_id = 0u, generation = 0u;
    hios_pm_process_record_t record;

    CHECK(hios_pm_registry_init(&registry, &app, 1u) == HIOS_PM_OK);
    CHECK(hios_pm_manager_init(&manager, &registry) == HIOS_PM_OK);
    CHECK(hios_pm_manager_begin(
        &manager, app.app_id, &instance_id, &generation) == HIOS_PM_OK);

    memset(arguments, 0, sizeof(arguments));
    for (size_t i = 0u; i < PM_RESOURCE_WORKERS; ++i) {
        arguments[i].manager = &manager;
        arguments[i].instance_id = instance_id;
        arguments[i].generation = generation;
        arguments[i].ready_count = &ready_count;
        arguments[i].start_flag = &start_flag;
        arguments[i].failure_flag = &failure_flag;
        CHECK(pthread_create(&threads[i], NULL,
            pm_concurrent_resource_worker, &arguments[i]) == 0);
    }
    while (__atomic_load_n(&ready_count, __ATOMIC_ACQUIRE) !=
           PM_RESOURCE_WORKERS) {
        /* Wait for every worker before releasing the start barrier. */
    }
    __atomic_store_n(&start_flag, 1u, __ATOMIC_RELEASE);
    for (size_t i = 0u; i < PM_RESOURCE_WORKERS; ++i)
        CHECK(pthread_join(threads[i], NULL) == 0);

    CHECK(__atomic_load_n(&failure_flag, __ATOMIC_ACQUIRE) == 0u);
    CHECK(hios_pm_manager_query(
        &manager, instance_id, generation, &record) == HIOS_PM_OK);
    CHECK(record.resource_used[HIOS_RESOURCE_CSPACE_SLOTS] == 0u);
    printf("HIOS_PM_CONCURRENT_RESOURCE_ACCOUNTING_PASS workers=%u iterations=%u shared_record=1 quota_preserved=1 final_used=0\n",
           PM_RESOURCE_WORKERS, PM_RESOURCE_ITERATIONS);
    return 0;
}


int main(void)
{
    CHECK(test_sha256_vectors() == 0);
    CHECK(test_catalog_validation() == 0);
    CHECK(test_process_lifecycle() == 0);
    CHECK(test_image_digest_rechecked_before_launch() == 0);
    CHECK(test_no_vfs_and_capacity() == 0);
    CHECK(test_concurrent_manager_begin() == 0);
    CHECK(test_concurrent_resource_accounting() == 0);
    CHECK(strcmp(hios_pm_status_string(HIOS_PM_OK), "ok") == 0);
    CHECK(strcmp(hios_pm_status_string(HIOS_PM_STALE_INSTANCE),
                 "stale_instance") == 0);
    CHECK(strcmp(hios_pm_status_string(HIOS_PM_RESOURCE_QUOTA_EXCEEDED),
                 "resource_quota_exceeded") == 0);
    printf("HIOS_PROCESS_MANAGER_TEST_PASS checks=%u apps=%u instances=%u metadata_only=1 registry_snapshot=1 sha256_verified=1\n",
           checks, HIOS_PM_MAX_APPLICATIONS, HIOS_PM_MAX_INSTANCES);
    return 0;
}
