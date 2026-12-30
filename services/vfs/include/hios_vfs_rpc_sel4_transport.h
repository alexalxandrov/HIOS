/* seL4 Call/Reply adapter for the HIOS app-facing VFS client. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RPC_SEL4_TRANSPORT_H
#define HIOS_VFS_RPC_SEL4_TRANSPORT_H

#include <sel4/sel4.h>
#include "hios_vfs_rpc_client.h"
#include "hios_vfs_rpc_transport.h"

typedef struct {
    seL4_CPtr endpoint;
    volatile hios_vfs_rpc_shared_page_t *shared;
    hios_vfs_rpc_session_t session;
    uint64_t page_cookie;
} hios_vfs_rpc_sel4_transport_t;

/*
 * Bind to an endpoint capability already minted by the trusted supervisor.
 * The shared page is private to this client; neither the request packet nor
 * the caller supplies a badge. Server identity comes from seL4 Recv badge.
 *
 * The current prototype server must have published SERVER_ACTIVE before
 * binding. Its current runtime loop is a finite integration harness; this
 * adapter does not turn that harness into a persistent service.
 */
hios_vfs_rpc_status_t hios_vfs_rpc_sel4_client_init(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_sel4_transport_t *transport,
    seL4_CPtr endpoint,
    volatile hios_vfs_rpc_shared_page_t *shared);

void hios_vfs_rpc_sel4_client_retire(
    hios_vfs_rpc_sel4_transport_t *transport);

#endif
