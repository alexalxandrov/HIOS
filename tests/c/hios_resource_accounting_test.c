/* Host tests for fixed-size resource accounting. SPDX-License-Identifier: MIT. */
#include "hios_resource_accounting.h"
#include <stdio.h>
#include <limits.h>

static unsigned checks;
#define CHECK(x) do { \
    ++checks; \
    if (!(x)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); \
        return 1; \
    } \
} while (0)

static int expect_usage(
    const hios_resource_ledger_t *ledger,
    hios_resource_word_t service,
    hios_resource_word_t kind,
    hios_resource_word_t expected_quota,
    hios_resource_word_t expected_used,
    hios_resource_word_t expected_available)
{
    hios_resource_word_t quota = 0, used = 0, available = 0;
    const int status = hios_resource_query(
        ledger, service, kind, &quota, &used, &available);
    CHECK(status == HIOS_RESOURCE_STATUS_OK);
    CHECK(quota == expected_quota);
    CHECK(used == expected_used);
    CHECK(available == expected_available);
    return 0;
}

int main(void)
{
    hios_resource_ledger_t ledger;
    hios_resource_word_t quota, used, available;

    hios_resource_ledger_init(&ledger);
    hios_resource_ledger_init(0);

    CHECK(HIOS_RESOURCE_MAX_SERVICES == 8u);
    /* All eight ledger owners start empty across every tracked dimension. */
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SUPERVISOR_ID,
                           kind, 0, 0, 0) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CONTROL_POOL_ID,
                           kind, 0, 0, 0) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_VFS_ID,
                           kind, 0, 0, 0) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_DISPLAY_ID,
                           kind, 0, 0, 0) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_BLOCK_ID,
                           kind, 0, 0, 0) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_FS_ID,
                           kind, 0, 0, 0) == 0);
    }

    /* Every resource dimension starts at zero and receives the same
       reserve/release, quota-boundary and cross-service isolation coverage. */
    for (hios_resource_word_t kind = 0;
         kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        const hios_resource_word_t service_quota = 5u + kind;
        const hios_resource_word_t first_reservation = 2u + kind;
        const hios_resource_word_t remainder =
            service_quota - first_reservation;

        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                           kind, 0, 0, 0) == 0);
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind,
                  service_quota) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind,
                  first_reservation) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind,
                  remainder) == HIOS_RESOURCE_STATUS_OK);

        /* Quota exhaustion and attempts to lower a live quota are atomic. */
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind, 1) ==
              HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind,
                  service_quota - 1u) ==
              HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           service_quota, service_quota, 0) == 0);

        /* Underflow must not change usage; an exact release returns to zero. */
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind,
                  service_quota + 1u) == HIOS_RESOURCE_STATUS_UNDERFLOW);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           service_quota, service_quota, 0) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind,
                  service_quota) == HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           service_quota, 0, service_quota) == 0);

        /* A second service has independent quota and usage for the same kind. */
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_CLIENT_ID, kind, 2) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_CLIENT_ID, kind, 2) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CLIENT_ID, kind,
                           2, 2, 0) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           service_quota, 0, service_quota) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_CLIENT_ID, kind, 2) ==
              HIOS_RESOURCE_STATUS_OK);

        /* Zero-sized operations are no-ops, including at a zero quota. */
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind, 0) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind, 0) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_SERVER_ID, kind, 0) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                           kind, 0, 0, 0) == 0);
    }

    /* The explicit per-service page-table quota is four VSpace levels. */
    CHECK(hios_resource_set_quota(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_PAGE_TABLES, 4) == HIOS_RESOURCE_STATUS_OK);
    for (hios_resource_word_t i = 0; i < 4; ++i) {
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SERVER_ID,
                  HIOS_RESOURCE_PAGE_TABLES, 1) == HIOS_RESOURCE_STATUS_OK);
    }
    CHECK(hios_resource_reserve(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_PAGE_TABLES, 1) ==
          HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
    CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                       HIOS_RESOURCE_PAGE_TABLES, 4, 4, 0) == 0);
    CHECK(hios_resource_release(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_PAGE_TABLES, 4) == HIOS_RESOURCE_STATUS_OK);
    CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                       HIOS_RESOURCE_PAGE_TABLES, 4, 0, 4) == 0);
    CHECK(hios_resource_set_quota(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_PAGE_TABLES, 0) == HIOS_RESOURCE_STATUS_OK);
    CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                       HIOS_RESOURCE_PAGE_TABLES, 0, 0, 0) == 0);

    /* Third-service isolation: the resident Supervisor has its own ledger row. */
    const hios_resource_word_t supervisor_quotas[HIOS_RESOURCE_KIND_COUNT] = {
        1u, 16u, 6u, 131072u, 4u, 2u, 0u
    };
    for (hios_resource_word_t kind = 0;
         kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t server_quota = 0, server_used = 0, server_available = 0;
        hios_resource_word_t client_quota = 0, client_used = 0, client_available = 0;
        const hios_resource_word_t quota_for_kind = supervisor_quotas[kind];
        CHECK(hios_resource_query(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                                  &server_quota, &server_used,
                                  &server_available) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_query(&ledger, HIOS_RESOURCE_CLIENT_ID, kind,
                                  &client_quota, &client_used,
                                  &client_available) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                  quota_for_kind) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                  quota_for_kind) == HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                           quota_for_kind, quota_for_kind, 0) == 0);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind, 1) ==
              HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           server_quota, server_used,
                           server_available) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CLIENT_ID, kind,
                           client_quota, client_used,
                           client_available) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                  quota_for_kind) == HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                           quota_for_kind, 0, quota_for_kind) == 0);
    }

    /* The Supervisor owns exactly two Endpoint objects in its dedicated pool. */
    CHECK(hios_resource_set_quota(
              &ledger, HIOS_RESOURCE_SUPERVISOR_ID,
              HIOS_RESOURCE_ENDPOINTS, 2) == HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(
              &ledger, HIOS_RESOURCE_SUPERVISOR_ID,
              HIOS_RESOURCE_ENDPOINTS, 2) == HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(
              &ledger, HIOS_RESOURCE_SUPERVISOR_ID,
              HIOS_RESOURCE_ENDPOINTS, 1) ==
          HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);
    CHECK(expect_usage(&ledger, HIOS_RESOURCE_SUPERVISOR_ID,
                       HIOS_RESOURCE_ENDPOINTS, 2, 2, 0) == 0);
    CHECK(hios_resource_release(
              &ledger, HIOS_RESOURCE_SUPERVISOR_ID,
              HIOS_RESOURCE_ENDPOINTS, 2) == HIOS_RESOURCE_STATUS_OK);

    /* The fourth ledger owner is a temporary shared control-plane pool,
       not a runnable TCB service. It owns three Endpoints, one Notification
       and one shared-owner Frame. */
    const hios_resource_word_t control_quotas[HIOS_RESOURCE_KIND_COUNT] = {
        0u, 0u, 1u, 131072u, 0u, 3u, 1u
    };
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        hios_resource_word_t server_quota = 0, server_used = 0, server_available = 0;
        hios_resource_word_t client_quota = 0, client_used = 0, client_available = 0;
        hios_resource_word_t supervisor_quota = 0, supervisor_used = 0, supervisor_available = 0;
        CHECK(hios_resource_query(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                                  &server_quota, &server_used, &server_available) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_query(&ledger, HIOS_RESOURCE_CLIENT_ID, kind,
                                  &client_quota, &client_used, &client_available) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_query(&ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                                  &supervisor_quota, &supervisor_used, &supervisor_available) == HIOS_RESOURCE_STATUS_OK);

        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                  control_quotas[kind]) == HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                  control_quotas[kind]) == HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                           control_quotas[kind], control_quotas[kind], 0) == 0);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind, 1) ==
              HIOS_RESOURCE_STATUS_QUOTA_EXCEEDED);

        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           server_quota, server_used, server_available) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CLIENT_ID, kind,
                           client_quota, client_used, client_available) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SUPERVISOR_ID, kind,
                           supervisor_quota, supervisor_used,
                           supervisor_available) == 0);

        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                  control_quotas[kind]) == HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                           control_quotas[kind], 0, control_quotas[kind]) == 0);
    }

    /* The dedicated VFS service has an independent ledger row. */
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_VFS_ID, kind, 3u + kind) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_VFS_ID, kind, 1u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_VFS_ID, kind,
                           3u + kind, 1u, 2u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           0u, 0u, 0u) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                           control_quotas[kind], 0u,
                           control_quotas[kind]) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_VFS_ID, kind, 1u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_VFS_ID, kind,
                           3u + kind, 0u, 3u + kind) == 0);
    }

    /* The isolated display service has its own independent resource row. */
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_DISPLAY_ID, kind, 8u + kind) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_DISPLAY_ID, kind, 2u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_DISPLAY_ID, kind,
                           8u + kind, 2u, 6u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_VFS_ID, kind,
                           3u + kind, 0u, 3u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID, kind,
                           0u, 0u, 0u) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_CONTROL_POOL_ID, kind,
                           control_quotas[kind], 0u,
                           control_quotas[kind]) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_DISPLAY_ID, kind, 2u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_DISPLAY_ID, kind,
                           8u + kind, 0u, 8u + kind) == 0);
    }

    /* The isolated Block Service has an independent resource row. */
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_BLOCK_ID, kind, 4u + kind) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_BLOCK_ID, kind, 2u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_BLOCK_ID, kind,
                           4u + kind, 2u, 2u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_DISPLAY_ID, kind,
                           8u + kind, 0u, 8u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_VFS_ID, kind,
                           3u + kind, 0u, 3u + kind) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_BLOCK_ID, kind, 2u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_BLOCK_ID, kind,
                           4u + kind, 0u, 4u + kind) == 0);
    }

    /* The isolated FS service has an eighth, independent resource row. */
    for (hios_resource_word_t kind = 0; kind < HIOS_RESOURCE_KIND_COUNT; ++kind) {
        CHECK(hios_resource_set_quota(
                  &ledger, HIOS_RESOURCE_FS_ID, kind, 10u + kind) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(hios_resource_reserve(
                  &ledger, HIOS_RESOURCE_FS_ID, kind, 3u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_FS_ID, kind,
                           10u + kind, 3u, 7u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_BLOCK_ID, kind,
                           4u + kind, 0u, 4u + kind) == 0);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_VFS_ID, kind,
                           3u + kind, 0u, 3u + kind) == 0);
        CHECK(hios_resource_release(
                  &ledger, HIOS_RESOURCE_FS_ID, kind, 3u) ==
              HIOS_RESOURCE_STATUS_OK);
        CHECK(expect_usage(&ledger, HIOS_RESOURCE_FS_ID, kind,
                           10u + kind, 0u, 10u + kind) == 0);
    }

    /* Invalid identities and kinds are rejected without changing outputs. */
    quota = 11; used = 12; available = 13;
    CHECK(hios_resource_set_quota(
              &ledger, 0, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_reserve(
              &ledger, 0, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_release(
              &ledger, 0, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_query(
              &ledger, 0, HIOS_RESOURCE_TCB,
              &quota, &used, &available) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_set_quota(
              &ledger, 99, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_reserve(
              &ledger, 99, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_release(
              &ledger, 99, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_query(
              &ledger, 99, HIOS_RESOURCE_TCB,
              &quota, &used, &available) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_set_quota(
              &ledger, 9, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(hios_resource_reserve(
              &ledger, 9, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_SERVICE);
    CHECK(quota == 11 && used == 12 && available == 13);

    CHECK(hios_resource_set_quota(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_KIND_COUNT, 1) ==
          HIOS_RESOURCE_STATUS_BAD_KIND);
    CHECK(hios_resource_reserve(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_KIND_COUNT, 1) ==
          HIOS_RESOURCE_STATUS_BAD_KIND);
    CHECK(hios_resource_release(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_KIND_COUNT, 1) ==
          HIOS_RESOURCE_STATUS_BAD_KIND);
    CHECK(hios_resource_query(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_KIND_COUNT,
              &quota, &used, &available) ==
          HIOS_RESOURCE_STATUS_BAD_KIND);
    CHECK(quota == 11 && used == 12 && available == 13);

    /* NULL arguments are rejected; init(NULL) is a documented no-op. */
    CHECK(hios_resource_set_quota(
              0, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_reserve(
              0, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_release(
              0, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB, 1) ==
          HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_query(
              0, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
              &quota, &used, &available) ==
          HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_query(
              &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
              0, &used, &available) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_query(
              &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
              &quota, 0, &available) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(hios_resource_query(
              &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
              &quota, &used, 0) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);

    /* Query outputs must be pairwise disjoint and outside the ledger. */
    quota = 21; used = 22; available = 23;
    CHECK(hios_resource_query(
              &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
              &quota, &quota, &available) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(quota == 21 && used == 22 && available == 23);
    CHECK(hios_resource_query(
              &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
              &quota, &used, &used) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
    CHECK(quota == 21 && used == 22 && available == 23);
    {
        const hios_resource_word_t saved =
            ledger.services[0].quota[HIOS_RESOURCE_TCB];
        CHECK(hios_resource_query(
                  &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
                  &ledger.services[0].quota[HIOS_RESOURCE_TCB],
                  &used, &available) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
        CHECK(ledger.services[0].quota[HIOS_RESOURCE_TCB] == saved);
        CHECK(used == 22 && available == 23);
    }
    {
        const hios_resource_word_t saved =
            ledger.services[0].used[HIOS_RESOURCE_TCB];
        CHECK(hios_resource_query(
                  &ledger, HIOS_RESOURCE_SERVER_ID, HIOS_RESOURCE_TCB,
                  &quota, &ledger.services[0].used[HIOS_RESOURCE_TCB],
                  &available) == HIOS_RESOURCE_STATUS_BAD_ARGUMENT);
        CHECK(ledger.services[0].used[HIOS_RESOURCE_TCB] == saved);
        CHECK(quota == 21 && available == 23);
    }

    /* Arithmetic overflow and release underflow preserve the ledger. */
    CHECK(hios_resource_set_quota(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_UNTYPED_BYTES, ULONG_MAX) ==
          HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_UNTYPED_BYTES, ULONG_MAX) ==
          HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_reserve(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_UNTYPED_BYTES, 1) ==
          HIOS_RESOURCE_STATUS_OVERFLOW);
    CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                       HIOS_RESOURCE_UNTYPED_BYTES,
                       ULONG_MAX, ULONG_MAX, 0) == 0);
    CHECK(hios_resource_release(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_UNTYPED_BYTES, ULONG_MAX) ==
          HIOS_RESOURCE_STATUS_OK);
    CHECK(hios_resource_release(
              &ledger, HIOS_RESOURCE_SERVER_ID,
              HIOS_RESOURCE_UNTYPED_BYTES, 1) ==
          HIOS_RESOURCE_STATUS_UNDERFLOW);
    CHECK(expect_usage(&ledger, HIOS_RESOURCE_SERVER_ID,
                       HIOS_RESOURCE_UNTYPED_BYTES, ULONG_MAX, 0,
                       ULONG_MAX) == 0);

    printf("HIOS_RESOURCE_ACCOUNTING_TEST_PASS checks=%u\n", checks);
    return 0;
}
