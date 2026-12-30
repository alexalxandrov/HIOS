/* HIOS bounded block-service policy core v1. SPDX-License-Identifier: MIT. */
#include "hios_block_service.h"

#include <string.h>

#define HIOS_BLOCK_SERVICE_STATE_MAGIC UINT32_C(0x48425331)
#define HIOS_BLOCK_SERVICE_STATE_ONLINE 1u
#define HIOS_BLOCK_SERVICE_STATE_GONE 2u
#define HIOS_BLOCK_SERVICE_STATE_QUARANTINED 3u

static int ranges_overlap(const void *left, size_t left_bytes,
                          const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b)
        return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static int provider_valid(const hios_block_provider_t *provider)
{
    if (provider == NULL || provider->context == NULL ||
        provider->context_bytes == 0u ||
        provider->device_id == 0u || provider->generation == 0u ||
        provider->block_count == 0u ||
        (provider->block_size != HIOS_BLOCK_MIN_SIZE &&
         provider->block_size != HIOS_BLOCK_MAX_SIZE) ||
        provider->max_transfer_blocks == 0u ||
        provider->max_transfer_blocks > HIOS_BLOCK_MAX_TRANSFER_BLOCKS ||
        provider->read == NULL || provider->write == NULL ||
        provider->flush == NULL)
        return 0;
    return 1;
}

static int service_valid(const hios_block_service_t *service)
{
    if (service == NULL || service->magic != HIOS_BLOCK_SERVICE_STATE_MAGIC ||
        service->service_generation == 0u ||
        !provider_valid(service->provider))
        return 0;
    const hios_block_provider_t *provider = service->provider;
    return provider->device_id == service->device_id &&
           provider->generation == service->device_generation &&
           !ranges_overlap(service, sizeof(*service), provider, sizeof(*provider)) &&
           !ranges_overlap(service, sizeof(*service),
                           provider->context, provider->context_bytes) &&
           !ranges_overlap(provider, sizeof(*provider),
                           provider->context, provider->context_bytes);
}

static int provider_context_overlaps(const hios_block_provider_t *provider,
                                     const void *pointer, size_t bytes)
{
    return provider != NULL && pointer != NULL && bytes != 0u &&
           ranges_overlap(provider->context, provider->context_bytes,
                          pointer, bytes);
}

static uint64_t make_session_token(const hios_block_service_t *service,
                                   uint32_t slot_generation,
                                   size_t slot_index)
{
    return ((uint64_t)service->service_generation << 48) |
           ((uint64_t)slot_generation << 16) |
           (uint64_t)(slot_index + 1u);
}

static int decode_session_token(const hios_block_service_t *service,
                                uint64_t token, size_t *slot_index,
                                uint32_t *slot_generation)
{
    const uint16_t service_generation = (uint16_t)(token >> 48);
    const uint32_t generation = (uint32_t)(token >> 16);
    const uint16_t slot_id = (uint16_t)token;
    if (token == 0u || service_generation == 0u ||
        service_generation != service->service_generation ||
        generation == 0u || slot_id == 0u ||
        slot_id > HIOS_BLOCK_SERVICE_MAX_CLIENTS)
        return 0;
    *slot_index = (size_t)(slot_id - 1u);
    *slot_generation = generation;
    return 1;
}

static hios_block_service_status_t response_finish(
    hios_block_service_response_t *response,
    const hios_block_service_request_t *request,
    const hios_block_service_t *service,
    hios_block_service_status_t status, size_t bytes_transferred,
    uint32_t durable)
{
    memset(response, 0, sizeof(*response));
    response->magic = HIOS_BLOCK_SERVICE_MAGIC;
    response->version = HIOS_BLOCK_SERVICE_VERSION;
    response->status = (int32_t)status;
    response->sequence = request != NULL ? request->sequence : 0u;
    response->write_epoch = service != NULL ? service->write_epoch : 0u;
    response->durable_epoch = service != NULL ? service->durable_epoch : 0u;
    response->bytes_transferred = bytes_transferred > UINT32_MAX
        ? UINT32_MAX : (uint32_t)bytes_transferred;
    response->durable = durable;
    return status;
}

