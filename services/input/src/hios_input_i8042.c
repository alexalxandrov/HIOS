/* HIOS passive i8042 polling adapter. SPDX-License-Identifier: MIT. */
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
    void *io_context,
    uint8_t mouse_packet_bytes)
{
    if (state == NULL || broker == NULL || read8 == NULL ||
        (mouse_packet_bytes != HIOS_PS2_MOUSE_PACKET_MIN_BYTES &&
         mouse_packet_bytes != HIOS_PS2_MOUSE_PACKET_MAX_BYTES))
        return HIOS_INPUT_BAD_ARGUMENT;

    memset(state, 0, sizeof(*state));
    state->read8 = read8;
    state->io_context = io_context;
    state->broker = broker;
    state->mouse_packet_bytes = mouse_packet_bytes;
    state->initialized = 1u;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_i8042_poll(
    hios_input_i8042_t *state,
    uint64_t timestamp_ns,
    size_t max_bytes,
    size_t *bytes_consumed_out)
{
    if (state == NULL || state->initialized != 1u ||
        state->read8 == NULL || state->broker == NULL ||
        timestamp_ns == 0u || max_bytes == 0u ||
        max_bytes > HIOS_I8042_MAX_POLL_BYTES ||
        bytes_consumed_out == NULL)
        return HIOS_INPUT_BAD_ARGUMENT;

    *bytes_consumed_out = 0u;
    for (size_t i = 0u; i < max_bytes; ++i) {
        uint8_t status = 0u;
        if (state->read8(state->io_context, HIOS_I8042_STATUS_PORT,
                         &status) != 0)
            return HIOS_INPUT_BAD_STATE;
        if ((status & HIOS_I8042_STATUS_OUTPUT_FULL) == 0u)
            break;

        uint8_t data = 0u;
        if (state->read8(state->io_context, HIOS_I8042_DATA_PORT,
                         &data) != 0)
            return HIOS_INPUT_BAD_STATE;
        ++*bytes_consumed_out;

        if ((status & (HIOS_I8042_STATUS_TIMEOUT |
                       HIOS_I8042_STATUS_PARITY)) != 0u) {
            if (state->controller_error_bytes != UINT64_MAX)
                ++state->controller_error_bytes;
            continue;
        }

        hios_input_status_t input_status;
        if ((status & HIOS_I8042_STATUS_AUXILIARY) != 0u) {
            if (state->mouse_device_id == 0u) {
                input_status = register_device(
                    state, HIOS_INPUT_CAP_POINTER, timestamp_ns,
                    &state->mouse_device_id);
                if (input_status != HIOS_INPUT_OK) return input_status;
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
                if (input_status != HIOS_INPUT_OK) return input_status;
                input_status = hios_ps2_keyboard_init(
                    &state->keyboard, state->keyboard_device_id);
                if (input_status != HIOS_INPUT_OK) return input_status;
            }
            input_status = hios_ps2_keyboard_process(
                state->broker, &state->keyboard, data, timestamp_ns);
        }

        if (input_status == HIOS_INPUT_BAD_EVENT) {
            if (state->malformed_bytes != UINT64_MAX)
                ++state->malformed_bytes;
            continue;
        }
        if (input_status != HIOS_INPUT_OK) return input_status;
    }
    return HIOS_INPUT_OK;
}
