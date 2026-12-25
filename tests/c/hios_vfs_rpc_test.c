/* HIOS read-only VFS RPC policy service tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc.h"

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

typedef struct {
    const char *text;
    size_t length;
} fixture_t;

static hios_vfs_status_t fixture_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    if (context == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length == 1u && path[0] == '/') {
        result->type = HIOS_VFS_NODE_DIRECTORY;
        result->size = 0u;
        result->flags = 0u;
        return HIOS_VFS_OK;
    }
    if (path_length == 10u && memcmp(path, "/hello.txt", 10u) == 0) {
        const fixture_t *fixture = context;
        result->type = HIOS_VFS_NODE_REGULAR;
        result->size = fixture->length;
        result->flags = 0x20u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NOT_FOUND;
}

static hios_vfs_status_t fixture_read(
    void *context, const char *path, size_t path_length, uint64_t offset,
    void *destination, size_t capacity, size_t *bytes_read)
{
    if (context == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    if (path_length != 10u || memcmp(path, "/hello.txt", 10u) != 0)
        return HIOS_VFS_NOT_FOUND;
    const fixture_t *fixture = context;
    if (offset >= fixture->length || capacity == 0u)
        return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > fixture->length - offset)
        count = fixture->length - (size_t)offset;
    memcpy(destination, fixture->text + (size_t)offset, count);
    *bytes_read = count;
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t fixture_ops = {
    fixture_stat,
    fixture_read
};

static void request_init(hios_vfs_rpc_request_t *request,
                         hios_vfs_rpc_session_t session,
                         uint64_t sequence, hios_vfs_rpc_opcode_t opcode)
{
    memset(request, 0, sizeof(*request));
    request->magic = HIOS_VFS_RPC_MAGIC;
    request->version = HIOS_VFS_RPC_VERSION;
    request->opcode = (uint32_t)opcode;
    request->sequence = sequence;
    request->session = session;
}

static void request_path(hios_vfs_rpc_request_t *request,
                         const char *path, size_t path_length)
{
    request->path_length = (uint32_t)path_length;
    memcpy(request->path, path, path_length);
}

static int test_ranges_overlap(const void *left, size_t left_bytes,
                                 const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    return a < b + right_bytes && b < a + left_bytes;
}

int main(void)
{
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t server;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_session_t reader = 0u, second_reader = 0u, stat_only = 0u;
    hios_vfs_rpc_file_t file = 0u, revoked_file = 0u;
    hios_vfs_rpc_request_t request;
    hios_vfs_rpc_response_t response;
    fixture_t fixture = { "hello world!", 12u };

    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &fixture_ops,
          &fixture, &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_server_init(NULL, &ns) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, 0u, HIOS_VFS_RPC_RIGHT_ALL,
          &reader) == HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xa11ce),
          HIOS_VFS_RPC_RIGHT_ALL | (1u << 7), &reader) == HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xa11ce),
          HIOS_VFS_RPC_RIGHT_ALL, &reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xa11ce),
          HIOS_VFS_RPC_RIGHT_STAT, &second_reader) == HIOS_VFS_BUSY);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xb0b),
          HIOS_VFS_RPC_RIGHT_ALL, &second_reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xcafe),
          HIOS_VFS_RPC_RIGHT_STAT, &stat_only) == HIOS_VFS_OK);

    request_init(&request, reader, 1u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/hello.txt", 10u);
    fprintf(stderr, "RPC_DIAG server_magic=0x%x ns_magic=0x%x ptr=%p expected=%p req=%p resp=%p sizes=%zu/%zu/%zu overlap_req_resp=%d server_req=%d server_resp=%d ns_req=%d ns_resp=%d\\n",
            (unsigned)server.magic, (unsigned)ns.magic,
            (void *)server.namespace_ref, (void *)&ns,
            (void *)&request, (void *)&response,
            sizeof(server), sizeof(request), sizeof(response),
            test_ranges_overlap(&request,sizeof(request),&response,sizeof(response)),
            test_ranges_overlap(&server,sizeof(server),&request,sizeof(request)),
            test_ranges_overlap(&server,sizeof(server),&response,sizeof(response)),
            test_ranges_overlap(&ns,sizeof(ns),&request,sizeof(request)),
            test_ranges_overlap(&ns,sizeof(ns),&response,sizeof(response)));
    hios_vfs_rpc_status_t diag_status = hios_vfs_rpc_dispatch(
        &server, UINT64_C(0xb0b), &request, &response);
    fprintf(stderr, "RPC_DIAG dispatch=%d response_status=%d\\n",
            (int)diag_status, (int)response.status);
    CHECK(diag_status == HIOS_VFS_RPC_UNAUTHORIZED);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);
    CHECK(response.node_type == HIOS_VFS_NODE_REGULAR);
    CHECK(response.size == 12u && response.flags == 0x20u);

    /* Authenticated sequences are strictly increasing; a replay is rejected. */
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_REPLAY);
    request.sequence = 2u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    /* A stat-only client cannot open a file. */
    request_init(&request, stat_only, 1u, HIOS_VFS_RPC_OP_OPEN);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);
    CHECK(response.file == 0u);

    request_init(&request, reader, 3u, HIOS_VFS_RPC_OP_OPEN);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);
    CHECK(response.file != 0u && response.size == 12u);
    file = response.file;

    /* A different badge/session cannot use another client's file token. */
    request_init(&request, second_reader, 1u, HIOS_VFS_RPC_OP_READ);
    request.file = file;
    request.offset = 0u;
    request.data_length = 12u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xb0b),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);
    CHECK(response.data_length == 0u);

    request_init(&request, reader, 4u, HIOS_VFS_RPC_OP_READ);
    request.file = file;
    request.offset = 6u;
    request.data_length = HIOS_VFS_RPC_MAX_READ_BYTES;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);
    CHECK(response.data_length == 6u);
    CHECK(memcmp(response.data, "world!", 6u) == 0);

    request.sequence = 5u;
    request.offset = 12u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.data_length == 0u);

    request_init(&request, reader, 6u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = file;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    request_init(&request, reader, 7u, HIOS_VFS_RPC_OP_READ);
    request.file = file;
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_STALE_HANDLE);

    /* Revoking a session closes its still-open files before revocation. */
    request_init(&request, reader, 8u, HIOS_VFS_RPC_OP_OPEN);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    revoked_file = response.file;
    CHECK(hios_vfs_rpc_revoke_client(&server, reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    request_init(&request, reader, 9u, HIOS_VFS_RPC_OP_READ);
    request.file = revoked_file;
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_UNAUTHORIZED);
    CHECK(hios_vfs_rpc_revoke_client(&server, reader) == HIOS_VFS_STALE_HANDLE);

    /* Malformed envelopes fail before authentication/dispatch. */
    request_init(&request, second_reader, 2u, HIOS_VFS_RPC_OP_READ);
    request.file = UINT64_C(0x100000001);
    request.data_length = HIOS_VFS_RPC_MAX_READ_BYTES + 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xb0b),
          &request, &response) == HIOS_VFS_RPC_BAD_ENVELOPE);
    request.data_length = 1u;
    request.reserved[1] = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xb0b),
          &request, &response) == HIOS_VFS_RPC_BAD_ENVELOPE);

    CHECK(hios_vfs_rpc_revoke_client(&server, second_reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, stat_only) == HIOS_VFS_OK);

    printf("HIOS_VFS_RPC_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
