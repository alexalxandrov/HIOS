/* HIOS transport-neutral read-only Block Service client. SPDX-License-Identifier: MIT. */
#include "hios_block_service_client.h"

#include <stdint.h>
#include <string.h>

static int ranges_overlap(const void *left, size_t left_bytes,
                          const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

hios_block_service_status_t hios_block_service_client_dispatch_direct(
    void *transport_context,
    uint64_t caller_badge,
    const hios_block_service_request_t *request,
    hios_block_service_response_t *response,
    void *staging_buffer,
    size_t staging_bytes)
{
    if (transport_context == NULL)
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    return hios_block_service_dispatch(
        (hios_block_service_t *)transport_context, caller_badge,
        request, response, staging_buffer, staging_bytes);
}

int hios_block_service_client_init(
    hios_block_service_client_t *client,
    hios_block_service_client_call_fn call,
    void *transport_context,
    uint64_t caller_badge,
    uint64_t session,
    uint64_t volume_block_count,
    uint32_t block_size,
    uint32_t max_transfer_blocks,
    void *staging_buffer,
    size_t staging_bytes)
{
    if (client == NULL || call == NULL || transport_context == NULL ||
        caller_badge == 0u || session == 0u || volume_block_count == 0u ||
        (block_size != HIOS_BLOCK_MIN_SIZE &&
         block_size != HIOS_BLOCK_MAX_SIZE) ||
        max_transfer_blocks == 0u ||
        max_transfer_blocks > HIOS_BLOCK_MAX_TRANSFER_BLOCKS ||
        staging_buffer == NULL || staging_bytes < block_size ||
        ranges_overlap(client, sizeof(*client),
                       staging_buffer, staging_bytes))
        return -1;

    size_t staging_blocks = staging_bytes / block_size;
    if (staging_blocks == 0u)
        return -1;
    if ((size_t)max_transfer_blocks > staging_blocks)
        max_transfer_blocks = (uint32_t)staging_blocks;

    memset(client, 0, sizeof(*client));
    client->call = call;
    client->transport_context = transport_context;
    client->caller_badge = caller_badge;
    client->session = session;
    client->volume_block_count = volume_block_count;
    client->next_sequence = 1u;
    client->block_size = block_size;
    client->max_transfer_blocks = max_transfer_blocks;
    client->staging_buffer = staging_buffer;
    client->staging_bytes = staging_bytes;
    client->active = 1u;
    return 0;
}

static int block_service_read(
    void *context, uint64_t lba, uint32_t block_count,
    void *destination, size_t destination_bytes)
{
    hios_block_service_client_t *client = context;
    if (client == NULL || client->active == 0u ||
        client->call == NULL || client->transport_context == NULL ||
        client->staging_buffer == NULL || destination == NULL ||
        block_count == 0u || client->block_size == 0u ||
        client->max_transfer_blocks == 0u)
        return -1;

    if (lba >= client->volume_block_count ||
        (uint64_t)block_count > client->volume_block_count - lba ||
        (size_t)block_count > (size_t)-1 / client->block_size ||
        destination_bytes != (size_t)block_count * client->block_size ||
        ranges_overlap(client, sizeof(*client), destination, destination_bytes) ||
        ranges_overlap(client->staging_buffer, client->staging_bytes,
                       destination, destination_bytes))
        return -1;

    const uint32_t calls_needed =
        block_count / client->max_transfer_blocks +
        (block_count % client->max_transfer_blocks != 0u ? 1u : 0u);
    if (client->next_sequence == 0u ||
        (uint64_t)(calls_needed - 1u) >
            UINT64_MAX - client->next_sequence) {
        client->active = 0u;
        return -1;
    }

    uint32_t completed_blocks = 0u;
    while (completed_blocks < block_count) {
        uint32_t chunk = block_count - completed_blocks;
        if (chunk > client->max_transfer_blocks)
            chunk = client->max_transfer_blocks;
        const size_t chunk_bytes = (size_t)chunk * client->block_size;

        memset(&client->request, 0, sizeof(client->request));
        client->request.magic = HIOS_BLOCK_SERVICE_MAGIC;
        client->request.version = HIOS_BLOCK_SERVICE_VERSION;
        client->request.opcode = HIOS_BLOCK_SERVICE_OP_READ;
        client->request.sequence = client->next_sequence;
        client->request.session = client->session;
        client->request.relative_lba = lba + completed_blocks;
        client->request.block_count = chunk;
        client->request.data_bytes = (uint32_t)chunk_bytes;
        memset(&client->response, 0, sizeof(client->response));

        const hios_block_service_status_t status = client->call(
            client->transport_context, client->caller_badge,
            &client->request, &client->response,
            client->staging_buffer, client->staging_bytes);
        if (client->response.magic != HIOS_BLOCK_SERVICE_MAGIC ||
            client->response.version != HIOS_BLOCK_SERVICE_VERSION ||
            client->response.sequence != client->request.sequence ||
            client->response.status != (int32_t)status) {
            client->active = 0u;
            return -1;
        }
        if (status != HIOS_BLOCK_SERVICE_OK ||
            client->response.bytes_transferred != chunk_bytes) {
            /* A failed/ambiguous call cannot safely be retried with this token. */
            client->active = 0u;
            return -1;
        }

        memcpy((uint8_t *)destination +
                   (size_t)completed_blocks * client->block_size,
               client->staging_buffer, chunk_bytes);
        ++client->next_sequence;
        completed_blocks += chunk;
    }
    return 0;
}

int hios_block_service_client_make_device(
    hios_block_service_client_t *client,
    hios_block_device_t *device)
{
    if (client == NULL || device == NULL || client->active == 0u ||
        client->block_size == 0u || client->volume_block_count == 0u ||
        client->max_transfer_blocks == 0u)
        return -1;
    device->context = client;
    device->block_count = client->volume_block_count;
    device->block_size = client->block_size;
    /*
     * The block API limit is the largest logical read accepted by this
     * adapter. The callback splits it into private staging-sized service
     * transactions, each bounded by client->max_transfer_blocks.
     */
    device->max_transfer_blocks = HIOS_BLOCK_MAX_TRANSFER_BLOCKS;
    device->read = block_service_read;
    return hios_block_device_validate(device) == HIOS_BLOCK_OK ? 0 : -1;
}
