/* Host tests for the bounded VFS file-manager model. SPDX-License-Identifier: MIT. */
#include "hios_vfs_file_manager.h"

#include <stdio.h>
#include <string.h>

#define TEST_BADGE UINT64_C(0xd39)
#define MAX_NODES 40u
#define MAX_FILE_BYTES HIOS_VFS_RPC_MAX_WRITE_BYTES

typedef struct {
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    hios_vfs_node_type_t type;
    uint8_t data[MAX_FILE_BYTES];
    size_t size;
    uint8_t active;
} mem_node_t;

typedef struct {
    mem_node_t nodes[MAX_NODES];
} memfs_t;

typedef struct {
    uint32_t cursor;
    uint8_t open;
} dir_cursor_t;

typedef struct {
    hios_vfs_rpc_server_t *server;
    uint64_t badge;
    uint32_t calls;
} direct_transport_t;

static unsigned checks;
#define CHECK(x) do { \
    ++checks; \
    if (!(x)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); \
        return 1; \
    } \
} while (0)

static mem_node_t *find_node(memfs_t *fs, const char *path, size_t length)
{
    if (fs == NULL || path == NULL || length == 0u ||
        length > HIOS_VFS_MAX_PATH_BYTES || path[0] != '/' ||
        (length > 1u && path[length - 1u] == '/'))
        return NULL;
    for (size_t i = 0u; i < MAX_NODES; ++i) {
        mem_node_t *node = &fs->nodes[i];
        if (node->active != 0u && strlen(node->path) == length &&
            memcmp(node->path, path, length) == 0)
            return node;
    }
    return NULL;
}

static int path_parent(const char *path, char *parent, size_t parent_capacity,
                       const char **name_out)
{
    if (path == NULL || path[0] != '/') return 0;
    const size_t length = strlen(path);
    if (length < 2u || length > HIOS_VFS_MAX_PATH_BYTES ||
        path[length - 1u] == '/')
        return 0;
    const char *slash = strrchr(path, '/');
    if (slash == NULL || slash[1] == '\0' ||
        strcmp(slash + 1u, ".") == 0 || strcmp(slash + 1u, "..") == 0)
        return 0;
    const size_t parent_length = slash == path ? 1u : (size_t)(slash - path);
    if (parent_length + 1u > parent_capacity) return 0;
    memcpy(parent, path, parent_length);
    parent[parent_length] = '\0';
    *name_out = slash + 1u;
    return 1;
}

static size_t direct_child_count(memfs_t *fs, const char *directory)
{
    size_t count = 0u;
    const size_t directory_length = strlen(directory);
    for (size_t i = 0u; i < MAX_NODES; ++i) {
        mem_node_t *node = &fs->nodes[i];
        if (node->active == 0u) continue;
        char parent[HIOS_VFS_MAX_PATH_BYTES + 1u];
        const char *name = NULL;
        if (path_parent(node->path, parent, sizeof(parent), &name) &&
            strcmp(parent, directory) == 0 &&
            strlen(name) != 0u && directory_length < HIOS_VFS_MAX_PATH_BYTES)
            ++count;
    }
    return count;
}

