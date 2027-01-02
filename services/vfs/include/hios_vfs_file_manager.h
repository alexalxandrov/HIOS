/* Fixed-memory file-manager model over the HIOS VFS RPC client. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_FILE_MANAGER_H
#define HIOS_VFS_FILE_MANAGER_H

#include <stddef.h>
#include <stdint.h>

#include "hios_vfs_rpc_client.h"

#ifndef HIOS_VFS_FILE_MANAGER_MAX_ENTRIES
#define HIOS_VFS_FILE_MANAGER_MAX_ENTRIES 32u
#endif
#define HIOS_VFS_FILE_MANAGER_NO_SELECTION UINT32_MAX

typedef struct {
    hios_vfs_dirent_t entry;
} hios_vfs_file_manager_item_t;

/*
 * UI-independent state for a bounded file-manager application.
 * The RPC client and its transport are borrowed. No heap allocation or
 * direct ext4/Block Service access is used. All methods are synchronous and
 * require external serialization, matching the client API contract.
 *
 * READ may partially fill the destination before a later RPC failure; callers
 * must discard the output unless the method returns RPC_OK and last_status is
 * HIOS_VFS_OK. A file larger than destination_capacity is rejected before
 * opening. Mutations invoke SYNC after the operation, but this model does not
 * claim a crash-atomic multi-operation save transaction.
 */
typedef struct {
    hios_vfs_rpc_client_t *client;
    char current_path[HIOS_VFS_MAX_PATH_BYTES + 1u];
    hios_vfs_file_manager_item_t items[HIOS_VFS_FILE_MANAGER_MAX_ENTRIES];
    uint32_t item_count;
    uint32_t selected_index;
    uint8_t truncated;
    uint8_t listing_valid;
    uint8_t reserved[2];
    hios_vfs_rpc_status_t last_rpc_status;
    hios_vfs_status_t last_status;
} hios_vfs_file_manager_t;

/* Initializes at "/" and immediately enumerates the root directory. */
hios_vfs_rpc_status_t hios_vfs_file_manager_init(
    hios_vfs_file_manager_t *manager,
    hios_vfs_rpc_client_t *client);

/* Re-enumerate current_path, storing at most 32 entries. */
hios_vfs_rpc_status_t hios_vfs_file_manager_refresh(
    hios_vfs_file_manager_t *manager);

hios_vfs_rpc_status_t hios_vfs_file_manager_select(
    hios_vfs_file_manager_t *manager,
    uint32_t index);

hios_vfs_rpc_status_t hios_vfs_file_manager_enter_selected(
    hios_vfs_file_manager_t *manager);

hios_vfs_rpc_status_t hios_vfs_file_manager_parent(
    hios_vfs_file_manager_t *manager);

hios_vfs_rpc_status_t hios_vfs_file_manager_create_file(
    hios_vfs_file_manager_t *manager,
    const char *name, const void *data, size_t data_length);

hios_vfs_rpc_status_t hios_vfs_file_manager_create_directory(
    hios_vfs_file_manager_t *manager,
    const char *name);

hios_vfs_rpc_status_t hios_vfs_file_manager_replace_selected(
    hios_vfs_file_manager_t *manager,
    const void *data, size_t data_length);

/*
 * destination and bytes_read_out must be disjoint from both manager and its
 * borrowed RPC client object, and disjoint from each other.
 */
hios_vfs_rpc_status_t hios_vfs_file_manager_read_selected(
    hios_vfs_file_manager_t *manager,
    void *destination, size_t destination_capacity,
    size_t *bytes_read_out);

hios_vfs_rpc_status_t hios_vfs_file_manager_rename_selected(
    hios_vfs_file_manager_t *manager,
    const char *new_name);

hios_vfs_rpc_status_t hios_vfs_file_manager_delete_selected(
    hios_vfs_file_manager_t *manager);

hios_vfs_rpc_status_t hios_vfs_file_manager_sync(
    hios_vfs_file_manager_t *manager);

#endif
