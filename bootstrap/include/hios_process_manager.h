/* Trusted static native-app catalog and bounded process-instance ledger. SPDX-License-Identifier: MIT. */
#ifndef HIOS_PROCESS_MANAGER_H
#define HIOS_PROCESS_MANAGER_H

#include <stddef.h>
#include <stdint.h>

#include "hios_resource_accounting.h"

#define HIOS_PM_MAX_APPLICATIONS 8u
#define HIOS_PM_MAX_INSTANCES 8u
#define HIOS_PM_APPLICATION_LABEL_BYTES 32u
#define HIOS_PM_MOUNT_SCOPE_BYTES 64u
#define HIOS_PM_IMAGE_SHA256_BYTES 32u

#define HIOS_PM_APP_ENABLED          (1u << 0)
#define HIOS_PM_APP_SINGLE_INSTANCE  (1u << 1)
#define HIOS_PM_APP_FLAGS_MASK       (HIOS_PM_APP_ENABLED | HIOS_PM_APP_SINGLE_INSTANCE)

/* Keep manifest rights bit-for-bit aligned with services/vfs/include/hios_vfs_rpc.h. */
#define HIOS_PM_VFS_RIGHT_STAT       (1u << 0)
#define HIOS_PM_VFS_RIGHT_OPEN       (1u << 1)
#define HIOS_PM_VFS_RIGHT_READ       (1u << 2)
#define HIOS_PM_VFS_RIGHT_CLOSE      (1u << 3)
#define HIOS_PM_VFS_RIGHT_OPENDIR    (1u << 4)
#define HIOS_PM_VFS_RIGHT_READDIR    (1u << 5)
#define HIOS_PM_VFS_RIGHT_CLOSEDIR   (1u << 6)
#define HIOS_PM_VFS_RIGHT_CREATE     (1u << 7)
#define HIOS_PM_VFS_RIGHT_MKDIR      (1u << 8)
#define HIOS_PM_VFS_RIGHT_WRITE      (1u << 9)
#define HIOS_PM_VFS_RIGHT_APPEND     (1u << 10)
#define HIOS_PM_VFS_RIGHT_TRUNCATE   (1u << 11)
#define HIOS_PM_VFS_RIGHT_RENAME     (1u << 12)
#define HIOS_PM_VFS_RIGHT_UNLINK     (1u << 13)
#define HIOS_PM_VFS_RIGHT_RMDIR      (1u << 14)
#define HIOS_PM_VFS_RIGHT_SYNC       (1u << 15)
#define HIOS_PM_VFS_RIGHT_MASK       ((1u << 16) - 1u)
#define HIOS_PM_VFS_RIGHTS_BASE      (HIOS_PM_VFS_RIGHT_STAT | HIOS_PM_VFS_RIGHT_OPEN | HIOS_PM_VFS_RIGHT_CLOSE)

typedef enum {
    HIOS_PM_OK = 0,
    HIOS_PM_BAD_ARGUMENT,
    HIOS_PM_BAD_CATALOG,
    HIOS_PM_CATALOG_NOT_SEALED,
    HIOS_PM_DUPLICATE_APP_ID,
    HIOS_PM_CATALOG_FULL,
    HIOS_PM_APP_NOT_FOUND,
    HIOS_PM_APP_DISABLED,
    HIOS_PM_INSTANCE_LIMIT,
    HIOS_PM_INSTANCE_TABLE_FULL,
    HIOS_PM_ID_EXHAUSTED,
    HIOS_PM_GENERATION_EXHAUSTED,
    HIOS_PM_STALE_INSTANCE,
    HIOS_PM_ILLEGAL_TRANSITION,
    HIOS_PM_VFS_GRANT_NOT_ALLOWED,
    HIOS_PM_RESOURCE_QUOTA_EXCEEDED,
    HIOS_PM_RESOURCE_UNDERFLOW,
    HIOS_PM_RESOURCES_STILL_RESERVED
} hios_pm_status_t;

typedef struct {
    uint32_t app_id;
    uint32_t source_component_id;
    uint32_t flags;
    uint32_t max_instances;
    const uint8_t *image_bytes;
    size_t image_size;
    uint8_t image_sha256[HIOS_PM_IMAGE_SHA256_BYTES];
    char label[HIOS_PM_APPLICATION_LABEL_BYTES];
    char mount_scope[HIOS_PM_MOUNT_SCOPE_BYTES];
    uint32_t vfs_rights;
    hios_resource_word_t resource_quota[HIOS_RESOURCE_KIND_COUNT];
} hios_pm_app_manifest_t;

