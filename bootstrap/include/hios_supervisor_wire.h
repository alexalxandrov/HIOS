/* Pure Supervisor v4 wire decoder. SPDX-License-Identifier: MIT. */
#ifndef HIOS_SUPERVISOR_WIRE_H
#define HIOS_SUPERVISOR_WIRE_H

#include "hios_supervisor_state.h"

#define HIOS_SUPERVISOR_READY_LABEL_VALUE ((hios_word_t)0x48535244u)
#define HIOS_SUPERVISOR_REQUEST_LABEL_VALUE ((hios_word_t)0x48535251u)
#define HIOS_SUPERVISOR_REPLY_LABEL_VALUE ((hios_word_t)0x48535250u)

#define HIOS_SUPERVISOR_WIRE_HEADER(version, opcode, service_id) \
    (((hios_word_t)(version) & 0xffu) | (((hios_word_t)(opcode) & 0xffu) << 8) | \
     (((hios_word_t)(service_id) & 0xffffu) << 16))
#define HIOS_SUPERVISOR_WIRE_VERSION(word) ((hios_word_t)(word) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_OPCODE(word) (((hios_word_t)(word) >> 8) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_SERVICE_ID(word) (((hios_word_t)(word) >> 16) & 0xffffu)
#define HIOS_SUPERVISOR_WIRE_STATUS_STATE_ACTION(status, state, action) \
    (((hios_word_t)(status) & 0xffu) | (((hios_word_t)(state) & 0xffu) << 8) | \
     (((hios_word_t)(action) & 0xffu) << 16))
#define HIOS_SUPERVISOR_WIRE_STATUS(word) ((hios_word_t)(word) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_STATE(word) (((hios_word_t)(word) >> 8) & 0xffu)
#define HIOS_SUPERVISOR_WIRE_ACTION(word) (((hios_word_t)(word) >> 16) & 0xffu)

typedef struct {
    hios_word_t label;
    hios_word_t length;
    hios_word_t extra_caps;
    hios_word_t badge;
    hios_word_t wire;
    hios_word_t request_id;
    hios_word_t status_state;
    hios_word_t generation;
} hios_supervisor_reply_frame_t;

typedef enum {
    HIOS_SUPERVISOR_WIRE_DECODE_OK = 0,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_ARGUMENT,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_ENVELOPE,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_RESERVED_BITS,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_VERSION,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_OPCODE,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_SEQUENCE,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_STATUS,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_ACTION,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_IDENTITY,
    HIOS_SUPERVISOR_WIRE_DECODE_BAD_EVENT_TYPE
} hios_supervisor_wire_decode_status_t;

/* Output is written only after every envelope and payload check succeeds. */
hios_supervisor_wire_decode_status_t hios_supervisor_decode_event_peek_reply(
    hios_word_t expected_sequence,
    const hios_supervisor_reply_frame_t *frame,
    hios_supervisor_event_t *event_out);

#endif
