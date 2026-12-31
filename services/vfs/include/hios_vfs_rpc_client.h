/* HIOS transport-independent VFS RPC client. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RPC_CLIENT_H
#define HIOS_VFS_RPC_CLIENT_H

#include <stddef.h>
#include <stdint.h>

#include "hios_vfs_rpc.h"

/*
 * The exchange callback is a trusted transport adapter. On seL4 it publishes
 * the request to a private page, signals a badge-bound request Notification,
 * and polls a separate per-client reply Notification until an absolute
 * deadline. It derives caller identity from the received kernel badge; the
 * request packet never supplies authority. Host tests may bind the callback
 * directly to hios_vfs_rpc_dispatch().
 *
 * The callback and its context are borrowed. Calls are serialized. A timeout,
 * stale response, or malformed response poisons the client because the
 * server may already have consumed the operation. Its shared page remains
 * quarantined until Supervisor-confirmed teardown and a fresh grant.
 */
typedef hios_vfs_rpc_status_t (*hios_vfs_rpc_exchange_fn)(
    void *context,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response);

typedef struct {
    hios_vfs_rpc_exchange_fn exchange;
    void *exchange_context;
    hios_vfs_rpc_session_t session;
    uint64_t next_sequence;
    uint8_t active;
    uint8_t reserved[7];
} hios_vfs_rpc_client_t;

/* Initialize from a trusted VFS-granted session token and transport binding. */
hios_vfs_rpc_status_t hios_vfs_rpc_client_init(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_exchange_fn exchange,
    void *exchange_context,
    hios_vfs_rpc_session_t session);

/* Retire local state. Server-side handle cleanup still requires session revoke. */
hios_vfs_rpc_status_t hios_vfs_rpc_client_retire(
    hios_vfs_rpc_client_t *client);

/*
 * Every operation returns an RPC/transport status. On HIOS_VFS_RPC_OK,
 * operation_status_out receives the filesystem result (including ordinary
 * errors such as NOT_FOUND or PERMISSION_DENIED). Outputs are published only
 * when the RPC and operation both succeed, except read bytes_read_out is set
 * to zero before dispatch and remains zero on failure.
 */
hios_vfs_rpc_status_t hios_vfs_rpc_client_stat(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_node_t *node_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_open(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    uint32_t open_mode,
    hios_vfs_rpc_file_t *file_out,
    hios_vfs_node_t *node_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_read(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    uint64_t offset,
    void *destination, size_t capacity,
    size_t *bytes_read_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_close(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_opendir(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_rpc_dir_t *directory_out,
    hios_vfs_node_t *node_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_readdir(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_dir_t directory,
    hios_vfs_dirent_t *entry_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_closedir(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_dir_t directory,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_create(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    const void *data, size_t data_length,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_mkdir(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_write(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    const void *data, size_t data_length,
    uint64_t *new_size_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_append(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_file_t file,
    const void *data, size_t data_length,
    uint64_t *new_size_out,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_truncate(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    uint64_t new_size,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_rename(
    hios_vfs_rpc_client_t *client,
    const char *old_path, size_t old_path_length,
    const char *new_path, size_t new_path_length,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_unlink(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_rmdir(
    hios_vfs_rpc_client_t *client,
    const char *path, size_t path_length,
    hios_vfs_status_t *operation_status_out);

hios_vfs_rpc_status_t hios_vfs_rpc_client_sync(
    hios_vfs_rpc_client_t *client,
    hios_vfs_status_t *operation_status_out);

#endif
