/* HIOS USB HID boot-protocol report decoders. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_HID_BOOT_H
#define HIOS_INPUT_HID_BOOT_H

#include "hios_input.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_HID_BOOT_KEYBOARD_REPORT_BYTES 8u
#define HIOS_HID_BOOT_MOUSE_REPORT_MIN_BYTES 3u
#define HIOS_HID_BOOT_MOUSE_REPORT_MAX_BYTES 4u

typedef struct {
    uint32_t device_id;
    uint64_t last_timestamp_ns;
    uint8_t modifiers;
    uint8_t keys[6];
    uint8_t initialized;
    uint8_t reserved;
} hios_hid_boot_keyboard_t;

typedef struct {
    uint32_t device_id;
    uint64_t last_timestamp_ns;
    uint8_t buttons;
    uint8_t initialized;
    uint8_t reserved[2];
} hios_hid_boot_mouse_t;

hios_input_status_t hios_hid_boot_keyboard_init(
    hios_hid_boot_keyboard_t *, uint32_t device_id);
hios_input_status_t hios_hid_boot_keyboard_process(
    hios_input_broker_t *, hios_hid_boot_keyboard_t *,
    const uint8_t *report, size_t report_bytes, uint64_t timestamp_ns);

hios_input_status_t hios_hid_boot_mouse_init(
    hios_hid_boot_mouse_t *, uint32_t device_id);
hios_input_status_t hios_hid_boot_mouse_process(
    hios_input_broker_t *, hios_hid_boot_mouse_t *,
    const uint8_t *report, size_t report_bytes, uint64_t timestamp_ns);

#ifdef __cplusplus
}
#endif

#endif