static hios_block_service_status_t map_provider_status(
    hios_block_service_t *service,
    hios_block_provider_status_t provider_status,
    int is_flush)
{
    switch (provider_status) {
    case HIOS_BLOCK_PROVIDER_OK:
        return HIOS_BLOCK_SERVICE_OK;
    case HIOS_BLOCK_PROVIDER_DEVICE_GONE:
        service->device_state = HIOS_BLOCK_SERVICE_STATE_GONE;
        return HIOS_BLOCK_SERVICE_DEVICE_GONE;
    case HIOS_BLOCK_PROVIDER_TIMEOUT:
    case HIOS_BLOCK_PROVIDER_RESET:
        service->device_state = HIOS_BLOCK_SERVICE_STATE_QUARANTINED;
        return HIOS_BLOCK_SERVICE_QUARANTINED;
    case HIOS_BLOCK_PROVIDER_IO_ERROR:
        return is_flush ? HIOS_BLOCK_SERVICE_FLUSH_FAILED
                        : HIOS_BLOCK_SERVICE_IO_ERROR;
    default:
        service->device_state = HIOS_BLOCK_SERVICE_STATE_QUARANTINED;
        return HIOS_BLOCK_SERVICE_PROVIDER_PROTOCOL_ERROR;
    }
}

hios_block_service_status_t hios_block_service_init(
    hios_block_service_t *service, const hios_block_provider_t *provider,
    uint32_t service_generation)
{
    if (service == NULL || service_generation == 0u ||
        service_generation > UINT32_C(0xffff))
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if (!provider_valid(provider)) return HIOS_BLOCK_SERVICE_BAD_DEVICE;
    if (ranges_overlap(service, sizeof(*service), provider, sizeof(*provider)) ||
        ranges_overlap(service, sizeof(*service),
                       provider->context, provider->context_bytes) ||
        ranges_overlap(provider, sizeof(*provider),
                       provider->context, provider->context_bytes))
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;

    memset(service, 0, sizeof(*service));
    service->magic = HIOS_BLOCK_SERVICE_STATE_MAGIC;
    service->device_state = HIOS_BLOCK_SERVICE_STATE_ONLINE;
    service->service_generation = (uint16_t)service_generation;
    service->device_id = provider->device_id;
    service->device_generation = provider->generation;
    service->provider = provider;
    return HIOS_BLOCK_SERVICE_OK;
}

hios_block_service_status_t hios_block_service_grant(
    hios_block_service_t *service, uint64_t trusted_badge,
    uint64_t volume_id, uint32_t volume_generation,
    uint64_t first_lba, uint64_t block_count, uint32_t rights,
    uint64_t *session_out)
{
    if (!service_valid(service) || trusted_badge == 0u || volume_id == 0u ||
        volume_generation == 0u || block_count == 0u || rights == 0u ||
        (rights & ~HIOS_BLOCK_SERVICE_RIGHT_ALL) != 0u || session_out == NULL)
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if (ranges_overlap(service, sizeof(*service), session_out,
                       sizeof(*session_out)) ||
        ranges_overlap(service->provider, sizeof(*service->provider),
                       session_out, sizeof(*session_out)) ||
        provider_context_overlaps(service->provider, session_out,
                                  sizeof(*session_out)))
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if ((rights & HIOS_BLOCK_SERVICE_RIGHT_WRITE) != 0u &&
        (rights & HIOS_BLOCK_SERVICE_RIGHT_FLUSH) == 0u)
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if ((rights & HIOS_BLOCK_SERVICE_RIGHT_FLUSH) != 0u &&
        (rights & HIOS_BLOCK_SERVICE_RIGHT_WRITE) == 0u)
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if (first_lba >= service->provider->block_count ||
        block_count > service->provider->block_count - first_lba)
        return HIOS_BLOCK_SERVICE_OUT_OF_RANGE;
    if (service->device_state != HIOS_BLOCK_SERVICE_STATE_ONLINE)
        return service->device_state == HIOS_BLOCK_SERVICE_STATE_GONE
            ? HIOS_BLOCK_SERVICE_DEVICE_GONE
            : HIOS_BLOCK_SERVICE_QUARANTINED;

    hios_block_service_session_t *free_slot = NULL;
    for (size_t i = 0u; i < HIOS_BLOCK_SERVICE_MAX_CLIENTS; ++i) {
        hios_block_service_session_t *slot = &service->sessions[i];
        if (slot->active != 0u && slot->badge == trusted_badge)
            return HIOS_BLOCK_SERVICE_UNAUTHORIZED;
        if (slot->active == 0u && slot->retired == 0u && free_slot == NULL)
            free_slot = slot;
    }
    if (free_slot == NULL) return HIOS_BLOCK_SERVICE_NO_CAPACITY;

    if (free_slot->generation == 0u)
        free_slot->generation = 1u;
    free_slot->badge = trusted_badge;
    free_slot->volume_id = volume_id;
    free_slot->volume_generation = volume_generation;
    free_slot->first_lba = first_lba;
    free_slot->block_count = block_count;
    free_slot->last_sequence = 0u;
    free_slot->rights = rights;
    free_slot->active = 1u;
    const size_t slot_index = (size_t)(free_slot - service->sessions);
    *session_out = make_session_token(service, free_slot->generation,
                                      slot_index);
    return HIOS_BLOCK_SERVICE_OK;
}