static hios_vfs_status_t mem_stat(
    void *context, const char *path, size_t length, hios_vfs_node_t *result)
{
    memfs_t *fs = context;
    if (fs == NULL || path == NULL || result == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (length == 1u && path[0] == '/') {
        *result = (hios_vfs_node_t){
            .type = HIOS_VFS_NODE_DIRECTORY, .size = 0u, .flags = 0u
        };
        return HIOS_VFS_OK;
    }
    mem_node_t *node = find_node(fs, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    *result = (hios_vfs_node_t){
        .type = node->type, .size = node->size, .flags = 0u
    };
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_read(
    void *context, const char *path, size_t length, uint64_t offset,
    void *destination, size_t capacity, size_t *bytes_read)
{
    if (bytes_read == NULL || (destination == NULL && capacity != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    *bytes_read = 0u;
    mem_node_t *node = find_node(context, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_REGULAR) return HIOS_VFS_NOT_REGULAR;
    if (offset >= node->size || capacity == 0u) return HIOS_VFS_OK;
    size_t count = capacity;
    if ((uint64_t)count > (uint64_t)node->size - offset)
        count = node->size - (size_t)offset;
    memcpy(destination, node->data + (size_t)offset, count);
    *bytes_read = count;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_opendir(
    void *context, const char *path, size_t length, void *state,
    size_t state_bytes)
{
    if (context == NULL || path == NULL || state == NULL)
        return HIOS_VFS_BAD_ARGUMENT;
    if (length == 1u && path[0] == '/') {
        if (state_bytes < sizeof(dir_cursor_t)) return HIOS_VFS_BUFFER_TOO_SMALL;
        memset(state, 0, state_bytes);
        ((dir_cursor_t *)state)->open = 1u;
        return HIOS_VFS_OK;
    }
    mem_node_t *node = find_node(context, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_DIRECTORY;
    if (state_bytes < sizeof(dir_cursor_t)) return HIOS_VFS_BUFFER_TOO_SMALL;
    memset(state, 0, state_bytes);
    ((dir_cursor_t *)state)->open = 1u;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_readdir(
    void *context, const char *path, size_t length, void *state,
    hios_vfs_dirent_t *result)
{
    if (context == NULL || path == NULL || state == NULL || result == NULL ||
        length != strlen(path))
        return HIOS_VFS_BAD_ARGUMENT;
    dir_cursor_t *cursor = state;
    if (cursor->open != 1u) return HIOS_VFS_STALE_HANDLE;
    if (cursor->cursor < 2u) {
        const char *name = cursor->cursor == 0u ? "." : "..";
        const size_t name_length = cursor->cursor == 0u ? 1u : 2u;
        memset(result, 0, sizeof(*result));
        result->type = HIOS_VFS_NODE_DIRECTORY;
        result->name_length = (uint16_t)name_length;
        memcpy(result->name, name, name_length);
        ++cursor->cursor;
        return HIOS_VFS_OK;
    }
    memfs_t *fs = context;
    size_t wanted = (size_t)cursor->cursor - 2u;
    for (size_t i = 0u; i < MAX_NODES; ++i) {
        mem_node_t *node = &fs->nodes[i];
        if (node->active == 0u) continue;
        char parent[HIOS_VFS_MAX_PATH_BYTES + 1u];
        const char *name = NULL;
        if (!path_parent(node->path, parent, sizeof(parent), &name) ||
            strcmp(parent, path) != 0)
            continue;
        if (wanted != 0u) { --wanted; continue; }
        const size_t name_length = strlen(name);
        memset(result, 0, sizeof(*result));
        result->type = node->type;
        result->size = node->size;
        result->name_length = (uint16_t)name_length;
        memcpy(result->name, name, name_length);
        ++cursor->cursor;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_END_OF_DIRECTORY;
}

static hios_vfs_status_t mem_closedir(
    void *context, void *state, size_t state_bytes)
{
    (void)context;
    if (state == NULL || state_bytes < sizeof(dir_cursor_t))
        return HIOS_VFS_BAD_ARGUMENT;
    memset(state, 0, state_bytes);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_create(
    void *context, const char *path, size_t length,
    const void *data, size_t data_length)
{
    memfs_t *fs = context;
    char parent[HIOS_VFS_MAX_PATH_BYTES + 1u];
    const char *name = NULL;
    if (fs == NULL || (data == NULL && data_length != 0u) ||
        data_length > MAX_FILE_BYTES ||
        !path_parent(path, parent, sizeof(parent), &name))
        return HIOS_VFS_BAD_ARGUMENT;
    if (find_node(fs, path, length) != NULL) return HIOS_VFS_ALREADY_EXISTS;
    if (strcmp(parent, "/") != 0) {
        mem_node_t *dir = find_node(fs, parent, strlen(parent));
        if (dir == NULL) return HIOS_VFS_NOT_FOUND;
        if (dir->type != HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_DIRECTORY;
    }
    for (size_t i = 0u; i < MAX_NODES; ++i) {
        mem_node_t *node = &fs->nodes[i];
        if (node->active != 0u) continue;
        memset(node, 0, sizeof(*node));
        memcpy(node->path, path, length);
        node->path[length] = '\0';
        if (data_length != 0u) memcpy(node->data, data, data_length);
        node->size = data_length;
        node->type = HIOS_VFS_NODE_REGULAR;
        node->active = 1u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

static hios_vfs_status_t mem_mkdir(void *context, const char *path, size_t length)
{
    memfs_t *fs = context;
    char parent[HIOS_VFS_MAX_PATH_BYTES + 1u];
    const char *name = NULL;
    if (fs == NULL || !path_parent(path, parent, sizeof(parent), &name))
        return HIOS_VFS_BAD_ARGUMENT;
    (void)name;
    if (find_node(fs, path, length) != NULL) return HIOS_VFS_ALREADY_EXISTS;
    if (strcmp(parent, "/") != 0) {
        mem_node_t *dir = find_node(fs, parent, strlen(parent));
        if (dir == NULL) return HIOS_VFS_NOT_FOUND;
        if (dir->type != HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_DIRECTORY;
    }
    for (size_t i = 0u; i < MAX_NODES; ++i) {
        mem_node_t *node = &fs->nodes[i];
        if (node->active != 0u) continue;
        memset(node, 0, sizeof(*node));
        memcpy(node->path, path, length);
        node->path[length] = '\0';
        node->type = HIOS_VFS_NODE_DIRECTORY;
        node->active = 1u;
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

static hios_vfs_status_t mem_write(
    void *context, const char *path, size_t length,
    const void *data, size_t data_length)
{
    if (data_length > MAX_FILE_BYTES || (data == NULL && data_length != 0u))
        return HIOS_VFS_BAD_ARGUMENT;
    mem_node_t *node = find_node(context, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_REGULAR) return HIOS_VFS_NOT_REGULAR;
    memset(node->data, 0, sizeof(node->data));
    if (data_length != 0u) memcpy(node->data, data, data_length);
    node->size = data_length;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_append(
    void *context, const char *path, size_t length,
    const void *data, size_t data_length)
{
    if (data == NULL || data_length == 0u) return HIOS_VFS_BAD_ARGUMENT;
    mem_node_t *node = find_node(context, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_REGULAR) return HIOS_VFS_NOT_REGULAR;
    if (data_length > MAX_FILE_BYTES - node->size) return HIOS_VFS_BUFFER_TOO_SMALL;
    memcpy(node->data + node->size, data, data_length);
    node->size += data_length;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_truncate(
    void *context, const char *path, size_t length, uint64_t new_size)
{
    if (new_size > MAX_FILE_BYTES) return HIOS_VFS_BUFFER_TOO_SMALL;
    mem_node_t *node = find_node(context, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_REGULAR) return HIOS_VFS_NOT_REGULAR;
    if (new_size > node->size)
        memset(node->data + node->size, 0, (size_t)new_size - node->size);
    node->size = (size_t)new_size;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_rename(
    void *context, const char *old_path, size_t old_length,
    const char *new_path, size_t new_length)
{
    memfs_t *fs = context;
    mem_node_t *node = find_node(fs, old_path, old_length);
    char parent[HIOS_VFS_MAX_PATH_BYTES + 1u];
    const char *name = NULL;
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (!path_parent(new_path, parent, sizeof(parent), &name))
        return HIOS_VFS_BAD_ARGUMENT;
    (void)name;
    if (find_node(fs, new_path, new_length) != NULL)
        return HIOS_VFS_ALREADY_EXISTS;
    if (strcmp(parent, "/") != 0) {
        mem_node_t *dir = find_node(fs, parent, strlen(parent));
        if (dir == NULL) return HIOS_VFS_NOT_FOUND;
        if (dir->type != HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_DIRECTORY;
    }
    memset(node->path, 0, sizeof(node->path));
    memcpy(node->path, new_path, new_length);
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_unlink(void *context, const char *path, size_t length)
{
    mem_node_t *node = find_node(context, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_REGULAR) return HIOS_VFS_NOT_REGULAR;
    memset(node, 0, sizeof(*node));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_rmdir(void *context, const char *path, size_t length)
{
    memfs_t *fs = context;
    mem_node_t *node = find_node(fs, path, length);
    if (node == NULL) return HIOS_VFS_NOT_FOUND;
    if (node->type != HIOS_VFS_NODE_DIRECTORY) return HIOS_VFS_NOT_DIRECTORY;
    if (direct_child_count(fs, path) != 0u) return HIOS_VFS_NOT_EMPTY;
    memset(node, 0, sizeof(*node));
    return HIOS_VFS_OK;
}

static hios_vfs_status_t mem_sync(void *context)
{
    return context == NULL ? HIOS_VFS_BAD_ARGUMENT : HIOS_VFS_OK;
}

static const hios_vfs_backend_ops_t mem_ops = {
    .stat = mem_stat,
    .read = mem_read,
    .opendir = mem_opendir,
    .readdir = mem_readdir,
    .closedir = mem_closedir,
    .create = mem_create,
    .mkdir = mem_mkdir,
    .write = mem_write,
    .append = mem_append,
    .truncate = mem_truncate,
    .rename = mem_rename,
    .unlink = mem_unlink,
    .rmdir = mem_rmdir,
    .sync = mem_sync
};

static hios_vfs_rpc_status_t direct_exchange(
    void *context, const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response)
{
    direct_transport_t *transport = context;
    if (transport == NULL || transport->server == NULL)
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    ++transport->calls;
    return hios_vfs_rpc_dispatch(
        transport->server, transport->badge, request, response);
}

static int test_file_manager_flow(void)
{
    memfs_t fs;
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_client_t client;
    hios_vfs_file_manager_t manager;
    direct_transport_t transport = {0};
    uint8_t readback[32] = {0};
    size_t bytes_read = 0u;
    memset(&fs, 0, sizeof(fs));

    CHECK(mem_create(&fs, "/readme.txt", 11u, "root", 4u) == HIOS_VFS_OK);
    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &mem_ops, &fs,
                                   &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns, &scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_grant_client(
        &server, TEST_BADGE, HIOS_VFS_RPC_RIGHT_ALL, &session) == HIOS_VFS_OK);
    transport.server = &server;
    transport.badge = TEST_BADGE;
    CHECK(hios_vfs_rpc_client_init(
        &client, direct_exchange, &transport, session) == HIOS_VFS_RPC_OK);

    CHECK(hios_vfs_file_manager_init(&manager, &client) == HIOS_VFS_RPC_OK);
    CHECK(manager.listing_valid == 1u && manager.item_count == 1u);
    CHECK(manager.items[0].entry.name_length == 10u &&
          memcmp(manager.items[0].entry.name, "readme.txt", 10u) == 0);

    CHECK(hios_vfs_file_manager_create_directory(&manager, "docs") ==
          HIOS_VFS_RPC_OK);
    CHECK(manager.last_status == HIOS_VFS_OK && manager.item_count == 2u);
    uint32_t docs_index = UINT32_MAX;
    for (uint32_t i = 0u; i < manager.item_count; ++i)
        if (manager.items[i].entry.name_length == 4u &&
            memcmp(manager.items[i].entry.name, "docs", 4u) == 0)
            docs_index = i;
    CHECK(docs_index != UINT32_MAX);
    CHECK(hios_vfs_file_manager_select(&manager, docs_index) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_enter_selected(&manager) == HIOS_VFS_RPC_OK);
    CHECK(strcmp(manager.current_path, "/docs") == 0);
    CHECK(manager.item_count == 0u);

    CHECK(hios_vfs_file_manager_create_file(
        &manager, "note.txt", "hello", 5u) == HIOS_VFS_RPC_OK);
    CHECK(manager.item_count == 1u && manager.items[0].entry.size == 5u);
    CHECK(hios_vfs_file_manager_select(&manager, 0u) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, &manager, sizeof(manager), &bytes_read) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(manager.client == &client && manager.listing_valid == 1u);
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, readback, sizeof(readback),
        (size_t *)(void *)manager.current_path) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(manager.client == &client && manager.current_path[0] == '/');

    /* Read outputs must not overwrite the borrowed RPC client object. */
    {
        uint8_t client_before[sizeof(client)];
        memcpy(client_before, &client, sizeof(client));
        CHECK(hios_vfs_file_manager_read_selected(
            &manager, &client, sizeof(client), &bytes_read) ==
              HIOS_VFS_RPC_BAD_ARGUMENT);
        CHECK(memcmp(client_before, &client, sizeof(client)) == 0);
        CHECK(hios_vfs_file_manager_read_selected(
            &manager, readback, sizeof(readback),
            (size_t *)(void *)&client) == HIOS_VFS_RPC_BAD_ARGUMENT);
        CHECK(memcmp(client_before, &client, sizeof(client)) == 0);
        CHECK(manager.client == &client && client.active == 1u);
    }

    union { uint8_t bytes[32]; size_t count; } overlapping_output;
    memset(&overlapping_output, 0xa5, sizeof(overlapping_output));
    const size_t output_sentinel = overlapping_output.count;
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, overlapping_output.bytes, sizeof(overlapping_output.bytes),
        &overlapping_output.count) == HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(overlapping_output.count == output_sentinel);
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, readback, sizeof(readback), &bytes_read) == HIOS_VFS_RPC_OK);
    CHECK(manager.last_status == HIOS_VFS_OK && bytes_read == 5u &&
          memcmp(readback, "hello", 5u) == 0);

    CHECK(hios_vfs_file_manager_replace_selected(
        &manager, "world!", 6u) == HIOS_VFS_RPC_OK);
    CHECK(manager.last_status == HIOS_VFS_OK && manager.items[0].entry.size == 6u);
    CHECK(hios_vfs_file_manager_select(&manager, 0u) == HIOS_VFS_RPC_OK);
    memset(readback, 0, sizeof(readback));
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, readback, sizeof(readback), &bytes_read) == HIOS_VFS_RPC_OK);
    CHECK(bytes_read == 6u && memcmp(readback, "world!", 6u) == 0);

    CHECK(hios_vfs_file_manager_replace_selected(&manager, NULL, 0u) ==
          HIOS_VFS_RPC_OK);
    CHECK(manager.items[0].entry.size == 0u);
    CHECK(hios_vfs_file_manager_select(&manager, 0u) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, readback, sizeof(readback), &bytes_read) == HIOS_VFS_RPC_OK);
    CHECK(bytes_read == 0u && manager.last_status == HIOS_VFS_OK);

    CHECK(hios_vfs_file_manager_replace_selected(
        &manager, "rename", 6u) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_select(&manager, 0u) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_rename_selected(
        &manager, "renamed.txt") == HIOS_VFS_RPC_OK);
    CHECK(manager.item_count == 1u &&
          manager.items[0].entry.name_length == 11u &&
          memcmp(manager.items[0].entry.name, "renamed.txt", 11u) == 0);

    CHECK(hios_vfs_file_manager_select(&manager, 0u) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_read_selected(
        &manager, readback, 1u, &bytes_read) == HIOS_VFS_RPC_OK);
    CHECK(manager.last_status == HIOS_VFS_BUFFER_TOO_SMALL && bytes_read == 0u);

    CHECK(hios_vfs_file_manager_delete_selected(&manager) == HIOS_VFS_RPC_OK);
    CHECK(manager.last_status == HIOS_VFS_OK && manager.item_count == 0u);
    CHECK(hios_vfs_file_manager_parent(&manager) == HIOS_VFS_RPC_OK);
    CHECK(strcmp(manager.current_path, "/") == 0 && manager.item_count == 2u);

    CHECK(hios_vfs_file_manager_select(&manager, 0u) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_rename_selected(&manager, "../escape") ==
          HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(manager.last_status == HIOS_VFS_INVALID_PATH);

    CHECK(hios_vfs_file_manager_sync(&manager) == HIOS_VFS_RPC_OK);
    CHECK(manager.last_status == HIOS_VFS_OK);
    CHECK(transport.calls > 20u);

    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_file_manager_listing_bound(void)
{
    memfs_t fs;
    hios_vfs_namespace_t ns;
    hios_vfs_mount_id_t mount_id = 0u;
    hios_vfs_rpc_server_t server;
    hios_vfs_rpc_scope_store_t scope_store;
    hios_vfs_rpc_session_t session = 0u;
    hios_vfs_rpc_client_t client;
    hios_vfs_file_manager_t manager;
    direct_transport_t transport = {0};
    char path[32];
    memset(&fs, 0, sizeof(fs));
    for (unsigned i = 0u; i < 34u; ++i) {
        const int n = snprintf(path, sizeof(path), "/f%02u", i);
        CHECK(n > 0 && (size_t)n < sizeof(path));
        CHECK(mem_create(&fs, path, (size_t)n, NULL, 0u) == HIOS_VFS_OK);
    }
    hios_vfs_namespace_init(&ns);
    CHECK(hios_vfs_namespace_mount(&ns, "/", 1u, &mem_ops, &fs,
                                   &mount_id) == HIOS_VFS_OK);
    CHECK(hios_vfs_rpc_server_init(&server, &ns, &scope_store) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_grant_client(
        &server, TEST_BADGE + 1u, HIOS_VFS_RPC_RIGHT_ALL, &session) ==
        HIOS_VFS_OK);
    transport.server = &server;
    transport.badge = TEST_BADGE + 1u;
    CHECK(hios_vfs_rpc_client_init(
        &client, direct_exchange, &transport, session) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_file_manager_init(&manager, &client) == HIOS_VFS_RPC_OK);
    CHECK(manager.item_count == HIOS_VFS_FILE_MANAGER_MAX_ENTRIES);
    CHECK(manager.truncated == 1u && manager.listing_valid == 1u);
    CHECK(hios_vfs_rpc_client_retire(&client) == HIOS_VFS_RPC_OK);
    CHECK(hios_vfs_rpc_revoke_client(&server, session) == HIOS_VFS_OK);
    CHECK(hios_vfs_namespace_unmount(&ns, mount_id) == HIOS_VFS_OK);
    return 0;
}

static int test_file_manager_init_rejects_alias(void)
{
    union {
        hios_vfs_rpc_client_t client;
        hios_vfs_file_manager_t manager;
    } state;
    memset(&state, 0, sizeof(state));
    state.client.active = 1u;
    CHECK(hios_vfs_file_manager_init(&state.manager, &state.client) ==
          HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(state.client.active == 1u);
    state.client.active = 0u;
    CHECK(hios_vfs_file_manager_init(&state.manager, &state.client) ==
          HIOS_VFS_RPC_BAD_ARGUMENT);
    CHECK(state.client.active == 0u);
    return 0;
}

int main(void)
{
    if (test_file_manager_init_rejects_alias() != 0) return 1;
    if (test_file_manager_flow() != 0) return 1;
    if (test_file_manager_listing_bound() != 0) return 1;
    printf("HIOS_VFS_FILE_MANAGER_TEST_PASS checks=%u operations=navigate/list/create/read/write/rename/delete/sync bounds=32 fail_closed=server_rpc_only\n",
           checks);
    return 0;
}
