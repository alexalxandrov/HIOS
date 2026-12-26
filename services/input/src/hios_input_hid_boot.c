/* HIOS USB HID boot-protocol report decoders. SPDX-License-Identifier: MIT. */
#include "hios_input_hid_boot.h"

#include <string.h>

static int ranges_overlap(const void *left, size_t left_bytes,
                          const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static int usage_present(const uint8_t keys[6], uint8_t usage)
{
    for (size_t i = 0u; i < 6u; ++i)
        if (keys[i] == usage) return 1;
    return 0;
}

static hios_input_event_t key_event(
    uint32_t device_id, uint64_t timestamp_ns,
    uint8_t usage, uint8_t pressed, uint8_t modifiers)
{
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = timestamp_ns;
    event.device_id = device_id;
    event.type = HIOS_INPUT_EVENT_KEY;
    event.data.key.usage = usage;
    event.data.key.pressed = pressed;
    event.data.key.modifiers = modifiers;
    return event;
}

hios_input_status_t hios_hid_boot_keyboard_init(
    hios_hid_boot_keyboard_t *state, uint32_t device_id)
{
    if (state == NULL || device_id == 0u) return HIOS_INPUT_BAD_ARGUMENT;
    memset(state, 0, sizeof(*state));
    state->device_id = device_id;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_hid_boot_keyboard_process(
    hios_input_broker_t *broker, hios_hid_boot_keyboard_t *state,
    const uint8_t *report, size_t report_bytes, uint64_t timestamp_ns)
{
    if (broker == NULL || state == NULL || state->device_id == 0u ||
        report == NULL || report_bytes != HIOS_HID_BOOT_KEYBOARD_REPORT_BYTES ||
        timestamp_ns == 0u ||
        ranges_overlap(broker, sizeof(*broker), state, sizeof(*state)) ||
        ranges_overlap(broker, sizeof(*broker), report, report_bytes) ||
        ranges_overlap(state, sizeof(*state), report, report_bytes))
        return HIOS_INPUT_BAD_ARGUMENT;
    if (timestamp_ns < state->last_timestamp_ns) return HIOS_INPUT_BAD_EVENT;

    uint32_t capabilities = 0u;
    hios_input_status_t status = hios_input_device_get_capabilities(
        broker, state->device_id, &capabilities);
    if (status != HIOS_INPUT_OK) return status;
    if ((capabilities & HIOS_INPUT_CAP_KEYBOARD) == 0u)
        return HIOS_INPUT_BAD_CAPABILITY;
    if (report[1] != 0u) return HIOS_INPUT_BAD_EVENT;

    const uint8_t modifiers = report[0];
    uint8_t next_keys[6];
    memcpy(next_keys, report + 2u, sizeof(next_keys));
    for (size_t i = 0u; i < 6u; ++i) {
        const uint8_t usage = next_keys[i];
        if (usage >= 1u && usage <= 3u) return HIOS_INPUT_BAD_EVENT;
        if (usage > 0xe7u) return HIOS_INPUT_BAD_EVENT;
        if (usage != 0u) {
            for (size_t j = i + 1u; j < 6u; ++j)
                if (next_keys[j] == usage) return HIOS_INPUT_BAD_EVENT;
        }
    }

    hios_input_event_t events[HIOS_INPUT_MAX_BATCH_EVENTS];
    size_t count = 0u;
    const uint8_t old_modifiers = state->initialized ? state->modifiers : 0u;
    const uint8_t old_keys[6] = {
        state->initialized ? state->keys[0] : 0u,
        state->initialized ? state->keys[1] : 0u,
        state->initialized ? state->keys[2] : 0u,
        state->initialized ? state->keys[3] : 0u,
        state->initialized ? state->keys[4] : 0u,
        state->initialized ? state->keys[5] : 0u
    };

    for (uint8_t bit = 0u; bit < 8u; ++bit) {
        const uint8_t mask = (uint8_t)(1u << bit);
        if ((old_modifiers & mask) != (modifiers & mask))
            events[count++] = key_event(state->device_id, timestamp_ns,
                (uint8_t)(0xe0u + bit), (uint8_t)((modifiers & mask) != 0u),
                modifiers);
    }
    for (size_t i = 0u; i < 6u; ++i) {
        const uint8_t usage = old_keys[i];
        if (usage != 0u && !usage_present(next_keys, usage))
            events[count++] = key_event(state->device_id, timestamp_ns,
                                        usage, 0u, modifiers);
    }
    for (size_t i = 0u; i < 6u; ++i) {
        const uint8_t usage = next_keys[i];
        if (usage != 0u && !usage_present(old_keys, usage))
            events[count++] = key_event(state->device_id, timestamp_ns,
                                        usage, 1u, modifiers);
    }

    if (count != 0u) {
        status = hios_input_publish_batch(broker, events, count);
        if (status != HIOS_INPUT_OK) return status;
    }
    state->modifiers = modifiers;
    memcpy(state->keys, next_keys, sizeof(state->keys));
    state->last_timestamp_ns = timestamp_ns;
    state->initialized = 1u;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_hid_boot_mouse_init(
    hios_hid_boot_mouse_t *state, uint32_t device_id)
{
    if (state == NULL || device_id == 0u) return HIOS_INPUT_BAD_ARGUMENT;
    memset(state, 0, sizeof(*state));
    state->device_id = device_id;
    return HIOS_INPUT_OK;
}

static int32_t signed_byte(uint8_t value)
{
    return value < 128u ? (int32_t)value : (int32_t)value - 256;
}

hios_input_status_t hios_hid_boot_mouse_process(
    hios_input_broker_t *broker, hios_hid_boot_mouse_t *state,
    const uint8_t *report, size_t report_bytes, uint64_t timestamp_ns)
{
    if (broker == NULL || state == NULL || state->device_id == 0u ||
        report == NULL ||
        (report_bytes != HIOS_HID_BOOT_MOUSE_REPORT_MIN_BYTES &&
         report_bytes != HIOS_HID_BOOT_MOUSE_REPORT_MAX_BYTES) ||
        timestamp_ns == 0u ||
        ranges_overlap(broker, sizeof(*broker), state, sizeof(*state)) ||
        ranges_overlap(broker, sizeof(*broker), report, report_bytes) ||
        ranges_overlap(state, sizeof(*state), report, report_bytes))
        return HIOS_INPUT_BAD_ARGUMENT;
    if (timestamp_ns < state->last_timestamp_ns) return HIOS_INPUT_BAD_EVENT;

    uint32_t capabilities = 0u;
    hios_input_status_t status = hios_input_device_get_capabilities(
        broker, state->device_id, &capabilities);
    if (status != HIOS_INPUT_OK) return status;
    if ((capabilities & HIOS_INPUT_CAP_POINTER) == 0u)
        return HIOS_INPUT_BAD_CAPABILITY;
    if ((report[0] & 0xf8u) != 0u) return HIOS_INPUT_BAD_EVENT;

    const uint8_t buttons = report[0];
    const int32_t dx = signed_byte(report[1]);
    const int32_t dy = signed_byte(report[2]);
    const int32_t wheel = report_bytes == 4u ? signed_byte(report[3]) : 0;
    const uint8_t old_buttons = state->initialized ? state->buttons : 0u;

    hios_input_event_t events[HIOS_INPUT_MAX_BATCH_EVENTS];
    size_t count = 0u;
    if (dx != 0 || dy != 0) {
        hios_input_event_t event;
        memset(&event, 0, sizeof(event));
        event.timestamp_ns = timestamp_ns;
        event.device_id = state->device_id;
        event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
        event.data.pointer_motion.delta_x_16_16 = dx * 65536;
        event.data.pointer_motion.delta_y_16_16 = dy * 65536;
        events[count++] = event;
    }
    for (uint8_t bit = 0u; bit < 3u; ++bit) {
        const uint8_t mask = (uint8_t)(1u << bit);
        if ((old_buttons & mask) != (buttons & mask)) {
            hios_input_event_t event;
            memset(&event, 0, sizeof(event));
            event.timestamp_ns = timestamp_ns;
            event.device_id = state->device_id;
            event.type = HIOS_INPUT_EVENT_POINTER_BUTTON;
            event.data.pointer_button.button = (uint16_t)(bit + 1u);
            event.data.pointer_button.pressed =
                (uint8_t)((buttons & mask) != 0u);
            events[count++] = event;
        }
    }
    if (wheel != 0) {
        hios_input_event_t event;
        memset(&event, 0, sizeof(event));
        event.timestamp_ns = timestamp_ns;
        event.device_id = state->device_id;
        event.type = HIOS_INPUT_EVENT_POINTER_SCROLL;
        event.data.pointer_scroll.delta_y_16_16 = wheel * 65536;
        events[count++] = event;
    }

    if (count != 0u) {
        status = hios_input_publish_batch(broker, events, count);
        if (status != HIOS_INPUT_OK) return status;
    }
    state->buttons = buttons;
    state->last_timestamp_ns = timestamp_ns;
    state->initialized = 1u;
    return HIOS_INPUT_OK;
}
