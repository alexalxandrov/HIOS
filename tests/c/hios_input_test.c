/* HIOS input broker regression tests. SPDX-License-Identifier: MIT. */
#include "hios_input.h"

#include <stdio.h>
#include <string.h>

static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

int main(void)
{
    hios_input_broker_t broker;
    uint32_t pointer_id = 0u, keyboard_id = 0u;
    hios_input_event_t event;
    int active = 0;

    CHECK(hios_input_broker_init(NULL) == HIOS_INPUT_BAD_ARGUMENT);
    CHECK(hios_input_broker_init(&broker) == HIOS_INPUT_OK);
    CHECK(hios_input_device_register(&broker, 0u, 1u, &pointer_id) ==
          HIOS_INPUT_BAD_CAPABILITY);
    CHECK(hios_input_device_register(&broker, HIOS_INPUT_CAP_POINTER,
          1u, &pointer_id) == HIOS_INPUT_OK);
    CHECK(pointer_id != 0u && broker.count == 1u);
    CHECK(hios_input_device_register(&broker, HIOS_INPUT_CAP_KEYBOARD,
          2u, &keyboard_id) == HIOS_INPUT_OK);
    CHECK(keyboard_id != pointer_id && broker.active_devices == 2u);

    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 3u;
    event.device_id = pointer_id;
    event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
    event.data.pointer_motion.delta_x_16_16 = 12 * 65536;
    event.data.pointer_motion.delta_y_16_16 = 34 * 65536;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_OK);

    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 3u;
    event.device_id = pointer_id;
    event.type = HIOS_INPUT_EVENT_KEY;
    event.data.key.usage = 0x04u;
    event.data.key.pressed = 1u;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_BAD_CAPABILITY);
    event.type = HIOS_INPUT_EVENT_POINTER_BUTTON;
    event.data.pointer_button.button = 0u;
    event.data.pointer_button.pressed = 1u;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_BAD_EVENT);
    event.type = HIOS_INPUT_EVENT_POINTER_BUTTON;
    event.data.pointer_button.button = 1u;
    event.data.pointer_button.pressed = 1u;
    event.data.pointer_button.reserved = 0u;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_OK);

    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 4u;
    event.device_id = keyboard_id;
    event.type = HIOS_INPUT_EVENT_KEY;
    event.data.key.usage = 0x04u;
    event.data.key.pressed = 1u;
    event.data.key.modifiers = 0x02u;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_OK);
    event.timestamp_ns = 5u;
    event.type = HIOS_INPUT_EVENT_TEXT;
    event.data.text.codepoint = 0x0444u; /* Cyrillic small letter ef */
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_OK);
    event.timestamp_ns = 6u;
    event.data.text.codepoint = 0xd800u;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_BAD_EVENT);

    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED &&
          event.device_id == pointer_id && event.sequence == 1u);
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.type == HIOS_INPUT_EVENT_DEVICE_ADDED &&
          event.device_id == keyboard_id && event.sequence == 2u);
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.type == HIOS_INPUT_EVENT_POINTER_MOTION &&
          event.sequence == 3u && event.data.pointer_motion.delta_x_16_16 == 12 * 65536);
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.type == HIOS_INPUT_EVENT_POINTER_BUTTON && event.sequence == 4u);
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.type == HIOS_INPUT_EVENT_KEY && event.sequence == 5u);
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.type == HIOS_INPUT_EVENT_TEXT && event.sequence == 6u);
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_NOT_FOUND);
    {
        hios_input_event_t batch[2];
        memset(batch, 0, sizeof(batch));
        batch[0].timestamp_ns = 7u;
        batch[0].device_id = pointer_id;
        batch[0].type = HIOS_INPUT_EVENT_POINTER_MOTION;
        batch[0].data.pointer_motion.delta_x_16_16 = 65536;
        batch[1].timestamp_ns = 8u;
        batch[1].device_id = pointer_id;
        batch[1].type = HIOS_INPUT_EVENT_POINTER_SCROLL;
        batch[1].data.pointer_scroll.delta_y_16_16 = -65536;
        CHECK(hios_input_publish_batch(&broker, batch, 2u) == HIOS_INPUT_OK);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK &&
              event.sequence == 7u && event.type == HIOS_INPUT_EVENT_POINTER_MOTION);
        CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK &&
              event.sequence == 8u && event.type == HIOS_INPUT_EVENT_POINTER_SCROLL);
        batch[0].timestamp_ns = 9u;
        batch[1].timestamp_ns = 8u;
        CHECK(hios_input_publish_batch(&broker, batch, 2u) == HIOS_INPUT_BAD_EVENT);
        CHECK(broker.count == 0u);
    }

    CHECK(hios_input_device_is_active(&broker, pointer_id, &active) == HIOS_INPUT_OK);
    CHECK(active == 1);
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 2u; /* older than the last accepted timestamp */
    event.device_id = pointer_id;
    event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_BAD_EVENT);

    for (unsigned i = 0u; i < HIOS_INPUT_QUEUE_CAPACITY; ++i) {
        memset(&event, 0, sizeof(event));
        event.timestamp_ns = 10u + i;
        event.device_id = pointer_id;
        event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
        event.data.pointer_motion.delta_x_16_16 = (int32_t)i;
        CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_OK);
    }
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 1000u;
    event.device_id = pointer_id;
    event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_QUEUE_FULL);
    CHECK(broker.dropped_events == 1u && broker.count == HIOS_INPUT_QUEUE_CAPACITY);
    CHECK(hios_input_device_remove(&broker, pointer_id, 2000u) ==
          HIOS_INPUT_QUEUE_FULL);
    CHECK(hios_input_device_is_active(&broker, pointer_id, &active) == HIOS_INPUT_OK);
    CHECK(active == 1);

    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_OK);
    CHECK(event.sequence == 9u);
    CHECK(hios_input_device_remove(&broker, pointer_id, 2000u) == HIOS_INPUT_OK);
    CHECK(hios_input_device_is_active(&broker, pointer_id, &active) == HIOS_INPUT_OK);
    CHECK(active == 0);
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = 2001u;
    event.device_id = pointer_id;
    event.type = HIOS_INPUT_EVENT_POINTER_MOTION;
    CHECK(hios_input_publish(&broker, &event) == HIOS_INPUT_NOT_FOUND);

    while (hios_input_pop(&broker, &event) == HIOS_INPUT_OK) { }
    CHECK(hios_input_pop(&broker, &event) == HIOS_INPUT_NOT_FOUND);
    CHECK(broker.active_devices == 1u);

    CHECK(hios_input_pop(&broker, &broker.events[0]) == HIOS_INPUT_BAD_ARGUMENT);
    puts("HIOS_INPUT_TEST_PASS");
    printf("HIOS_INPUT_TEST_CHECKS=%u\n", checks);
    return 0;
}
