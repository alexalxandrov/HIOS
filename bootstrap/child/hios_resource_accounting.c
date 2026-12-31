/* Fixed-size per-service resource accounting metadata. SPDX-License-Identifier: MIT. */
#include "hios_resource_accounting.h"
#include <stddef.h>
#include <stdint.h>

static int ranges_overlap(const void *a_ptr, size_t a_bytes,
                          const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr;
    const uintptr_t b = (uintptr_t)b_ptr;
    if (a_bytes == 0u || b_bytes == 0u) return 0;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}
#define HIOS_RESOURCE_WORD_MAX (~(hios_resource_word_t)0)
static hios_resource_service_t *find_service(hios_resource_ledger_t *ledger, hios_resource_word_t id) {
    if (id == HIOS_RESOURCE_SERVER_ID) return &ledger->services[0];
    if (id == HIOS_RESOURCE_CLIENT_ID) return &ledger->services[1];
    if (id == HIOS_RESOURCE_SUPERVISOR_ID) return &ledger->services[2];
    if (id == HIOS_RESOURCE_CONTROL_POOL_ID) return &ledger->services[3];
    if (id == HIOS_RESOURCE_VFS_ID) return &ledger->services[4];
    if (id == HIOS_RESOURCE_DISPLAY_ID) return &ledger->services[5];
    if (id == HIOS_RESOURCE_BLOCK_ID) return &ledger->services[6];
    if (id == HIOS_RESOURCE_FS_ID) return &ledger->services[7];
    return 0;
}
static const hios_resource_service_t *find_service_const(const hios_resource_ledger_t *ledger, hios_resource_word_t id) {
    if (id == HIOS_RESOURCE_SERVER_ID) return &ledger->services[0];
    if (id == HIOS_RESOURCE_CLIENT_ID) return &ledger->services[1];
    if (id == HIOS_RESOURCE_SUPERVISOR_ID) return &ledger->services[2];
    if (id == HIOS_RESOURCE_CONTROL_POOL_ID) return &ledger->services[3];
    if (id == HIOS_RESOURCE_VFS_ID) return &ledger->services[4];
    if (id == HIOS_RESOURCE_DISPLAY_ID) return &ledger->services[5];
    if (id == HIOS_RESOURCE_BLOCK_ID) return &ledger->services[6];
    if (id == HIOS_RESOURCE_FS_ID) return &ledger->services[7];
    return 0;
}
static int validate(hios_resource_word_t service_id, hios_resource_word_t kind) {
    if (service_id != HIOS_RESOURCE_SERVER_ID && service_id != HIOS_RESOURCE_CLIENT_ID && service_id != HIOS_RESOURCE_SUPERVISOR_ID && service_id != HIOS_RESOURCE_CONTROL_POOL_ID && service_id != HIOS_RESOURCE_VFS_ID && service_id != HIOS_RESOURCE_DISPLAY_ID && service_id != HIOS_RESOURCE_BLOCK_ID && service_id != HIOS_RESOURCE_FS_ID) return HIOS_RESOURCE_STATUS_BAD_SERVICE;
    if (kind >= HIOS_RESOURCE_KIND_COUNT) return HIOS_RESOURCE_STATUS_BAD_KIND;
    return HIOS_RESOURCE_STATUS_OK;
}
void hios_resource_ledger_init(hios_resource_ledger_t *ledger) {
    if (!ledger) return;
    for (hios_resource_word_t s = 0; s < HIOS_RESOURCE_MAX_SERVICES; ++s)
        for (hios_resource_word_t k = 0; k < HIOS_RESOURCE_KIND_COUNT; ++k) {
            ledger->services[s].quota[k] = 0;
            ledger->services[s].used[k] = 0;
        }
}
int hios_resource_set_quota(hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t quota) {
    if (!ledger) return HIOS_RESOURCE_STATUS_BAD_ARGUMENT;
    int status = validate(service_id, kind);
    if (status != HIOS_RESOURCE_STATUS_OK) return status;
    hios_resource_service_t *service = find_service(ledger, service_id);
    if (quota < service->used[kind]) return HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED;
    service->quota[kind] = quota;
    return HIOS_RESOURCE_STATUS_OK;
}
int hios_resource_reserve(hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t amount) {
    if (!ledger) return HIOS_RESOURCE_STATUS_BAD_ARGUMENT;
    int status = validate(service_id, kind);
    if (status != HIOS_RESOURCE_STATUS_OK) return status;
    hios_resource_service_t *service = find_service(ledger, service_id);
    const hios_resource_word_t used = service->used[kind];
    if (amount > HIOS_RESOURCE_WORD_MAX - used) return HIOS_RESOURCE_STATUS_OVERFLOW;
    const hios_resource_word_t next = used + amount;
    if (next > service->quota[kind]) return HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED;
    service->used[kind] = next;
    return HIOS_RESOURCE_STATUS_OK;
}
int hios_resource_release(hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t amount) {
    if (!ledger) return HIOS_RESOURCE_STATUS_BAD_ARGUMENT;
    int status = validate(service_id, kind);
    if (status != HIOS_RESOURCE_STATUS_OK) return status;
    hios_resource_service_t *service = find_service(ledger, service_id);
    if (amount > service->used[kind]) return HIOS_RESOURCE_STATUS_UNDERFLOW;
    service->used[kind] -= amount;
    return HIOS_RESOURCE_STATUS_OK;
}
int hios_resource_query(const hios_resource_ledger_t *ledger, hios_resource_word_t service_id, hios_resource_word_t kind, hios_resource_word_t *quota, hios_resource_word_t *used, hios_resource_word_t *available) {
    if (!ledger || !quota || !used || !available)
        return HIOS_RESOURCE_STATUS_BAD_ARGUMENT;
    if (ranges_overlap(ledger, sizeof(*ledger), quota, sizeof(*quota)) ||
        ranges_overlap(ledger, sizeof(*ledger), used, sizeof(*used)) ||
        ranges_overlap(ledger, sizeof(*ledger), available, sizeof(*available)) ||
        ranges_overlap(quota, sizeof(*quota), used, sizeof(*used)) ||
        ranges_overlap(quota, sizeof(*quota), available, sizeof(*available)) ||
        ranges_overlap(used, sizeof(*used), available, sizeof(*available)))
        return HIOS_RESOURCE_STATUS_BAD_ARGUMENT;
    int status = validate(service_id, kind);
    if (status != HIOS_RESOURCE_STATUS_OK) return status;
    const hios_resource_service_t *service = find_service_const(ledger, service_id);
    const hios_resource_word_t quota_value = service->quota[kind];
    const hios_resource_word_t used_value = service->used[kind];
    *quota = quota_value;
    *used = used_value;
    *available = quota_value - used_value;
    return HIOS_RESOURCE_STATUS_OK;
}
