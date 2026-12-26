/* HIOS PS/2 and i8042 input tests. SPDX-License-Identifier: MIT. */
#include "hios_input_i8042.h"
#include "hios_input_ps2.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void register_input_device(
    hios_input_broker_t *broker, uint32_t caps, uint32_t *id_out)
{
    assert(hios_input_device_register(broker, caps, 1u, id_out) == HIOS_INPUT_OK);
}

static hios_input_event_t pop_event(hios_input_broker_t *broker)
{
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    assert(hios_input_pop(broker, &event) == HIOS_INPUT_OK);
    return event;
}

static void drain_broker(hios_input_broker_t *broker)
{
    hios_input_event_t event;
    while (hios_input_pop(broker, &event) == HIOS_INPUT_OK) { }
}

static void test_keyboard_set1_mapping_and_modifiers(void)
{
    hios_input_broker_t broker;
    hios_ps2_keyboard_t keyboard;
    uint32_t device_id = 0u;
    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_KEYBOARD, &device_id);
    drain_broker(&broker);
    assert(hios_ps2_keyboard_init(&keyboard, device_id) == HIOS_INPUT_OK);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x1eu, 10u) == HIOS_INPUT_OK);
    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_KEY);
    assert(event.data.key.usage == 0x04u);
    assert(event.data.key.pressed == 1u);
    assert(event.data.key.modifiers == 0u);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x9eu, 11u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x04u && event.data.key.pressed == 0u);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x2au, 12u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0xe1u);
    assert(event.data.key.pressed == 1u);
    assert((event.data.key.modifiers & 0x02u) != 0u);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x1eu, 13u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x04u);
    assert(event.data.key.modifiers == 0x02u);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0xaaU, 14u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0xe1u);
    assert(event.data.key.pressed == 0u);
    assert(event.data.key.modifiers == 0u);
}

static void test_keyboard_extended_pause_and_fake_shift(void)
{
    hios_input_broker_t broker;
    hios_ps2_keyboard_t keyboard;
    uint32_t device_id = 0u;
    const uint8_t pause[] = {0xe1u, 0x1du, 0x45u, 0xe1u, 0x9du, 0xc5u};
    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_KEYBOARD, &device_id);
    drain_broker(&broker);
    assert(hios_ps2_keyboard_init(&keyboard, device_id) == HIOS_INPUT_OK);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0xe0u, 10u) == HIOS_INPUT_OK);
    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x48u, 11u) == HIOS_INPUT_OK);
    hios_input_event_t event = pop_event(&broker);
    assert(event.data.key.usage == 0x52u && event.data.key.pressed == 1u);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0xe0u, 12u) == HIOS_INPUT_OK);
    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0xc8u, 13u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x52u && event.data.key.pressed == 0u);

    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0xe0u, 14u) == HIOS_INPUT_OK);
    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x2au, 15u) == HIOS_INPUT_OK);
    assert(hios_input_pop(&broker, &event) == HIOS_INPUT_NOT_FOUND);

    for (size_t i = 0u; i < sizeof(pause); ++i)
        assert(hios_ps2_keyboard_process(&broker, &keyboard, pause[i], 20u + i) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x48u && event.data.key.pressed == 1u);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x48u && event.data.key.pressed == 0u);
}

