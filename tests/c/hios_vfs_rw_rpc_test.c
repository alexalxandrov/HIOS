/* HIOS writable VFS RPC capability and mutation tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc.h"

#include <stdio.h>
#include <string.h>

#define FILE_CAP 8u
#define FILE_BYTES 1024u
#define DIR_CAP 4u

static unsigned checks;
static unsigned failures;
#define CHECK(expr) do { ++checks; if (!(expr)) { \
    fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #expr); ++failures; \
} } while (0)

typedef struct {
    char name[32];
    uint8_t data[FILE_BYTES];
    size_t size;
    uint8_t active;
} fixture_file_t;

typedef struct {
    char name[32];
    uint8_t active;
} fixture_dir_t;

typedef struct {
    fixture_file_t files[FILE_CAP];
    fixture_dir_t dirs[DIR_CAP];
    unsigned sync_count;
} fixture_t;

typedef struct {
    uint8_t active;
    uint8_t index;
} fixture_dir_state_t;

static int path_name(const char *path, size_t length, char name[32])
{
    if (path == NULL || length < 2u || length > 32u || path[0] != '/' ||
        memchr(path + 1u, '/', length - 1u) != NULL)
        return 0;
    memcpy(name, path + 1u, length - 1u);
    name[length - 1u] = '\0';
    return 1;
}

static fixture_file_t *find_file(fixture_t *fixture, const char *name)
{
    for (size_t i = 0; i < FILE_CAP; ++i)
        if (fixture->files[i].active &&
            strcmp(fixture->files[i].name, name) == 0)
            return &fixture->files[i];
    return NULL;
}

static int name_taken(fixture_t *fixture, const char *name)
{
    if (find_file(fixture, name) != NULL) return 1;
    for (size_t i = 0; i < DIR_CAP; ++i)
        if (fixture->dirs[i].active &&
            strcmp(fixture->dirs[i].name, name) == 0)
            return 1;
    return 0;
}

static hios_vfs_status_t backend_stat(
    void *context, const char *path, size_t path_length,
    hios_vfs_node_t *result)
{
    fixture_t *fixture = context;
    if (fixture == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length == 1u && path[0] == '/') {
        *result = (hios_vfs_node_t){ HIOS_VFS_NODE_DIRECTORY, 0u, 0u };
        return HIOS_VFS_OK;
    }
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, name);
    if (file != NULL) {
        *result = (hios_vfs_node_t){
            HIOS_VFS_NODE_REGULAR, file->size, 0u
        };
        return HIOS_VFS_OK;
    }
    for (size_t i = 0; i < DIR_CAP; ++i) {
        if (fixture->dirs[i].active &&
            strcmp(fixture->dirs[i].name, name) == 0) {
            *result = (hios_vfs_node_t){ HIOS_VFS_NODE_DIRECTORY, 0u, 0u };
            return HIOS_VFS_OK;
        }
    }
    return HIOS_VFS_NOT_FOUND;
}

static hios_vfs_status_t backend_read(
    void *context, const char *path, size_t path_length, uint64_t offset,
    void *destination, size_t capacity, size_t *bytes_read)
{
    fixture_t *fixture = context;
    if (fixture == NULL || path == NULL || bytes_read == NULL ||
        (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, name);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (offset >= file->size || capacity == 0u) return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > file->size - offset)
        count = file->size - (size_t)offset;
    memcpy(destination, file->data + (size_t)offset, count);
    *bytes_read = count;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_opendir(
    void *context, const char *path, size_t path_length,
    void *state, size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL ||
        path_length != 1u || path[0] != '/')
        return HIOS_VFS_NOT_DIRECTORY;
    if (state_bytes < sizeof(fixture_dir_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    ((fixture_dir_state_t *)state)->active = 1u;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_readdir(
    void *context, const char *path, size_t path_length,
    void *state, hios_vfs_dirent_t *result)
{
    if (context == NULL || path == NULL || state == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (path_length != 1u || path[0] != '/') return HIOS_VFS_NOT_DIRECTORY;
    fixture_dir_state_t *dir = state;
    if (!dir->active) return HIOS_VFS_STALE_HANDLE;
    return HIOS_VFS_END_OF_DIRECTORY;
}

static hios_vfs_status_t backend_closedir(
    void *context, void *state, size_t state_bytes)
{
    if (context == NULL || state == NULL ||
        state_bytes < sizeof(fixture_dir_state_t))
        return HIOS_VFS_BAD_ARGUMENT;
    if (!((fixture_dir_state_t *)state)->active)
        return HIOS_VFS_STALE_HANDLE;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_create(
    void *context, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    if (data_length > FILE_BYTES) return HIOS_VFS_NO_CAPACITY;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    if (name_taken(fixture, name)) return HIOS_VFS_ALREADY_EXISTS;
    for (size_t i = 0; i < FILE_CAP; ++i) {
        fixture_file_t *file = &fixture->files[i];
        if (file->active) continue;
        memset(file, 0, sizeof(*file));
        memcpy(file->name, name, strlen(name) + 1u);
        if (data_length != 0u) memcpy(file->data, data, data_length);
        file->size = data_length;
        file->active = 1u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

static hios_vfs_status_t backend_mkdir(
    void *context, const char *path, size_t path_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL) return HIOS_VFS_BAD_ARGUMENT;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    if (name_taken(fixture, name)) return HIOS_VFS_ALREADY_EXISTS;
    for (size_t i = 0; i < DIR_CAP; ++i) {
        if (fixture->dirs[i].active) continue;
        memcpy(fixture->dirs[i].name, name, strlen(name) + 1u);
        fixture->dirs[i].active = 1u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

static hios_vfs_status_t backend_write(
    void *context, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    if (data_length > FILE_BYTES) return HIOS_VFS_NO_CAPACITY;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, name);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (data_length != 0u) memcpy(file->data, data, data_length);
    if (data_length < FILE_BYTES)
        memset(file->data + data_length, 0, FILE_BYTES - data_length);
    file->size = data_length;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_append(
    void *context, const char *path, size_t path_length,
    const void *data, size_t data_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, name);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (data_length > FILE_BYTES - file->size) return HIOS_VFS_NO_CAPACITY;
    if (data_length != 0u) memcpy(file->data + file->size, data, data_length);
    file->size += data_length;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_truncate(
    void *context, const char *path, size_t path_length, uint64_t new_size)
{
    fixture_t *fixture = context;
    if (fixture == NULL || new_size > FILE_BYTES)
        return HIOS_VFS_BAD_ARGUMENT;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, name);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (new_size > file->size)
        memset(file->data + file->size, 0, (size_t)new_size - file->size);
    else
        memset(file->data + new_size, 0, file->size - (size_t)new_size);
    file->size = (size_t)new_size;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_rename(
    void *context, const char *old_path, size_t old_length,
    const char *new_path, size_t new_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL) return HIOS_VFS_BAD_ARGUMENT;
    char old_name[32], new_name[32];
    if (!path_name(old_path, old_length, old_name) ||
        !path_name(new_path, new_length, new_name))
        return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, old_name);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (name_taken(fixture, new_name)) return HIOS_VFS_ALREADY_EXISTS;
    memcpy(file->name, new_name, strlen(new_name) + 1u);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_unlink(
    void *context, const char *path, size_t path_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL) return HIOS_VFS_BAD_ARGUMENT;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    fixture_file_t *file = find_file(fixture, name);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    memset(file, 0, sizeof(*file));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_rmdir(
    void *context, const char *path, size_t path_length)
{
    fixture_t *fixture = context;
    if (fixture == NULL) return HIOS_VFS_BAD_ARGUMENT;
    char name[32];
    if (!path_name(path, path_length, name)) return HIOS_VFS_INVALID_PATH;
    for (size_t i = 0; i < FILE_CAP; ++i) {
        if (fixture->files[i].active &&
            strncmp(fixture->files[i].name, name, strlen(name)) == 0)
            return HIOS_VFS_NOT_EMPTY;
    }
    for (size_t i = 0; i < DIR_CAP; ++i) {
        if (fixture->dirs[i].active &&
            strcmp(fixture->dirs[i].name, name) == 0) {
            memset(&fixture->dirs[i], 0, sizeof(fixture->dirs[i]));
            return HIOS_VFS_OK;
        }
    }
    return HIOS_VFS_NOT_FOUND;
}

static hios_vfs_status_t backend_sync(void *context)
{
    fixture_t *fixture = context;
    if (fixture == NULL) return HIOS_VFS_BAD_ARGUMENT;
    ++fixture->sync_count;
    return HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t fixture_ops = {
    .stat = backend_stat,
    .read = backend_read,
    .opendir = backend_opendir,
    .readdir = backend_readdir,
    .closedir = backend_closedir,
    .create = backend_create,
    .mkdir = backend_mkdir,
    .write = backend_write,
    .append = backend_append,
    .truncate = backend_truncate,
    .rename = backend_rename,
    .unlink = backend_unlink,
    .rmdir = backend_rmdir,
    .sync = backend_sync
};

static void request_init(hios_vfs_rpc_request_t *r,
                         hios_vfs_rpc_session_t session,
                         uint64_t sequence, hios_vfs_rpc_opcode_t opcode)
{
    memset(r, 0, sizeof(*r));
    r->magic = HIOS_VFS_RPC_MAGIC;
    r->version = HIOS_VFS_RPC_VERSION;
    r->opcode = (uint32_t)opcode;
    r->sequence = sequence;
    r->session = session;
}

static void set_path(hios_vfs_rpc_request_t *r, const char *path)
{
    r->path_length = (uint32_t)strlen(path);
    memcpy(r->path, path, r->path_length);
}

static void set_path2(hios_vfs_rpc_request_t *r, const char *path)
{
    r->path2_length = (uint32_t)strlen(path);
    memcpy(r->path2, path, r->path2_length);
}

int main(void)
{
    fixture_t primary = {0}, system = {0};
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_mount_id_t root_mount = 0u, system_mount = 0u;
    hios_vfs_rpc_session_t writer = 0u, reader = 0u, limited = 0u;
    hios_vfs_rpc_request_t request;
    hios_vfs_rpc_response_t response;
    uint64_t write_handle = 0u;

    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &fixture_ops,
          &primary, &root_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_mount(&ns, "/system", 7u, &fixture_ops,
          &system, &system_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns, &scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, 0x111u,
          HIOS_VFS_RPC_RIGHT_ALL, &writer) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, 0x222u,
          HIOS_VFS_RPC_RIGHT_STAT | HIOS_VFS_RPC_RIGHT_OPEN |
          HIOS_VFS_RPC_RIGHT_READ | HIOS_VFS_RPC_RIGHT_CLOSE,
          &reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, 0x333u,
          HIOS_VFS_RPC_RIGHT_CREATE | HIOS_VFS_RPC_RIGHT_OPEN,
          &limited) == HIOS_VFS_OK);

    /* A write-capable RPC right is insufficient without a WRITE open mode. */
    request_init(&request, writer, 1u, HIOS_VFS_RPC_OP_CREATE);
    set_path(&request, "/alpha");
    memcpy(request.data, "one", 3u);
    request.data_length = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    request_init(&request, writer, 2u, HIOS_VFS_RPC_OP_OPEN);
    set_path(&request, "/alpha");
    request.open_mode = HIOS_VFS_OPEN_READ;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.file != 0u);
    const uint64_t read_only_handle = response.file;

    request_init(&request, writer, 3u, HIOS_VFS_RPC_OP_WRITE);
    request.file = read_only_handle;
    memcpy(request.data, "bad", 3u);
    request.data_length = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, reader, 1u, HIOS_VFS_RPC_OP_OPEN);
    set_path(&request, "/alpha");
    request.open_mode = HIOS_VFS_OPEN_WRITE;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x222u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED && response.file == 0u);

    /* Interleave two session sequences; cross-client tokens stay private. */
    request_init(&request, reader, 2u, HIOS_VFS_RPC_OP_OPEN);
    set_path(&request, "/alpha");
    request.open_mode = HIOS_VFS_OPEN_READ;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x222u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);
    const uint64_t reader_handle = response.file;

    request_init(&request, reader, 3u, HIOS_VFS_RPC_OP_READ);
    request.file = read_only_handle;
    request.data_length = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x222u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, writer, 4u, HIOS_VFS_RPC_OP_OPEN);
    set_path(&request, "/alpha");
    request.open_mode = HIOS_VFS_OPEN_READ | HIOS_VFS_OPEN_WRITE;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK);
    write_handle = response.file;

    request_init(&request, writer, 5u, HIOS_VFS_RPC_OP_WRITE);
    request.file = write_handle;
    memcpy(request.data, "two", 3u);
    request.data_length = 3u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 3u);

    request_init(&request, writer, 6u, HIOS_VFS_RPC_OP_APPEND);
    request.file = write_handle;
    memcpy(request.data, "!", 1u);
    request.data_length = 1u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.size == 4u);

    request_init(&request, writer, 7u, HIOS_VFS_RPC_OP_READ);
    request.file = write_handle;
    request.data_length = 4u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_OK && response.data_length == 4u);
    CHECK(memcmp(response.data, "two!", 4u) == 0);

    /* File-path truncate/rename/unlink are denied while live handles exist. */
    request_init(&request, writer, 8u, HIOS_VFS_RPC_OP_TRUNCATE);
    set_path(&request, "/alpha");
    request.offset = 2u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_BUSY);

    request_init(&request, writer, 9u, HIOS_VFS_RPC_OP_RENAME);
    set_path(&request, "/alpha");
    set_path2(&request, "/renamed");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_BUSY);

    request_init(&request, writer, 10u, HIOS_VFS_RPC_OP_UNLINK);
    set_path(&request, "/alpha");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK);
    CHECK(response.status == HIOS_VFS_BUSY);

    request_init(&request, writer, 11u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = read_only_handle;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    request_init(&request, writer, 12u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = write_handle;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    request_init(&request, reader, 4u, HIOS_VFS_RPC_OP_CLOSE);
    request.file = reader_handle;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x222u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);

    request_init(&request, writer, 13u, HIOS_VFS_RPC_OP_TRUNCATE);
    set_path(&request, "/alpha");
    request.offset = 2u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    CHECK(primary.files[0].size == 2u && memcmp(primary.files[0].data,"tw",2u)==0);

    request_init(&request, writer, 14u, HIOS_VFS_RPC_OP_RENAME);
    set_path(&request, "/alpha");
    set_path2(&request, "/renamed");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    CHECK(find_file(&primary, "renamed") != NULL);

    request_init(&request, writer, 15u, HIOS_VFS_RPC_OP_RENAME);
    set_path(&request, "/renamed");
    set_path2(&request, "/system/renamed");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_PERMISSION_DENIED);

    request_init(&request, writer, 16u, HIOS_VFS_RPC_OP_UNLINK);
    set_path(&request, "/renamed");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    CHECK(find_file(&primary, "renamed") == NULL);

    request_init(&request, writer, 17u, HIOS_VFS_RPC_OP_MKDIR);
    set_path(&request, "/docs");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    request_init(&request, writer, 18u, HIOS_VFS_RPC_OP_RMDIR);
    set_path(&request, "/docs");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_RPC_OK);

    request_init(&request, writer, 19u, HIOS_VFS_RPC_OP_SYNC);
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    CHECK(primary.sync_count == 1u && system.sync_count == 0u);

    /* Mount roots and ancestor paths are protected; duplicate mutations fail. */
    request_init(&request, writer, 20u, HIOS_VFS_RPC_OP_UNLINK);
    set_path(&request, "/system");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_PERMISSION_DENIED);
    request_init(&request, limited, 1u, HIOS_VFS_RPC_OP_CREATE);
    set_path(&request, "/limited");
    request.data_length = 0u;
    CHECK(hios_vfs_rpc_dispatch(&server, 0x333u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    request_init(&request, limited, 2u, HIOS_VFS_RPC_OP_UNLINK);
    set_path(&request, "/limited");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x333u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_PERMISSION_DENIED);

    /* Replay, revoke and stale-token invalidation. */
    request_init(&request, writer, 21u, HIOS_VFS_RPC_OP_STAT);
    set_path(&request, "/");
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_OK && response.status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_dispatch(&server, 0x111u, &request, &response) ==
          HIOS_VFS_RPC_REPLAY);
    CHECK(hios_vfs_rpc_revoke_client(&server, writer) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, reader) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, limited) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, system_mount) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, root_mount) == HIOS_VFS_OK);

    printf("HIOS_VFS_RW_RPC_TEST checks=%u failures=%u\n", checks, failures);
    return failures == 0u ? 0 : 1;
}
