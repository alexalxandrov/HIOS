/* HIOS USB HID boot report regression tests. SPDX-License-Identifier: MIT. */
#include "hios_input_hid_boot.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

int main(void)
{
    hios_input_broker_t broker;
    hios_hid_boot_keyboard_t keyboard;
    hios_hid_boot_mouse_t mouse;
    uint32_t keyboard_id = 0u, mouse_id = 0u;
    hios_input_event_t event;

    CHECK(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    CHECK(hios_input_device_register(&broker, HIOS_INPUT_CAP_KEYBOARD,
          1u, &keyboard_id) == HIOS_INPUT_OK);
    CHECK(hios_input_device_register(&broker, HIOS_INPUT_CAP_POINTER,
          1u, &mouse_id) == HIOS_INPUT_OK);
    CHECK(hios_hid_boot_keyboard_init(&keyboard, keyboard_id) == HIOS_INPUT_OK);
    CHECK(hios_hid_boot_mouse_init(&mouse, mouse_id) == HIOS_INPUT_OK);

    {
        const uint8_t report[8] = {0x02u, 0u, 0x04u, 0u, 0u, 0u, 0u, 0u};
        CHECK(hios_hid_boot_keyboard_process(&broker, &keyboard, report,
              sizeof(report), 2u) == HIOS_INPUT_OK);
        CHECK(keyboard.modifiers == 0x02u && keyboard.keys[0] == 0x04u);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_KEY && event.data.key.usage == 0xe1u &&
              event.data.key.pressed == 1u && event.data.key.modifiers == 0x02u);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_KEY && event.data.key.usage == 0x04u &&
              event.data.key.pressed == 1u);

        const uint8_t release[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
        CHECK(hios_hid_boot_keyboard_process(&broker, &keyboard, release,
              sizeof(release), 3u) == HIOS_INPUT_OK);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.data.key.usage == 0xe1u && event.data.key.pressed == 0u);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.data.key.usage == 0x04u && event.data.key.pressed == 0u);

        uint8_t rollover[8] = {0u, 0u, 0x01u, 0u, 0u, 0u, 0u, 0u};
        CHECK(hios_hid_boot_keyboard_process(&broker, &keyboard, rollover,
              sizeof(rollover), 4u) == HIOS_INPUT_BAD_EVENT);
        CHECK(keyboard.last_timestamp_ns == 3u && keyboard.keys[0] == 0u);
        uint8_t duplicate[8] = {0u, 0u, 0x04u, 0x04u, 0u, 0u, 0u, 0u};
        CHECK(hios_hid_boot_keyboard_process(&broker, &keyboard, duplicate,
              sizeof(duplicate), 4u) == HIOS_INPUT_BAD_EVENT);
        uint8_t bad_reserved[8] = {0u, 1u, 0u, 0u, 0u, 0u, 0u, 0u};
        CHECK(hios_hid_boot_keyboard_process(&broker, &keyboard, bad_reserved,
              sizeof(bad_reserved), 4u) == HIOS_INPUT_BAD_EVENT);
    }

    {
        const uint8_t report[4] = {0x01u, 5u, 0xfeu, 1u};
        CHECK(hios_hid_boot_mouse_process(&broker, &mouse, report,
              sizeof(report), 2u) == HIOS_INPUT_OK);
        CHECK(mouse.buttons == 1u);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_POINTER_MOTION &&
              event.data.pointer_motion.delta_x_16_16 == 5 * 65536 &&
              event.data.pointer_motion.delta_y_16_16 == -2 * 65536);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON &&
              event.data.pointer_button.button == 1u &&
              event.data.pointer_button.pressed == 1u);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_POINTER_SCROLL &&
              event.data.pointer_scroll.delta_y_16_16 == 65536);

        const uint8_t release[3] = {0u, 0u, 0u};
        CHECK(hios_hid_boot_mouse_process(&broker, &mouse, release,
              sizeof(release), 3u) == HIOS_INPUT_OK);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
        CHECK(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON &&
              event.data.pointer_button.button == 1u &&
              event.data.pointer_button.pressed == 0u);

        const uint8_t bad_buttons[3] = {0x80u, 0u, 0u};
        CHECK(hios_hid_boot_mouse_process(&broker, &mouse, bad_buttons,
              sizeof(bad_buttons), 4u) == HIOS_INPUT_BAD_EVENT);
        CHECK(mouse.last_timestamp_ns == 3u && mouse.buttons == 0u);
    }

    puts("HIOS_HID_BOOT_TEST_PASS");
    printf("HIOS_HID_BOOT_TEST_CHECKS=%u\n", checks);
    return 0;
}
