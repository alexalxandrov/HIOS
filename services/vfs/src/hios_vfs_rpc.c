/* HIOS bounded read-only VFS RPC policy service. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc.h"

#include <string.h>

#define HIOS_VFS_RPC_SERVER_MAGIC UINT32_C(0x48565250)

_Static_assert(sizeof(hios_vfs_rpc_request_t) <= 4096u,
               "VFS RPC request must fit one 4 KiB shared page");
_Static_assert(sizeof(hios_vfs_rpc_response_t) <= 4096u,
               "VFS RPC response must fit one 4 KiB shared page");

static int memory_ranges_overlap(const void *left, size_t left_bytes,
                                 const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static uint64_t make_token(uint32_t generation, uint32_t slot)
{
    return ((uint64_t)generation << 32) | (uint64_t)(slot + 1u);
}

static int split_token(uint64_t token, uint32_t limit,
                       uint32_t *generation_out, uint32_t *slot_out)
{
    const uint32_t encoded_slot = (uint32_t)token;
    const uint32_t generation = (uint32_t)(token >> 32);
    if (token == 0u || encoded_slot == 0u || generation == 0u ||
        encoded_slot > limit)
        return 0;
    *generation_out = generation;
    *slot_out = encoded_slot - 1u;
    return 1;
}

#define HIOS_VFS_RPC_HANDLE_GENERATION_MAX UINT32_C(0x7fffffff)
#define HIOS_VFS_RPC_DIRECTORY_TOKEN_TAG (UINT64_C(1) << 63)

static uint64_t make_handle_token(
    uint32_t generation, uint32_t slot, int directory)
{
    return (directory ? HIOS_VFS_RPC_DIRECTORY_TOKEN_TAG : 0u) |
        ((uint64_t)generation << 32) | (uint64_t)(slot + 1u);
}

static int split_handle_token(
    uint64_t token, uint32_t limit, int directory,
    uint32_t *generation_out, uint32_t *slot_out)
{
    const int is_directory =
        (token & HIOS_VFS_RPC_DIRECTORY_TOKEN_TAG) != 0u;
    const uint32_t encoded_slot = (uint32_t)token;
    const uint32_t generation = (uint32_t)(
        (token >> 32) & HIOS_VFS_RPC_HANDLE_GENERATION_MAX);
    if (is_directory != (directory != 0) || encoded_slot == 0u ||
        generation == 0u || encoded_slot > limit)
        return 0;
    *generation_out = generation;
    *slot_out = encoded_slot - 1u;
    return 1;
}

static int server_valid(const hios_vfs_rpc_server_t *server)
{
    return server != NULL &&
           server->magic == HIOS_VFS_RPC_SERVER_MAGIC &&
           server->namespace_ref != NULL &&
           server->namespace_ref->magic == HIOS_VFS_NS_MAGIC &&
           server->scope_store != NULL &&
           server->scope_store->magic == HIOS_VFS_RPC_SCOPE_STORE_MAGIC;
}

static void response_init(hios_vfs_rpc_response_t *response)
{
    memset(response, 0, sizeof(*response));
    response->magic = HIOS_VFS_RPC_MAGIC;
    response->version = HIOS_VFS_RPC_VERSION;
    response->status = HIOS_VFS_BAD_ARGUMENT;
}

static hios_vfs_rpc_status_t find_client(
    hios_vfs_rpc_server_t *server, uint64_t badge, uint64_t token,
    uint32_t *slot_out)
{
    /*
     * The session token selects a slot/generation, but is not authority.
     * A request is authorized only when the kernel-supplied endpoint badge
     * also matches the badge bound to that active session.
     */
    uint32_t generation, slot;
    if (badge == 0u ||
        !split_token(token, HIOS_VFS_RPC_MAX_CLIENTS, &generation, &slot))
        return HIOS_VFS_RPC_UNAUTHORIZED;
    hios_vfs_rpc_client_slot_t *client = &server->clients[slot];
    if (!client->active || client->generation != generation ||
        client->badge != badge)
        return HIOS_VFS_RPC_UNAUTHORIZED;
    *slot_out = slot;
    return HIOS_VFS_RPC_OK;
}

static hios_vfs_rpc_status_t find_file(
    hios_vfs_rpc_server_t *server, uint32_t owner_slot,
    uint32_t owner_generation, uint64_t token, uint32_t *file_slot_out)
{
    uint32_t generation, slot;
    if (!split_handle_token(token, HIOS_VFS_NS_MAX_HANDLES, 0, &generation, &slot))
        return HIOS_VFS_RPC_STALE_FILE;
    const hios_vfs_rpc_file_slot_t *file = &server->files[slot];
    if (!file->active || file->generation != generation)
        return HIOS_VFS_RPC_STALE_FILE;
    if (file->owner_slot != owner_slot ||
        file->owner_generation != owner_generation)
        return HIOS_VFS_RPC_NOT_OWNER;
    *file_slot_out = slot;
    return HIOS_VFS_RPC_OK;
}

