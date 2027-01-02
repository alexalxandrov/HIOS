/* seL4 Call/Reply adapter for the HIOS app-facing VFS client. SPDX-License-Identifier: MIT. */
#include "hios_vfs_rpc_sel4_transport.h"

#include <string.h>

static int ranges_overlap(const volatile void *left, size_t left_bytes,
                    const volatile void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static hios_vfs_rpc_status_t hios_vfs_rpc_sel4_exchange(
    void *context,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response)
{
    hios_vfs_rpc_sel4_transport_t *transport = context;
    if (transport == NULL || request == NULL || response == NULL ||
        transport->endpoint == 0u || transport->shared == NULL ||
        transport->session == 0u ||
        ranges_overlap(transport, sizeof(*transport), request, sizeof(*request)) ||
        ranges_overlap(transport, sizeof(*transport), response, sizeof(*response)) ||
        ranges_overlap(request, sizeof(*request), response, sizeof(*response)) ||
        ranges_overlap(transport->shared, sizeof(*transport->shared),
                       request, sizeof(*request)) ||
        ranges_overlap(transport->shared, sizeof(*transport->shared),
                       response, sizeof(*response)))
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
    /*
     * transport_status describes the previous RPC exchange; it is not part
     * of the binding identity or proof that the service is active. A completed
     * negative probe (for example cross-client UNAUTHORIZED) may legitimately
     * leave an error here. The first new exchange resets it to BAD_ENVELOPE
     * and requires the active server to overwrite it before accepting a reply.
     */
    if (client == NULL || transport == NULL || endpoint == 0u ||
        shared == NULL || shared->session == 0u ||
        shared->page_cookie == 0u ||
        shared->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
        ranges_overlap(client, sizeof(*client), transport, sizeof(*transport)) ||
        ranges_overlap(client, sizeof(*client), shared, sizeof(*shared)) ||
        ranges_overlap(transport, sizeof(*transport), shared, sizeof(*shared)))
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
