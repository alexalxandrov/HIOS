/* HIOS app-facing VFS RPC client tests. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc_client.h"

#include <stdio.h>
#include <string.h>

#define TEST_BADGE UINT64_C(0xb22)
#define TEST_FILE_CAPACITY 4u
#define TEST_FILE_NAME_BYTES 31u
#define TEST_FILE_DATA_BYTES 256u

typedef struct {
    char name[TEST_FILE_NAME_BYTES + 1u];
    uint8_t data[TEST_FILE_DATA_BYTES];
    size_t length;
    uint8_t active;
} memory_file_t;

typedef struct {
    memory_file_t files[TEST_FILE_CAPACITY];
} memory_fs_t;

typedef struct {
    uint32_t index;
} directory_state_t;

typedef struct {
    hios_vfs_rpc_server_t *server;
    uint64_t badge;
    uint32_t calls;
    uint8_t drop_reply;
    uint8_t corrupt_reply;
    uint8_t invalid_stat_node_type;
} direct_transport_t;

static unsigned checks;
#define CHECK(expression) do { \
    ++checks; \
    if (!(expression)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expression); \
        return 1; \
    } \
} while (0)

static int parse_name(const char *path, size_t length, char name[32])
{
    if (path == NULL || length < 2u || path[0] != '/' ||
        length > TEST_FILE_NAME_BYTES + 1u ||
        memchr(path + 1u, '/', length - 1u) != NULL ||
        memchr(path, '\0', length) != NULL)
        return 0;
    memcpy(name, path + 1u, length - 1u);
    name[length - 1u] = '\0';
    return name[0] != '\0' && strcmp(name, ".") != 0 &&
           strcmp(name, "..") != 0;
}

static memory_file_t *find_file(memory_fs_t *fs,
                                const char *path, size_t length)
{
    char name[32];
    if (fs == NULL || !parse_name(path, length, name)) return NULL;
    for (size_t i = 0u; i < TEST_FILE_CAPACITY; ++i)
        if (fs->files[i].active != 0u &&
            strcmp(fs->files[i].name, name) == 0)
            return &fs->files[i];
    return NULL;
}

static hios_vfs_status_t backend_stat(void *context, const char *path,
                                      size_t length, hios_vfs_node_t *out)
{
    if (context == NULL || path == NULL || out == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (length == 1u && path[0] == '/') {
        *out = (hios_vfs_node_t) {
            .type = HIOS_VFS_NODE_DIRECTORY, .size = 0u, .flags = 0u
        };
        return HIOS_VFS_OK;
    }
    memory_file_t *file = find_file(context, path, length);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    *out = (hios_vfs_node_t) {
        .type = HIOS_VFS_NODE_REGULAR,
        .size = file->length,
        .flags = 0u
    };
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_read(void *context, const char *path,
                                      size_t length, uint64_t offset,
                                      void *destination, size_t capacity,
                                      size_t *read_out)
{
    if (context == NULL || destination == NULL || read_out == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    *read_out = 0u;
    memory_file_t *file = find_file(context, path, length);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (offset >= file->length || capacity == 0u) return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > (uint64_t)file->length - offset)
        count = file->length - (size_t)offset;
    memcpy(destination, file->data + (size_t)offset, count);
    *read_out = count;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_opendir(void *context, const char *path,
                                         size_t length, void *state,
                                         size_t state_bytes)
{
    if (context == NULL || state == NULL ||
        (length != 1u || path[0] != '/'))
        return HIOS_VFS_NOT_DIRECTORY;
    if (state_bytes < sizeof(directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_readdir(void *context, const char *path,
                                         size_t length, void *state,
                                         hios_vfs_dirent_t *out)
{
    if (context == NULL || state == NULL || out == NULL ||
        length != 1u || path[0] != '/')
        return HIOS_VFS_BAD_ARGUMENT;
    memory_fs_t *fs = context;
    directory_state_t *cursor = state;
    if (cursor->index == 0u || cursor->index == 1u) {
        const char *name = cursor->index == 0u ? "." : "..";
        memset(out, 0, sizeof(*out));
        out->type = HIOS_VFS_NODE_DIRECTORY;
        out->name_length = cursor->index == 0u ? 1u : 2u;
        memcpy(out->name, name, out->name_length);
        ++cursor->index;
        return HIOS_VFS_OK;
    }
    size_t wanted = (size_t)(cursor->index - 2u);
    for (size_t i = 0u; i < TEST_FILE_CAPACITY; ++i) {
        if (fs->files[i].active == 0u) continue;
        if (wanted != 0u) { --wanted; continue; }
        memset(out, 0, sizeof(*out));
        out->type = HIOS_VFS_NODE_REGULAR;
        out->size = fs->files[i].length;
        out->name_length = (uint16_t)strlen(fs->files[i].name);
        memcpy(out->name, fs->files[i].name, out->name_length);
        ++cursor->index;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_END_OF_DIRECTORY;
}

static hios_vfs_status_t backend_closedir(void *context, void *state,
                                          size_t state_bytes)
{
    if (context == NULL || state == NULL) return HIOS_VFS_BAD_ARGUMENT;
    if (state_bytes < sizeof(directory_state_t))
        return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_create(void *context, const char *path,
                                        size_t length, const void *data,
                                        size_t data_length)
{
    memory_fs_t *fs = context;
    char name[32];
    if (fs == NULL || !parse_name(path, length, name) ||
        data_length > TEST_FILE_DATA_BYTES ||
        (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    if (find_file(fs, path, length) != NULL) return HIOS_VFS_ALREADY_EXISTS;
    for (size_t i = 0u; i < TEST_FILE_CAPACITY; ++i) {
        memory_file_t *file = &fs->files[i];
        if (file->active != 0u) continue;
        memset(file, 0, sizeof(*file));
        memcpy(file->name, name, strlen(name) + 1u);
        if (data_length != 0u) memcpy(file->data, data, data_length);
        file->length = data_length;
        file->active = 1u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

static hios_vfs_status_t backend_write(void *context, const char *path,
                                       size_t length, const void *data,
                                       size_t data_length)
{
    memory_file_t *file = find_file(context, path, length);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (data == NULL || data_length == 0u ||
        data_length > TEST_FILE_DATA_BYTES)
        return HIOS_VFS_BAD_ARGUMENT;
    memcpy(file->data, data, data_length);
    file->length = data_length;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_append(void *context, const char *path,
                                        size_t length, const void *data,
                                        size_t data_length)
{
    memory_file_t *file = find_file(context, path, length);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (data == NULL || data_length == 0u ||
        data_length > TEST_FILE_DATA_BYTES - file->length)
        return HIOS_VFS_BAD_ARGUMENT;
    memcpy(file->data + file->length, data, data_length);
    file->length += data_length;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_truncate(void *context, const char *path,
                                          size_t length, uint64_t new_size)
{
    memory_file_t *file = find_file(context, path, length);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (new_size > TEST_FILE_DATA_BYTES) return HIOS_VFS_BUFFER_TOO_SMALL;
    if (new_size > file->length)
        memset(file->data + file->length, 0, (size_t)new_size - file->length);
    file->length = (size_t)new_size;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_rename(void *context,
                                        const char *old_path, size_t old_length,
                                        const char *new_path, size_t new_length)
{
    memory_file_t *file = find_file(context, old_path, old_length);
    char new_name[32];
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    if (!parse_name(new_path, new_length, new_name))
        return HIOS_VFS_BAD_ARGUMENT;
    if (find_file(context, new_path, new_length) != NULL)
        return HIOS_VFS_ALREADY_EXISTS;
    memcpy(file->name, new_name, strlen(new_name) + 1u);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_unlink(void *context, const char *path,
                                        size_t length)
{
    memory_file_t *file = find_file(context, path, length);
    if (file == NULL) return HIOS_VFS_NOT_FOUND;
    memset(file, 0, sizeof(*file));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t backend_sync(void *context)
{
    return context == NULL ? HIOS_VFS_BAD_ARGUMENT : HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t backend = {
    .stat = backend_stat,
    .read = backend_read,
    .opendir = backend_opendir,
    .readdir = backend_readdir,
    .closedir = backend_closedir,
    .create = backend_create,
    .write = backend_write,
    .append = backend_append,
    .truncate = backend_truncate,
    .rename = backend_rename,
    .unlink = backend_unlink,
    .sync = backend_sync
};

static hios_vfs_rpc_status_t direct_exchange(
    void *context,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response)
{
    direct_transport_t *transport = context;
    if (transport == NULL || transport->server == NULL) 
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    ++transport->calls;
    const hios_vfs_rpc_status_t status = hios_vfs_rpc_dispatch(
        transport->server, transport->badge, request, response);
    if (transport->drop_reply != 0u) return HIOS_VFS_RPC_BAD_ARGUMENT;
    if (transport->corrupt_reply != 0u) response->magic ^= 1u;
    if (transport->invalid_stat_node_type != 0u &&
        request->opcode == HIOS_VFS_RPC_OP_STAT &&
        response->status == HIOS_VFS_OK)
        response->node_type = 0u;
    return status;
}

static int test_client_operations(void)
{
    memory_fs_t fs;
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_client_t client;
    direct_transport_t transport = {0};
    hios_vfs_status_t operation_status = HIOS_VFS_IO_ERROR;
    hios_vfs_node_t node;
    hios_vfs_rpc_file_t file = 0u;
    hios_vfs_rpc_dir_t directory = 0u;
    char data[16] = {0};
    size_t bytes_read = 0u;
    uint64_t new_size = 0u;
    hios_vfs_dirent_t entry;

    memset(&fs, 0, sizeof(fs));
    CHECK(backend_create(&fs, "/notes.txt", 10u, "hello", 5u) == HIOS_VFS_OK);
    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &backend, &fs,
                                   &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns, &scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_grant_client(&server, TEST_BADGE,
          HIOS_VFS_RPC_RIGHT_ALL, &session) == HIOS_VFS_OK);
    transport.server = &server;
    transport.badge = TEST_BADGE;
    CHECK(hios_vfs_rpc_client_init(&client, direct_exchange, &transport,
                                   session) == HIOS_VFS_RPC_OK);

    CHECK(hios_vfs_rpc_client_stat(&client, "/notes.txt", 10u, &node,
          &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK &&
          node.type == HIOS_VFS_NODE_REGULAR && node.size == 5u);

    CHECK(hios_vfs_rpc_client_open(&client, "/notes.txt", 10u,
          HIOS_VFS_OPEN_READ, &file, &node, &operation_status) ==
          HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && file != 0u);
    CHECK(hios_vfs_rpc_client_read(&client, file, 0u, data, 4u,
          &bytes_read, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && bytes_read == 4u &&
          memcmp(data, "hell", 4u) == 0);
    CHECK(hios_vfs_rpc_client_read(&client, file, 4u, data, 8u,
          &bytes_read, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && bytes_read == 1u && data[0] == 'o');
    CHECK(hios_vfs_rpc_client_read(&client, file, 5u, data, 1u,
          &bytes_read, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && bytes_read == 0u);
    CHECK(hios_vfs_rpc_client_close(&client, file, &operation_status) ==
          HIOS_VFS_RPC_OK && operation_status == HIOS_VFS_OK);

    CHECK(hios_vfs_rpc_client_opendir(&client, "/", 1u,
          &directory, &node, &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && directory != 0u);
    CHECK(hios_vfs_rpc_client_readdir(&client, directory, &entry,
          &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && entry.name_length == 1u &&
          entry.name[0] == '.');
    CHECK(hios_vfs_rpc_client_readdir(&client, directory, &entry,
          &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && entry.name_length == 2u &&
          memcmp(entry.name, "..", 2u) == 0);
    CHECK(hios_vfs_rpc_client_readdir(&client, directory, &entry,
          &operation_status) == HIOS_VFS_RPC_OK);
    CHECK(operation_status == HIOS_VFS_OK && entry.name_length == 9u &&
          memcmp(entry.name, "notes.txt", 9u) == 0);
    CHECK(hios_vfs_rpc_client_readdir(&client, directory, &entry,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_END_OF_DIRECTORY);
    CHECK(hios_vfs_rpc_client_closedir(&client, directory,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK);

    CHECK(hios_vfs_rpc_client_create(&client, "/new.txt", 8u, "abc", 3u,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_client_open(&client, "/new.txt", 8u,
          HIOS_VFS_OPEN_WRITE, &file, &node, &operation_status) ==
          HIOS_VFS_RPC_OK && operation_status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_client_write(&client, file, "XY", 2u,
          &new_size, &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK && new_size == 2u);
    CHECK(hios_vfs_rpc_client_append(&client, file, "!", 1u,
          &new_size, &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK && new_size == 3u);
    CHECK(hios_vfs_rpc_client_close(&client, file, &operation_status) ==
          HIOS_VFS_RPC_OK && operation_status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_client_truncate(&client, "/new.txt", 8u, 1u,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_client_rename(&client, "/new.txt", 8u,
          "/renamed.txt", 12u, &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_client_stat(&client, "/new.txt", 8u, &node,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_NOT_FOUND);
    CHECK(hios_vfs_rpc_client_stat(&client, "/renamed.txt", 12u, &node,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK && node.size == 1u);
    CHECK(hios_vfs_rpc_client_unlink(&client, "/renamed.txt", 12u,
          &operation_status) == HIOS_VFS_RPC_OK &&
          operation_status == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_client_sync(&client, &operation_status) ==
          HIOS_VFS_RPC_OK && operation_status == HIOS_VFS_OK);

    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_client_fail_closed(void)
{
    memory_fs_t fs;
    hios_vfs_namespace_t ns;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_client_t client;
    direct_transport_t transport = {0};
    hios_vfs_status_t operation_status;
    hios_vfs_node_t node;
    uint32_t calls_before;

    memset(&fs, 0, sizeof(fs));
    CHECK(backend_create(&fs, "/notes.txt", 10u, "hello", 5u) == HIOS_VFS_OK);
    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &backend, &fs,
                                   &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns, &scope_store) == HIOS_VFS_RPC_OK);

    CHECK(hios_vfs_rpc_grant_client(&server, TEST_BADGE,
          HIOS_VFS_RPC_RIGHT_ALL, &session) == HIOS_VFS_OK);
    transport.server = &server;
    transport.badge = TEST_BADGE;
    transport.drop_reply = 1u;
    CHECK(hios_vfs_rpc_client_init(&client, direct_exchange, &transport,
                                   session) == HIOS_VFS_RPC_OK);
    calls_before = transport.calls;
    CHECK(hios_vfs_rpc_client_stat(&client, "/notes.txt", 10u, &node,
          &operation_status) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(client.active == 0u && transport.calls == calls_before + 1u);
    CHECK(hios_vfs_rpc_client_stat(&client, "/notes.txt", 10u, &node,
          &operation_status) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(transport.calls == calls_before + 1u);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);

    CHECK(hios_vfs_rpc_grant_client(&server, TEST_BADGE + 1u,
          HIOS_VFS_RPC_RIGHT_ALL, &session) == HIOS_VFS_OK);
    transport.badge = TEST_BADGE + 1u;
    transport.drop_reply = 0u;
    transport.corrupt_reply = 1u;
    CHECK(hios_vfs_rpc_client_init(&client, direct_exchange, &transport,
                                   session) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_client_stat(&client, "/notes.txt", 10u, &node,
          &operation_status) == HIOS_VFS_RPC_BAD_ENVELOPE);
    CHECK(client.active == 0u);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);

    /* Semantic payload rejection must not publish operation_status_out. */
    CHECK(hios_vfs_rpc_grant_client(&server, TEST_BADGE + 3u,
          HIOS_VFS_RPC_RIGHT_ALL, &session) == HIOS_VFS_OK);
    transport.badge = TEST_BADGE + 3u;
    transport.corrupt_reply = 0u;
    transport.invalid_stat_node_type = 1u;
    CHECK(hios_vfs_rpc_client_init(&client, direct_exchange, &transport,
                                   session) == HIOS_VFS_RPC_OK);
    operation_status = HIOS_VFS_IO_ERROR;
    node = (hios_vfs_node_t) {
        .type = HIOS_VFS_NODE_DIRECTORY,
        .size = UINT64_C(0x1122334455667788),
        .flags = UINT32_C(0xaabbccdd)
    };
    CHECK(hios_vfs_rpc_client_stat(&client, "/notes.txt", 10u, &node,
          &operation_status) == HIOS_VFS_RPC_BAD_ENVELOPE);
    CHECK(client.active == 0u);
    CHECK(operation_status == HIOS_VFS_IO_ERROR);
    CHECK(node.type == HIOS_VFS_NODE_DIRECTORY &&
          node.size == UINT64_C(0x1122334455667788) &&
          node.flags == UINT32_C(0xaabbccdd));
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);

    CHECK(hios_vfs_rpc_grant_client(&server, TEST_BADGE + 2u,
          HIOS_VFS_RPC_RIGHT_ALL, &session) == HIOS_VFS_OK);
    transport.badge = TEST_BADGE + 2u;
    transport.corrupt_reply = 0u;
    CHECK(hios_vfs_rpc_client_init(&client, direct_exchange, &transport,
                                   session) == HIOS_VFS_RPC_OK);
    client.next_sequence = UINT64_MAX;
    calls_before = transport.calls;
    CHECK(hios_vfs_rpc_client_stat(&client, "/notes.txt", 10u, &node,
          &operation_status) == HIOS_VFS_RPC_SEQUENCE_EXHAUSTED);
    CHECK(client.active == 0u && transport.calls == calls_before);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

int main(void)
{
    if (test_client_operations() != 0) return 1;
    if (test_client_fail_closed() != 0) return 1;
    printf("HIOS_VFS_RPC_CLIENT_TEST_PASS checks=%u operations=stat/open/read/close/opendir/readdir/create/write/append/truncate/rename/unlink/sync fail_closed=transport/malformed/sequence\n",
           checks);
    return 0;
}