static hios_vfs_rpc_status_t find_directory(
    hios_vfs_rpc_server_t *server, uint32_t owner_slot,
    uint32_t owner_generation, uint64_t token, uint32_t *directory_slot_out)
{
    uint32_t generation, slot;
    if (!split_handle_token(token, HIOS_VFS_NS_MAX_HANDLES, 1, &generation, &slot))
        return HIOS_VFS_RPC_STALE_DIRECTORY;
    const hios_vfs_rpc_dir_slot_t *directory = &server->directories[slot];
    if (!directory->active || directory->generation != generation)
        return HIOS_VFS_RPC_STALE_DIRECTORY;
    if (directory->owner_slot != owner_slot ||
        directory->owner_generation != owner_generation)
        return HIOS_VFS_RPC_NOT_OWNER;
    *directory_slot_out = slot;
    return HIOS_VFS_RPC_OK;
}

static void retire_directory_slot(hios_vfs_rpc_dir_slot_t *directory)
{
    directory->active = 0u;
    directory->namespace_directory = 0u;
    directory->owner_generation = 0u;
    directory->owner_slot = 0u;
    directory->scope_mount_id = 0u;
    if (directory->generation == HIOS_VFS_RPC_HANDLE_GENERATION_MAX) {
        directory->retired = 1u;
    } else {
        ++directory->generation;
    }
}

static hios_vfs_status_t close_directory_slot(
    hios_vfs_rpc_server_t *server, hios_vfs_rpc_dir_slot_t *directory)
{
    const hios_vfs_status_t status = hios_vfs_namespace_closedir(
        server->namespace_ref, directory->namespace_directory);
    if (status == HIOS_VFS_OK || status == HIOS_VFS_STALE_HANDLE)
        retire_directory_slot(directory);
    return status;
}

static void retire_file_slot(hios_vfs_rpc_file_slot_t *file)
{
    file->active = 0u;
    file->namespace_file = 0u;
    file->owner_generation = 0u;
    file->owner_slot = 0u;
    file->open_mode = 0u;
    file->size = 0u;
    file->scope_mount_id = 0u;
    if (file->generation == HIOS_VFS_RPC_HANDLE_GENERATION_MAX) {
        file->retired = 1u;
    } else {
        ++file->generation;
    }
}

static hios_vfs_status_t close_file_slot(
    hios_vfs_rpc_server_t *server, hios_vfs_rpc_file_slot_t *file)
{
    const hios_vfs_status_t status = hios_vfs_namespace_close(
        server->namespace_ref, file->namespace_file);
    if (status == HIOS_VFS_OK || status == HIOS_VFS_STALE_HANDLE) {
        retire_file_slot(file);
    }
    return status;
}

