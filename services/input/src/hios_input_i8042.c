/* HIOS bounded i8042 polling adapter. SPDX-License-Identifier: MIT. */
#include "hios_input_i8042.h"

#include <string.h>

static hios_input_status_t register_device(
    hios_input_i8042_t *state, uint32_t capabilities,
    uint64_t timestamp_ns, uint32_t *device_id_out)
{
    return hios_input_device_register(
        state->broker, capabilities, timestamp_ns, device_id_out);
}

hios_input_status_t hios_input_i8042_init(
    hios_input_i8042_t *state,
    hios_input_broker_t *broker,
    hios_i8042_read8_fn read8,
    hios_i8042_write8_fn write8,
    void *io_context,
    uint8_t mouse_packet_bytes)
{
    if (state == NULL || broker == NULL || read8 == NULL || write8 == NULL ||
        (mouse_packet_bytes != HIOS_PS2_MOUSE_PACKET_MIN_BYTES &&
         mouse_packet_bytes != HIOS_PS2_MOUSE_PACKET_MAX_BYTES))
        return HIOS_INPUT_BAD_ARGUMENT;

    memset(state, 0, sizeof(*state));
    state->read8 = read8;
    state->write8 = write8;
    state->io_context = io_context;
    state->broker = broker;
    state->mouse_packet_bytes = mouse_packet_bytes;
    state->initialized = 1u;
    return HIOS_INPUT_OK;
}

static hios_input_status_t wait_input_buffer_clear(
    hios_input_i8042_t *state)
{
    for (size_t i = 0u; i < HIOS_I8042_INIT_POLL_LIMIT; ++i) {
        uint8_t status = 0u;
        if (state->read8(state->io_context, HIOS_I8042_STATUS_PORT,
                         &status) != 0)
            return HIOS_INPUT_BAD_STATE;
        if ((status & HIOS_I8042_STATUS_INPUT_FULL) == 0u)
            return HIOS_INPUT_OK;
    }
    return HIOS_INPUT_NOT_FOUND;
}

static hios_input_status_t write_controller_command(
    hios_input_i8042_t *state, uint8_t command)
{
    hios_input_status_t status = wait_input_buffer_clear(state);
    if (status != HIOS_INPUT_OK) return status;
    return state->write8(state->io_context, HIOS_I8042_STATUS_PORT,
                         command) == 0
        ? HIOS_INPUT_OK : HIOS_INPUT_BAD_STATE;
}

static hios_input_status_t write_mouse_byte(
    hios_input_i8042_t *state, uint8_t value)
{
    hios_input_status_t status =
        write_controller_command(state, HIOS_I8042_COMMAND_WRITE_AUX);
    if (status != HIOS_INPUT_OK) return status;
    status = wait_input_buffer_clear(state);
    if (status != HIOS_INPUT_OK) return status;
    return state->write8(state->io_context, HIOS_I8042_DATA_PORT, value) == 0
        ? HIOS_INPUT_OK : HIOS_INPUT_BAD_STATE;
}


static hios_input_status_t wait_aux_response(
    hios_input_i8042_t *state, uint8_t *response_out)
{
    if (response_out == NULL) return HIOS_INPUT_BAD_ARGUMENT;
    for (size_t i = 0u; i < HIOS_I8042_INIT_POLL_LIMIT; ++i) {
        uint8_t controller_status = 0u;
        if (state->read8(state->io_context, HIOS_I8042_STATUS_PORT,
                         &controller_status) != 0)
            return HIOS_INPUT_BAD_STATE;
        if ((controller_status & HIOS_I8042_STATUS_OUTPUT_FULL) == 0u)
            continue;

        uint8_t response = 0u;
        if (state->read8(state->io_context, HIOS_I8042_DATA_PORT,
                         &response) != 0)
            return HIOS_INPUT_BAD_STATE;

        if ((controller_status & (HIOS_I8042_STATUS_TIMEOUT |
                                  HIOS_I8042_STATUS_PARITY)) != 0u)
            continue;

        if ((controller_status & HIOS_I8042_STATUS_AUXILIARY) == 0u) {
            /* Never consume a keyboard byte as a mouse command response. */
            if (state->pending_valid != 0u)
                return HIOS_INPUT_BAD_STATE;
            state->pending_byte = response;
            state->pending_auxiliary = 0u;
            state->pending_valid = 1u;
            return HIOS_INPUT_NOT_FOUND;
        }

        *response_out = response;
        return HIOS_INPUT_OK;
    }
    return HIOS_INPUT_NOT_FOUND;
}

/* One bounded PS/2 command byte, with a single retry only on RESEND. */
static hios_input_status_t send_aux_byte_acked(
    hios_input_i8042_t *state, uint8_t value)
{
    for (size_t attempt = 0u; attempt < 2u; ++attempt) {
        hios_input_status_t status = write_mouse_byte(state, value);
        if (status != HIOS_INPUT_OK) return status;

        uint8_t response = 0u;
        status = wait_aux_response(state, &response);
        if (status != HIOS_INPUT_OK) return status;
        if (response == HIOS_PS2_RESPONSE_ACK)
            return HIOS_INPUT_OK;
        if (response != HIOS_PS2_RESPONSE_RESEND || attempt != 0u)
            return HIOS_INPUT_NOT_FOUND;
    }
    return HIOS_INPUT_NOT_FOUND;
}

