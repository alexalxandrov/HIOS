/* Host tests for the actual seL4 VFS Call/Reply adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc_sel4_transport.h"

#include <stdio.h>
#include <string.h>

#define TEST_ENDPOINT ((seL4_CPtr)0x55u)
#define TEST_BADGE UINT64_C(0xb22)
#define TEST_COOKIE UINT64_C(0x564653434c493031)

typedef struct { const char *bytes; size_t length; } fixture_t;

static hios_vfs_rpc_server_t *fake_server;
static volatile hios_vfs_rpc_shared_page_t *fake_page;
static uint64_t fake_badge;
static uint32_t fake_calls;
static uint8_t fake_bad_reply;
static uint8_t fake_end_service;

static unsigned checks;
#define CHECK(x) do { \
    ++checks; \
    if (!(x)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
        return 1; \
    } \
} while (0)

seL4_MessageInfo_t seL4_CallWithMRs(
    seL4_CPtr endpoint, seL4_MessageInfo_t request,
    seL4_Word *mr0, seL4_Word *mr1,
    seL4_Word *mr2, seL4_Word *mr3)
{
    (void)mr0; (void)mr1; (void)mr2; (void)mr3;
    if (endpoint != TEST_ENDPOINT ||
        request.label != HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL ||
        request.length != 0u || request.extra_caps != 0u ||
        fake_server == NULL || fake_page == NULL)
        return seL4_MessageInfo_new(UINT64_C(0xdead), 0u, 0u, 0u);

    ++fake_calls;
    const hios_vfs_rpc_status_t status = hios_vfs_rpc_dispatch(
        fake_server, fake_badge,
        (const hios_vfs_rpc_request_t *)(const void *)&fake_page->request,
        (hios_vfs_rpc_response_t *)(void *)&fake_page->response);
    fake_page->transport_status = (int32_t)status;
    if (fake_end_service != 0u)
        fake_page->reserved = HIOS_VFS_RPC_SERVER_DONE_MARKER;
    if (fake_bad_reply != 0u)
        return seL4_MessageInfo_new(UINT64_C(0xdead), 0u, 0u, 0u);
    return seL4_MessageInfo_new(
        HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL, 0u, 0u, 0u);
}

static hios_vfs_status_t fixture_stat(
    void *context, const char *path, size_t length, hios_vfs_node_t *node)
{
    if (context == NULL || path == NULL || node == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (length == 1u && path[0] == '/') {
        *node = (hios_vfs_node_t){
            .type = HIOS_VFS_NODE_DIRECTORY, .size = 0u, .flags = 0u
        };
        return HIOS_VFS_OK;
    }
    const fixture_t *fixture = context;
    if (length != 10u || memcmp(path, "/hello.txt", 10u) != 0)
        return HIOS_VFS_NOT_FOUND;
    *node = (hios_vfs_node_t){
        .type = HIOS_VFS_NODE_REGULAR,
        .size = fixture->length, .flags = 0u
    };
    return HIOS_VFS_OK;
}

static hios_vfs_status_t fixture_read(
    void *context, const char *path, size_t length, uint64_t offset,
    void *destination, size_t capacity, size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    const fixture_t *fixture = context;
    if (length != 10u || memcmp(path, "/hello.txt", 10u) != 0)
        return HIOS_VFS_NOT_FOUND;
    if (offset >= fixture->length || capacity == 0u)
        return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > (uint64_t)fixture->length - offset)
        count = fixture->length - (size_t)offset;
    memcpy(destination, fixture->bytes + (size_t)offset, count);
    *bytes_read = count;
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t fixture_ops = {
    .stat = fixture_stat,
    .read = fixture_read
};

static int setup(
    fixture_t *fixture,
    hios_vfs_namespace_t *ns,
    hios_vfs_mount_id_t *mount_id,
    hios_vfs_rpc_server_t *server,
    hios_vfs_rpc_scope_store_t *scope_store,
    hios_vfs_rpc_session_t *session,
    hios_vfs_rpc_shared_page_t *page)
{
    hios_vfs_namespace_init(ns);
    if (hios_vfs_namespace_mount(ns, "/", 1u, &fixture_ops, fixture,
                                 mount_id) != HIOS_VFS_OK ||
        hios_vfs_rpc_server_init(server, ns, scope_store) != HIOS_VFS_RPC_OK ||
        hios_vfs_rpc_grant_client(
            server, TEST_BADGE,
            HIOS_VFS_RPC_RIGHT_STAT | HIOS_VFS_RPC_RIGHT_OPEN |
            HIOS_VFS_RPC_RIGHT_READ | HIOS_VFS_RPC_RIGHT_CLOSE,
            session) != HIOS_VFS_OK)
        return -1;

    memset(page, 0, sizeof(*page));
    page->session = *session;
    page->page_cookie = TEST_COOKIE;
    page->transport_status = (int32_t)HIOS_VFS_RPC_OK;
    page->reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    fake_server = server;
    fake_page = page;
    fake_badge = TEST_BADGE;
    fake_calls = 0u;
    fake_bad_reply = 0u;
    fake_end_service = 0u;
    return 0;
}

static int test_seL4_rpc_round_trip(void)
{
    fixture_t fixture = {"hello", 5u};
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_sel4_transport_t transport;
    hios_vfs_rpc_client_t client;
    hios_vfs_node_t node = {0};
    hios_vfs_rpc_file_t file = 0u;
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;
    char buffer[8] = {0};
    size_t bytes_read = 0u;

    CHECK(setup(&fixture, &ns, &mount_id, &server, &scope_store, &session, &page) == 0);
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_ENDPOINT, &page) == HIOS_VFS_RPC_OK);
    CHECK(transport.session == session && transport.page_cookie == TEST_COOKIE);

    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK &&
          node.type == HIOS_VFS_NODE_REGULAR && node.size == 5u);
    CHECK(hios_vfs_rpc_client_open(
        &client, "/hello.txt", 10u, HIOS_VFS_OPEN_READ,
        &file, &node, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && file != 0u);
    CHECK(hios_vfs_rpc_client_read(
        &client, file, 0u, buffer, sizeof(buffer),
        &bytes_read, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && bytes_read == 5u &&
          memcmp(buffer, "hello", 5u) == 0);
    CHECK(hios_vfs_rpc_client_close(
        &client, file, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && fake_calls == 4u);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    hios_vfs_rpc_sel4_client_retire(&transport);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_bad_reply_and_stale_page_fail_closed(void)
{
    fixture_t fixture = {"hello", 5u};
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_sel4_transport_t transport;
    hios_vfs_rpc_client_t client;
    hios_vfs_node_t node = {0};
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;

    CHECK(setup(&fixture, &ns, &mount_id, &server, &scope_store, &session, &page) == 0);
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_ENDPOINT, &page) == HIOS_VFS_RPC_OK);
    fake_bad_reply = 1u;
    const uint32_t before_bad_reply = fake_calls;
    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_BAD_ENVELOPE);
    CHECK(client.active == 0u && fake_calls == before_bad_reply + 1u);
    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(fake_calls == before_bad_reply + 1u);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);

    fake_bad_reply = 0u;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_ENDPOINT, &page) == HIOS_VFS_RPC_OK);
    page.page_cookie ^= 1u;
    const uint32_t before_stale = fake_calls;
    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_UNAUTHORIZED);
    CHECK(client.active == 0u && fake_calls == before_stale);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    hios_vfs_rpc_sel4_client_retire(&transport);

    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_init_ignores_stale_transport_result(void)
{
    fixture_t fixture = {"hello", 5u};
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_sel4_transport_t transport;
    hios_vfs_rpc_client_t client;
    hios_vfs_node_t node = {0};
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;

    CHECK(setup(&fixture, &ns, &mount_id, &server, &scope_store,
                &session, &page) == 0);
    page.transport_status = (int32_t)HIOS_VFS_RPC_UNAUTHORIZED;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_ENDPOINT, &page) == HIOS_VFS_RPC_OK);
    CHECK(page.transport_status == (int32_t)HIOS_VFS_RPC_UNAUTHORIZED);

    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK &&
          node.type == HIOS_VFS_NODE_REGULAR && node.size == 5u);
    CHECK(page.transport_status == (int32_t)HIOS_VFS_RPC_OK);
    CHECK(fake_calls == 1u);

    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    hios_vfs_rpc_sel4_client_retire(&transport);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_init_rejects_overlapping_objects(void)
{
    union {
        hios_vfs_rpc_shared_page_t page;
        hios_vfs_rpc_sel4_transport_t transport;
    } shared_transport;
    hios_vfs_rpc_client_t client;
    memset(&shared_transport, 0, sizeof(shared_transport));
    memset(&client, 0, sizeof(client));
    shared_transport.page.session = 1u;
    shared_transport.page.page_cookie = TEST_COOKIE;
    shared_transport.page.transport_status = (int32_t)HIOS_VFS_RPC_OK;
    shared_transport.page.reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &shared_transport.transport, TEST_ENDPOINT,
        &shared_transport.page) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(shared_transport.page.session == 1u);
    CHECK(shared_transport.page.page_cookie == TEST_COOKIE);
    CHECK(shared_transport.page.reserved == HIOS_VFS_RPC_SERVER_ACTIVE_MARKER);
    CHECK(client.active == 0u);
    return 0;
}

static int test_init_requires_active_server(void)
{
    hios_vfs_rpc_shared_page_t page = {0};
    hios_vfs_rpc_sel4_transport_t transport = {0};
    hios_vfs_rpc_client_t client = {0};
    page.session = 1u;
    page.page_cookie = TEST_COOKIE;
    page.transport_status = (int32_t)HIOS_VFS_RPC_OK;
    page.reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_ENDPOINT, &page) ==
        HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(client.active == 0u);
    return 0;
}

int main(void)
{
    if (test_seL4_rpc_round_trip() != 0) return 1;
    if (test_bad_reply_and_stale_page_fail_closed() != 0) return 1;
    if (test_init_requires_active_server() != 0) return 1;
    if (test_init_ignores_stale_transport_result() != 0) return 1;
    if (test_init_rejects_overlapping_objects() != 0) return 1;
    printf("HIOS_VFS_RPC_SEL4_TRANSPORT_TEST_PASS checks=%u paths=stat/open/read/close failures=bad_reply/stale_page/inactive_server/stale_transport_status badge=kernel_derived\n",
           checks);
    return 0;
}
