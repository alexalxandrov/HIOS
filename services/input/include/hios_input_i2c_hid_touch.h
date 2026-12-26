/* HIOS generic HID multitouch event mapper. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_I2C_HID_TOUCH_H
#define HIOS_INPUT_I2C_HID_TOUCH_H

#include "hios_input.h"
#include "hios_input_i2c_hid.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_I2C_HID_MAX_TOUCH_CONTACTS 10u
#define HIOS_I2C_HID_TOUCH_EVENT_CAPACITY 20u

typedef struct {
    uint32_t contact_id;
    int32_t x_16_16;
    int32_t y_16_16;
    uint16_t pressure;
    uint8_t active;
    uint8_t reserved;
} hios_i2c_hid_touch_slot_t;

typedef struct {
    hios_i2c_hid_touch_slot_t slots[HIOS_I2C_HID_MAX_TOUCH_CONTACTS];
    uint16_t screen_width;
    uint16_t screen_height;
    uint8_t initialized;
    uint8_t reserved;
} hios_i2c_hid_touch_mapper_t;

/*
 * Initialize a generic HID multitouch mapper with the logical desktop size
 * used for absolute coordinate normalization. Width/height are limited to
 * 32768 because the input ABI stores signed 16.16 coordinates.
 */
hios_input_i2c_hid_status_t hios_i2c_hid_touch_mapper_init(
    hios_i2c_hid_touch_mapper_t *mapper,
    uint16_t screen_width,
    uint16_t screen_height);

/*
 * Decode one already validated HID input packet into an atomic batch of
 * HIOS_INPUT_EVENT_TOUCH events. Supports:
 *   - repeated Digitizers/Finger physical collections identified by parser
 *     collection instance IDs; and
 *   - parallel variable arrays indexed by Contact ID/Tip Switch/X/Y.
 *
 * Required usages: Digitizers Contact ID (0x0d/0x51), Tip Switch (0x0d/0x42),
 * Generic Desktop X/Y (0x01/0x30, 0x01/0x31). Contact Count (0x0d/0x54)
 * and Pressure (0x0d/0x30) are optional. A report lacking an explicit
 * Contact ID, Tip Switch, X or Y is rejected; no Synaptics-specific byte
 * layout or guessed report format is used.
 *
 * State is committed only if the full frame validates and the caller's
 * event buffer can hold the whole batch. Missing contacts generate UP.
 */
hios_input_i2c_hid_status_t hios_i2c_hid_decode_touch_frame(
    hios_i2c_hid_touch_mapper_t *mapper,
    const hios_i2c_hid_report_layout_t *layout,
    const hios_i2c_hid_packet_view_t *packet,
    uint32_t device_id,
    uint64_t timestamp_ns,
    hios_input_event_t *events,
    size_t event_capacity,
    size_t *event_count_out);

#ifdef __cplusplus
}
#endif
#endif