/*
 * IntelliMouse wheel negotiation is best-effort. Unsupported devices remain
 * usable as ordinary 3-byte PS/2 mice. The sample-rate sequence is the
 * standard 200/100/80 Hz wheel unlock; Get Device ID distinguishes 0x03
 * wheel mice and 0x04 five-button Explorer mice.
 */
static hios_input_status_t negotiate_mouse_packet_size(
    hios_input_i8042_t *state)
{
    static const uint8_t sample_rates[3] = { 200u, 100u, 80u };
    state->mouse_packet_bytes = HIOS_PS2_MOUSE_PACKET_MIN_BYTES;

    for (size_t i = 0u; i < 3u; ++i) {
        hios_input_status_t status = send_aux_byte_acked(
            state, HIOS_PS2_MOUSE_SET_SAMPLE_RATE);
        if (status != HIOS_INPUT_OK) return status;
        status = send_aux_byte_acked(state, sample_rates[i]);
        if (status != HIOS_INPUT_OK) return status;
    }

    hios_input_status_t status = send_aux_byte_acked(
        state, HIOS_PS2_MOUSE_GET_DEVICE_ID);
    if (status != HIOS_INPUT_OK) return status;

    uint8_t device_id = 0u;
    status = wait_aux_response(state, &device_id);
    if (status != HIOS_INPUT_OK) return status;
    if (device_id == 0x03u || device_id == 0x04u)
        state->mouse_packet_bytes = HIOS_PS2_MOUSE_PACKET_MAX_BYTES;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_i8042_enable_mouse(
    hios_input_i8042_t *state)
{
    if (state == NULL || state->initialized != 1u ||
        state->read8 == NULL || state->write8 == NULL)
        return HIOS_INPUT_BAD_ARGUMENT;
    if (state->mouse_enabled != 0u) return HIOS_INPUT_OK;
    if (state->mouse_enable_attempted != 0u) return HIOS_INPUT_NOT_FOUND;

    state->mouse_enable_attempted = 1u;

    hios_input_status_t status = write_controller_command(
        state, HIOS_I8042_COMMAND_ENABLE_AUX);
    if (status != HIOS_INPUT_OK) return status;

    status = negotiate_mouse_packet_size(state);
    if (status == HIOS_INPUT_BAD_STATE)
        return status;
    /* No ID/ACK or a keyboard byte during negotiation means a safe 3-byte fallback. */

    for (size_t attempt = 0u; attempt < 2u; ++attempt) {
        status = write_mouse_byte(
            state, HIOS_PS2_MOUSE_ENABLE_REPORTING);
        if (status != HIOS_INPUT_OK) return status;
        int resend_requested = 0;

        for (size_t i = 0u; i < HIOS_I8042_INIT_POLL_LIMIT; ++i) {
            uint8_t controller_status = 0u;
            if (state->read8(state->io_context, HIOS_I8042_STATUS_PORT,
                             &controller_status) != 0)
                return HIOS_INPUT_BAD_STATE;
            if ((controller_status & HIOS_I8042_STATUS_OUTPUT_FULL) == 0u)
                continue;

            uint8_t response = 0u;
            if (state->read8(state->io_context, HIOS_I8042_DATA_PORT,
                             &response) != 0)
                return HIOS_INPUT_BAD_STATE;

            if ((controller_status & (HIOS_I8042_STATUS_TIMEOUT |
                                      HIOS_I8042_STATUS_PARITY)) != 0u)
                continue;

            if ((controller_status & HIOS_I8042_STATUS_AUXILIARY) == 0u) {
                /* Preserve an early keyboard byte instead of stealing it. */
                if (state->pending_valid != 0u) return HIOS_INPUT_BAD_STATE;
                state->pending_byte = response;
                state->pending_auxiliary = 0u;
                state->pending_valid = 1u;
                return HIOS_INPUT_NOT_FOUND;
            }

            if (response == HIOS_PS2_RESPONSE_ACK) {
                state->mouse_enabled = 1u;
                return HIOS_INPUT_OK;
            }
            if (response == HIOS_PS2_RESPONSE_RESEND) {
                resend_requested = 1;
                break;
            }
            return HIOS_INPUT_NOT_FOUND;
        }

        /* Retry only on an explicit RESEND response, never on timeout. */
        if (resend_requested == 0 || attempt != 0u)
            return HIOS_INPUT_NOT_FOUND;
    }
    return HIOS_INPUT_NOT_FOUND;
}

hios_input_status_t hios_input_i8042_poll(
    hios_input_i8042_t *state,
    uint64_t timestamp_ns,
    size_t max_bytes,
    size_t *bytes_consumed_out)
{
    if (state == NULL || state->initialized != 1u ||
        state->read8 == NULL || state->write8 == NULL || state->broker == NULL ||
        timestamp_ns == 0u || max_bytes == 0u ||
        max_bytes > HIOS_I8042_MAX_POLL_BYTES ||
        bytes_consumed_out == NULL)
        return HIOS_INPUT_BAD_ARGUMENT;

    *bytes_consumed_out = 0u;

    /* Deliver complete reports retained after queue backpressure first. */
    if (state->keyboard_device_id != 0u &&
        state->keyboard.pause_index == 6u) {
        const hios_input_status_t flush = hios_ps2_keyboard_flush(
            state->broker, &state->keyboard, timestamp_ns);
        if (flush != HIOS_INPUT_OK) return flush;
    }
    if (state->mouse_device_id != 0u &&
        state->mouse.packet_length == state->mouse.packet_bytes) {
        const hios_input_status_t flush = hios_ps2_mouse_flush(
            state->broker, &state->mouse, timestamp_ns);
        if (flush != HIOS_INPUT_OK) return flush;
    }

    for (size_t i = 0u; i < max_bytes; ++i) {
        uint8_t status = 0u, data = 0u;
        const int from_pending = state->pending_valid != 0u;
        if (from_pending) {
            data = state->pending_byte;
            status = state->pending_auxiliary != 0u
                ? HIOS_I8042_STATUS_AUXILIARY : 0u;
        } else {
            if (state->read8(state->io_context, HIOS_I8042_STATUS_PORT,
                             &status) != 0)
                return HIOS_INPUT_BAD_STATE;
            if ((status & HIOS_I8042_STATUS_OUTPUT_FULL) == 0u)
                break;

            if (state->read8(state->io_context, HIOS_I8042_DATA_PORT,
                             &data) != 0)
                return HIOS_INPUT_BAD_STATE;
            ++*bytes_consumed_out;
        }

        if ((status & (HIOS_I8042_STATUS_TIMEOUT |
                       HIOS_I8042_STATUS_PARITY)) != 0u) {
            if (from_pending) state->pending_valid = 0u;
            if (state->controller_error_bytes != UINT64_MAX)
                ++state->controller_error_bytes;
            continue;
        }

        const int auxiliary =
            (status & HIOS_I8042_STATUS_AUXILIARY) != 0u;
        hios_input_status_t input_status;
        if (auxiliary) {
            if (state->mouse_device_id == 0u) {
                input_status = register_device(
                    state, HIOS_INPUT_CAP_POINTER, timestamp_ns,
                    &state->mouse_device_id);
                if (input_status != HIOS_INPUT_OK) {
                    state->pending_byte = data;
                    state->pending_auxiliary = 1u;
                    state->pending_valid = 1u;
                    return input_status;
                }
                input_status = hios_ps2_mouse_init(
                    &state->mouse, state->mouse_device_id,
                    state->mouse_packet_bytes);
                if (input_status != HIOS_INPUT_OK) return input_status;
            }
            input_status = hios_ps2_mouse_process(
                state->broker, &state->mouse, data, timestamp_ns);
        } else {
            if (state->keyboard_device_id == 0u) {
                input_status = register_device(
                    state, HIOS_INPUT_CAP_KEYBOARD, timestamp_ns,
                    &state->keyboard_device_id);
                if (input_status != HIOS_INPUT_OK) {
                    state->pending_byte = data;
                    state->pending_auxiliary = 0u;
                    state->pending_valid = 1u;
                    return input_status;
                }
                input_status = hios_ps2_keyboard_init(
                    &state->keyboard, state->keyboard_device_id);
                if (input_status != HIOS_INPUT_OK) return input_status;
            }
            const uint8_t previous_pause_index = state->keyboard.pause_index;
            input_status = hios_ps2_keyboard_process(
                state->broker, &state->keyboard, data, timestamp_ns);
            if (input_status == HIOS_INPUT_QUEUE_FULL) {
                /*
                 * The final Pause byte is consumed when the state advances
                 * to 6; all other queue-full cases leave this scan byte
                 * unconsumed and require replay after the queue is drained.
                 */
                if (previous_pause_index == 6u ||
                    state->keyboard.pause_index != 6u) {
                    state->pending_byte = data;
                    state->pending_auxiliary = 0u;
                    state->pending_valid = 1u;
                } else {
                    state->pending_valid = 0u;
                }
                return input_status;
            }
        }

        if (input_status == HIOS_INPUT_BAD_EVENT) {
            if (from_pending) state->pending_valid = 0u;
            if (state->malformed_bytes != UINT64_MAX)
                ++state->malformed_bytes;
            continue;
        }
        if (input_status == HIOS_INPUT_QUEUE_FULL) {
            /*
             * A mouse byte that completes a packet is retained by the mouse
             * decoder itself, so do not replay it as an additional byte.
             */
            if (from_pending) state->pending_valid = 0u;
            return input_status;
        }
        if (input_status != HIOS_INPUT_OK) return input_status;
        if (from_pending) state->pending_valid = 0u;
    }
    return HIOS_INPUT_OK;
}
