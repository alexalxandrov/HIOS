/* HIOS bounded i8042 polling adapter. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_I8042_H
#define HIOS_INPUT_I8042_H

#include <stddef.h>
#include <stdint.h>

#include "hios_input.h"
#include "hios_input_ps2.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_I8042_DATA_PORT UINT16_C(0x0060)
#define HIOS_I8042_STATUS_PORT UINT16_C(0x0064)
#define HIOS_I8042_STATUS_OUTPUT_FULL UINT8_C(0x01)
#define HIOS_I8042_STATUS_INPUT_FULL UINT8_C(0x02)
#define HIOS_I8042_STATUS_AUXILIARY UINT8_C(0x20)
#define HIOS_I8042_STATUS_TIMEOUT UINT8_C(0x40)
#define HIOS_I8042_STATUS_PARITY UINT8_C(0x80)
#define HIOS_I8042_MAX_POLL_BYTES 64u
#define HIOS_I8042_INIT_POLL_LIMIT 4096u
#define HIOS_I8042_COMMAND_ENABLE_AUX UINT8_C(0xa8)
#define HIOS_I8042_COMMAND_WRITE_AUX UINT8_C(0xd4)
#define HIOS_PS2_MOUSE_ENABLE_REPORTING UINT8_C(0xf4)
#define HIOS_PS2_MOUSE_GET_DEVICE_ID UINT8_C(0xf2)
#define HIOS_PS2_MOUSE_SET_SAMPLE_RATE UINT8_C(0xf3)
#define HIOS_PS2_RESPONSE_ACK UINT8_C(0xfa)
#define HIOS_PS2_RESPONSE_RESEND UINT8_C(0xfe)

typedef int (*hios_i8042_read8_fn)(
    void *context, uint16_t port, uint8_t *value_out);
typedef int (*hios_i8042_write8_fn)(
    void *context, uint16_t port, uint8_t value);

typedef struct {
    hios_i8042_read8_fn read8;
    hios_i8042_write8_fn write8;
    void *io_context;
    hios_input_broker_t *broker;
    hios_ps2_keyboard_t keyboard;
    hios_ps2_mouse_t mouse;
    uint32_t keyboard_device_id;
    uint32_t mouse_device_id;
    uint64_t malformed_bytes;
    uint64_t controller_error_bytes;
    uint8_t mouse_packet_bytes;
    uint8_t initialized;
    uint8_t pending_byte;
    uint8_t pending_auxiliary;
    uint8_t pending_valid;
    uint8_t mouse_enable_attempted;
    uint8_t mouse_enabled;
    uint8_t reserved[1];
} hios_input_i8042_t;

/*
 * Attach to an already-running controller. Reads remain passive until the
 * explicit bounded mouse-enable operation is requested. The keyboard path
 * never requires controller writes.
 */
hios_input_status_t hios_input_i8042_init(
    hios_input_i8042_t *state,
    hios_input_broker_t *broker,
    hios_i8042_read8_fn read8,
    hios_i8042_write8_fn write8,
    void *io_context,
    uint8_t mouse_packet_bytes);

/* Enable i8042 AUX and PS/2 mouse data reporting using bounded waits and ACK. */
hios_input_status_t hios_input_i8042_enable_mouse(
    hios_input_i8042_t *state);

/* Consume at most max_bytes already-buffered controller bytes. */
hios_input_status_t hios_input_i8042_poll(
    hios_input_i8042_t *state,
    uint64_t timestamp_ns,
    size_t max_bytes,
    size_t *bytes_consumed_out);

#ifdef __cplusplus
}
#endif
#endif
