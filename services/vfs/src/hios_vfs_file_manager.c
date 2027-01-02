/* Fixed-memory file-manager model over the HIOS VFS RPC client. SPDX-License-Identifier: MIT. */
#include "hios_vfs_file_manager.h"

#include <string.h>
#include <stdint.h>

static int ranges_overlap(const void *left, size_t left_bytes,
                    const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static hios_vfs_rpc_status_t local_error(
    hios_vfs_file_manager_t *manager, hios_vfs_status_t status)
{
    if (manager != NULL &&
        (manager->client == NULL ||
         !ranges_overlap(manager, sizeof(*manager),
                         manager->client, sizeof(*manager->client)))) {
        manager->last_rpc_status = HIOS_VFS_RPC_BAD_ARGUMENT;
        manager->last_status = status;
    }
    return HIOS_VFS_RPC_BAD_ARGUMENT;
}

static hios_vfs_rpc_status_t record_result(
    hios_vfs_file_manager_t *manager,
    hios_vfs_rpc_status_t rpc_status,
    hios_vfs_status_t fs_status)
{
    manager->last_rpc_status = rpc_status;
    manager->last_status = fs_status;
    return rpc_status;
}

static int manager_valid(const hios_vfs_file_manager_t *manager)
{
    return manager != NULL && manager->client != NULL &&
           !ranges_overlap(manager, sizeof(*manager),
                           manager->client, sizeof(*manager->client)) &&
           manager->client->active == 1u;
}

static int valid_name(const char *name, size_t *length_out)
{
    if (name == NULL) return 0;
    const size_t length = strlen(name);
    if (length == 0u || length > HIOS_VFS_MAX_NAME_BYTES ||
        strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
        memchr(name, '/', length) != NULL)
        return 0;
    if (length_out != NULL) *length_out = length;
    return 1;
}

static int make_child_path(
    const char *parent, const char *name, size_t name_length,
    char output[HIOS_VFS_MAX_PATH_BYTES + 1u])
{
    const size_t parent_length = strlen(parent);
    const size_t separator = parent_length == 1u ? 0u : 1u;
    if (parent_length == 0u || parent[0] != '/' ||
        parent_length + separator + name_length > HIOS_VFS_MAX_PATH_BYTES)
        return 0;
    memcpy(output, parent, parent_length);
    size_t offset = parent_length;
    if (separator != 0u) output[offset++] = '/';
    memcpy(output + offset, name, name_length);
    output[offset + name_length] = '\0';
    return 1;
}

static hios_vfs_rpc_status_t sync_and_refresh(
    hios_vfs_file_manager_t *manager)
{
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_sync(
        manager->client, &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    return hios_vfs_file_manager_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_init(
    hios_vfs_file_manager_t *manager,
    hios_vfs_rpc_client_t *client)
{
    if (manager == NULL || client == NULL)
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    if (ranges_overlap(manager, sizeof(*manager), client, sizeof(*client)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;
    if (client->active != 1u)
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    memset(manager, 0, sizeof(*manager));
    manager->client = client;
    manager->selected_index = HIOS_VFS_FILE_MANAGER_NO_SELECTION;
    manager->last_rpc_status = HIOS_VFS_RPC_OK;
    manager->last_status = HIOS_VFS_OK;
    manager->current_path[0] = '/';
    manager->current_path[1] = '\0';
    return hios_vfs_file_manager_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_refresh(
    hios_vfs_file_manager_t *manager)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);

    manager->item_count = 0u;
    manager->selected_index = HIOS_VFS_FILE_MANAGER_NO_SELECTION;
    manager->truncated = 0u;
    manager->listing_valid = 0u;

    hios_vfs_rpc_dir_t directory = 0u;
    hios_vfs_node_t node = {0};
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_opendir(
        manager->client, manager->current_path,
        strlen(manager->current_path), &directory, &node, &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    if (node.type != HIOS_VFS_NODE_DIRECTORY)
        return record_result(manager, HIOS_VFS_RPC_OK, HIOS_VFS_NOT_DIRECTORY);

    int enumeration_failed = 0;
    for (;;) {
        hios_vfs_dirent_t entry = {0};
        fs_status = HIOS_VFS_IO_ERROR;
        rpc = hios_vfs_rpc_client_readdir(
            manager->client, directory, &entry, &fs_status);
        if (rpc != HIOS_VFS_RPC_OK) {
            enumeration_failed = 1;
            break;
        }
        if (fs_status == HIOS_VFS_END_OF_DIRECTORY) break;
        if (fs_status != HIOS_VFS_OK) {
            enumeration_failed = 1;
            break;
        }
        if ((entry.name_length == 1u && entry.name[0] == '.') ||
            (entry.name_length == 2u && entry.name[0] == '.' &&
             entry.name[1] == '.'))
            continue;
        if (manager->item_count == HIOS_VFS_FILE_MANAGER_MAX_ENTRIES) {
            manager->truncated = 1u;
            break;
        }
        manager->items[manager->item_count++].entry = entry;
    }

    hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t close_rpc =
        hios_vfs_rpc_client_closedir(
            manager->client, directory, &close_status);
    if (enumeration_failed) {
        manager->item_count = 0u;
        manager->listing_valid = 0u;
        return record_result(manager, rpc, fs_status);
    }
    if (close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK) {
        manager->item_count = 0u;
        manager->listing_valid = 0u;
        return record_result(manager, close_rpc, close_status);
    }

    manager->listing_valid = 1u;
    manager->selected_index = HIOS_VFS_FILE_MANAGER_NO_SELECTION;
    return record_result(manager, HIOS_VFS_RPC_OK, HIOS_VFS_OK);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_select(
    hios_vfs_file_manager_t *manager, uint32_t index)
{
    if (!manager_valid(manager) || manager->listing_valid == 0u ||
        index >= manager->item_count)
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    manager->selected_index = index;
    return record_result(manager, HIOS_VFS_RPC_OK, HIOS_VFS_OK);
}

static const hios_vfs_dirent_t *selected_entry(
    const hios_vfs_file_manager_t *manager)
{
    if (manager == NULL || manager->listing_valid == 0u ||
        manager->selected_index >= manager->item_count)
        return NULL;
    return &manager->items[manager->selected_index].entry;
}

static int selected_path(
    const hios_vfs_file_manager_t *manager,
    const char *replacement_name, char output[HIOS_VFS_MAX_PATH_BYTES + 1u])
{
    const hios_vfs_dirent_t *entry = selected_entry(manager);
    if (entry == NULL) return 0;
    const char *name = replacement_name != NULL
        ? replacement_name : entry->name;
    size_t name_length = 0u;
    if (!valid_name(name, &name_length)) return 0;
    return make_child_path(manager->current_path, name, name_length, output);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_enter_selected(
    hios_vfs_file_manager_t *manager)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    const hios_vfs_dirent_t *entry = selected_entry(manager);
    if (entry == NULL || entry->type != HIOS_VFS_NODE_DIRECTORY)
        return local_error(manager, HIOS_VFS_NOT_DIRECTORY);
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (!selected_path(manager, NULL, path))
        return local_error(manager, HIOS_VFS_PATH_TOO_LONG);
    const size_t old_length = strlen(manager->current_path) + 1u;
    char previous[HIOS_VFS_MAX_PATH_BYTES + 1u];
    memcpy(previous, manager->current_path, old_length);
    memcpy(manager->current_path, path, strlen(path) + 1u);
    const hios_vfs_rpc_status_t rpc =
        hios_vfs_file_manager_refresh(manager);
    if (rpc != HIOS_VFS_RPC_OK || manager->last_status != HIOS_VFS_OK)
        memcpy(manager->current_path, previous, old_length);
    return rpc;
}

hios_vfs_rpc_status_t hios_vfs_file_manager_parent(
    hios_vfs_file_manager_t *manager)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    const size_t length = strlen(manager->current_path);
    if (length <= 1u) return record_result(manager, HIOS_VFS_RPC_OK, HIOS_VFS_OK);
    char previous[HIOS_VFS_MAX_PATH_BYTES + 1u];
    memcpy(previous, manager->current_path, length + 1u);
    size_t parent_length = length;
    while (parent_length > 1u && manager->current_path[parent_length - 1u] != '/')
        --parent_length;
    if (parent_length > 1u) --parent_length;
    manager->current_path[parent_length] = '\0';
    const hios_vfs_rpc_status_t rpc =
        hios_vfs_file_manager_refresh(manager);
    if (rpc != HIOS_VFS_RPC_OK || manager->last_status != HIOS_VFS_OK)
        memcpy(manager->current_path, previous, length + 1u);
    return rpc;
}

hios_vfs_rpc_status_t hios_vfs_file_manager_create_file(
    hios_vfs_file_manager_t *manager,
    const char *name, const void *data, size_t data_length)
{
    if (!manager_valid(manager) ||
        (data == NULL && data_length != 0u) ||
        data_length > HIOS_VFS_RPC_MAX_WRITE_BYTES)
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    size_t name_length = 0u;
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (!valid_name(name, &name_length) ||
        !make_child_path(manager->current_path, name, name_length, path))
        return local_error(manager, HIOS_VFS_INVALID_PATH);
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_create(
        manager->client, path, strlen(path), data, data_length, &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    return sync_and_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_create_directory(
    hios_vfs_file_manager_t *manager, const char *name)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    size_t name_length = 0u;
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (!valid_name(name, &name_length) ||
        !make_child_path(manager->current_path, name, name_length, path))
        return local_error(manager, HIOS_VFS_INVALID_PATH);
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_mkdir(
        manager->client, path, strlen(path), &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    return sync_and_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_replace_selected(
    hios_vfs_file_manager_t *manager,
    const void *data, size_t data_length)
{
    if (!manager_valid(manager) ||
        (data == NULL && data_length != 0u) ||
        data_length > HIOS_VFS_RPC_MAX_WRITE_BYTES)
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    const hios_vfs_dirent_t *entry = selected_entry(manager);
    if (entry == NULL || entry->type != HIOS_VFS_NODE_REGULAR)
        return local_error(manager, HIOS_VFS_NOT_REGULAR);
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (!selected_path(manager, NULL, path))
        return local_error(manager, HIOS_VFS_INVALID_PATH);

    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    if (data_length == 0u) {
        const hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_truncate(
            manager->client, path, strlen(path), 0u, &fs_status);
        record_result(manager, rpc, fs_status);
        if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    } else {
        hios_vfs_rpc_file_t file = 0u;
        hios_vfs_node_t node = {0};
        hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_open(
            manager->client, path, strlen(path), HIOS_VFS_OPEN_WRITE,
            &file, &node, &fs_status);
        record_result(manager, rpc, fs_status);
        if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
        uint64_t new_size = 0u;
        rpc = hios_vfs_rpc_client_write(
            manager->client, file, data, data_length, &new_size, &fs_status);
        if (rpc == HIOS_VFS_RPC_OK && fs_status == HIOS_VFS_OK &&
            new_size != data_length) {
            rpc = HIOS_VFS_RPC_BAD_ENVELOPE;
            fs_status = HIOS_VFS_IO_ERROR;
        }
        hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
        const hios_vfs_rpc_status_t close_rpc =
            hios_vfs_rpc_client_close(manager->client, file, &close_status);
        if (rpc == HIOS_VFS_RPC_OK && fs_status == HIOS_VFS_OK &&
            (close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK)) {
            rpc = close_rpc;
            fs_status = close_status;
        }
        record_result(manager, rpc, fs_status);
        if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    }
    return sync_and_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_read_selected(
    hios_vfs_file_manager_t *manager,
    void *destination, size_t destination_capacity,
    size_t *bytes_read_out)
{
    if (!manager_valid(manager) || destination == NULL ||
        bytes_read_out == NULL ||
        ranges_overlap(manager, sizeof(*manager), destination, destination_capacity) ||
        ranges_overlap(manager, sizeof(*manager), bytes_read_out, sizeof(*bytes_read_out)) ||
        ranges_overlap(manager->client, sizeof(*manager->client),
                       destination, destination_capacity) ||
        ranges_overlap(manager->client, sizeof(*manager->client),
                       bytes_read_out, sizeof(*bytes_read_out)) ||
        ranges_overlap(destination, destination_capacity, bytes_read_out, sizeof(*bytes_read_out)))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    *bytes_read_out = 0u;
    const hios_vfs_dirent_t *entry = selected_entry(manager);
    if (entry == NULL || entry->type != HIOS_VFS_NODE_REGULAR)
        return local_error(manager, HIOS_VFS_NOT_REGULAR);
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (!selected_path(manager, NULL, path))
        return local_error(manager, HIOS_VFS_INVALID_PATH);

    hios_vfs_rpc_file_t file = 0u;
    hios_vfs_node_t node = {0};
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_open(
        manager->client, path, strlen(path), HIOS_VFS_OPEN_READ,
        &file, &node, &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    if (node.size > (uint64_t)((size_t)-1) || node.size > destination_capacity) {
        hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
        const hios_vfs_rpc_status_t close_rpc =
            hios_vfs_rpc_client_close(manager->client, file, &close_status);
        if (close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK)
            return record_result(manager, close_rpc, close_status);
        return record_result(manager, HIOS_VFS_RPC_OK, HIOS_VFS_BUFFER_TOO_SMALL);
    }

    size_t total = 0u;
    while ((uint64_t)total < node.size) {
        uint8_t chunk[HIOS_VFS_RPC_MAX_READ_BYTES];
        size_t capacity = sizeof(chunk);
        const uint64_t remaining = node.size - (uint64_t)total;
        if ((uint64_t)capacity > remaining) capacity = (size_t)remaining;
        size_t got = 0u;
        rpc = hios_vfs_rpc_client_read(
            manager->client, file, (uint64_t)total, chunk, capacity,
            &got, &fs_status);
        if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK || got == 0u) {
            if (rpc == HIOS_VFS_RPC_OK && fs_status == HIOS_VFS_OK)
                fs_status = HIOS_VFS_IO_ERROR;
            break;
        }
        memcpy((uint8_t *)destination + total, chunk, got);
        total += got;
    }
    hios_vfs_status_t close_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t close_rpc =
        hios_vfs_rpc_client_close(manager->client, file, &close_status);
    if (rpc == HIOS_VFS_RPC_OK && fs_status == HIOS_VFS_OK &&
        (close_rpc != HIOS_VFS_RPC_OK || close_status != HIOS_VFS_OK)) {
        rpc = close_rpc;
        fs_status = close_status;
    }
    if (rpc == HIOS_VFS_RPC_OK && fs_status == HIOS_VFS_OK &&
        (uint64_t)total != node.size)
        fs_status = HIOS_VFS_IO_ERROR;
    if (rpc == HIOS_VFS_RPC_OK && fs_status == HIOS_VFS_OK)
        *bytes_read_out = total;
    record_result(manager, rpc, fs_status);
    return rpc;
}

hios_vfs_rpc_status_t hios_vfs_file_manager_rename_selected(
    hios_vfs_file_manager_t *manager, const char *new_name)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    const hios_vfs_dirent_t *entry = selected_entry(manager);
    size_t new_length = 0u;
    char old_path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    char new_path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (entry == NULL || !selected_path(manager, NULL, old_path) ||
        !valid_name(new_name, &new_length) ||
        !make_child_path(manager->current_path, new_name, new_length, new_path))
        return local_error(manager, HIOS_VFS_INVALID_PATH);
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_rename(
        manager->client, old_path, strlen(old_path),
        new_path, strlen(new_path), &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    return sync_and_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_delete_selected(
    hios_vfs_file_manager_t *manager)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    const hios_vfs_dirent_t *entry = selected_entry(manager);
    char path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    if (entry == NULL || !selected_path(manager, NULL, path))
        return local_error(manager, HIOS_VFS_INVALID_PATH);
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t rpc = entry->type == HIOS_VFS_NODE_DIRECTORY
        ? hios_vfs_rpc_client_rmdir(manager->client, path, strlen(path), &fs_status)
        : hios_vfs_rpc_client_unlink(manager->client, path, strlen(path), &fs_status);
    record_result(manager, rpc, fs_status);
    if (rpc != HIOS_VFS_RPC_OK || fs_status != HIOS_VFS_OK) return rpc;
    return sync_and_refresh(manager);
}

hios_vfs_rpc_status_t hios_vfs_file_manager_sync(
    hios_vfs_file_manager_t *manager)
{
    if (!manager_valid(manager))
        return local_error(manager, HIOS_VFS_BAD_ARGUMENT);
    hios_vfs_status_t fs_status = HIOS_VFS_IO_ERROR;
    const hios_vfs_rpc_status_t rpc = hios_vfs_rpc_client_sync(
        manager->client, &fs_status);
    return record_result(manager, rpc, fs_status);
}
