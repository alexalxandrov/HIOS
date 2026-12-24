/* Pure Supervisor v4 wire decoder. SPDX-License-Identifier: MIT. */
#include "hios_supervisor_wire.h"

hios_supervisor_wire_decode_status_t hios_supervisor_decode_event_peek_reply(
    hios_word_t expected_sequence,
    const hios_supervisor_reply_frame_t *frame,
    hios_supervisor_event_t *event_out)
{
    if (expected_sequence == 0 || frame == 0 || event_out == 0) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_ARGUMENT;
    }

    if (frame->label != HIOS_SUPERVISOR_REPLY_LABEL_VALUE ||
        frame->length != 4u ||
        frame->extra_caps != 0u ||
        frame->badge != 0u) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_ENVELOPE;
    }

    /* The wire header occupies 32 bits and MR2 occupies 24 bits. */
    if ((frame->wire & ~((hios_word_t)0xffffffffu)) != 0u ||
        (frame->status_state & ~((hios_word_t)0x00ffffffu)) != 0u) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_RESERVED_BITS;
    }
    if (HIOS_SUPERVISOR_WIRE_VERSION(frame->wire) !=
        HIOS_SUPERVISOR_PROTOCOL_VERSION) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_VERSION;
    }
    if (HIOS_SUPERVISOR_WIRE_OPCODE(frame->wire) !=
        HIOS_SUPERVISOR_OP_EVENT_PEEK) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_OPCODE;
    }
    if (frame->request_id != expected_sequence) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_SEQUENCE;
    }
    if (HIOS_SUPERVISOR_WIRE_STATUS(frame->status_state) !=
        HIOS_SUPERVISOR_STATUS_OK) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_STATUS;
    }
    if (HIOS_SUPERVISOR_WIRE_ACTION(frame->status_state) !=
        HIOS_SUPERVISOR_ACTION_NONE) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_ACTION;
    }

    const hios_word_t service_id =
        HIOS_SUPERVISOR_WIRE_SERVICE_ID(frame->wire);
    const hios_word_t event_type =
        HIOS_SUPERVISOR_WIRE_STATE(frame->status_state);
    if (service_id == 0u || frame->generation == 0u) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_IDENTITY;
    }
    if (event_type < HIOS_SUPERVISOR_EVENT_STARTING ||
        event_type > HIOS_SUPERVISOR_EVENT_STOPPED) {
        return HIOS_SUPERVISOR_WIRE_DECODE_BAD_EVENT_TYPE;
    }

    event_out->sequence = frame->request_id;
    event_out->service_id = service_id;
    event_out->generation = frame->generation;
    event_out->type = event_type;
    return HIOS_SUPERVISOR_WIRE_DECODE_OK;
}
