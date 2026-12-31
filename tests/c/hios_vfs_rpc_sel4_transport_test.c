/* Host tests for the asynchronous seL4 VFS Notification adapter. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc_sel4_transport.h"

#include <stdio.h>
#include <string.h>

#define TEST_REQUEST_NOTIFICATION ((seL4_CPtr)0x55u)
#define TEST_REPLY_NOTIFICATION ((seL4_CPtr)0x66u)
#define TEST_REPLY_BADGE ((seL4_Word)0xb221u)
#define TEST_BADGE UINT64_C(0xb22)
#define TEST_COOKIE UINT64_C(0x564653434c493031)
#define TEST_GENERATION UINT64_C(9)

typedef struct { const char *bytes; size_t length; } fixture_t;

static hios_vfs_rpc_server_t *fake_server;
static volatile hios_vfs_rpc_shared_page_t *fake_page;
static uint64_t fake_badge;
static uint32_t fake_calls;
static uint8_t fake_no_reply;
static uint8_t fake_badge_mismatch;
static uint8_t fake_end_service;
static uint8_t fake_reply_pending;
static seL4_Word fake_reply_badge;

static unsigned checks;
#define CHECK(x) do { \
    ++checks; \
    if (!(x)) { \
        fprintf(stderr, "FAIL %s:%d: %s\\n", __FILE__, __LINE__, #x); \
        return 1; \
    } \
} while (0)

void seL4_Signal(seL4_CPtr notification)
{
    if (notification != TEST_REQUEST_NOTIFICATION ||
        fake_server == NULL || fake_page == NULL)
        return;

    ++fake_calls;
    if (fake_no_reply != 0u) return;

    const hios_vfs_rpc_status_t status = hios_vfs_rpc_dispatch(
        fake_server, fake_badge,
        (const hios_vfs_rpc_request_t *)(const void *)&fake_page->request,
        (hios_vfs_rpc_response_t *)(void *)&fake_page->response);
    fake_page->transport_status = (int32_t)status;
    fake_page->response_generation = fake_page->service_generation;
    fake_page->response_sequence = fake_page->request_sequence;
    if (fake_end_service != 0u)
        fake_page->reserved = HIOS_VFS_RPC_SERVER_DONE_MARKER;
    fake_reply_badge = fake_badge_mismatch != 0u
        ? (seL4_Word)0xc441u : TEST_REPLY_BADGE;
    fake_reply_pending = 1u;
}

seL4_MessageInfo_t seL4_Poll(
    seL4_CPtr notification, seL4_Word *sender)
{
    if (sender == NULL) return seL4_MessageInfo_new(0u, 0u, 0u, 0u);
    *sender = 0u;
    if (notification == TEST_REPLY_NOTIFICATION && fake_reply_pending != 0u) {
        *sender = fake_reply_badge;
        fake_reply_pending = 0u;
    }
    return seL4_MessageInfo_new(0u, 0u, 0u, 0u);
}

void seL4_Yield(void) { }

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
    hios_vfs_rpc_session_t *session,
    hios_vfs_rpc_shared_page_t *page)
{
    hios_vfs_namespace_init(ns);
    if (hios_vfs_namespace_mount(ns, "/", 1u, &fixture_ops, fixture,
                                 mount_id) != HIOS_VFS_OK ||
        hios_vfs_rpc_server_init(server, ns) != HIOS_VFS_RPC_OK ||
        hios_vfs_rpc_grant_client(
            server, TEST_BADGE,
            HIOS_VFS_RPC_RIGHT_STAT | HIOS_VFS_RPC_RIGHT_OPEN |
            HIOS_VFS_RPC_RIGHT_READ | HIOS_VFS_RPC_RIGHT_CLOSE,
            session) != HIOS_VFS_OK)
        return -1;

    memset(page, 0, sizeof(*page));
    page->session = *session;
    page->page_cookie = TEST_COOKIE;
    page->service_generation = TEST_GENERATION;
    page->transport_status = (int32_t)HIOS_VFS_RPC_OK;
    page->reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    fake_server = server;
    fake_page = page;
    fake_badge = TEST_BADGE;
    fake_calls = 0u;
    fake_no_reply = 0u;
    fake_badge_mismatch = 0u;
    fake_end_service = 0u;
    fake_reply_pending = 0u;
    fake_reply_badge = 0u;
    return 0;
}

static hios_vfs_rpc_status_t init_client(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_sel4_transport_t *transport,
    hios_vfs_rpc_shared_page_t *page)
{
    return hios_vfs_rpc_sel4_client_init(
        client, transport,
        TEST_REQUEST_NOTIFICATION, TEST_REPLY_NOTIFICATION,
        TEST_REPLY_BADGE, TEST_GENERATION, page);
}

static int test_request_deadline_window_is_bounded(void)
{
    const uint64_t now = UINT64_C(100);
    CHECK(hios_vfs_rpc_deadline_is_within_window(
        now, now + HIOS_VFS_RPC_TIMEOUT_TICKS));
    CHECK(hios_vfs_rpc_deadline_is_within_window(now, now + 1u));
    CHECK(!hios_vfs_rpc_deadline_is_within_window(now, now));
    CHECK(!hios_vfs_rpc_deadline_is_within_window(now, now - 1u));
    CHECK(!hios_vfs_rpc_deadline_is_within_window(
        now, now + HIOS_VFS_RPC_TIMEOUT_TICKS + 1u));
    CHECK(!hios_vfs_rpc_deadline_is_within_window(
        now, now + UINT64_C(0x8000000000000001)));

    const uint64_t near_wrap = UINT64_MAX - 2u;
    CHECK(hios_vfs_rpc_deadline_is_within_window(
        near_wrap, near_wrap + 5u));
    return 0;
}

static int test_async_round_trip(void)
{
    fixture_t fixture = {"hello", 5u};
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_sel4_transport_t transport;
    hios_vfs_rpc_client_t client;
    hios_vfs_node_t node = {0};
    hios_vfs_rpc_file_t file = 0u;
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;
    char buffer[8] = {0};
    size_t bytes_read = 0u;

    CHECK(setup(&fixture, &ns, &mount_id, &server, &session, &page) == 0);
    CHECK(init_client(&client, &transport, &page) == HIOS_VFS_RPC_OK);
    CHECK(transport.session == session &&
          transport.page_cookie == TEST_COOKIE &&
          transport.service_generation == TEST_GENERATION);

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
    CHECK(page.request_sequence == 4u && page.response_sequence == 4u);
    CHECK(page.request_state == HIOS_VFS_RPC_REQUEST_IDLE &&
          page.quarantined == 0u);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    hios_vfs_rpc_sel4_client_retire(&transport);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_bad_reply_and_stale_page_quarantine(void)
{
    fixture_t fixture = {"hello", 5u};
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_sel4_transport_t transport;
    hios_vfs_rpc_client_t client;
    hios_vfs_node_t node = {0};
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;

    CHECK(setup(&fixture, &ns, &mount_id, &server, &session, &page) == 0);
    CHECK(init_client(&client, &transport, &page) == HIOS_VFS_RPC_OK);
    fake_badge_mismatch = 1u;
    const uint32_t before_bad_reply = fake_calls;
    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_STALE_RESPONSE);
    CHECK(client.active == 0u && fake_calls == before_bad_reply + 1u);
    CHECK(page.quarantined == 1u &&
          page.request_state == HIOS_VFS_RPC_REQUEST_TIMED_OUT);
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_REQUEST_NOTIFICATION,
        TEST_REPLY_NOTIFICATION, TEST_REPLY_BADGE, TEST_GENERATION, &page) ==
        HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    hios_vfs_rpc_sel4_client_retire(&transport);

    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_timeout_quarantines_shared_page(void)
{
    fixture_t fixture = {"hello", 5u};
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_shared_page_t page;
    hios_vfs_rpc_sel4_transport_t transport;
    hios_vfs_rpc_client_t client;
    hios_vfs_node_t node = {0};
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;

    CHECK(setup(&fixture, &ns, &mount_id, &server, &session, &page) == 0);
    CHECK(init_client(&client, &transport, &page) == HIOS_VFS_RPC_OK);
    fake_no_reply = 1u;
    transport.timeout_ticks = 1u;
    transport.max_polls = 8u;
    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_TIMEOUT);
    CHECK(client.active == 0u && transport.quarantined == 1u);
    CHECK(page.quarantined == 1u &&
          page.request_state == HIOS_VFS_RPC_REQUEST_TIMED_OUT);
    const uint32_t before = fake_calls;
    CHECK(hios_vfs_rpc_client_stat(
        &client, "/hello.txt", 10u, &node, &operation_status) ==
        HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(fake_calls == before);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    hios_vfs_rpc_sel4_client_retire(&transport);
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_REQUEST_NOTIFICATION,
        TEST_REPLY_NOTIFICATION, TEST_REPLY_BADGE, TEST_GENERATION, &page) ==
        HIOS_VFS_RPC_BAD_ARGUMENT);

    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_stale_service_generation_and_overlap_rejected(void)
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
    shared_transport.page.service_generation = TEST_GENERATION;
    shared_transport.page.transport_status = (int32_t)HIOS_VFS_RPC_OK;
    shared_transport.page.reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &shared_transport.transport,
        TEST_REQUEST_NOTIFICATION, TEST_REPLY_NOTIFICATION,
        TEST_REPLY_BADGE, TEST_GENERATION, &shared_transport.page) ==
        HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(shared_transport.page.session == 1u);
    CHECK(shared_transport.page.page_cookie == TEST_COOKIE);
    CHECK(shared_transport.page.reserved == HIOS_VFS_RPC_SERVER_ACTIVE_MARKER);
    CHECK(client.active == 0u);
    return 0;
}

static int test_init_requires_active_server_and_matching_generation(void)
{
    hios_vfs_rpc_shared_page_t page = {0};
    hios_vfs_rpc_sel4_transport_t transport = {0};
    hios_vfs_rpc_client_t client = {0};
    page.session = 1u;
    page.page_cookie = TEST_COOKIE;
    page.service_generation = TEST_GENERATION;
    page.transport_status = (int32_t)HIOS_VFS_RPC_OK;
    page.reserved = HIOS_VFS_RPC_SERVER_READY_MARKER;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_REQUEST_NOTIFICATION,
        TEST_REPLY_NOTIFICATION, TEST_REPLY_BADGE,
        TEST_GENERATION, &page) == HIOS_VFS_RPC_BAD_ARGUMENT);
    page.reserved = HIOS_VFS_RPC_SERVER_ACTIVE_MARKER;
    CHECK(hios_vfs_rpc_sel4_client_init(
        &client, &transport, TEST_REQUEST_NOTIFICATION,
        TEST_REPLY_NOTIFICATION, TEST_REPLY_BADGE,
        TEST_GENERATION + 1u, &page) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(client.active == 0u);
    return 0;
}

int main(void)
{
    if (test_request_deadline_window_is_bounded() != 0) return 1;
    if (test_async_round_trip() != 0) return 1;
    if (test_bad_reply_and_stale_page_quarantine() != 0) return 1;
    if (test_timeout_quarantines_shared_page() != 0) return 1;
    if (test_stale_service_generation_and_overlap_rejected() != 0) return 1;
    if (test_init_requires_active_server_and_matching_generation() != 0)
        return 1;
    printf("HIOS_VFS_RPC_SEL4_ASYNC_TRANSPORT_TEST_PASS checks=%u requests=notify replies=private-notification timeout=quarantine stale-generation=rejected\\n",
           checks);
    return 0;
}
