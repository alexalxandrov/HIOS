/* Asynchronous seL4 Notification adapter for the HIOS VFS client. SPDX-License-Identifier: MIT. */
#ifndef HIOS_VFS_RPC_SEL4_TRANSPORT_H
#define HIOS_VFS_RPC_SEL4_TRANSPORT_H

#include <sel4/sel4.h>
#include "hios_vfs_rpc_client.h"
#include "hios_vfs_rpc_transport.h"

typedef struct {
    seL4_CPtr request_notification;
    seL4_CPtr reply_notification;
    seL4_Word reply_badge;
    volatile hios_vfs_rpc_shared_page_t *shared;
    hios_vfs_rpc_session_t session;
    uint64_t page_cookie;
    uint64_t service_generation;
    uint64_t next_request_sequence;
    uint64_t timeout_ticks;
    uint64_t max_polls;
    uint8_t quarantined;
} hios_vfs_rpc_sel4_transport_t;

/*
 * Bind to request-Signal and reply-Poll capabilities minted by the trusted
 * Supervisor. Request and response notifications are distinct; the caller
 * cannot supply a badge in the RPC packet. service_generation and reply_badge
 * are trusted values derived from the Supervisor's application grant.
 *
 * After timeout or a stale/late response the shared page is permanently
 * quarantined. It must not be rebound until the owning service is stopped,
 * its endpoint/capabilities are revoked, and a fresh page is granted.
 */
hios_vfs_rpc_status_t hios_vfs_rpc_sel4_client_init(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_sel4_transport_t *transport,
    seL4_CPtr request_notification,
    seL4_CPtr reply_notification,
    seL4_Word reply_badge,
    uint64_t service_generation,
    volatile hios_vfs_rpc_shared_page_t *shared);

void hios_vfs_rpc_sel4_client_retire(
    hios_vfs_rpc_sel4_transport_t *transport);

#endif