static void test_mouse_motion_buttons_and_wheel(void)
{
    hios_input_broker_t broker;
    hios_ps2_mouse_t mouse;
    uint32_t device_id = 0u;
    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_POINTER, &device_id);
    drain_broker(&broker);
    assert(hios_ps2_mouse_init(&mouse, device_id, 3u) == HIOS_INPUT_OK);

    assert(hios_ps2_mouse_process(&broker, &mouse, 0x28u, 10u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x05u, 10u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0xfdu, 10u) == HIOS_INPUT_OK);
    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_MOTION);
    assert(event.data.pointer_motion.delta_x_16_16 == 5 * 65536);
    assert(event.data.pointer_motion.delta_y_16_16 == 3 * 65536);

    assert(hios_ps2_mouse_process(&broker, &mouse, 0x09u, 11u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 11u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 11u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON);
    assert(event.data.pointer_button.button == 1u);
    assert(event.data.pointer_button.pressed == 1u);

    assert(hios_ps2_mouse_process(&broker, &mouse, 0x08u, 12u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 12u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 12u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.data.pointer_button.button == 1u);
    assert(event.data.pointer_button.pressed == 0u);

    assert(hios_ps2_mouse_init(&mouse, device_id, 4u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x08u, 13u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 13u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 13u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x0fu, 13u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_SCROLL);
    assert(event.data.pointer_scroll.delta_y_16_16 == -65536);

    /* Explorer-compatible 4-byte reports expose buttons 4/5 in byte four. */
    assert(hios_ps2_mouse_init(&mouse, device_id, 4u) == HIOS_INPUT_OK);
    const uint8_t explorer_down[] = {0x08u, 0x00u, 0x00u, 0x31u};
    for (size_t i = 0u; i < sizeof(explorer_down); ++i)
        assert(hios_ps2_mouse_process(
            &broker, &mouse, explorer_down[i], 14u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON);
    assert(event.data.pointer_button.button == 4u);
    assert(event.data.pointer_button.pressed == 1u);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON);
    assert(event.data.pointer_button.button == 5u);
    assert(event.data.pointer_button.pressed == 1u);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_SCROLL);
    assert(event.data.pointer_scroll.delta_y_16_16 == 65536);

    const uint8_t explorer_up[] = {0x08u, 0x00u, 0x00u, 0x00u};
    for (size_t i = 0u; i < sizeof(explorer_up); ++i)
        assert(hios_ps2_mouse_process(
            &broker, &mouse, explorer_up[i], 15u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON);
    assert(event.data.pointer_button.button == 4u);
    assert(event.data.pointer_button.pressed == 0u);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON);
    assert(event.data.pointer_button.button == 5u);
    assert(event.data.pointer_button.pressed == 0u);
}

typedef struct {
    uint8_t status[16];
    uint8_t data[16];
    size_t count;
    size_t index;
    uint16_t write_port[32];
    uint8_t write_data[32];
    size_t write_count;
    int write_fail;
} fake_i8042_t;

static int fake_i8042_read(void *context, uint16_t port, uint8_t *value_out)
{
    fake_i8042_t *fake = context;
    if (fake == NULL || value_out == NULL) return -1;
    if (port == HIOS_I8042_STATUS_PORT) {
        *value_out = fake->index < fake->count ? fake->status[fake->index] : 0u;
        return 0;
    }
    if (port == HIOS_I8042_DATA_PORT) {
        if (fake->index >= fake->count) return -1;
        *value_out = fake->data[fake->index++];
        return 0;
    }
    return -1;
}

static int fake_i8042_write(void *context, uint16_t port, uint8_t value)
{
    fake_i8042_t *fake = context;
    if (fake == NULL || fake->write_fail != 0 ||
        fake->write_count >= (sizeof(fake->write_port) / sizeof(fake->write_port[0])))
        return -1;
    fake->write_port[fake->write_count] = port;
    fake->write_data[fake->write_count] = value;
    ++fake->write_count;
    return 0;
}

static void test_i8042_passive_polling_and_device_discovery(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    size_t consumed = 0u;
    memset(&fake, 0, sizeof(fake));
    fake.status[0] = HIOS_I8042_STATUS_OUTPUT_FULL;
    fake.status[1] = HIOS_I8042_STATUS_OUTPUT_FULL;
    fake.status[2] = HIOS_I8042_STATUS_OUTPUT_FULL | HIOS_I8042_STATUS_AUXILIARY;
    fake.status[3] = HIOS_I8042_STATUS_OUTPUT_FULL | HIOS_I8042_STATUS_AUXILIARY;
    fake.status[4] = HIOS_I8042_STATUS_OUTPUT_FULL | HIOS_I8042_STATUS_AUXILIARY;
    fake.data[0] = 0x1eu; /* Set-1 A make */
    fake.data[1] = 0x9eu; /* Set-1 A break */
    fake.data[2] = 0x08u; /* PS/2 mouse packet: no buttons */
    fake.data[3] = 0x01u;
    fake.data[4] = 0x00u;
    fake.count = 5u;

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);
    assert(hios_input_i8042_poll(&controller, 100u, 8u, &consumed) == HIOS_INPUT_OK);
    assert(consumed == 5u);
    assert(controller.keyboard_device_id != 0u);
    assert(controller.mouse_device_id != 0u);
    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED);
    assert(event.data.device.capabilities == HIOS_INPUT_CAP_KEYBOARD);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_KEY && event.data.key.usage == 0x04u);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_KEY && event.data.key.pressed == 0u);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED);
    assert(event.data.device.capabilities == HIOS_INPUT_CAP_POINTER);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_MOTION);
    assert(event.data.pointer_motion.delta_x_16_16 == 65536);
}

