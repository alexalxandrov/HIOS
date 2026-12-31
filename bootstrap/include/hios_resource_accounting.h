/* Fixed-size per-service resource accounting metadata. SPDX-License-Identifier: MIT. */
#ifndef HIOS_RESOURCE_ACCOUNTING_H
#define HIOS_RESOURCE_ACCOUNTING_H
typedef unsigned long hios_resource_word_t;
typedef unsigned char hios_resource_bool_t;
_Static_assert(sizeof(hios_resource_word_t) == 8, "HIOS resource accounting requires x86_64 words");
#define HIOS_RESOURCE_MAX_SERVICES 8u
#define HIOS_RESOURCE_SERVER_ID 1u
#define HIOS_RESOURCE_CLIENT_ID 2u
#define HIOS_RESOURCE_SUPERVISOR_ID 3u
#define HIOS_RESOURCE_CONTROL_POOL_ID 4u
#define HIOS_RESOURCE_VFS_ID 5u
#define HIOS_RESOURCE_DISPLAY_ID 6u
#define HIOS_RESOURCE_BLOCK_ID 7u
#define HIOS_RESOURCE_FS_ID 8u
#define HIOS_RESOURCE_KIND_COUNT 7u
#define HIOS_RESOURCE_TCB 0u
#define HIOS_RESOURCE_CSPACE_SLOTS 1u
#define HIOS_RESOURCE_FRAMES 2u
#define HIOS_RESOURCE_UNTYPED_BYTES 3u
#define HIOS_RESOURCE_PAGE_TABLES 4u
#define HIOS_RESOURCE_ENDPOINTS 5u
#define HIOS_RESOURCE_NOTIFICATIONS 6u
#define HIOS_RESOURCE_STATUS_OK 0
#define HIOS_RESOURCE_STATUS_BAD_ARGUMENT 1
#define HIOS_RESOURCE_STATUS_BAD_SERVICE 2
#define HIOS_RESOURCE_STATUS_BAD_KIND 3
#define HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED 4
#define HIOS_RESOURCE_STATUS_OVERFLOW 5
#define HIOS_RESOURCE_STATUS_UNDERFLOW 6
typedef struct { hios_resource_word_t quota[HIOS_RESOURCE_KIND_COUNT]; hios_resource_word_t used[HIOS_RESOURCE_KIND_COUNT]; } hios_resource_service_t;
typedef struct { hios_resource_service_t services[HIOS_RESOURCE_MAX_SERVICES]; } hios_resource_ledger_t;
/*
 * Metadata only: caller must validate identity and hold actual allocation
 * authority. hios_resource_query requires three pairwise-disjoint output words
 * that do not overlap the ledger; invalid aliasing returns BAD_ARGUMENT
 * without modifying the ledger or any output.
 */
void hios_resource_ledger_init(hios_resource_ledger_t *ledger);
int hios_resource_set_quota(hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t quota);
int hios_resource_reserve(hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t amount);
int hios_resource_release(hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t amount);
int hios_resource_query(const hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t *quota, hios_resource_word_t *used, hios_resource_word_t *available);
#endif