typedef struct {
    hios_pm_app_manifest_t applications[HIOS_PM_MAX_APPLICATIONS];
    size_t application_count;
    uint8_t sealed;
    uint8_t reserved[7];
} hios_pm_registry_t;

typedef enum {
    HIOS_PM_PROCESS_EMPTY = 0,
    HIOS_PM_PROCESS_VALIDATED,
    HIOS_PM_PROCESS_RESERVED,
    HIOS_PM_PROCESS_CONSTRUCTED,
    HIOS_PM_PROCESS_VFS_GRANTED,
    HIOS_PM_PROCESS_STARTED,
    HIOS_PM_PROCESS_RUNNING,
    HIOS_PM_PROCESS_FAULTED,
    HIOS_PM_PROCESS_STOPPING,
    HIOS_PM_PROCESS_QUIESCED,
    HIOS_PM_PROCESS_REVOKED,
    HIOS_PM_PROCESS_RECLAIMED
} hios_pm_process_state_t;

/*
 * Metadata-only instance record. It deliberately contains no CSpace slot,
 * capability pointer, endpoint badge, virtual address or kernel object handle.
 */
typedef struct {
    uint64_t instance_id;
    uint64_t generation;
    uint32_t app_id;
    uint32_t manifest_index;
    hios_pm_process_state_t state;
    int32_t failure_reason;
    hios_resource_word_t resource_used[HIOS_RESOURCE_KIND_COUNT];
} hios_pm_process_record_t;

typedef struct {
    hios_pm_app_manifest_t applications[HIOS_PM_MAX_APPLICATIONS];
    size_t application_count;
    hios_pm_process_record_t instances[HIOS_PM_MAX_INSTANCES];
    uint64_t slot_generation[HIOS_PM_MAX_INSTANCES];
    uint64_t next_instance_id;
    uint8_t initialized;
    volatile uint8_t access_lock;
    uint8_t reserved[6];
} hios_pm_manager_t;

/*
 * Build a sealed catalog from a compile-time trusted manifest array.
 * This API is not a runtime package/path loader. The caller must provide
 * image bytes and their SHA-256 digest; registry/manager initialization
 * independently recompute SHA-256 when accepting a manifest snapshot.
 */
hios_pm_status_t hios_pm_registry_init(
    hios_pm_registry_t *registry,
    const hios_pm_app_manifest_t *compiled_catalog,
    size_t application_count);

const hios_pm_app_manifest_t *hios_pm_registry_find(
    const hios_pm_registry_t *registry, uint32_t app_id);

/* Initialization requires exclusive ownership; all later manager operations serialize internally. */
hios_pm_status_t hios_pm_manager_init(
    hios_pm_manager_t *manager,
    const hios_pm_registry_t *sealed_registry);

const hios_pm_app_manifest_t *hios_pm_manager_find_app(
    const hios_pm_manager_t *manager, uint32_t app_id);

/* Reserves one metadata slot and enters VALIDATED; creates no kernel objects. */
hios_pm_status_t hios_pm_manager_begin(
    hios_pm_manager_t *manager,
    uint32_t app_id,
    uint64_t *instance_id_out,
    uint64_t *generation_out);

/* Strict, generation-checked lifecycle transition. */
/* Reserve/release bounded numeric quota; no kernel capabilities are stored. */
hios_pm_status_t hios_pm_manager_reserve_resource(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    size_t resource_kind,
    hios_resource_word_t amount);

hios_pm_status_t hios_pm_manager_release_resource(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    size_t resource_kind,
    hios_resource_word_t amount);

hios_pm_status_t hios_pm_manager_transition(
    hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    hios_pm_process_state_t next_state,
    int32_t failure_reason);

/* Copies a metadata-only record; stale generations are rejected. */
hios_pm_status_t hios_pm_manager_query(
    const hios_pm_manager_t *manager,
    uint64_t instance_id,
    uint64_t generation,
    hios_pm_process_record_t *record_out);

const char *hios_pm_status_string(hios_pm_status_t status);

#endif