static void test_bad_arguments_and_resynchronization(void)
{
    hios_input_broker_t broker;
    hios_ps2_keyboard_t keyboard;
    hios_ps2_mouse_t mouse;
    uint32_t key_id = 0u, pointer_id = 0u;
    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_KEYBOARD, &key_id);
    register_input_device(&broker, HIOS_INPUT_CAP_POINTER, &pointer_id);
    drain_broker(&broker);
    assert(hios_ps2_keyboard_init(&keyboard, key_id) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_init(&mouse, pointer_id, 3u) == HIOS_INPUT_OK);
    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x1eu, 0u) == HIOS_INPUT_BAD_ARGUMENT);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x08u, 1u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x80u, 1u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 1u) == HIOS_INPUT_BAD_EVENT);
    assert(mouse.packet_length == 0u);
    assert(hios_input_i8042_poll(NULL, 1u, 1u, NULL) == HIOS_INPUT_BAD_ARGUMENT);
}

static void fill_pointer_queue(
    hios_input_broker_t *broker, uint32_t device_id, uint64_t first_timestamp_ns)
{
    for (uint64_t i = 0u; i < HIOS_INPUT_QUEUE_CAPACITY; ++i) {
        hios_input_event_t event;
        memset(&event, 0, sizeof(event));
        event.timestamp_ns = first_timestamp_ns + i;
        event.device_id = device_id;
        event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
        event.data.pointer_motion.delta_x_16_16 = 65536;
        assert(hios_input_publish(broker, &event) == HIOS_INPUT_OK);
    }
}

static void fill_keyboard_queue(
    hios_input_broker_t *broker, uint32_t device_id, uint64_t first_timestamp_ns)
{
    for (uint64_t i = 0u; i < HIOS_INPUT_QUEUE_CAPACITY; ++i) {
        hios_input_event_t event;
        memset(&event, 0, sizeof(event));
        event.timestamp_ns = first_timestamp_ns + i;
        event.device_id = device_id;
        event.type = HIOS_INPUT_EVENT_KEY;
        event.data.key.usage = 0x05u;
        event.data.key.pressed = (uint8_t)(i & 1u);
        assert(hios_input_publish(broker, &event) == HIOS_INPUT_OK);
    }
}

