/* Asynchronous seL4 Notification adapter for the HIOS VFS client. SPDX-License-Identifier: MIT. */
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

static uint64_t hios_vfs_rpc_sel4_read_tsc(void)
{
    unsigned int low = 0u, high = 0u;
    __asm__ volatile("lfence\\n\\trdtsc\\n\\tlfence"
                     : "=a"(low), "=d"(high) : : "memory");
    return ((uint64_t)high << 32) | low;
}

static void quarantine(
    hios_vfs_rpc_sel4_transport_t *transport,
    hios_vfs_rpc_status_t reason)
{
    transport->quarantined = 1u;
    transport->shared->request_state = HIOS_VFS_RPC_REQUEST_TIMED_OUT;
    transport->shared->quarantined = 1u;
    transport->shared->quarantine_reason = (uint32_t)(-reason);
    __asm__ volatile("mfence" ::: "memory");
}

static hios_vfs_rpc_status_t hios_vfs_rpc_sel4_exchange(
    void *context,
    const hios_vfs_rpc_request_t *request,
    hios_vfs_rpc_response_t *response)
{
    hios_vfs_rpc_sel4_transport_t *transport = context;
    if (transport == NULL || request == NULL || response == NULL ||
        transport->request_notification == 0u ||
        transport->reply_notification == 0u ||
        transport->reply_badge == 0u || transport->shared == NULL ||
        transport->session == 0u || transport->service_generation == 0u ||
        transport->timeout_ticks == 0u || transport->max_polls == 0u ||
        transport->quarantined != 0u ||
        ranges_overlap(transport, sizeof(*transport), request, sizeof(*request)) ||
        ranges_overlap(transport, sizeof(*transport), response, sizeof(*response)) ||
        ranges_overlap(request, sizeof(*request), response, sizeof(*response)) ||
        ranges_overlap(transport->shared, sizeof(*transport->shared),
                       request, sizeof(*request)) ||
        ranges_overlap(transport->shared, sizeof(*transport->shared),
                       response, sizeof(*response)))
        return transport != NULL && transport->quarantined != 0u
            ? HIOS_VFS_RPC_QUARANTINED : HIOS_VFS_RPC_BAD_ARGUMENT;

    volatile hios_vfs_rpc_shared_page_t *page = transport->shared;
    if (page->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
        page->session != transport->session ||
        page->page_cookie != transport->page_cookie ||
        page->service_generation != transport->service_generation)
        return HIOS_VFS_RPC_UNAUTHORIZED;
    if (page->quarantined != 0u ||
        page->request_state != HIOS_VFS_RPC_REQUEST_IDLE)
        return HIOS_VFS_RPC_QUARANTINED;
    if (transport->next_request_sequence == UINT64_MAX) {
        quarantine(transport, HIOS_VFS_RPC_STALE_RESPONSE);
        return HIOS_VFS_RPC_STALE_RESPONSE;
    }

    memcpy((void *)&page->request, request, sizeof(*request));
    const uint64_t transport_sequence = ++transport->next_request_sequence;
    const uint64_t start_ticks = hios_vfs_rpc_sel4_read_tsc();
    page->transport_status = (int32_t)HIOS_VFS_RPC_BAD_ENVELOPE;
    page->request_sequence = transport_sequence;
    page->request_generation = transport->service_generation;
    page->request_deadline_ticks = start_ticks + transport->timeout_ticks;
    page->request_state = HIOS_VFS_RPC_REQUEST_PUBLISHED;
    __asm__ volatile("mfence" ::: "memory");

    /* seL4_Signal never waits for a VFS receiver; notification badges OR
     * together, so the VFS service inspects both client pages when awakened. */
    seL4_Signal(transport->request_notification);

    for (uint64_t poll = 0u; poll < transport->max_polls; ++poll) {
        seL4_Word badge = 0u;
        (void)seL4_Poll(transport->reply_notification, &badge);
        if (badge != 0u) {
            __asm__ volatile("mfence" ::: "memory");
            if (badge != transport->reply_badge ||
                page->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
                page->session != transport->session ||
                page->page_cookie != transport->page_cookie ||
                page->service_generation != transport->service_generation ||
                page->response_generation != transport->service_generation ||
                page->response_sequence != transport_sequence ||
                page->response_ticks == 0u ||
                (uint64_t)(page->response_ticks - start_ticks) >=
                    transport->timeout_ticks) {
                quarantine(transport, HIOS_VFS_RPC_STALE_RESPONSE);
                return HIOS_VFS_RPC_STALE_RESPONSE;
            }

            const int32_t status = page->transport_status;
            if (status != (int32_t)HIOS_VFS_RPC_OK) {
                if (status == (int32_t)HIOS_VFS_RPC_TIMEOUT) {
                    quarantine(transport, HIOS_VFS_RPC_TIMEOUT);
                    return HIOS_VFS_RPC_TIMEOUT;
                }
                if (status > (int32_t)HIOS_VFS_RPC_OK ||
                    status < (int32_t)HIOS_VFS_RPC_QUARANTINED)
                    return HIOS_VFS_RPC_BAD_ENVELOPE;
                page->request_state = HIOS_VFS_RPC_REQUEST_IDLE;
                __asm__ volatile("mfence" ::: "memory");
                return (hios_vfs_rpc_status_t)status;
            }

            memcpy(response, (const void *)&page->response, sizeof(*response));
            page->request_state = HIOS_VFS_RPC_REQUEST_IDLE;
            __asm__ volatile("mfence" ::: "memory");
            return HIOS_VFS_RPC_OK;
        }

        if (page->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
            page->service_generation != transport->service_generation) {
            quarantine(transport, HIOS_VFS_RPC_STALE_RESPONSE);
            return HIOS_VFS_RPC_STALE_RESPONSE;
        }
        if ((uint64_t)(hios_vfs_rpc_sel4_read_tsc() - start_ticks) >=
            transport->timeout_ticks) {
            quarantine(transport, HIOS_VFS_RPC_TIMEOUT);
            return HIOS_VFS_RPC_TIMEOUT;
        }
        seL4_Yield();
    }

    quarantine(transport, HIOS_VFS_RPC_TIMEOUT);
    return HIOS_VFS_RPC_TIMEOUT;
}

