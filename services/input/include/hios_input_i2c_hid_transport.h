/* HIOS HID-over-I2C transport on bounded DesignWare PIO. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_I2C_HID_TRANSPORT_H
#define HIOS_INPUT_I2C_HID_TRANSPORT_H

#include "hios_input_i2c_dw.h"
#include "hios_input_i2c_hid.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HIOS_I2C_HID_POWER_ON = 0,
    HIOS_I2C_HID_POWER_SLEEP = 1
} hios_i2c_hid_power_state_t;

typedef struct {
    hios_i2c_dw_pio_t *controller;
    hios_i2c_hid_descriptor_t descriptor;
    uint16_t target_address;
    uint16_t hid_descriptor_register;
    uint8_t descriptor_valid;
    uint8_t reserved;
} hios_i2c_hid_transport_t;

/*
 * Bind an already initialized PIO controller to a known I2C target and the
 * HID descriptor register address supplied by a validated platform source
 * (for ACPI, the HID-over-I2C _DSM result). This function performs no I2C I/O.
 */
hios_input_i2c_hid_status_t hios_i2c_hid_transport_init(
    hios_i2c_hid_transport_t *transport,
    hios_i2c_dw_pio_t *controller,
    uint16_t target_address,
    uint16_t hid_descriptor_register);

/* Read and validate the 30-byte HID-over-I2C device descriptor. */
hios_input_i2c_hid_status_t hios_i2c_hid_transport_read_descriptor(
    hios_i2c_hid_transport_t *transport);

/*
 * Fetch the report descriptor into caller-owned storage. The caller may then
 * pass it to hios_i2c_hid_parse_report_descriptor().
 */
hios_input_i2c_hid_status_t hios_i2c_hid_transport_read_report_descriptor(
    hios_i2c_hid_transport_t *transport,
    uint8_t *buffer,
    size_t buffer_capacity,
    size_t *length_out);

/* Read a complete wMaxInputLength packet and validate it against its layout. */
hios_input_i2c_hid_status_t hios_i2c_hid_transport_read_input(
    hios_i2c_hid_transport_t *transport,
    const hios_i2c_hid_report_layout_t *layout,
    uint8_t *packet_buffer,
    size_t packet_capacity,
    hios_i2c_hid_packet_view_t *view_out);

/* Send SET_POWER or RESET through wCommandRegister. RESET is separate: the caller chooses any device-specific wake delay after SET_POWER(ON). Completion is asynchronous. */
hios_input_i2c_hid_status_t hios_i2c_hid_transport_set_power(
    hios_i2c_hid_transport_t *transport,
    hios_i2c_hid_power_state_t power_state);

hios_input_i2c_hid_status_t hios_i2c_hid_transport_reset(
    hios_i2c_hid_transport_t *transport);

#ifdef __cplusplus
}
#endif
#endif