static void test_queue_backpressure_retains_reports(void)
{
    hios_input_broker_t broker;
    hios_ps2_mouse_t mouse;
    hios_ps2_keyboard_t keyboard;
    uint32_t pointer_id = 0u, keyboard_id = 0u;

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_POINTER, &pointer_id);
    drain_broker(&broker);
    assert(hios_ps2_mouse_init(&mouse, pointer_id, 3u) == HIOS_INPUT_OK);
    fill_pointer_queue(&broker, pointer_id, 2u);

    assert(hios_ps2_mouse_process(&broker, &mouse, 0x08u, 100u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x04u, 100u) == HIOS_INPUT_OK);
    assert(hios_ps2_mouse_process(&broker, &mouse, 0x00u, 100u) == HIOS_INPUT_QUEUE_FULL);
    assert(mouse.packet_length == HIOS_PS2_MOUSE_PACKET_MIN_BYTES);
    drain_broker(&broker);
    assert(hios_ps2_mouse_flush(&broker, &mouse, 200u) == HIOS_INPUT_OK);
    assert(mouse.packet_length == 0u);
    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_MOTION);
    assert(event.data.pointer_motion.delta_x_16_16 == 4 * 65536);

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_KEYBOARD, &keyboard_id);
    drain_broker(&broker);
    assert(hios_ps2_keyboard_init(&keyboard, keyboard_id) == HIOS_INPUT_OK);
    fill_keyboard_queue(&broker, keyboard_id, 2u);
    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x1eu, 100u) == HIOS_INPUT_QUEUE_FULL);
    assert((keyboard.pressed[0] & (uint8_t)(1u << 4)) == 0u);
    drain_broker(&broker);
    assert(hios_ps2_keyboard_process(&broker, &keyboard, 0x1eu, 200u) == HIOS_INPUT_OK);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_KEY);
    assert(event.data.key.usage == 0x04u && event.data.key.pressed == 1u);

    drain_broker(&broker);
    fill_keyboard_queue(&broker, keyboard_id, 201u);
    static const uint8_t pause[] = {0xe1u, 0x1du, 0x45u, 0xe1u, 0x9du, 0xc5u};
    for (size_t i = 0u; i + 1u < sizeof(pause); ++i)
        assert(hios_ps2_keyboard_process(
            &broker, &keyboard, pause[i], 300u + i) == HIOS_INPUT_OK);
    assert(hios_ps2_keyboard_process(
        &broker, &keyboard, pause[5], 305u) == HIOS_INPUT_QUEUE_FULL);
    assert(keyboard.pause_index == 6u);
    drain_broker(&broker);
    assert(hios_ps2_keyboard_flush(&broker, &keyboard, 400u) == HIOS_INPUT_OK);
    assert(keyboard.pause_index == 0u);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x48u && event.data.key.pressed == 1u);
    event = pop_event(&broker);
    assert(event.data.key.usage == 0x48u && event.data.key.pressed == 0u);
}

static void test_i8042_retries_pending_keyboard_byte(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    size_t consumed = 0u;
    uint32_t filler_device = 0u;
    memset(&fake, 0, sizeof(fake));
    fake.status[0] = HIOS_I8042_STATUS_OUTPUT_FULL;
    fake.data[0] = 0x1eu; /* Set-1 A make */
    fake.count = 1u;

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    register_input_device(&broker, HIOS_INPUT_CAP_POINTER, &filler_device);
    drain_broker(&broker);
    fill_pointer_queue(&broker, filler_device, 2u);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);

    assert(hios_input_i8042_poll(&controller, 100u, 4u, &consumed) == HIOS_INPUT_QUEUE_FULL);
    assert(consumed == 1u);
    assert(controller.pending_valid == 1u);
    assert(controller.keyboard_device_id == 0u);
    drain_broker(&broker);

    assert(hios_input_i8042_poll(&controller, 200u, 4u, &consumed) == HIOS_INPUT_OK);
    assert(consumed == 0u);
    assert(controller.pending_valid == 0u);
    assert(controller.keyboard_device_id != 0u);
    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED);
    assert(event.data.device.capabilities == HIOS_INPUT_CAP_KEYBOARD);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_KEY);
    assert(event.data.key.usage == 0x04u && event.data.key.pressed == 1u);
}

static void test_i8042_flushes_completed_mouse_packet(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    size_t consumed = 0u;
    memset(&fake, 0, sizeof(fake));
    fake.status[0] = HIOS_I8042_STATUS_OUTPUT_FULL | HIOS_I8042_STATUS_AUXILIARY;
    fake.data[0] = 0x08u; /* Mouse packet header */
    fake.count = 1u;

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);
    assert(hios_input_i8042_poll(&controller, 10u, 4u, &consumed) == HIOS_INPUT_OK);
    assert(consumed == 1u);
    assert(controller.mouse_device_id != 0u);
    drain_broker(&broker);

    fill_pointer_queue(&broker, controller.mouse_device_id, 11u);
    fake.status[1] = HIOS_I8042_STATUS_OUTPUT_FULL | HIOS_I8042_STATUS_AUXILIARY;
    fake.status[2] = HIOS_I8042_STATUS_OUTPUT_FULL | HIOS_I8042_STATUS_AUXILIARY;
    fake.data[1] = 0x04u;
    fake.data[2] = 0x00u;
    fake.count = 3u;
    assert(hios_input_i8042_poll(&controller, 100u, 4u, &consumed) == HIOS_INPUT_QUEUE_FULL);
    assert(consumed == 2u);
    assert(controller.mouse.packet_length == HIOS_PS2_MOUSE_PACKET_MIN_BYTES);

    drain_broker(&broker);
    assert(hios_input_i8042_poll(&controller, 200u, 4u, &consumed) == HIOS_INPUT_OK);
    assert(consumed == 0u);
    assert(controller.mouse.packet_length == 0u);
    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_POINTER_MOTION);
    assert(event.data.pointer_motion.delta_x_16_16 == 4 * 65536);
}