hios_block_service_status_t hios_block_service_revoke(
    hios_block_service_t *service, uint64_t session)
{
    if (!service_valid(service) || session == 0u)
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    size_t slot_index = 0u;
    uint32_t generation = 0u;
    if (!decode_session_token(service, session, &slot_index, &generation))
        return HIOS_BLOCK_SERVICE_STALE_SESSION;
    hios_block_service_session_t *slot = &service->sessions[slot_index];
    if (slot->active == 0u || slot->generation != generation)
        return HIOS_BLOCK_SERVICE_STALE_SESSION;

    slot->active = 0u;
    slot->badge = 0u;
    slot->volume_id = 0u;
    slot->volume_generation = 0u;
    slot->first_lba = 0u;
    slot->block_count = 0u;
    slot->last_sequence = 0u;
    slot->rights = 0u;
    if (slot->generation == UINT32_MAX)
        slot->retired = 1u;
    else
        ++slot->generation;
    return HIOS_BLOCK_SERVICE_OK;
}

hios_block_service_status_t hios_block_service_dispatch(
    hios_block_service_t *service, uint64_t caller_badge,
    const hios_block_service_request_t *request,
    hios_block_service_response_t *response,
    void *buffer, size_t buffer_bytes)
{
    if (response == NULL) return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if (request == NULL || service == NULL) {
        const hios_block_service_t *safe_service =
            service_valid(service) ? service : NULL;
        return response_finish(response, NULL, safe_service,
                               HIOS_BLOCK_SERVICE_BAD_ARGUMENT, 0u, 0u);
    }
    if (ranges_overlap(request, sizeof(*request), response, sizeof(*response)) ||
        ranges_overlap(service, sizeof(*service), response, sizeof(*response)) ||
        ranges_overlap(service, sizeof(*service), request, sizeof(*request)))
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if (service_valid(service) &&
        (ranges_overlap(service->provider, sizeof(*service->provider),
                        response, sizeof(*response)) ||
         ranges_overlap(service->provider, sizeof(*service->provider),
                        request, sizeof(*request)) ||
         provider_context_overlaps(service->provider, response,
                                   sizeof(*response)) ||
         provider_context_overlaps(service->provider, request,
                                   sizeof(*request))))
        return HIOS_BLOCK_SERVICE_BAD_ARGUMENT;
    if (!service_valid(service))
        return response_finish(response, NULL, NULL,
                               HIOS_BLOCK_SERVICE_BAD_ARGUMENT, 0u, 0u);

    hios_block_service_request_t packet;
    memcpy(&packet, request, sizeof(packet));
    const hios_block_provider_t *provider = service->provider;
    if (packet.magic != HIOS_BLOCK_SERVICE_MAGIC ||
        packet.version != HIOS_BLOCK_SERVICE_VERSION ||
        packet.sequence == 0u || packet.session == 0u ||
        packet.flags != 0u || packet.reserved != 0u ||
        (packet.opcode != HIOS_BLOCK_SERVICE_OP_READ &&
         packet.opcode != HIOS_BLOCK_SERVICE_OP_WRITE &&
         packet.opcode != HIOS_BLOCK_SERVICE_OP_FLUSH &&
         packet.opcode != HIOS_BLOCK_SERVICE_OP_INFO))
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_BAD_ENVELOPE, 0u, 0u);

    size_t required_bytes = 0u;
    if (packet.opcode == HIOS_BLOCK_SERVICE_OP_FLUSH ||
        packet.opcode == HIOS_BLOCK_SERVICE_OP_INFO) {
        if (packet.relative_lba != 0u || packet.block_count != 0u ||
            packet.data_bytes != 0u || buffer != NULL || buffer_bytes != 0u)
            return response_finish(response, &packet, service,
                                   HIOS_BLOCK_SERVICE_BAD_ENVELOPE, 0u, 0u);
    } else {
        if (packet.block_count == 0u)
            return response_finish(response, &packet, service,
                                   HIOS_BLOCK_SERVICE_BAD_ENVELOPE, 0u, 0u);
        if (packet.block_count > provider->max_transfer_blocks ||
            packet.block_count > HIOS_BLOCK_MAX_TRANSFER_BLOCKS)
            return response_finish(response, &packet, service,
                                   HIOS_BLOCK_SERVICE_REQUEST_TOO_LARGE, 0u, 0u);
        const uint64_t required64 =
            (uint64_t)packet.block_count * provider->block_size;
        if (required64 > (uint64_t)(size_t)-1 ||
            required64 > UINT32_MAX)
            return response_finish(response, &packet, service,
                                   HIOS_BLOCK_SERVICE_BUFFER_TOO_SMALL, 0u, 0u);
        required_bytes = (size_t)required64;
        if (packet.data_bytes != (uint32_t)required_bytes)
            return response_finish(response, &packet, service,
                packet.data_bytes < required_bytes
                    ? HIOS_BLOCK_SERVICE_BUFFER_TOO_SMALL
                    : HIOS_BLOCK_SERVICE_BAD_ENVELOPE, 0u, 0u);
        if (buffer == NULL || buffer_bytes < required_bytes)
            return response_finish(response, &packet, service,
                                   HIOS_BLOCK_SERVICE_BUFFER_TOO_SMALL, 0u, 0u);
        if (ranges_overlap(buffer, required_bytes, service, sizeof(*service)) ||
            ranges_overlap(buffer, required_bytes, provider, sizeof(*provider)) ||
            provider_context_overlaps(provider, buffer, required_bytes) ||
            ranges_overlap(buffer, required_bytes, request, sizeof(*request)) ||
            ranges_overlap(buffer, required_bytes, response, sizeof(*response)))
            return response_finish(response, &packet, service,
                                   HIOS_BLOCK_SERVICE_BAD_ARGUMENT, 0u, 0u);
    }

    size_t slot_index = 0u;
    uint32_t generation = 0u;
    if (!decode_session_token(service, packet.session,
                              &slot_index, &generation))
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_STALE_SESSION, 0u, 0u);
    hios_block_service_session_t *session =
        &service->sessions[slot_index];
    if (session->active == 0u || session->generation != generation)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_STALE_SESSION, 0u, 0u);
    if (session->badge != caller_badge || caller_badge == 0u)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_UNAUTHORIZED, 0u, 0u);
    if (session->last_sequence == UINT64_MAX)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_SEQUENCE_EXHAUSTED, 0u, 0u);
    if (packet.sequence <= session->last_sequence)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_REPLAY, 0u, 0u);
    session->last_sequence = packet.sequence;

    if (service->device_state == HIOS_BLOCK_SERVICE_STATE_GONE)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_DEVICE_GONE, 0u, 0u);
    if (service->device_state != HIOS_BLOCK_SERVICE_STATE_ONLINE)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_QUARANTINED, 0u, 0u);

    uint32_t required_right = packet.opcode == HIOS_BLOCK_SERVICE_OP_INFO
        ? HIOS_BLOCK_SERVICE_RIGHT_INFO :
        packet.opcode == HIOS_BLOCK_SERVICE_OP_READ
            ? HIOS_BLOCK_SERVICE_RIGHT_READ :
        packet.opcode == HIOS_BLOCK_SERVICE_OP_WRITE
            ? HIOS_BLOCK_SERVICE_RIGHT_WRITE : HIOS_BLOCK_SERVICE_RIGHT_FLUSH;
    if ((session->rights & required_right) == 0u)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_PERMISSION_DENIED, 0u, 0u);

    if (packet.opcode == HIOS_BLOCK_SERVICE_OP_INFO) {
        (void)response_finish(response, &packet, service,
                              HIOS_BLOCK_SERVICE_OK, 0u, 0u);
        response->volume_id = session->volume_id;
        response->volume_block_count = session->block_count;
        response->volume_generation = session->volume_generation;
        response->block_size = provider->block_size;
        uint32_t transfer_limit = provider->max_transfer_blocks;
        if (transfer_limit > HIOS_BLOCK_MAX_TRANSFER_BLOCKS)
            transfer_limit = HIOS_BLOCK_MAX_TRANSFER_BLOCKS;
        if ((uint64_t)transfer_limit > session->block_count)
            transfer_limit = (uint32_t)session->block_count;
        response->max_transfer_blocks = transfer_limit;
        response->supported_rights = session->rights;
        return HIOS_BLOCK_SERVICE_OK;
    }

    if (packet.opcode == HIOS_BLOCK_SERVICE_OP_FLUSH) {
        const hios_block_provider_status_t provider_status =
            provider->flush(provider->context);
        const hios_block_service_status_t status =
            map_provider_status(service, provider_status, 1);
        if (status != HIOS_BLOCK_SERVICE_OK)
            return response_finish(response, &packet, service,
                                   status, 0u, 0u);
        service->durable_epoch = service->write_epoch;
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_OK, 0u, 1u);
    }

    if (packet.relative_lba >= session->block_count ||
        (uint64_t)packet.block_count >
            session->block_count - packet.relative_lba)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_OUT_OF_RANGE, 0u, 0u);
    if (session->first_lba > UINT64_MAX - packet.relative_lba)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_OUT_OF_RANGE, 0u, 0u);
    if (packet.opcode == HIOS_BLOCK_SERVICE_OP_WRITE &&
        service->write_epoch == UINT64_MAX)
        return response_finish(response, &packet, service,
                               HIOS_BLOCK_SERVICE_SEQUENCE_EXHAUSTED, 0u, 0u);

    size_t completed_bytes = 0u;
    hios_block_provider_status_t provider_status;
    if (packet.opcode == HIOS_BLOCK_SERVICE_OP_READ) {
        provider_status = provider->read(
            provider->context, session->first_lba + packet.relative_lba,
            packet.block_count, buffer, required_bytes, &completed_bytes);
    } else {
        provider_status = provider->write(
            provider->context, session->first_lba + packet.relative_lba,
            packet.block_count, buffer, required_bytes, &completed_bytes);
    }

    if (completed_bytes > required_bytes) {
        service->device_state = HIOS_BLOCK_SERVICE_STATE_QUARANTINED;
        return response_finish(response, &packet, service,
            HIOS_BLOCK_SERVICE_PROVIDER_PROTOCOL_ERROR, 0u, 0u);
    }
    if (packet.opcode == HIOS_BLOCK_SERVICE_OP_WRITE && completed_bytes != 0u)
        ++service->write_epoch;

    hios_block_service_status_t status =
        map_provider_status(service, provider_status, 0);
    if (status == HIOS_BLOCK_SERVICE_OK && completed_bytes != required_bytes)
        status = HIOS_BLOCK_SERVICE_SHORT_IO;
    return response_finish(response, &packet, service, status,
                           completed_bytes, 0u);
}
