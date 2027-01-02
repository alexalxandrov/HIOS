/* HIOS transport-independent VFS RPC client. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc_client.h"

#include <string.h>

static int ranges_overlap(const void *a, size_t an, const void *b, size_t bn)
{
    const uintptr_t x = (uintptr_t)a;
    const uintptr_t y = (uintptr_t)b;
    if (an > UINTPTR_MAX - x || bn > UINTPTR_MAX - y) return 1;
    return x < y + bn && y < x + an;
}

static int client_valid(const hios_vfs_rpc_client_t *client)
{
    return client != NULL && client->active == 1u &&
        client->exchange != NULL && client->exchange_context != NULL &&
        client->session != 0u && client->next_sequence != 0u;
}

static int path_valid(const hios_vfs_rpc_client_t *client,
                      const char *path, size_t length)
{
    return path != NULL && length != 0u &&
        length <= HIOS_VFS_MAX_PATH_BYTES &&
        !ranges_overlap(client, sizeof(*client), path, length);
}

static int output_disjoint(const hios_vfs_rpc_client_t *client,
                           const void *output, size_t bytes)
{
    return output != NULL &&
        !ranges_overlap(client, sizeof(*client), output, bytes);
}

static int node_type_valid(uint32_t value)
{
    return value == HIOS_VFS_NODE_REGULAR ||
           value == HIOS_VFS_NODE_DIRECTORY;
}

static hios_vfs_rpc_status_t invoke(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || request == NULL || response == NULL ||
        operation_status_out == NULL ||
        ranges_overlap(client, sizeof(*client), request, sizeof(*request)) ||
        ranges_overlap(client, sizeof(*client), response, sizeof(*response)) ||
        ranges_overlap(request, sizeof(*request), response, sizeof(*response)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;

    if (client->next_sequence == UINT64_MAX) {
        client->active = 0u;
        return HIOS_VFS_RPC_SEQUENCE_EXHAUSTED;
    }

    request->magic = HIOS_VFS_RPC_MAGIC;
    request->version = HIOS_VFS_RPC_VERSION;
    request->sequence = client->next_sequence;
    request->session = client->session;
    request->reserved = 0u;

    /* The exchange may have reached the server even when its reply is lost. */
    ++client->next_sequence;
    memset(response, 0, sizeof(*response));
    const hios_vfs_rpc_status_t transport =
        client->exchange(client->exchange_context, request, response);
    if (transport != HIOS_VFS_RPC_OK) {
        client->active = 0u;
        return transport;
    }

    if (response->magic != HIOS_VFS_RPC_MAGIC ||
        response->version != HIOS_VFS_RPC_VERSION ||
        response->sequence != request->sequence ||
        response->reserved != 0u ||
        response->data_length > HIOS_VFS_RPC_MAX_READ_BYTES ||
        response->status > HIOS_VFS_OK ||
        response->status < HIOS_VFS_NOT_EMPTY) {
        client->active = 0u;
        return HIOS_VFS_RPC_BAD_ENVELOPE;
    }

    *operation_status_out = (hios_vfs_status_t)response->status;
    return HIOS_VFS_RPC_OK;
}

static void set_path(hios_vfs_rpc_request_t *request,
                     const char *path, size_t length)
{
    request->path_length = (uint32_t)length;
    memcpy(request->path, path, length);
}