static void test_i8042_mouse_enable_ack_sequence(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    memset(&fake, 0, sizeof(fake));
    for (size_t i = 0u; i < 9u; ++i)
        fake.status[i] = HIOS_I8042_STATUS_OUTPUT_FULL |
                         HIOS_I8042_STATUS_AUXILIARY;
    const uint8_t responses[9] = {
        HIOS_PS2_RESPONSE_ACK, HIOS_PS2_RESPONSE_ACK,
        HIOS_PS2_RESPONSE_ACK, HIOS_PS2_RESPONSE_ACK,
        HIOS_PS2_RESPONSE_ACK, HIOS_PS2_RESPONSE_ACK,
        HIOS_PS2_RESPONSE_ACK, 0x03u, HIOS_PS2_RESPONSE_ACK
    };
    memcpy(fake.data, responses, sizeof(responses));
    fake.count = sizeof(responses);

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);
    const hios_input_status_t enable_result =
        hios_input_i8042_enable_mouse(&controller);
    if (enable_result != HIOS_INPUT_OK) {
        fprintf(stderr, "i8042 mouse enable diagnostic: rc=%d fake_index=%zu count=%zu writes=%zu packet_bytes=%u\\n",
                (int)enable_result, fake.index, fake.count,
                fake.write_count, (unsigned)controller.mouse_packet_bytes);
        for (size_t i = 0u; i < fake.write_count; ++i)
            fprintf(stderr, "write[%zu]: port=0x%04x value=0x%02x\\n",
                    i, fake.write_port[i], fake.write_data[i]);
    }
    assert(enable_result == HIOS_INPUT_OK);
    assert(controller.mouse_enable_attempted == 1u);
    assert(controller.mouse_enabled == 1u);
    assert(controller.mouse_packet_bytes == 4u);
    assert(fake.write_count == 17u);
    assert(fake.write_port[0] == HIOS_I8042_STATUS_PORT);
    assert(fake.write_data[0] == HIOS_I8042_COMMAND_ENABLE_AUX);
    assert(fake.write_port[1] == HIOS_I8042_STATUS_PORT);
    assert(fake.write_data[1] == HIOS_I8042_COMMAND_WRITE_AUX);
    assert(fake.write_port[2] == HIOS_I8042_DATA_PORT);
    assert(fake.write_data[2] == HIOS_PS2_MOUSE_SET_SAMPLE_RATE);
    assert(fake.write_data[3] == HIOS_I8042_COMMAND_WRITE_AUX);
    assert(fake.write_data[4] == 200u);
    assert(fake.write_data[6] == HIOS_PS2_MOUSE_SET_SAMPLE_RATE);
    assert(fake.write_data[8] == 100u);
    assert(fake.write_data[10] == HIOS_PS2_MOUSE_SET_SAMPLE_RATE);
    assert(fake.write_data[12] == 80u);
    assert(fake.write_data[14] == HIOS_PS2_MOUSE_GET_DEVICE_ID);
    assert(fake.write_data[16] == HIOS_PS2_MOUSE_ENABLE_REPORTING);
}

static void test_i8042_mouse_enable_preserves_keyboard_byte(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    size_t consumed = 0u;
    memset(&fake, 0, sizeof(fake));
    fake.status[0] = HIOS_I8042_STATUS_OUTPUT_FULL;
    fake.data[0] = 0x1eu; /* A make byte arrives before the mouse ACK. */
    fake.count = 1u;

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);
    assert(hios_input_i8042_enable_mouse(&controller) == HIOS_INPUT_NOT_FOUND);
    assert(controller.mouse_enable_attempted == 1u);
    assert(controller.mouse_enabled == 0u);
    assert(controller.pending_valid == 1u);
    assert(controller.pending_auxiliary == 0u);
    assert(controller.pending_byte == 0x1eu);

    fake.status[1] = 0u;
    assert(hios_input_i8042_poll(&controller, 10u, 4u, &consumed) == HIOS_INPUT_OK);
    assert(consumed == 0u);
    assert(controller.keyboard_device_id != 0u);
    assert(controller.pending_valid == 0u);

    hios_input_event_t event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED);
    assert(event.data.device.capabilities == HIOS_INPUT_CAP_KEYBOARD);
    event = pop_event(&broker);
    assert(event.type == HIOS_INPUT_EVENT_KEY);
    assert(event.data.key.usage == 0x04u);
    assert(event.data.key.pressed == 1u);
}

