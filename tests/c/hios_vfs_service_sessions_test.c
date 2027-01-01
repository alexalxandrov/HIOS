/* Host tests for dynamic VFS service JOIN/REVOKE and per-client page routing. SPDX-License-Identifier: MIT. */
#include "hios_vfs_service_sessions.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
static unsigned failures;

#define CHECK(expr) do { \
    ++checks; \
    if (!(expr)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); \
        ++failures; \
    } \
} while (0)

static hios_vfs_status_t fixture_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *node)
{
    if (context == NULL || path == NULL || node == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length > 10u && memcmp(path, "/apps/app", 9u) == 0) {
        node->type = HIOS_VFS_NODE_REGULAR;
        node->size = 3u;
        node->flags = 0u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NOT_FOUND;
}

static hios_vfs_status_t fixture_read(
    void *context, const char *path, size_t path_length, uint64_t offset,
    void *destination, size_t capacity, size_t *bytes_read)
{
    (void)path;
    (void)path_length;
    (void)offset;
    (void)destination;
    (void)capacity;
    if (context == NULL || bytes_read == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t backend = {
    .stat = fixture_stat,
    .read = fixture_read
};

static void init_stat_request(
    hios_vfs_rpc_shared_page_t *page,
    uint64_t session,
    uint64_t sequence,
    const char *path)
{
    memset(&page->request, 0, sizeof(page->request));
    page->request.magic = HIOS_VFS_RPC_MAGIC;
    page->request.version = HIOS_VFS_RPC_VERSION;
    page->request.opcode = HIOS_VFS_RPC_OP_STAT;
    page->request.sequence = sequence;
    page->request.session = session;
    page->request.path_length = (uint32_t)strlen(path);
    memcpy(page->request.path, path, page->request.path_length);
}

static int test_dynamic_join_dispatch_revoke(void)
{
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t rpc;
    hios_vfs_rpc_scope_store_t rpc_scope_store;
    hios_vfs_service_session_table_t table;
    hios_vfs_rpc_shared_page_t pages[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_rpc_shared_page_t *page_ptrs[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_service_join_result_t results[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_service_join_result_t peer;
    hios_vfs_service_session_record_t record;
    uint64_t mount_id = 0u;
    memset(pages, 0, sizeof(pages));
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        page_ptrs[i] = &pages[i];
        pages[i].page_cookie = UINT64_C(0x5041474500000000) + i;
    }

    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(
        &ns, "/", 1u, &backend, &ns, &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&rpc, &ns, &rpc_scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_service_sessions_init(&table, &rpc, page_ptrs) ==
          HIOS_VFS_SERVICE_SESSION_OK);

    CHECK(hios_vfs_service_sessions_join(
        &table, 0xdeadU, 0x100u, 0u,
        HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/app0", sizeof("/apps/app0") - 1u, &results[0]) ==
        HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED);
    CHECK(hios_vfs_service_sessions_join(
        &table, HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE, 0u, 0u,
        HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/app0", sizeof("/apps/app0") - 1u, &results[0]) ==
        HIOS_VFS_SERVICE_SESSION_BAD_ARGUMENT);
    CHECK(hios_vfs_service_sessions_join(
        &table, HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE, 0x100u, 0u,
        HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/app0", sizeof("/apps/app0") - 1u, &results[0]) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(results[0].client_badge == 0x100u);
    CHECK(results[0].session != 0u && results[0].mount_id == mount_id);
    CHECK(results[0].page_slot == 0u);
    CHECK(results[0].scope_path_length == sizeof("/apps/app0") - 1u);
    CHECK(memcmp(results[0].scope_path, "/apps/app0",
                 sizeof("/apps/app0") - 1u) == 0);
    CHECK(pages[0].session == results[0].session);
    CHECK(pages[0].reserved == HIOS_VFS_RPC_SERVER_READY_MARKER);
    CHECK(pages[0].request.magic == 0u && pages[0].response.status == 0);
    CHECK(pages[0].peer_session == UINT64_MAX);

    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x100u, 1u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/other", sizeof("/apps/other") - 1u, &results[1]) ==
        HIOS_VFS_SERVICE_SESSION_CONFLICT);
    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x101u, 0u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/other", sizeof("/apps/other") - 1u, &results[1]) ==
        HIOS_VFS_SERVICE_SESSION_CONFLICT);
    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x101u, 1u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/app1", sizeof("/apps/app1") - 1u, &peer) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(peer.page_slot == 1u && peer.session != results[0].session);
    CHECK(pages[0].session == results[0].session);
    CHECK(pages[1].session == peer.session);
    CHECK(&pages[0] != &pages[1]);
    CHECK(pages[0].page_cookie != pages[1].page_cookie);

    init_stat_request(&pages[0], results[0].session, 1u,
                      "/apps/app0/file");
    CHECK(hios_vfs_service_sessions_dispatch(&table, 0x102u) ==
          HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED);
    CHECK(hios_vfs_service_sessions_dispatch(&table, 0x100u) ==
          HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(pages[0].transport_status == HIOS_VFS_RPC_OK);
    CHECK(pages[0].response.status == HIOS_VFS_OK);
    CHECK(pages[0].response.size == 3u);

    /* A valid peer token is still rejected when replayed through another
       client's kernel-badged endpoint and private page. */
    init_stat_request(&pages[0], peer.session, 3u, "/apps/app0/file");
    CHECK(hios_vfs_service_sessions_dispatch(&table, 0x100u) ==
          HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(pages[0].transport_status == HIOS_VFS_RPC_UNAUTHORIZED);
    CHECK(pages[0].response.status == HIOS_VFS_PERMISSION_DENIED);
    CHECK(pages[1].session == peer.session);

    init_stat_request(&pages[0], results[0].session, 2u,
                      "/apps/app01/file");
    CHECK(hios_vfs_service_sessions_dispatch(&table, 0x100u) ==
          HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(pages[0].response.status == HIOS_VFS_PERMISSION_DENIED);

    CHECK(hios_vfs_service_sessions_query(&table, 0x100u, &record) ==
          HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(record.session == results[0].session &&
          record.shared_page == &pages[0]);
    const uint64_t retired_session = results[0].session;

    /* Revocation retires stale request/response data before page reuse. */
    pages[0].request.magic = HIOS_VFS_RPC_MAGIC;
    pages[0].response.size = 0x1234u;
    pages[0].legacy[6] = UINT64_C(0xfeed);

    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0u, 0x100u, results[0].session, 0) ==
        HIOS_VFS_SERVICE_SESSION_NOT_QUIESCED);
    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0xdeadU, 0x100u, results[0].session, 1) ==
        HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED);
    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0u, 0x100u, results[0].session, 1) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(pages[0].session == 0u);
    CHECK(pages[0].reserved == HIOS_VFS_RPC_SERVER_DONE_MARKER);
    CHECK(pages[0].request.magic == 0u && pages[0].response.size == 0u);
    CHECK(pages[0].legacy[6] == 0u && pages[0].peer_session == UINT64_MAX);
    CHECK(hios_vfs_service_sessions_query(&table, 0x100u, &record) ==
          HIOS_VFS_SERVICE_SESSION_STALE);
    CHECK(hios_vfs_service_sessions_dispatch(&table, 0x100u) ==
          HIOS_VFS_SERVICE_SESSION_UNAUTHORIZED);
    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0u, 0x100u, results[0].session, 1) ==
        HIOS_VFS_SERVICE_SESSION_STALE);

    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x200u, 0u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/app1", sizeof("/apps/app1") - 1u, &results[0]) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(results[0].session != 0u);
    CHECK(results[0].session != retired_session);
    CHECK(results[0].page_slot == 0u);
    CHECK(pages[0].session == results[0].session);
    CHECK(pages[0].request.magic == 0u && pages[0].response.size == 0u);
    init_stat_request(&pages[0], retired_session, 1u, "/apps/app1/file");
    CHECK(hios_vfs_service_sessions_dispatch(&table, 0x200u) ==
          HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(pages[0].transport_status == HIOS_VFS_RPC_UNAUTHORIZED);
    CHECK(pages[0].response.status == HIOS_VFS_PERMISSION_DENIED);
    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0u, 0x200u, results[0].session, 1) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0u, 0x101u, peer.session, 1) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(hios_vfs_service_sessions_query(&table, 0x101u, &record) ==
        HIOS_VFS_SERVICE_SESSION_STALE);
    return 0;
}

static int test_eight_client_capacity_and_scope_isolation(void)
{
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t rpc;
    hios_vfs_rpc_scope_store_t rpc_scope_store;
    hios_vfs_service_session_table_t table;
    hios_vfs_rpc_shared_page_t pages[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_rpc_shared_page_t *page_ptrs[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_service_join_result_t result;
    uint64_t mount_id = 0u;
    memset(pages, 0, sizeof(pages));
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i)
        page_ptrs[i] = &pages[i];
    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(
        &ns, "/", 1u, &backend, &ns, &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&rpc, &ns, &rpc_scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_service_sessions_init(&table, &rpc, page_ptrs) ==
          HIOS_VFS_SERVICE_SESSION_OK);

    for (uint32_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i) {
        char scope[HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES];
        const int n = snprintf(scope, sizeof(scope), "/apps/app%u", i);
        CHECK(n > 0 && (size_t)n < sizeof(scope));
        CHECK(hios_vfs_service_sessions_join(
            &table, 0u, UINT64_C(0x1000) + i, i,
            HIOS_VFS_RPC_RIGHT_STAT, mount_id, scope, (size_t)n, &result) ==
            HIOS_VFS_SERVICE_SESSION_OK);
        CHECK(result.page_slot == i && result.client_badge == UINT64_C(0x1000) + i);
    }
    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x2000u, 0u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/overflow", sizeof("/apps/overflow") - 1u, &result) ==
        HIOS_VFS_SERVICE_SESSION_CONFLICT);
    CHECK(hios_vfs_service_sessions_revoke(
        &table, 0u, 0x1003u, pages[3].session, 1) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x2000u, 3u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/replacement", sizeof("/apps/replacement") - 1u, &result) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(result.page_slot == 3u);
    return 0;
}

static int test_rpc_core_capacity_failure(void)
{
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t rpc;
    hios_vfs_rpc_scope_store_t rpc_scope_store;
    hios_vfs_service_session_table_t table;
    hios_vfs_rpc_shared_page_t pages[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_rpc_shared_page_t *page_ptrs[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS];
    hios_vfs_service_join_result_t result;
    uint64_t mount_id = 0u;
    memset(pages, 0, sizeof(pages));
    for (size_t i = 0u; i < HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS; ++i)
        page_ptrs[i] = &pages[i];
    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(
        &ns, "/", 1u, &backend, &ns, &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&rpc, &ns, &rpc_scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_service_sessions_init(&table, &rpc, page_ptrs) ==
          HIOS_VFS_SERVICE_SESSION_OK);

    for (uint32_t i = 0u; i < HIOS_VFS_RPC_MAX_CLIENTS; ++i) {
        hios_vfs_rpc_session_t external = 0u;
        CHECK(hios_vfs_rpc_grant_client_path_scoped(
            &rpc, UINT64_C(0x3000) + i, HIOS_VFS_RPC_RIGHT_STAT,
            mount_id, "/", 1u, &external) == HIOS_VFS_OK);
    }
    CHECK(hios_vfs_service_sessions_join(
        &table, 0u, 0x4000u, 0u, HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/apps/no-slot", sizeof("/apps/no-slot") - 1u, &result) ==
        HIOS_VFS_SERVICE_SESSION_NO_CAPACITY);
    return 0;
}


static int test_vfs_crash_restart_rejects_old_sessions(void)
{
    hios_vfs_namespace_t old_ns, new_ns;
    hios_vfs_rpc_server_t old_rpc, new_rpc;
    hios_vfs_rpc_scope_store_t old_scope_store, new_scope_store;
    hios_vfs_service_session_table_t old_table, new_table;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_shared_page_t *page_slots[HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS] = {0};
    hios_vfs_service_join_result_t old_join, new_join;
    hios_vfs_service_session_record_t record;
    uint64_t old_mount = 0u, new_mount = 0u;
    const uint64_t client_badge = UINT64_C(0x7a11);
    const uint32_t old_incarnation = 41u;
    const uint32_t new_incarnation = 42u;

    memset(&page, 0, sizeof(page));
    page.page_cookie = UINT64_C(0x4352415348524553);
    page_slots[0] = &page;

    hios_vfs_namespace_init(&old_ns);
    CHECK(hios_vfs_namespace_mount(
        &old_ns, "/", 1u, &backend, &old_ns, &old_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init_incarnation(
        &old_rpc, &old_ns, &old_scope_store, old_incarnation) ==
        HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_service_sessions_init(
        &old_table, &old_rpc, page_slots) == HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(hios_vfs_service_sessions_join(
        &old_table, HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE, client_badge, 0u,
        HIOS_VFS_RPC_RIGHT_STAT, old_mount, "/apps/crash",
        sizeof("/apps/crash") - 1u, &old_join) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK((uint32_t)(old_join.session >> 32) == old_incarnation);

    /* Model an abrupt VFS TCB death: no orderly REVOKE acknowledgement is
     * available, but the root creates a fresh service incarnation. */
    page.request.magic = HIOS_VFS_RPC_MAGIC;
    page.request.session = old_join.session;
    page.response.size = UINT64_C(0xdeadbeef);
    page.legacy[6] = UINT64_C(0xfeedface);

    hios_vfs_namespace_init(&new_ns);
    CHECK(hios_vfs_namespace_mount(
        &new_ns, "/", 1u, &backend, &new_ns, &new_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init_incarnation(
        &new_rpc, &new_ns, &new_scope_store, new_incarnation) ==
        HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_service_sessions_init(
        &new_table, &new_rpc, page_slots) == HIOS_VFS_SERVICE_SESSION_OK);

    CHECK(hios_vfs_service_sessions_join(
        &new_table, HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE, client_badge, 0u,
        HIOS_VFS_RPC_RIGHT_STAT, new_mount, "/apps/crash",
        sizeof("/apps/crash") - 1u, &new_join) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(new_join.session != old_join.session);
    CHECK((uint32_t)(new_join.session >> 32) == new_incarnation);
    CHECK(page.session == new_join.session);
    CHECK(page.request.magic == 0u && page.request.session == 0u);
    CHECK(page.response.size == 0u && page.legacy[6] == 0u);

    /* An old request replayed after restart cannot cross the incarnation
     * boundary, even though the client badge and page slot were reused. */
    init_stat_request(&page, old_join.session, 1u, "/apps/crash/file");
    CHECK(hios_vfs_service_sessions_dispatch(&new_table, client_badge) ==
        HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(page.transport_status == HIOS_VFS_RPC_UNAUTHORIZED);
    CHECK(page.response.status == HIOS_VFS_PERMISSION_DENIED);
    CHECK(hios_vfs_service_sessions_query(
        &new_table, client_badge, &record) == HIOS_VFS_SERVICE_SESSION_OK);
    CHECK(record.session == new_join.session);
    CHECK(hios_vfs_service_sessions_revoke(
        &new_table, HIOS_VFS_SERVICE_ROOT_CONTROL_BADGE, client_badge,
        new_join.session, 1) == HIOS_VFS_SERVICE_SESSION_OK);

    printf("HIOS_VFS_CRASH_RESTART_SESSION_FENCE_PASS old_incarnation=%u new_incarnation=%u badge_reused=1 page_reused=1 stale_session_rejected=1\n",
        old_incarnation, new_incarnation);
    return 0;
}


int main(void)
{
    CHECK(test_dynamic_join_dispatch_revoke() == 0);
    CHECK(test_eight_client_capacity_and_scope_isolation() == 0);
    CHECK(test_rpc_core_capacity_failure() == 0);
    CHECK(test_vfs_crash_restart_rejects_old_sessions() == 0);
    if (failures != 0u) return 1;
    printf("HIOS_VFS_SERVICE_SESSIONS_TEST_PASS checks=%u capacity=%u root_only_join_revoke=1 badge_page_binding=1 quiesced_revoke=1\n",
           checks, HIOS_VFS_SERVICE_SESSION_MAX_CLIENTS);
    return 0;
}
