/* seL4 Call/Reply adapter for the HIOS app-facing VFS client. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc_sel4_transport.h"

#include <string.h>

static hios_vfs_rpc_status_t hios_vfs_rpc_sel4_exchange(
    void *context,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response)
{
    hios_vfs_rpc_sel4_transport_t *transport = context;
    if (transport == NULL || request == NULL || response == NULL ||
        transport->endpoint == 0u || transport->shared == NULL ||
        transport->session == 0u)
        return HIOS_VFS_RPC_BAD_ARGUMENT;

    volatile hios_vfs_rpc_shared_page_t *page = transport->shared;
    if (page->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
        page->session != transport->session ||
        page->page_cookie != transport->page_cookie)
        return HIOS_VFS_RPC_UNAUTHORIZED;

    memcpy((void *)&page->request, request, sizeof(*request));
    page->transport_status = (int32_t)HIOS_VFS_RPC_BAD_ENVELOPE;
    __asm__ volatile("mfence" ::: "memory");

    const seL4_MessageInfo_t reply = seL4_CallWithMRs(
        transport->endpoint,
        seL4_MessageInfo_new(HIOS_VFS_RPC_ENDPOINT_REQUEST_LABEL, 0u, 0u, 0u),
        seL4_Null, seL4_Null, seL4_Null, seL4_Null);

    __asm__ volatile("mfence" ::: "memory");
    if (seL4_MessageInfo_get_label(reply) !=
            HIOS_VFS_RPC_ENDPOINT_REPLY_LABEL ||
        seL4_MessageInfo_get_length(reply) != 0u ||
        seL4_MessageInfo_get_extraCaps(reply) != 0u ||
        page->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
        page->session != transport->session ||
        page->page_cookie != transport->page_cookie)
        return HIOS_VFS_RPC_BAD_ENVELOPE;

    const int32_t status = page->transport_status;
    if (status != (int32_t)HIOS_VFS_RPC_OK)
        return status <= (int32_t)HIOS_VFS_RPC_OK &&
               status >= (int32_t)HIOS_VFS_RPC_STALE_DIRECTORY
            ? (hios_vfs_rpc_status_t)status
            : HIOS_VFS_RPC_BAD_ENVELOPE;

    memcpy(response, (const void *)&page->response, sizeof(*response));
    return HIOS_VFS_RPC_OK;
}

hios_vfs_rpc_status_t hios_vfs_rpc_sel4_client_init(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_sel4_transport_t *transport,
    seL4_CPtr endpoint,
    volatile hios_vfs_rpc_shared_page_t *shared)
{
    if (client == NULL || transport == NULL || endpoint == 0u ||
        shared == NULL || shared->session == 0u ||
        shared->page_cookie == 0u ||
        shared->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
        shared->transport_status != (int32_t)HIOS_VFS_RPC_OK)
        return HIOS_VFS_RPC_BAD_ARGUMENT;

    memset(transport, 0, sizeof(*transport));
    transport->endpoint = endpoint;
    transport->shared = shared;
    transport->session = shared->session;
    transport->page_cookie = shared->page_cookie;
    return hios_vfs_rpc_client_init(
        client, hios_vfs_rpc_sel4_exchange, transport, transport->session);
}

void hios_vfs_rpc_sel4_client_retire(
    hios_vfs_rpc_sel4_transport_t *transport)
{
    if (transport != NULL)
        memset(transport, 0, sizeof(*transport));
}