static void test_i8042_mouse_enable_timeout_is_bounded(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    memset(&fake, 0, sizeof(fake));

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);
    assert(hios_input_i8042_enable_mouse(&controller) == HIOS_INPUT_NOT_FOUND);
    assert(controller.mouse_enable_attempted == 1u);
    assert(controller.mouse_enabled == 0u);
    assert(fake.write_count == 5u);
    assert(hios_input_i8042_enable_mouse(&controller) == HIOS_INPUT_NOT_FOUND);
    /* A failed attempt is latched; retrying must not issue more controller writes. */
    assert(fake.write_count == 5u);
}

static void test_i8042_mouse_enable_retries_only_on_resend(void)
{
    hios_input_broker_t broker;
    hios_input_i8042_t controller;
    fake_i8042_t fake;
    memset(&fake, 0, sizeof(fake));
    const uint8_t responses[10] = {
        HIOS_PS2_RESPONSE_RESEND, HIOS_PS2_RESPONSE_ACK,
        HIOS_PS2_RESPONSE_ACK, HIOS_PS2_RESPONSE_ACK,
        HIOS_PS2_RESPONSE_ACK, HIOS_PS2_RESPONSE_ACK,
        HIOS_PS2_RESPONSE_ACK, HIOS_PS2_RESPONSE_ACK,
        0x03u, HIOS_PS2_RESPONSE_ACK
    };
    for (size_t i = 0u; i < sizeof(responses); ++i)
        fake.status[i] = HIOS_I8042_STATUS_OUTPUT_FULL |
                         HIOS_I8042_STATUS_AUXILIARY;
    memcpy(fake.data, responses, sizeof(responses));
    fake.count = sizeof(responses);

    assert(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    assert(hios_input_i8042_init(
        &controller, &broker, fake_i8042_read, fake_i8042_write, &fake, 3u) == HIOS_INPUT_OK);
    assert(hios_input_i8042_enable_mouse(&controller) == HIOS_INPUT_OK);
    assert(controller.mouse_enabled == 1u);
    assert(controller.mouse_packet_bytes == 4u);
    assert(fake.write_count == 19u);
    assert(fake.write_data[0] == HIOS_I8042_COMMAND_ENABLE_AUX);
    assert(fake.write_data[1] == HIOS_I8042_COMMAND_WRITE_AUX);
    assert(fake.write_data[2] == HIOS_PS2_MOUSE_SET_SAMPLE_RATE);
    assert(fake.write_data[3] == HIOS_I8042_COMMAND_WRITE_AUX);
    assert(fake.write_data[4] == HIOS_PS2_MOUSE_SET_SAMPLE_RATE);
    assert(fake.write_data[17] == HIOS_I8042_COMMAND_WRITE_AUX);
    assert(fake.write_data[18] == HIOS_PS2_MOUSE_ENABLE_REPORTING);
}

int main(void)
{
    test_keyboard_set1_mapping_and_modifiers();
    test_keyboard_extended_pause_and_fake_shift();
    test_mouse_motion_buttons_and_wheel();
    test_i8042_passive_polling_and_device_discovery();
    test_bad_arguments_and_resynchronization();
    test_queue_backpressure_retains_reports();
    test_i8042_retries_pending_keyboard_byte();
    test_i8042_flushes_completed_mouse_packet();
    test_i8042_mouse_enable_ack_sequence();
    test_i8042_mouse_enable_preserves_keyboard_byte();
    test_i8042_mouse_enable_timeout_is_bounded();
    test_i8042_mouse_enable_retries_only_on_resend();
    puts("HIOS PS/2 input tests: PASS");
    return 0;
}