hios_vfs_rpc_status_t hios_vfs_rpc_sel4_client_init(
    hios_vfs_rpc_client_t *client,
    hios_vfs_rpc_sel4_transport_t *transport,
    seL4_CPtr request_notification,
    seL4_CPtr reply_notification,
    seL4_Word reply_badge,
    uint64_t service_generation,
    volatile hios_vfs_rpc_shared_page_t *shared)
{
    if (client == NULL || transport == NULL ||
        request_notification == 0u || reply_notification == 0u ||
        reply_badge == 0u || service_generation == 0u ||
        shared == NULL || shared->session == 0u ||
        shared->page_cookie == 0u ||
        shared->service_generation != service_generation ||
        shared->request_state != HIOS_VFS_RPC_REQUEST_IDLE ||
        shared->quarantined != 0u ||
        shared->reserved != HIOS_VFS_RPC_SERVER_ACTIVE_MARKER ||
        shared->transport_status != (int32_t)HIOS_VFS_RPC_OK ||
        ranges_overlap(client, sizeof(*client), transport, sizeof(*transport)) ||
        ranges_overlap(client, sizeof(*client), shared, sizeof(*shared)) ||
        ranges_overlap(transport, sizeof(*transport), shared, sizeof(*shared)))
        return HIOS_VFS_RPC_BAD_ARGUMENT;

    memset(transport, 0, sizeof(*transport));
    transport->request_notification = request_notification;
    transport->reply_notification = reply_notification;
    transport->reply_badge = reply_badge;
    transport->shared = shared;
    transport->session = shared->session;
    transport->page_cookie = shared->page_cookie;
    transport->service_generation = service_generation;
    transport->next_request_sequence = shared->request_sequence;
    transport->timeout_ticks = HIOS_VFS_RPC_TIMEOUT_TICKS;
    transport->max_polls = HIOS_VFS_RPC_MAX_POLLS;
    return hios_vfs_rpc_client_init(
        client, hios_vfs_rpc_sel4_exchange, transport, transport->session);
}

void hios_vfs_rpc_sel4_client_retire(
    hios_vfs_rpc_sel4_transport_t *transport)
{
    if (transport != NULL)
        memset(transport, 0, sizeof(*transport));
}