hios_vfs_rpc_status_t hios_vfs_rpc_server_init(
    hios_vfs_rpc_server_t *server, hios_vfs_namespace_t *namespace_ref,
    hios_vfs_rpc_scope_store_t *scope_store)
{
    if (server == NULL || namespace_ref == NULL || scope_store == NULL ||
        namespace_ref->magic != HIOS_VFS_NS_MAGIC ||
        memory_ranges_overlap(server, sizeof(*server),
                              namespace_ref, sizeof(*namespace_ref)) ||
        memory_ranges_overlap(server, sizeof(*server),
                              scope_store, sizeof(*scope_store)) ||
        memory_ranges_overlap(namespace_ref, sizeof(*namespace_ref),
                              scope_store, sizeof(*scope_store)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;

    /* Namespace, server metadata and the private scope store are disjoint. */
    memset(server, 0, sizeof(*server));
    memset(scope_store, 0, sizeof(*scope_store));
    scope_store->magic = HIOS_VFS_RPC_SCOPE_STORE_MAGIC;
    server->magic = HIOS_VFS_RPC_SERVER_MAGIC;
    server->namespace_ref = namespace_ref;
    server->scope_store = scope_store;
    for (size_t i = 0; i < HIOS_VFS_RPC_MAX_CLIENTS; ++i)
        server->clients[i].generation = 1u;
    for (size_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        server->files[i].generation = 1u;
        server->directories[i].generation = 1u;
    }
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_server_init_incarnation(
    hios_vfs_rpc_server_t *server, hios_vfs_namespace_t *namespace_ref,
    hios_vfs_rpc_scope_store_t *scope_store, uint32_t incarnation)
{
    if (incarnation == 0u) return HIOS_VFS_RPC_BAD_ARGUMENT;
    const hios_vfs_rpc_status_t status = hios_vfs_rpc_server_init(
        server, namespace_ref, scope_store);
    if (status != HIOS_VFS_RPC_OK) return status;

    /*
     * The session's high 32 bits are the client-slot generation. Seed every
     * slot from a trusted VFS incarnation before any JOIN can allocate it.
     * Revoke increments from this value; exhausted generations are retired
     * by the normal RPC policy.
     */
    for (size_t i = 0u; i < HIOS_VFS_RPC_MAX_CLIENTS; ++i)
        server->clients[i].generation = incarnation;
    return HIOS_VFS_RPC_OK;
}

hios_vfs_status_t hios_vfs_rpc_grant_client(
    hios_vfs_rpc_server_t *server, uint64_t trusted_badge,
    uint32_t rights, hios_vfs_rpc_session_t *session_out)
{
    if (!server_valid(server)) return HIOS_VFS_BAD_ARGUMENT;
    hios_vfs_mount_id_t mount_id = 0u;
    const hios_vfs_status_t status = hios_vfs_namespace_default_mount_id(
        server->namespace_ref, &mount_id);
    if (status != HIOS_VFS_OK) return status;
    return hios_vfs_rpc_grant_client_path_scoped(
        server, trusted_badge, rights, mount_id, "/", 1u, session_out);
}

hios_vfs_status_t hios_vfs_rpc_grant_client_scoped(
    hios_vfs_rpc_server_t *server, uint64_t trusted_badge,
    uint32_t rights, hios_vfs_mount_id_t scope_mount_id,
    hios_vfs_rpc_session_t *session_out)
{
    return hios_vfs_rpc_grant_client_path_scoped(
        server, trusted_badge, rights, scope_mount_id, "/", 1u,
        session_out);
}

hios_vfs_status_t hios_vfs_rpc_grant_client_path_scoped(
    hios_vfs_rpc_server_t *server, uint64_t trusted_badge,
    uint32_t rights, hios_vfs_mount_id_t scope_mount_id,
    const char *scope_path, size_t scope_path_length,
    hios_vfs_rpc_session_t *session_out)
{
    if (!server_valid(server) || trusted_badge == 0u ||
        scope_path == NULL || scope_path_length == 0u ||
        scope_path_length > HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES ||
        session_out == NULL || rights == 0u ||
        (rights & ~HIOS_VFS_RPC_RIGHT_ALL) != 0u ||
        memory_ranges_overlap(server, sizeof(*server),
                              session_out, sizeof(*session_out)) ||
        memory_ranges_overlap(server->namespace_ref,
                              sizeof(*server->namespace_ref),
                              session_out, sizeof(*session_out)) ||
        memory_ranges_overlap(server->scope_store,
                              sizeof(*server->scope_store),
                              session_out, sizeof(*session_out)) ||
        memory_ranges_overlap(server->scope_store,
                              sizeof(*server->scope_store),
                              scope_path, scope_path_length))
        return HIOS_VFS_BAD_ARGUMENT;

    hios_vfs_mount_id_t resolved_mount = 0u;
    if (hios_vfs_namespace_path_mount_id(
            server->namespace_ref, scope_path, scope_path_length,
            &resolved_mount) != HIOS_VFS_OK ||
        resolved_mount != scope_mount_id)
        return HIOS_VFS_BAD_ARGUMENT;

    uint32_t free_slot = HIOS_VFS_RPC_MAX_CLIENTS;
    for (uint32_t i = 0; i < HIOS_VFS_RPC_MAX_CLIENTS; ++i) {
        hios_vfs_rpc_client_slot_t *client = &server->clients[i];
        if (client->active && client->badge == trusted_badge)
            return HIOS_VFS_BUSY;
        if (!client->active && !client->retired &&
            free_slot == HIOS_VFS_RPC_MAX_CLIENTS)
            free_slot = i;
    }
    if (free_slot == HIOS_VFS_RPC_MAX_CLIENTS)
        return HIOS_VFS_NO_CAPACITY;

    hios_vfs_rpc_client_slot_t *client = &server->clients[free_slot];
    client->badge = trusted_badge;
    client->last_sequence = 0u;
    client->rights = rights;
    client->scope_mount_id = scope_mount_id;
    client->scope_path_length = (uint8_t)scope_path_length;
    memset(server->scope_store->paths[free_slot], 0,
           HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES);
    memcpy(server->scope_store->paths[free_slot],
           scope_path, scope_path_length);
    client->active = 1u;
    *session_out = make_token(client->generation, free_slot);
    return HIOS_VFS_OK;
}

hios_vfs_status_t hios_vfs_rpc_revoke_client(
    hios_vfs_rpc_server_t *server, hios_vfs_rpc_session_t session)
{
    if (!server_valid(server)) return HIOS_VFS_BAD_ARGUMENT;
    uint32_t generation, slot;
    if (!split_token(session, HIOS_VFS_RPC_MAX_CLIENTS,
                     &generation, &slot))
        return HIOS_VFS_STALE_HANDLE;
    hios_vfs_rpc_client_slot_t *client = &server->clients[slot];
    if (!client->active || client->generation != generation)
        return HIOS_VFS_STALE_HANDLE;

    hios_vfs_status_t first_error = HIOS_VFS_OK;
    for (size_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        hios_vfs_rpc_file_slot_t *file = &server->files[i];
        if (!file->active || file->owner_slot != slot ||
            file->owner_generation != generation)
            continue;
        const hios_vfs_status_t status = close_file_slot(server, file);
        if (status != HIOS_VFS_OK && status != HIOS_VFS_STALE_HANDLE &&
            first_error == HIOS_VFS_OK)
            first_error = status;
    }
    for (size_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        hios_vfs_rpc_dir_slot_t *directory = &server->directories[i];
        if (!directory->active || directory->owner_slot != slot ||
            directory->owner_generation != generation)
            continue;
        const hios_vfs_status_t status = close_directory_slot(server, directory);
        if (status != HIOS_VFS_OK && status != HIOS_VFS_STALE_HANDLE &&
            first_error == HIOS_VFS_OK)
            first_error = status;
    }
    if (first_error != HIOS_VFS_OK) return first_error;

    client->active = 0u;
    client->badge = 0u;
    client->rights = 0u;
    client->last_sequence = 0u;
    client->scope_mount_id = 0u;
    client->scope_path_length = 0u;
    client->reserved = 0u;
    memset(server->scope_store->paths[slot], 0,
           HIOS_VFS_RPC_MAX_SCOPE_PATH_BYTES);
    if (client->generation == UINT32_MAX) {
        client->retired = 1u;
    } else {
        ++client->generation;
    }
    return HIOS_VFS_OK;
}

static hios_vfs_rpc_status_t validate_request(
    const hios_vfs_rpc_request_t *request)
{
    if (request->magic != HIOS_VFS_RPC_MAGIC ||
        request->version != HIOS_VFS_RPC_VERSION ||
        request->sequence == 0u || request->session == 0u ||
        request->reserved != 0u ||
        request->path_length > HIOS_VFS_MAX_PATH_BYTES ||
        request->path2_length > HIOS_VFS_MAX_PATH_BYTES ||
        request->data_length > HIOS_VFS_RPC_MAX_WRITE_BYTES)
        return HIOS_VFS_RPC_BAD_ENVELOPE;

    switch (request->opcode) {
    case HIOS_VFS_RPC_OP_STAT:
    case HIOS_VFS_RPC_OP_OPENDIR:
        if (request->path_length == 0u || request->file != 0u ||
            request->offset != 0u || request->path2_length != 0u ||
            request->data_length != 0u || request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_OPEN:
        if (request->path_length == 0u || request->file != 0u ||
            request->offset != 0u || request->path2_length != 0u ||
            request->data_length != 0u ||
            request->open_mode == 0u ||
            (request->open_mode & ~HIOS_VFS_OPEN_ALL) != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_READ:
        if (request->path_length != 0u || request->path2_length != 0u ||
            request->file == 0u || request->data_length == 0u ||
            request->data_length > HIOS_VFS_RPC_MAX_READ_BYTES ||
            request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_CLOSE:
    case HIOS_VFS_RPC_OP_READDIR:
    case HIOS_VFS_RPC_OP_CLOSEDIR:
        if (request->path_length != 0u || request->path2_length != 0u ||
            request->file == 0u || request->offset != 0u ||
            request->data_length != 0u || request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_CREATE:
        if (request->path_length == 0u || request->file != 0u ||
            request->offset != 0u || request->path2_length != 0u ||
            request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_MKDIR:
    case HIOS_VFS_RPC_OP_UNLINK:
    case HIOS_VFS_RPC_OP_RMDIR:
        if (request->path_length == 0u || request->file != 0u ||
            request->offset != 0u || request->path2_length != 0u ||
            request->data_length != 0u || request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_WRITE:
    case HIOS_VFS_RPC_OP_APPEND:
        if (request->path_length != 0u || request->path2_length != 0u ||
            request->file == 0u || request->data_length == 0u ||
            request->open_mode != 0u ||
            (request->opcode == HIOS_VFS_RPC_OP_WRITE &&
             request->offset != 0u))
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_TRUNCATE:
        if (request->path_length == 0u || request->file != 0u ||
            request->path2_length != 0u || request->data_length != 0u ||
            request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_RENAME:
        if (request->path_length == 0u || request->path2_length == 0u ||
            request->file != 0u || request->offset != 0u ||
            request->data_length != 0u || request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    case HIOS_VFS_RPC_OP_SYNC:
        if (request->path_length != 0u || request->path2_length != 0u ||
            request->file != 0u || request->offset != 0u ||
            request->data_length != 0u || request->open_mode != 0u)
            return HIOS_VFS_RPC_BAD_ENVELOPE;
        break;
    default:
        return HIOS_VFS_RPC_BAD_ENVELOPE;
    }
    return HIOS_VFS_RPC_OK;
}

static uint32_t client_open_handles(
    const hios_vfs_rpc_server_t *server, uint32_t owner_slot,
    uint32_t owner_generation)
{
    uint32_t count = 0u;
    for (uint32_t i = 0u; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        const hios_vfs_rpc_file_slot_t *file = &server->files[i];
        const hios_vfs_rpc_dir_slot_t *directory = &server->directories[i];
        if (file->active && file->owner_slot == owner_slot &&
            file->owner_generation == owner_generation)
            ++count;
        if (directory->active && directory->owner_slot == owner_slot &&
            directory->owner_generation == owner_generation)
            ++count;
    }
    return count;
}

static hios_vfs_status_t check_client_path_scope(
    const hios_vfs_rpc_server_t *server,
    uint32_t client_slot,
    const hios_vfs_rpc_client_slot_t *client,
    const char *path, size_t path_length)
{
    hios_vfs_mount_id_t resolved_mount = 0u;
    const hios_vfs_status_t status = hios_vfs_namespace_path_mount_id(
        server->namespace_ref, path, path_length, &resolved_mount);
    if (status != HIOS_VFS_OK) return status;
    if (resolved_mount != client->scope_mount_id)
        return HIOS_VFS_PERMISSION_DENIED;
    if (client->scope_path_length == 0u)
        return HIOS_VFS_PERMISSION_DENIED;
    const size_t prefix_length = client->scope_path_length;
    if (prefix_length == 1u) return HIOS_VFS_OK;
    if (path_length < prefix_length ||
        memcmp(server->scope_store->paths[client_slot],
               path, prefix_length) != 0 ||
        (path_length != prefix_length && path[prefix_length] != '/'))
        return HIOS_VFS_PERMISSION_DENIED;
    return HIOS_VFS_OK;
}

static hios_vfs_status_t allocate_rpc_file(
    hios_vfs_rpc_server_t *server, uint32_t owner_slot,
    uint32_t owner_generation, hios_vfs_file_t namespace_file,
    uint32_t open_mode, uint64_t file_size, uint64_t scope_mount_id,
    uint64_t *rpc_file_out)
{
    if (client_open_handles(server, owner_slot, owner_generation) >=
        HIOS_VFS_RPC_CLIENT_MAX_HANDLES)
        return HIOS_VFS_NO_CAPACITY;
    for (uint32_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        hios_vfs_rpc_file_slot_t *file = &server->files[i];
        if (file->active || file->retired) continue;
        file->namespace_file = namespace_file;
        file->owner_slot = (uint8_t)owner_slot;
        file->owner_generation = owner_generation;
        file->open_mode = open_mode;
        file->size = file_size;
        file->scope_mount_id = scope_mount_id;
        file->active = 1u;
        *rpc_file_out = make_handle_token(file->generation, i, 0);
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

static hios_vfs_status_t allocate_rpc_directory(
    hios_vfs_rpc_server_t *server, uint32_t owner_slot,
    uint32_t owner_generation, hios_vfs_dir_t namespace_directory,
    uint64_t scope_mount_id, uint64_t *rpc_directory_out)
{
    if (client_open_handles(server, owner_slot, owner_generation) >=
        HIOS_VFS_RPC_CLIENT_MAX_HANDLES)
        return HIOS_VFS_NO_CAPACITY;
    for (uint32_t i = 0; i < HIOS_VFS_NS_MAX_HANDLES; ++i) {
        hios_vfs_rpc_dir_slot_t *directory = &server->directories[i];
        if (directory->active || directory->retired) continue;
        directory->namespace_directory = namespace_directory;
        directory->owner_slot = (uint8_t)owner_slot;
        directory->owner_generation = owner_generation;
        directory->scope_mount_id = scope_mount_id;
        directory->active = 1u;
        *rpc_directory_out = make_handle_token(directory->generation, i, 1);
        return HIOS_VFS_OK;
    }
    return HIOS_VFS_NO_CAPACITY;
}

hios_vfs_rpc_status_t hios_vfs_rpc_dispatch(
    hios_vfs_rpc_server_t *server, uint64_t caller_badge,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response)
{
    if (!server_valid(server) || request == NULL || response == NULL ||
        memory_ranges_overlap(request, sizeof(*request),
                              response, sizeof(*response)) ||
        memory_ranges_overlap(request, sizeof(*request),
                              server, sizeof(*server)) ||
        memory_ranges_overlap(response, sizeof(*response),
                              server, sizeof(*server)) ||
        memory_ranges_overlap(request, sizeof(*request),
                              server->namespace_ref,
                              sizeof(*server->namespace_ref)) ||
        memory_ranges_overlap(response, sizeof(*response),
                              server->namespace_ref,
                              sizeof(*server->namespace_ref)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;

    /* Snapshot the fixed packet before parsing any client-controlled fields. */
    hios_vfs_rpc_request_t snapshot;
    memcpy(&snapshot, request, sizeof(snapshot));
    response_init(response);
    response->sequence = snapshot.sequence;

    const hios_vfs_rpc_status_t envelope = validate_request(&snapshot);
    if (envelope != HIOS_VFS_RPC_OK) return envelope;

    uint32_t client_slot;
    const hios_vfs_rpc_status_t auth = find_client(
        server, caller_badge, snapshot.session, &client_slot);
    if (auth != HIOS_VFS_RPC_OK) {
        response->status = HIOS_VFS_PERMISSION_DENIED;
        return auth;
    }

    hios_vfs_rpc_client_slot_t *client = &server->clients[client_slot];
    if (client->last_sequence == UINT64_MAX)
        return HIOS_VFS_RPC_SEQUENCE_EXHAUSTED;
    if (snapshot.sequence <= client->last_sequence) {
        response->status = HIOS_VFS_STALE_HANDLE;
        return HIOS_VFS_RPC_REPLAY;
    }
    client->last_sequence = snapshot.sequence;

    hios_vfs_status_t status = HIOS_VFS_PERMISSION_DENIED;
    if (snapshot.path_length != 0u) {
        status = check_client_path_scope(
            server, client_slot, client, (const char *)snapshot.path, snapshot.path_length);
        if (status != HIOS_VFS_OK) {
            response->status = status;
            return HIOS_VFS_RPC_OK;
        }
    }
    if (snapshot.path2_length != 0u) {
        status = check_client_path_scope(
            server, client_slot, client, (const char *)snapshot.path2,
            snapshot.path2_length);
        if (status != HIOS_VFS_OK) {
            response->status = status;
            return HIOS_VFS_RPC_OK;
        }
    }
    status = HIOS_VFS_PERMISSION_DENIED;
    switch (snapshot.opcode) {
    case HIOS_VFS_RPC_OP_STAT:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_STAT) == 0u)
            break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            hios_vfs_node_t node;
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_stat(
                server->namespace_ref, path, snapshot.path_length, &node);
            if (status == HIOS_VFS_OK) {
                response->size = node.size;
                response->node_type = (uint32_t)node.type;
                response->flags = node.flags;
            }
        }
        break;
    case HIOS_VFS_RPC_OP_OPEN:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_OPEN) == 0u)
            break;
        if ((snapshot.open_mode & HIOS_VFS_OPEN_READ) != 0u &&
            (client->rights & HIOS_VFS_RPC_RIGHT_READ) == 0u)
            break;
        if ((snapshot.open_mode & HIOS_VFS_OPEN_WRITE) != 0u &&
            (client->rights & HIOS_VFS_RPC_RIGHT_WRITE) == 0u)
            break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            hios_vfs_node_t node;
            hios_vfs_file_t namespace_file;
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_stat(
                server->namespace_ref, path, snapshot.path_length, &node);
            if (status != HIOS_VFS_OK) break;
            if (node.type != HIOS_VFS_NODE_REGULAR) {
                status = HIOS_VFS_NOT_REGULAR;
                break;
            }
            status = hios_vfs_namespace_open_mode(
                server->namespace_ref, path, snapshot.path_length,
                snapshot.open_mode, &namespace_file);
            if (status != HIOS_VFS_OK) break;
            status = allocate_rpc_file(
                server, client_slot, client->generation, namespace_file,
                snapshot.open_mode, node.size,
                client->scope_mount_id, &response->file);
            if (status != HIOS_VFS_OK) {
                (void)hios_vfs_namespace_close(
                    server->namespace_ref, namespace_file);
                response->file = 0u;
                break;
            }
            response->size = node.size;
            response->node_type = (uint32_t)node.type;
            response->flags = node.flags;
        }
        break;
    case HIOS_VFS_RPC_OP_READ:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_READ) == 0u)
            break;
        {
            uint32_t file_slot;
            const hios_vfs_rpc_status_t file_status = find_file(
                server, client_slot, client->generation,
                snapshot.file, &file_slot);
            if (file_status == HIOS_VFS_RPC_STALE_FILE) {
                status = HIOS_VFS_STALE_HANDLE;
                break;
            }
            if (file_status == HIOS_VFS_RPC_NOT_OWNER) {
                status = HIOS_VFS_PERMISSION_DENIED;
                break;
            }
            if (file_status != HIOS_VFS_RPC_OK) {
                status = HIOS_VFS_CORRUPT;
                break;
            }
            if (server->files[file_slot].scope_mount_id !=
                    client->scope_mount_id ||
                (server->files[file_slot].open_mode & HIOS_VFS_OPEN_READ) == 0u) {
                status = HIOS_VFS_PERMISSION_DENIED;
                break;
            }
            size_t bytes_read = 0u;
            status = hios_vfs_namespace_read(
                server->namespace_ref,
                server->files[file_slot].namespace_file,
                snapshot.offset, response->data, snapshot.data_length,
                &bytes_read);
            if (status == HIOS_VFS_OK)
                response->data_length = (uint32_t)bytes_read;
        }
        break;
    case HIOS_VFS_RPC_OP_CLOSE:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_CLOSE) == 0u)
            break;
        {
            uint32_t file_slot;
            const hios_vfs_rpc_status_t file_status = find_file(
                server, client_slot, client->generation,
                snapshot.file, &file_slot);
            if (file_status != HIOS_VFS_RPC_OK) {
                status = file_status == HIOS_VFS_RPC_NOT_OWNER
                    ? HIOS_VFS_PERMISSION_DENIED : HIOS_VFS_STALE_HANDLE;
                break;
            }
            if (server->files[file_slot].scope_mount_id !=
                client->scope_mount_id) {
                status = HIOS_VFS_PERMISSION_DENIED;
                break;
            }
            status = close_file_slot(server, &server->files[file_slot]);
        }
        break;
    case HIOS_VFS_RPC_OP_OPENDIR:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_OPENDIR) == 0u)
            break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            hios_vfs_node_t node;
            hios_vfs_dir_t namespace_directory;
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_stat(
                server->namespace_ref, path, snapshot.path_length, &node);
            if (status != HIOS_VFS_OK) break;
            if (node.type != HIOS_VFS_NODE_DIRECTORY) {
                status = HIOS_VFS_NOT_DIRECTORY;
                break;
            }
            status = hios_vfs_namespace_opendir(
                server->namespace_ref, path, snapshot.path_length,
                &namespace_directory);
            if (status != HIOS_VFS_OK) break;
            status = allocate_rpc_directory(
                server, client_slot, client->generation,
                namespace_directory, client->scope_mount_id,
                &response->file);
            if (status != HIOS_VFS_OK) {
                (void)hios_vfs_namespace_closedir(
                    server->namespace_ref, namespace_directory);
                response->file = 0u;
                break;
            }
            response->size = node.size;
            response->node_type = (uint32_t)node.type;
            response->flags = node.flags;
        }
        break;
    case HIOS_VFS_RPC_OP_READDIR:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_READDIR) == 0u)
            break;
        {
            uint32_t directory_slot;
            const hios_vfs_rpc_status_t directory_status = find_directory(
                server, client_slot, client->generation,
                snapshot.file, &directory_slot);
            if (directory_status != HIOS_VFS_RPC_OK) {
                status = directory_status == HIOS_VFS_RPC_NOT_OWNER
                    ? HIOS_VFS_PERMISSION_DENIED : HIOS_VFS_STALE_HANDLE;
                break;
            }
            if (server->directories[directory_slot].scope_mount_id !=
                client->scope_mount_id) {
                status = HIOS_VFS_PERMISSION_DENIED;
                break;
            }
            response->file = snapshot.file;
            hios_vfs_dirent_t entry;
            status = hios_vfs_namespace_readdir(
                server->namespace_ref,
                server->directories[directory_slot].namespace_directory,
                &entry);
            if (status == HIOS_VFS_OK) {
                response->file = snapshot.file;
                response->size = entry.size;
                response->node_type = (uint32_t)entry.type;
                response->flags = entry.flags;
                response->data_length = entry.name_length;
                memcpy(response->data, entry.name, entry.name_length);
            }
        }
        break;
    case HIOS_VFS_RPC_OP_CLOSEDIR:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_CLOSEDIR) == 0u)
            break;
        {
            uint32_t directory_slot;
            const hios_vfs_rpc_status_t directory_status = find_directory(
                server, client_slot, client->generation,
                snapshot.file, &directory_slot);
            if (directory_status != HIOS_VFS_RPC_OK) {
                status = directory_status == HIOS_VFS_RPC_NOT_OWNER
                    ? HIOS_VFS_PERMISSION_DENIED : HIOS_VFS_STALE_HANDLE;
                break;
            }
            if (server->directories[directory_slot].scope_mount_id !=
                client->scope_mount_id) {
                status = HIOS_VFS_PERMISSION_DENIED;
                break;
            }
            status = close_directory_slot(
                server, &server->directories[directory_slot]);
        }
        break;
    case HIOS_VFS_RPC_OP_CREATE:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_CREATE) == 0u) break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_create(
                server->namespace_ref, path, snapshot.path_length,
                snapshot.data, snapshot.data_length);
            if (status == HIOS_VFS_OK) response->size = snapshot.data_length;
        }
        break;
    case HIOS_VFS_RPC_OP_MKDIR:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_MKDIR) == 0u) break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_mkdir(
                server->namespace_ref, path, snapshot.path_length);
        }
        break;
    case HIOS_VFS_RPC_OP_WRITE:
    case HIOS_VFS_RPC_OP_APPEND:
        if ((client->rights & (snapshot.opcode == HIOS_VFS_RPC_OP_WRITE
                ? HIOS_VFS_RPC_RIGHT_WRITE : HIOS_VFS_RPC_RIGHT_APPEND)) == 0u)
            break;
        {
            uint32_t file_slot = 0u;
            const hios_vfs_rpc_status_t file_status = find_file(
                server, client_slot, client->generation,
                snapshot.file, &file_slot);
            if (file_status != HIOS_VFS_RPC_OK) {
                status = file_status == HIOS_VFS_RPC_NOT_OWNER
                    ? HIOS_VFS_PERMISSION_DENIED : HIOS_VFS_STALE_HANDLE;
                break;
            }
            hios_vfs_rpc_file_slot_t *file = &server->files[file_slot];
            if (file->scope_mount_id != client->scope_mount_id ||
                (file->open_mode & HIOS_VFS_OPEN_WRITE) == 0u) {
                status = HIOS_VFS_PERMISSION_DENIED;
                break;
            }
            status = snapshot.opcode == HIOS_VFS_RPC_OP_WRITE
                ? hios_vfs_namespace_write(
                    server->namespace_ref, file->namespace_file,
                    snapshot.data, snapshot.data_length)
                : hios_vfs_namespace_append(
                    server->namespace_ref, file->namespace_file,
                    snapshot.data, snapshot.data_length);
            if (status == HIOS_VFS_OK) {
                if (snapshot.opcode == HIOS_VFS_RPC_OP_WRITE)
                    file->size = snapshot.data_length;
                else if ((uint64_t)snapshot.data_length > UINT64_MAX - file->size)
                    status = HIOS_VFS_CORRUPT;
                else
                    file->size += snapshot.data_length;
                response->file = snapshot.file;
                response->size = file->size;
            }
        }
        break;
    case HIOS_VFS_RPC_OP_TRUNCATE:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_TRUNCATE) == 0u) break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_truncate(
                server->namespace_ref, path, snapshot.path_length,
                snapshot.offset);
            if (status == HIOS_VFS_OK) response->size = snapshot.offset;
        }
        break;
    case HIOS_VFS_RPC_OP_RENAME:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_RENAME) == 0u) break;
        {
            char old_path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            char new_path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            memcpy(old_path, snapshot.path, snapshot.path_length);
            old_path[snapshot.path_length] = '\0';
            memcpy(new_path, snapshot.path2, snapshot.path2_length);
            new_path[snapshot.path2_length] = '\0';
            status = hios_vfs_namespace_rename(
                server->namespace_ref, old_path, snapshot.path_length,
                new_path, snapshot.path2_length);
        }
        break;
    case HIOS_VFS_RPC_OP_UNLINK:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_UNLINK) == 0u) break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_unlink(
                server->namespace_ref, path, snapshot.path_length);
        }
        break;
    case HIOS_VFS_RPC_OP_RMDIR:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_RMDIR) == 0u) break;
        {
            char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
            memcpy(path, snapshot.path, snapshot.path_length);
            path[snapshot.path_length] = '\0';
            status = hios_vfs_namespace_rmdir(
                server->namespace_ref, path, snapshot.path_length);
        }
        break;
    case HIOS_VFS_RPC_OP_SYNC:
        if ((client->rights & HIOS_VFS_RPC_RIGHT_SYNC) == 0u) break;
        status = hios_vfs_namespace_sync_mount(
            server->namespace_ref, client->scope_mount_id);
        break;
    default:
        return HIOS_VFS_RPC_BAD_ENVELOPE;
    }

    response->status = status;
    return HIOS_VFS_RPC_OK;
}
