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
    if ((path_length == 10u && memcmp(path, "/hello.txt", 10u) == 0) ||
        (path_length == sizeof("/private/app/inside.txt") - 1u &&
         memcmp(path, "/private/app/inside.txt",
                sizeof("/private/app/inside.txt") - 1u) == 0)) {
        const fixture_t *fixture = context;
        result->type = HIOS_VFS_NODE_REGULAR;
        result->size = fixture->length;
        result->flags = 0x20u;
        return HIOS_VFS_OK;
    }
    if (path_length == sizeof("/private/app") - 1u &&
        memcmp(path, "/private/app", sizeof("/private/app") - 1u) == 0) {
        result->type = HIOS_VFS_NODE_DIRECTORY;
        result->size = 0u;
        result->flags = 0u;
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
    if (!((path_length == 10u && memcmp(path, "/hello.txt", 10u) == 0) ||
          (path_length == sizeof("/private/app/inside.txt") - 1u &&
           memcmp(path, "/private/app/inside.txt",
                  sizeof("/private/app/inside.txt") - 1u) == 0)))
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

typedef struct {
    uint8_t open;
    uint8_t read_once;
} fixture_directory_state_t;

static hios_vfs_status_t fixture_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    if (state_bytes < sizeof(fixture_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    ((fixture_directory_state_t *)state)->open = 1u;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t fixture_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    if (context == NULL || path == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    fixture_directory_state_t *directory = state;
    if (directory->open != 1u) return HIOS_VFS_STALE_HANDLE;
    if (directory->read_once != 0u) return HIOS_VFS_END_OF_DIRECTORY;
    const fixture_t *fixture = context;
    memset(result, 0, sizeof(*result));
    result->type = HIOS_VFS_NODE_REGULAR;
    result->size = fixture->length;
    result->flags = 0x20u;
    result->name_length = 9u;
    memcpy(result->name, "hello.txt", 9u);
    result->name[9] = '\0';
    directory->read_once = 1u;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t fixture_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(fixture_directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    fixture_directory_state_t *directory = state;
    if (directory->open != 1u) return HIOS_VFS_STALE_HANDLE;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t fixture_ops = {
    .stat = fixture_stat,
    .read = fixture_read,
    .opendir = fixture_opendir,
    .readdir = fixture_readdir,
    .closedir = fixture_closedir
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
    if (opcode == HIOS_VFS_RPC_OP_OPEN)
        request->open_mode = HIOS_VFS_OPEN_READ;
}

static void request_path(hios_vfs_rpc_request_t *request,
                         const char *path, size_t path_length)
{
    request->path_length = (uint32_t)path_length;
    memcpy(request->path, path, path_length);
}

int main(void)
{
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_session_t reader = 0u, second_reader = 0u, stat_only = 0u;
    hios_vfs_rpc_session_t scoped_reader = 0u, scoped_renamer = 0u;
    hios_vfs_rpc_file_t file = 0u, revoked_file = 0u;
    hios_vfs_rpc_dir_t directory = 0u, revoked_directory = 0u;
    hios_vfs_rpc_request_t request;
    hios_vfs_rpc_response_t response;
    fixture_t fixture = { "hello world!", 12u };

    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &fixture_ops,
          &fixture, &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns, &scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_server_init(NULL, &ns, &scope_store) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, 0u, HIOS_VFS_RPC_RIGHT_ALL,
          &reader) == HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xdead),
          HIOS_VFS_RPC_RIGHT_STAT,
          (hios_vfs_rpc_session_t *)(void *)&server.clients[0].badge) ==
          HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xbeef),
          HIOS_VFS_RPC_RIGHT_STAT,
          (hios_vfs_rpc_session_t *)(void *)&ns.magic) ==
          HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xa11ce),
          HIOS_VFS_RPC_RIGHT_ALL | (1u << 16), &reader) == HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xa11ce),
          HIOS_VFS_RPC_RIGHT_ALL, &reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xa11ce),
          HIOS_VFS_RPC_RIGHT_STAT, &second_reader) == HIOS_VFS_BUSY);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xb0b),
          HIOS_VFS_RPC_RIGHT_ALL, &second_reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, UINT64_C(0xcafe),
          HIOS_VFS_RPC_RIGHT_STAT, &stat_only) == HIOS_VFS_OK);

    static const char app_scope[] = "/private/app";
    const uint32_t scoped_read_rights =
        HIOS_VFS_RPC_RIGHT_STAT | HIOS_VFS_RPC_RIGHT_OPEN |
        HIOS_VFS_RPC_RIGHT_READ | HIOS_VFS_RPC_RIGHT_CLOSE;
    CHECK(hios_vfs_rpc_grant_client_path_scoped(
        &server, UINT64_C(0xd00d), scoped_read_rights, mount_id,
        app_scope, sizeof(app_scope) - 1u, &scoped_reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client_path_scoped(
        &server, UINT64_C(0xd00e), HIOS_VFS_RPC_RIGHT_STAT, mount_id,
        "/private//app", sizeof("/private//app") - 1u,
        &scoped_renamer) == HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client_path_scoped(
        &server, UINT64_C(0xd00e), HIOS_VFS_RPC_RIGHT_STAT, 0u,
        app_scope, sizeof(app_scope) - 1u,
        &scoped_renamer) == HIOS_VFS_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_grant_client_path_scoped(
        &server, UINT64_C(0xd00e), HIOS_VFS_RPC_RIGHT_RENAME, mount_id,
        app_scope, sizeof(app_scope) - 1u, &scoped_renamer) == HIOS_VFS_OK);


    /* Path-prefix scope uses component boundaries and canonical paths. */
    request_init(&request, scoped_reader, 1u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/private/app/inside.txt",
                 sizeof("/private/app/inside.txt") - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK &&
          response.node_type == HIOS_VFS_NODE_REGULAR &&
          response.size == fixture.length);

    request_init(&request, scoped_reader, 2u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/private/application/inside.txt",
                 sizeof("/private/application/inside.txt") - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, scoped_reader, 3u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/private/app2/inside.txt",
                 sizeof("/private/app2/inside.txt") - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, scoped_reader, 4u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/private/app/../secret.txt",
                 sizeof("/private/app/../secret.txt") - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_INVALID_PATH);

    request_init(&request, scoped_reader, 5u, HIOS_VFS_RPC_OP_OPEN);
    request_path(&request, "/private/app/inside.txt",
                 sizeof("/private/app/inside.txt") - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    const hios_vfs_rpc_file_t scoped_file = response.file;

    request_init(&request, scoped_reader, 6u, HIOS_VFS_RPC_OP_READ);
    request.file = scoped_file;
    request.data_length = 12u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK &&
          response.data_length == fixture.length);

    /* RENAME must keep both source and destination below the session prefix. */
    request_init(&request, scoped_renamer, 1u, HIOS_VFS_RPC_OP_RENAME);
    request.path_length = (uint32_t)(sizeof("/private/app/from.txt") - 1u);
    memcpy(request.path, "/private/app/from.txt",
           sizeof("/private/app/from.txt") - 1u);
    request.path2_length = (uint32_t)(sizeof("/private/application/to.txt") - 1u);
    memcpy(request.path2, "/private/application/to.txt",
           sizeof("/private/application/to.txt") - 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00e),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, scoped_reader, 7u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = scoped_file;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xd00d),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    request_init(&request, reader, 1u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xb0b),
          &request, &response) == HIOS_VFS_RPC_UNAUTHORIZED);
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

    /* A stat-only session has STAT authority and none of the other six rights. */
    request_init(&request, stat_only, 1u, HIOS_VFS_RPC_OP_STAT);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 12u);
    request_init(&request, stat_only, 2u, HIOS_VFS_RPC_OP_OPEN);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED && response.file == 0u);
    request_init(&request, stat_only, 3u, HIOS_VFS_RPC_OP_READ);
    request.file = 1u;
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED && response.data_length == 0u);
    request_init(&request, stat_only, 4u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);
    request_init(&request, stat_only, 5u, HIOS_VFS_RPC_OP_OPENDIR);
    request_path(&request, "/", 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);
    request_init(&request, stat_only, 6u, HIOS_VFS_RPC_OP_READDIR);
    request.file = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);
    request_init(&request, stat_only, 7u, HIOS_VFS_RPC_OP_CLOSEDIR);
    request.file = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xcafe),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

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

    /* Directory tokens are typed, owned by a session and revoked with it. */
    request_init(&request, reader, 8u, HIOS_VFS_RPC_OP_OPENDIR);
    request_path(&request, "/", 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    directory = response.file;
    CHECK((directory & (UINT64_C(1) << 63)) != 0u);

    request_init(&request, second_reader, 2u, HIOS_VFS_RPC_OP_READDIR);
    request.file = directory;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xb0b),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, reader, 9u, HIOS_VFS_RPC_OP_READDIR);
    request.file = directory;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.data_length == 9u);
    CHECK(memcmp(response.data, "hello.txt", 9u) == 0);
    CHECK(response.node_type == HIOS_VFS_NODE_REGULAR && response.size == 12u);

    request_init(&request, reader, 10u, HIOS_VFS_RPC_OP_READDIR);
    request.file = directory;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_END_OF_DIRECTORY &&
          response.data_length == 0u);

    request_init(&request, reader, 11u, HIOS_VFS_RPC_OP_CLOSEDIR);
    request.file = directory;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);

    request_init(&request, reader, 12u, HIOS_VFS_RPC_OP_READDIR);
    request.file = directory;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_STALE_HANDLE);

    /* Revocation closes both an open directory and an open file. */
    request_init(&request, reader, 13u, HIOS_VFS_RPC_OP_OPENDIR);
    request_path(&request, "/", 1u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    revoked_directory = response.file;

    request_init(&request, reader, 14u, HIOS_VFS_RPC_OP_OPEN);
    request_path(&request, "/hello.txt", 10u);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, &response) == HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    revoked_file = response.file;
    CHECK(revoked_file != revoked_directory);
    CHECK(hios_vfs_rpc_revoke_client(&server, reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    request_init(&request, reader, 15u, HIOS_VFS_RPC_OP_READDIR);
    request.file = revoked_directory;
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
    request.reserved = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xb0b),
          &request, &response) == HIOS_VFS_RPC_BAD_ENVELOPE);

    CHECK(hios_vfs_rpc_revoke_client(&server, second_reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, stat_only) == HIOS_VFS_OK);

    /* Session and RPC handle generations retire rather than wrapping. */
    {
        hios_vfs_namespace_t rollover_ns;
        hios_vfs_rpc_server_t rollover_server;
        hios_vfs_rpc_scope_store_t rollover_scope_store;
        hios_vfs_mount_id_t rollover_mount;
        hios_vfs_rpc_session_t rollover_session;
        hios_vfs_rpc_request_t rollover_request;
        hios_vfs_rpc_response_t rollover_response;
        fixture_t rollover_fixture = { "hello world!", 12u };
        hios_vfs_namespace_init(&rollover_ns);
        CHECK(hios_vfs_namespace_mount(&rollover_ns, "/", 1u, &fixture_ops,
              &rollover_fixture, &rollover_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_server_init(&rollover_server, &rollover_ns, &rollover_scope_store) == HIOS_VFS_RPC_OK);
        rollover_server.clients[0].generation = UINT32_MAX;
        CHECK(hios_vfs_rpc_grant_client(&rollover_server, UINT64_C(0xf001),
              HIOS_VFS_RPC_RIGHT_ALL, &rollover_session) == HIOS_VFS_OK);
        CHECK((uint32_t)(rollover_session >> 32) == UINT32_MAX);
        CHECK(hios_vfs_rpc_revoke_client(&rollover_server, rollover_session) == HIOS_VFS_OK);
        CHECK(rollover_server.clients[0].retired == 1u);
        CHECK(hios_vfs_rpc_grant_client(&rollover_server, UINT64_C(0xf002),
              HIOS_VFS_RPC_RIGHT_ALL, &rollover_session) == HIOS_VFS_OK);
        CHECK((uint32_t)rollover_session == 2u);

        rollover_server.files[0].generation = UINT32_C(0x7fffffff);
        request_init(&rollover_request, rollover_session, 1u, HIOS_VFS_RPC_OP_OPEN);
        request_path(&rollover_request, "/hello.txt", 10u);
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK(rollover_response.status == HIOS_VFS_OK);
        CHECK((uint32_t)(rollover_response.file >> 32) == UINT32_C(0x7fffffff));
        request_init(&rollover_request, rollover_session, 2u, HIOS_VFS_RPC_OP_CLOSE);
        rollover_request.file = rollover_response.file;
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK(rollover_server.files[0].retired == 1u);
        request_init(&rollover_request, rollover_session, 3u, HIOS_VFS_RPC_OP_OPEN);
        request_path(&rollover_request, "/hello.txt", 10u);
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK((uint32_t)rollover_response.file == 2u);
        request_init(&rollover_request, rollover_session, 4u, HIOS_VFS_RPC_OP_CLOSE);
        rollover_request.file = rollover_response.file;
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);

        rollover_server.directories[0].generation = UINT32_C(0x7fffffff);
        request_init(&rollover_request, rollover_session, 5u, HIOS_VFS_RPC_OP_OPENDIR);
        request_path(&rollover_request, "/", 1u);
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK((rollover_response.file & (UINT64_C(1) << 63)) != 0u);
        CHECK(((rollover_response.file >> 32) & UINT64_C(0x7fffffff)) ==
              UINT64_C(0x7fffffff));
        request_init(&rollover_request, rollover_session, 6u, HIOS_VFS_RPC_OP_CLOSEDIR);
        rollover_request.file = rollover_response.file;
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK(rollover_server.directories[0].retired == 1u);
        request_init(&rollover_request, rollover_session, 7u, HIOS_VFS_RPC_OP_OPENDIR);
        request_path(&rollover_request, "/", 1u);
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK((uint32_t)rollover_response.file == 2u);
        request_init(&rollover_request, rollover_session, 8u, HIOS_VFS_RPC_OP_CLOSEDIR);
        rollover_request.file = rollover_response.file;
        CHECK(hios_vfs_rpc_dispatch(&rollover_server, UINT64_C(0xf002),
              &rollover_request, &rollover_response) == HIOS_VFS_RPC_OK);
        CHECK(hios_vfs_rpc_revoke_client(&rollover_server, rollover_session) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&rollover_ns, rollover_mount) == HIOS_VFS_OK);
    }

    /* The fixed session table rejects the ninth active client without aliasing. */
    {
        hios_vfs_namespace_t capacity_ns;
        hios_vfs_rpc_server_t capacity_server;
        hios_vfs_rpc_scope_store_t capacity_scope_store;
        hios_vfs_mount_id_t capacity_mount;
        hios_vfs_rpc_session_t sessions[HIOS_VFS_RPC_MAX_CLIENTS];
        hios_vfs_rpc_session_t overflow_session;
        fixture_t capacity_fixture = { "hello world!", 12u };
        hios_vfs_namespace_init(&capacity_ns);
        CHECK(hios_vfs_namespace_mount(&capacity_ns, "/", 1u, &fixture_ops,
              &capacity_fixture, &capacity_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_server_init(&capacity_server, &capacity_ns, &capacity_scope_store) == HIOS_VFS_RPC_OK);
        for (uint64_t i = 0u; i < HIOS_VFS_RPC_MAX_CLIENTS; ++i)
            CHECK(hios_vfs_rpc_grant_client(&capacity_server, i + 1u,
                  HIOS_VFS_RPC_RIGHT_STAT, &sessions[i]) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_grant_client(&capacity_server, UINT64_C(0x999),
              HIOS_VFS_RPC_RIGHT_STAT, &overflow_session) == HIOS_VFS_NO_CAPACITY);
        for (size_t i = 0u; i < HIOS_VFS_RPC_MAX_CLIENTS; ++i)
            CHECK(hios_vfs_rpc_revoke_client(&capacity_server, sessions[i]) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_OK);
    }

    /* RPC handle-table exhaustion rolls back the just-opened namespace object. */
    {
        hios_vfs_namespace_t capacity_ns;
        hios_vfs_rpc_server_t capacity_server;
        hios_vfs_rpc_scope_store_t capacity_scope_store;
        hios_vfs_mount_id_t capacity_mount;
        hios_vfs_rpc_session_t capacity_session;
        hios_vfs_rpc_request_t capacity_request;
        hios_vfs_rpc_response_t capacity_response;
        fixture_t capacity_fixture = { "hello world!", 12u };
        hios_vfs_namespace_init(&capacity_ns);
        CHECK(hios_vfs_namespace_mount(&capacity_ns, "/", 1u, &fixture_ops,
              &capacity_fixture, &capacity_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_server_init(&capacity_server, &capacity_ns, &capacity_scope_store) == HIOS_VFS_RPC_OK);
        CHECK(hios_vfs_rpc_grant_client(&capacity_server, UINT64_C(0xc001),
              HIOS_VFS_RPC_RIGHT_ALL, &capacity_session) == HIOS_VFS_OK);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
            capacity_server.files[i].active = 1u;
            capacity_server.files[i].owner_slot = 0u;
            capacity_server.files[i].owner_generation = 1u;
        }
        request_init(&capacity_request, capacity_session, 1u, HIOS_VFS_RPC_OP_OPEN);
        request_path(&capacity_request, "/hello.txt", 10u);
        CHECK(hios_vfs_rpc_dispatch(&capacity_server, UINT64_C(0xc001),
              &capacity_request, &capacity_response) == HIOS_VFS_RPC_OK);
        CHECK(capacity_response.status == HIOS_VFS_NO_CAPACITY);
        CHECK(capacity_ns.mounts[0].open_handles == 0u);
        CHECK(hios_vfs_rpc_revoke_client(&capacity_server, capacity_session) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_OK);
    }
    {
        hios_vfs_namespace_t capacity_ns;
        hios_vfs_rpc_server_t capacity_server;
        hios_vfs_rpc_scope_store_t capacity_scope_store;
        hios_vfs_mount_id_t capacity_mount;
        hios_vfs_rpc_session_t capacity_session;
        hios_vfs_rpc_request_t capacity_request;
        hios_vfs_rpc_response_t capacity_response;
        fixture_t capacity_fixture = { "hello world!", 12u };
        hios_vfs_namespace_init(&capacity_ns);
        CHECK(hios_vfs_namespace_mount(&capacity_ns, "/", 1u, &fixture_ops,
              &capacity_fixture, &capacity_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_server_init(&capacity_server, &capacity_ns, &capacity_scope_store) == HIOS_VFS_RPC_OK);
        CHECK(hios_vfs_rpc_grant_client(&capacity_server, UINT64_C(0xc002),
              HIOS_VFS_RPC_RIGHT_ALL, &capacity_session) == HIOS_VFS_OK);
        for (size_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
            capacity_server.directories[i].active = 1u;
            capacity_server.directories[i].owner_slot = 0u;
            capacity_server.directories[i].owner_generation = 1u;
        }
        request_init(&capacity_request, capacity_session, 1u, HIOS_VFS_RPC_OP_OPENDIR);
        request_path(&capacity_request, "/", 1u);
        CHECK(hios_vfs_rpc_dispatch(&capacity_server, UINT64_C(0xc002),
              &capacity_request, &capacity_response) == HIOS_VFS_RPC_OK);
        CHECK(capacity_response.status == HIOS_VFS_NO_CAPACITY);
        CHECK(capacity_ns.mounts[0].open_handles == 0u);
        CHECK(hios_vfs_rpc_revoke_client(&capacity_server, capacity_session) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&capacity_ns, capacity_mount) == HIOS_VFS_OK);
    }

    /* Server, namespace and packet objects must never alias. */
    {
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_rpc_server_t) +
                                sizeof(hios_vfs_namespace_t) + 32u];
        } overlap_storage;
        const size_t offset =
            (sizeof(hios_vfs_rpc_server_t) - 1u) &
            ~((size_t)_Alignof(max_align_t) - 1u);
        hios_vfs_rpc_server_t *overlap_server =
            (hios_vfs_rpc_server_t *)(void *)overlap_storage.bytes;
        hios_vfs_namespace_t *overlap_namespace =
            (hios_vfs_namespace_t *)(void *)(overlap_storage.bytes + offset);
        hios_vfs_rpc_scope_store_t overlap_scope_store;
        hios_vfs_namespace_init(overlap_namespace);
        CHECK(hios_vfs_rpc_server_init(overlap_server, overlap_namespace, &overlap_scope_store) ==
              HIOS_VFS_RPC_BAD_ARGUMENT);
    }
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          (const hios_vfs_rpc_request_t *)(const void *)&server,
          &response) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, (hios_vfs_rpc_response_t *)(void *)&server) ==
          HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
          &request, (hios_vfs_rpc_response_t *)(void *)&ns) ==
          HIOS_VFS_RPC_BAD_ARGUMENT);
    {
        union {
            max_align_t alignment;
            unsigned char bytes[sizeof(hios_vfs_rpc_request_t) +
                                sizeof(hios_vfs_rpc_response_t) + 32u];
        } packet_storage;
        hios_vfs_rpc_request_t *overlap_request =
            (hios_vfs_rpc_request_t *)(void *)packet_storage.bytes;
        hios_vfs_rpc_response_t *overlap_response =
            (hios_vfs_rpc_response_t *)(void *)(
                packet_storage.bytes + _Alignof(max_align_t));
        request_init(overlap_request, reader, 100u, HIOS_VFS_RPC_OP_STAT);
        request_path(overlap_request, "/hello.txt", 10u);
        CHECK(hios_vfs_rpc_dispatch(&server, UINT64_C(0xa11ce),
              overlap_request, overlap_response) == HIOS_VFS_RPC_BAD_ARGUMENT);
    }

    /*
     * A client token from an earlier VFS server incarnation must remain
     * invalid even if the replacement server reuses the same badge and slot.
     * This models a VFS restart while an old client endpoint may still exist.
     */
    {
        hios_vfs_namespace_t old_ns, new_ns;
        hios_vfs_rpc_server_t old_server, new_server;
        hios_vfs_rpc_scope_store_t old_scope_store, new_scope_store;
        hios_vfs_mount_id_t old_mount = 0u, new_mount = 0u;
        hios_vfs_rpc_session_t old_session = 0u, new_session = 0u;
        hios_vfs_rpc_request_t restart_request;
        hios_vfs_rpc_response_t restart_response;
        fixture_t old_fixture = { "old instance", 12u };
        fixture_t new_fixture = { "new instance", 12u };
        const uint64_t reused_badge = UINT64_C(0xd00d);

        hios_vfs_namespace_init(&old_ns);
        hios_vfs_namespace_init(&new_ns);
        CHECK(hios_vfs_namespace_mount(&old_ns, "/", 1u, &fixture_ops,
              &old_fixture, &old_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_mount(&new_ns, "/", 1u, &fixture_ops,
              &new_fixture, &new_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_server_init_incarnation(
              &old_server, &old_ns, &old_scope_store, 17u) == HIOS_VFS_RPC_OK);
        CHECK(hios_vfs_rpc_server_init_incarnation(
              &new_server, &new_ns, &new_scope_store, 18u) == HIOS_VFS_RPC_OK);
        CHECK(hios_vfs_rpc_grant_client(
              &old_server, reused_badge, HIOS_VFS_RPC_RIGHT_ALL,
              &old_session) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_grant_client(
              &new_server, reused_badge, HIOS_VFS_RPC_RIGHT_ALL,
              &new_session) == HIOS_VFS_OK);
        CHECK(old_session != 0u && new_session != 0u &&
              old_session != new_session);
        CHECK((uint32_t)(old_session >> 32) == 17u);
        CHECK((uint32_t)(new_session >> 32) == 18u);

        request_init(&restart_request, old_session, 1u, HIOS_VFS_RPC_OP_STAT);
        request_path(&restart_request, "/hello.txt", 10u);
        CHECK(hios_vfs_rpc_dispatch(
              &new_server, reused_badge, &restart_request,
              &restart_response) == HIOS_VFS_RPC_UNAUTHORIZED);
        CHECK(restart_response.status == HIOS_VFS_PERMISSION_DENIED);

        request_init(&restart_request, new_session, 1u, HIOS_VFS_RPC_OP_STAT);
        request_path(&restart_request, "/hello.txt", 10u);
        CHECK(hios_vfs_rpc_dispatch(
              &new_server, reused_badge, &restart_request,
              &restart_response) == HIOS_VFS_RPC_OK);
        CHECK(restart_response.status == HIOS_VFS_OK);

        CHECK(hios_vfs_rpc_revoke_client(&old_server, old_session) == HIOS_VFS_OK);
        CHECK(hios_vfs_rpc_revoke_client(&new_server, new_session) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&old_ns, old_mount) == HIOS_VFS_OK);
        CHECK(hios_vfs_namespace_unmount(&new_ns, new_mount) == HIOS_VFS_OK);
    }

    printf("HIOS_VFS_RPC_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
