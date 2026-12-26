/* HIOS passive i8042 polling adapter. SPDX-License-Identifier: MIT. */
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
#define HIOS_I8042_STATUS_AUXILIARY UINT8_C(0x20)
#define HIOS_I8042_STATUS_TIMEOUT UINT8_C(0x40)
#define HIOS_I8042_STATUS_PARITY UINT8_C(0x80)
#define HIOS_I8042_MAX_POLL_BYTES 64u

typedef int (*hios_i8042_read8_fn)(
    void *context, uint16_t port, uint8_t *value_out);

typedef struct {
    hios_i8042_read8_fn read8;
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
    uint8_t reserved[3];
} hios_input_i8042_t;

/*
 * Attach to an already-running controller. This adapter is deliberately
 * passive: it only reads status/data ports and never resets, enables, disables,
 * reconfigures or sends commands to the controller or attached devices.
 */
hios_input_status_t hios_input_i8042_init(
    hios_input_i8042_t *state,
    hios_input_broker_t *broker,
    hios_i8042_read8_fn read8,
    void *io_context,
    uint8_t mouse_packet_bytes);

/*
 * Consume at most max_bytes already-buffered controller bytes. No wait, IRQ,
 * DMA, bus mastering, or controller write is performed.
 */
hios_input_status_t hios_input_i8042_poll(
    hios_input_i8042_t *state,
    uint64_t timestamp_ns,
    size_t max_bytes,
    size_t *bytes_consumed_out);

#ifdef __cplusplus
}
#endif
#endif
