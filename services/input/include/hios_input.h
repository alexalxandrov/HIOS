/* HIOS bounded input broker ABI. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_H
#define HIOS_INPUT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_INPUT_ABI_VERSION 1u
#define HIOS_INPUT_MAX_DEVICES 16u
#define HIOS_INPUT_QUEUE_CAPACITY 64u
#define HIOS_INPUT_MAX_BATCH_EVENTS 24u
#define HIOS_INPUT_MAGIC UINT32_C(0x48494e50)
#define HIOS_INPUT_MODIFIER_MASK UINT32_C(0x000000ff)

typedef enum {
    HIOS_INPUT_OK = 0,
    HIOS_INPUT_BAD_ARGUMENT = -1,
    HIOS_INPUT_BAD_STATE = -2,
    HIOS_INPUT_BAD_EVENT = -3,
    HIOS_INPUT_BAD_CAPABILITY = -4,
    HIOS_INPUT_DEVICE_LIMIT = -5,
    HIOS_INPUT_QUEUE_FULL = -6,
    HIOS_INPUT_NOT_FOUND = -7,
    HIOS_INPUT_SEQUENCE_EXHAUSTED = -8
} hios_input_status_t;

typedef enum {
    HIOS_INPUT_CAP_POINTER = UINT32_C(0x01),
    HIOS_INPUT_CAP_KEYBOARD = UINT32_C(0x02),
    HIOS_INPUT_CAP_TOUCH = UINT32_C(0x04),
    HIOS_INPUT_CAP_PEN = UINT32_C(0x08),
    HIOS_INPUT_CAP_SYSTEM = UINT32_C(0x10)
} hios_input_capability_t;

#define HIOS_INPUT_CAP_ALL UINT32_C(0x1f)

typedef enum {
    HIOS_INPUT_EVENT_NONE = 0,
    HIOS_INPUT_EVENT_DEVICE_ADDED = 1,
    HIOS_INPUT_EVENT_DEVICE_REMOVED = 2,
    HIOS_INPUT_EVENT_POINTER_MOTION = 3,
    HIOS_INPUT_EVENT_POINTER_BUTTON = 4,
    HIOS_INPUT_EVENT_POINTER_SCROLL = 5,
    HIOS_INPUT_EVENT_KEY = 6,
    HIOS_INPUT_EVENT_TEXT = 7,
    HIOS_INPUT_EVENT_TOUCH = 8,
    HIOS_INPUT_EVENT_PEN = 9,
    HIOS_INPUT_EVENT_SYSTEM_BUTTON = 10
} hios_input_event_type_t;

typedef enum {
    HIOS_INPUT_TOUCH_DOWN = 0,
    HIOS_INPUT_TOUCH_MOVE = 1,
    HIOS_INPUT_TOUCH_UP = 2
} hios_input_touch_phase_t;

typedef struct {
    uint64_t timestamp_ns;
    uint64_t sequence; /* assigned by the broker; callers must submit zero */
    uint32_t device_id;
    uint16_t type;
    uint16_t flags; /* reserved; must be zero in ABI v1 */
    union {
        struct { uint32_t capabilities; } device;
        /* Relative pointer movement in signed 16.16 pixel units. */
        struct { int32_t delta_x_16_16, delta_y_16_16; } pointer_motion;
        struct { uint16_t button; uint8_t pressed, reserved; } pointer_button;
        struct { int32_t delta_x_16_16, delta_y_16_16; } pointer_scroll;
        struct { uint16_t usage; uint8_t pressed, reserved; uint32_t modifiers; } key;
        struct { uint32_t codepoint; } text;
        struct {
            uint32_t contact_id;
            int32_t x_16_16, y_16_16;
            uint16_t pressure;
            uint8_t phase, reserved;
        } touch;
        struct {
            uint32_t buttons;
            int32_t x_16_16, y_16_16;
            uint16_t pressure;
            uint8_t phase, reserved;
        } pen;
        struct { uint16_t button; uint8_t pressed, reserved; } system_button;
    } data;
} hios_input_event_t;

typedef struct {
    uint32_t id;
    uint32_t capabilities;
    uint64_t last_timestamp_ns;
    uint8_t active;
    uint8_t reserved[7];
} hios_input_device_t;

/*
 * Single-owner bounded queue. Calls must be serialized by the owning Input
 * Service TCB; this core deliberately contains no locks or device authority.
 */
typedef struct {
    uint32_t magic;
    uint32_t head, tail, count, active_devices, next_device_id;
    uint64_t next_sequence, dropped_events;
    hios_input_device_t devices[HIOS_INPUT_MAX_DEVICES];
    hios_input_event_t events[HIOS_INPUT_QUEUE_CAPACITY];
} hios_input_broker_t;

hios_input_status_t hios_input_broker_init(hios_input_broker_t *);
hios_input_status_t hios_input_device_register(
    hios_input_broker_t *, uint32_t capabilities, uint64_t timestamp_ns,
    uint32_t *device_id_out);
hios_input_status_t hios_input_device_remove(
    hios_input_broker_t *, uint32_t device_id, uint64_t timestamp_ns);
hios_input_status_t hios_input_publish_batch(
    hios_input_broker_t *, const hios_input_event_t *, size_t count);
hios_input_status_t hios_input_publish(
    hios_input_broker_t *, const hios_input_event_t *);
hios_input_status_t hios_input_pop(
    hios_input_broker_t *, hios_input_event_t *);
hios_input_status_t hios_input_device_is_active(
    const hios_input_broker_t *, uint32_t device_id, int *active_out);
hios_input_status_t hios_input_device_get_capabilities(
    const hios_input_broker_t *, uint32_t device_id, uint32_t *capabilities_out);

#ifdef __cplusplus
}
#endif

#endif
