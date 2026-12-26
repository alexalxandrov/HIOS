/* HIOS legacy PS/2 Set-1 input decoders. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_PS2_H
#define HIOS_INPUT_PS2_H

#include "hios_input.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_PS2_MOUSE_PACKET_MIN_BYTES 3u
#define HIOS_PS2_MOUSE_PACKET_MAX_BYTES 4u
#define HIOS_PS2_KEYBOARD_PRESSED_BYTES 32u

typedef struct {
    uint32_t device_id;
    uint32_t modifiers;
    uint8_t pressed[HIOS_PS2_KEYBOARD_PRESSED_BYTES];
    uint8_t extended_prefix;
    uint8_t pause_index;
    uint8_t reserved[2];
} hios_ps2_keyboard_t;

typedef struct {
    uint32_t device_id;
    uint8_t packet[HIOS_PS2_MOUSE_PACKET_MAX_BYTES];
    uint8_t packet_length;
    uint8_t packet_bytes;
    uint8_t buttons;
    uint8_t reserved;
} hios_ps2_mouse_t;

/*
 * Decode translated PS/2 Set-1 keyboard bytes into the HIOS HID-usage event
 * ABI. The controller must already be configured to translate Set-2 to Set-1.
 */
hios_input_status_t hios_ps2_keyboard_init(
    hios_ps2_keyboard_t *state, uint32_t device_id);
hios_input_status_t hios_ps2_keyboard_process(
    hios_input_broker_t *broker, hios_ps2_keyboard_t *state,
    uint8_t scan_byte, uint64_t timestamp_ns);
hios_input_status_t hios_ps2_keyboard_flush(
    hios_input_broker_t *broker, hios_ps2_keyboard_t *state,
    uint64_t timestamp_ns);

/* Decode standard 3-byte PS/2 mouse packets or 4-byte IntelliMouse packets. */
hios_input_status_t hios_ps2_mouse_init(
    hios_ps2_mouse_t *state, uint32_t device_id, uint8_t packet_bytes);
hios_input_status_t hios_ps2_mouse_process(
    hios_input_broker_t *broker, hios_ps2_mouse_t *state,
    uint8_t packet_byte, uint64_t timestamp_ns);
hios_input_status_t hios_ps2_mouse_flush(
    hios_input_broker_t *broker, hios_ps2_mouse_t *state,
    uint64_t timestamp_ns);

#ifdef __cplusplus
}
#endif
#endif