static void set_node(const hios_vfs_rpc_response_t *response,
                     hios_vfs_node_t *node)
{
    node->type = (hios_vfs_node_type_t)response->node_type;
    node->size = response->size;
    node->flags = response->flags;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_init(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_exchange_fn exchange,
    void *exchange_context,
    hios_vfs_rpc_session_t session)
{
    if (client == NULL || exchange == NULL || exchange_context == NULL ||
        session == 0u ||
        ranges_overlap(client, sizeof(*client), exchange_context, 1u))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    memset(client, 0, sizeof(*client));
    client->exchange = exchange;
    client->exchange_context = exchange_context;
    client->session = session;
    client->next_sequence = 1u;
    client->active = 1u;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_retire(
    hios_vfs_rpc_client_t *client)
{
    if (client == NULL) return HIOS_VFS_RPC_BAD_ARGUMENT;
    memset(client, 0, sizeof(*client));
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_stat(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_node_t *node_out,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || !path_valid(client, path, path_length) ||
        !output_disjoint(client, node_out, sizeof(*node_out)) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)) ||
        ranges_overlap(node_out, sizeof(*node_out),
                       operation_status_out, sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_STAT;
    set_path(&request, path, path_length);
    hios_vfs_status_t operation_status;
    const hios_vfs_rpc_status_t transport =
        invoke(client, &request, &response, &operation_status);
    if (transport != HIOS_VFS_RPC_OK) return transport;
    if (operation_status == HIOS_VFS_OK) {
        if (!node_type_valid(response.node_type)) {
            client->active = 0u;
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        set_node(&response, node_out);
    }
    *operation_status_out = operation_status;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_open(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    uint32_t open_mode,
    hios_vfs_rpc_file_t *file_out,
    hios_vfs_node_t *node_out,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || !path_valid(client, path, path_length) ||
        open_mode == 0u || (open_mode & ~HIOS_VFS_OPEN_ALL) != 0u ||
        !output_disjoint(client, file_out, sizeof(*file_out)) ||
        !output_disjoint(client, node_out, sizeof(*node_out)) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)) ||
        ranges_overlap(file_out, sizeof(*file_out), node_out, sizeof(*node_out)) ||
        ranges_overlap(file_out, sizeof(*file_out), operation_status_out,
                       sizeof(*operation_status_out)) ||
        ranges_overlap(node_out, sizeof(*node_out), operation_status_out,
                       sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_OPEN;
    request.open_mode = open_mode;
    set_path(&request, path, path_length);
    hios_vfs_status_t operation_status;
    const hios_vfs_rpc_status_t transport =
        invoke(client, &request, &response, &operation_status);
    if (transport != HIOS_VFS_RPC_OK) return transport;
    if (operation_status == HIOS_VFS_OK) {
        if (response.file == 0u ||
            response.node_type != HIOS_VFS_NODE_REGULAR) {
            client->active = 0u;
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        *file_out = response.file;
        set_node(&response, node_out);
    }
    *operation_status_out = operation_status;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_read(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    uint64_t offset,
    void *destination, size_t capacity,
    size_t *bytes_read_out,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || file == 0u ||
        destination == NULL || capacity == 0u ||
        capacity > HIOS_VFS_RPC_MAX_READ_BYTES ||
        !output_disjoint(client, destination, capacity) ||
        !output_disjoint(client, bytes_read_out, sizeof(*bytes_read_out)) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)) ||
        ranges_overlap(destination, capacity, bytes_read_out,
                       sizeof(*bytes_read_out)) ||
        ranges_overlap(destination, capacity, operation_status_out,
                       sizeof(*operation_status_out)) ||
        ranges_overlap(bytes_read_out, sizeof(*bytes_read_out),
                       operation_status_out,
                       sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    *bytes_read_out = 0u;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_READ;
    request.file = file;
    request.offset = offset;
    request.data_length = (uint32_t)capacity;
    hios_vfs_status_t operation_status;
    const hios_vfs_rpc_status_t transport =
        invoke(client, &request, &response, &operation_status);
    if (transport != HIOS_VFS_RPC_OK) return transport;
    if (operation_status == HIOS_VFS_OK) {
        if (response.data_length > capacity) {
            client->active = 0u;
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        if (response.data_length != 0u)
            memcpy(destination, response.data, response.data_length);
        *bytes_read_out = response.data_length;
    }
    *operation_status_out = operation_status;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_close(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || file == 0u ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_CLOSE;
    request.file = file;
    return invoke(client, &request, &response, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_opendir(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_rpc_dir_t *directory_out,
    hios_vfs_node_t *node_out,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || !path_valid(client, path, path_length) ||
        !output_disjoint(client, directory_out, sizeof(*directory_out)) ||
        !output_disjoint(client, node_out, sizeof(*node_out)) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)) ||
        ranges_overlap(directory_out, sizeof(*directory_out),
                       node_out, sizeof(*node_out)) ||
        ranges_overlap(directory_out, sizeof(*directory_out),
                       operation_status_out, sizeof(*operation_status_out)) ||
        ranges_overlap(node_out, sizeof(*node_out),
                       operation_status_out, sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_OPENDIR;
    set_path(&request, path, path_length);
    hios_vfs_status_t operation_status;
    const hios_vfs_rpc_status_t transport =
        invoke(client, &request, &response, &operation_status);
    if (transport != HIOS_VFS_RPC_OK) return transport;
    if (operation_status == HIOS_VFS_OK) {
        if (response.file == 0u ||
            response.node_type != HIOS_VFS_NODE_DIRECTORY) {
            client->active = 0u;
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        *directory_out = response.file;
        set_node(&response, node_out);
    }
    *operation_status_out = operation_status;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_readdir(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_dir_t directory,
    hios_vfs_dirent_t *entry_out,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || directory == 0u ||
        !output_disjoint(client, entry_out, sizeof(*entry_out)) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)) ||
        ranges_overlap(entry_out, sizeof(*entry_out),
                       operation_status_out, sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_READDIR;
    request.file = directory;
    hios_vfs_status_t operation_status;
    const hios_vfs_rpc_status_t transport =
        invoke(client, &request, &response, &operation_status);
    if (transport != HIOS_VFS_RPC_OK) return transport;
    if (operation_status == HIOS_VFS_OK) {
        if (response.file != directory || !node_type_valid(response.node_type) ||
            response.data_length == 0u ||
            response.data_length > HIOS_VFS_MAX_NAME_BYTES ||
            memchr(response.data, '\0', response.data_length) != NULL ||
            memchr(response.data, '/', response.data_length) != NULL) {
            client->active = 0u;
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        hios_vfs_dirent_t entry = {0};
        entry.type = (hios_vfs_node_type_t)response.node_type;
        entry.size = response.size;
        entry.flags = response.flags;
        entry.name_length = (uint16_t)response.data_length;
        memcpy(entry.name, response.data, response.data_length);
        entry.name[response.data_length] = '\0';
        *entry_out = entry;
    } else if (operation_status == HIOS_VFS_END_OF_DIRECTORY &&
               response.data_length != 0u) {
        client->active = 0u;
        return HIOS_VFS_RPC_BAD_ENVELOPE;
    }
    *operation_status_out = operation_status;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_closedir(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_dir_t directory,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || directory == 0u ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_CLOSEDIR;
    request.file = directory;
    return invoke(client, &request, &response, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_create(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    const void *data, size_t data_length,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || !path_valid(client, path, path_length) ||
        data_length > HIOS_VFS_RPC_MAX_WRITE_BYTES ||
        (data == NULL && data_length != 0u) ||
        (data != NULL && ranges_overlap(client, sizeof(*client), data, data_length)) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_CREATE;
    set_path(&request, path, path_length);
    request.data_length = (uint32_t)data_length;
    if (data_length != 0u) memcpy(request.data, data, data_length);
    return invoke(client, &request, &response, operation_status_out);
}

static hios_vfs_rpc_status_t path_operation(
    hios_vfs_rpc_client_t *client, uint32_t opcode,
    const char *path, size_t path_length,
    uint64_t size, hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || !path_valid(client, path, path_length) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = opcode;
    set_path(&request, path, path_length);
    if (opcode == HIOS_VFS_RPC_OP_TRUNCATE)
        request.offset = size;
    return invoke(client, &request, &response, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_mkdir(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_status_t *operation_status_out)
{
    return path_operation(client, HIOS_VFS_RPC_OP_MKDIR,
                          path, path_length, 0u, operation_status_out);
}

static hios_vfs_rpc_status_t file_data_operation(
    hios_vfs_rpc_client_t *client, uint32_t opcode,
    hios_vfs_rpc_file_t file, const void *data, size_t data_length,
    uint64_t *new_size_out,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) || file == 0u || data == NULL ||
        data_length == 0u || data_length > HIOS_VFS_RPC_MAX_WRITE_BYTES ||
        ranges_overlap(client, sizeof(*client), data, data_length) ||
        (new_size_out != NULL &&
         !output_disjoint(client, new_size_out, sizeof(*new_size_out))) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)) ||
        (new_size_out != NULL &&
         ranges_overlap(new_size_out, sizeof(*new_size_out),
                        operation_status_out,
                        sizeof(*operation_status_out))))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = opcode;
    request.file = file;
    request.data_length = (uint32_t)data_length;
    memcpy(request.data, data, data_length);
    hios_vfs_status_t operation_status;
    const hios_vfs_rpc_status_t transport =
        invoke(client, &request, &response, &operation_status);
    if (transport != HIOS_VFS_RPC_OK) return transport;
    if (operation_status == HIOS_VFS_OK) {
        if (response.file != file) {
            client->active = 0u;
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        }
        if (new_size_out != NULL) *new_size_out = response.size;
    }
    *operation_status_out = operation_status;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_write(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    const void *data, size_t data_length,
    uint64_t *new_size_out,
    hios_vfs_status_t *operation_status_out)
{
    return file_data_operation(client, HIOS_VFS_RPC_OP_WRITE,
                               file, data, data_length,
                               new_size_out, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_append(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    const void *data, size_t data_length,
    uint64_t *new_size_out,
    hios_vfs_status_t *operation_status_out)
{
    return file_data_operation(client, HIOS_VFS_RPC_OP_APPEND,
                               file, data, data_length,
                               new_size_out, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_truncate(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    uint64_t new_size,
    hios_vfs_status_t *operation_status_out)
{
    return path_operation(client, HIOS_VFS_RPC_OP_TRUNCATE,
                          path, path_length, new_size, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_rename(
    hios_vfs_rpc_client_t *client,
    const char *old_path, size_t old_path_length,
    const char *new_path, size_t new_path_length,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) ||
        !path_valid(client, old_path, old_path_length) ||
        !path_valid(client, new_path, new_path_length) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_RENAME;
    set_path(&request, old_path, old_path_length);
    request.path2_length = (uint32_t)new_path_length;
    memcpy(request.path2, new_path, new_path_length);
    return invoke(client, &request, &response, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_unlink(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_status_t *operation_status_out)
{
    return path_operation(client, HIOS_VFS_RPC_OP_UNLINK,
                          path, path_length, 0u, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_rmdir(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_status_t *operation_status_out)
{
    return path_operation(client, HIOS_VFS_RPC_OP_RMDIR,
                          path, path_length, 0u, operation_status_out);
}

hios_vfs_rpc_status_t hios_vfs_rpc_client_sync(
    hios_vfs_rpc_client_t *client,
    hios_vfs_status_t *operation_status_out)
{
    if (!client_valid(client) ||
        !output_disjoint(client, operation_status_out,
                         sizeof(*operation_status_out)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    hios_vfs_rpc_request_t request = {0};
    hios_vfs_rpc_response_t response;
    request.opcode = HIOS_VFS_RPC_OP_SYNC;
    return invoke(client, &request, &response, operation_status_out);
}
