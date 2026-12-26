/* HIOS bounded input broker. SPDX-License-Identifier: MIT. */
#include "hios_input.h"

#include <limits.h>
#include <string.h>

static int ranges_overlap(const void *left, size_t left_bytes,
                          const void *right, size_t right_bytes)
{
    const uintptr_t a = (uintptr_t)left;
    const uintptr_t b = (uintptr_t)right;
    if (left_bytes > UINTPTR_MAX - a || right_bytes > UINTPTR_MAX - b) return 1;
    return a < b + right_bytes && b < a + left_bytes;
}

static int broker_valid(const hios_input_broker_t *broker)
{
    return broker != NULL && broker->magic == HIOS_INPUT_MAGIC &&
        broker->head < HIOS_INPUT_QUEUE_CAPACITY &&
        broker->tail < HIOS_INPUT_QUEUE_CAPACITY &&
        broker->count <= HIOS_INPUT_QUEUE_CAPACITY &&
        broker->active_devices <= HIOS_INPUT_MAX_DEVICES;
}

static hios_input_device_t *find_device(
    hios_input_broker_t *broker, uint32_t device_id)
{
    for (uint32_t i = 0u; i < HIOS_INPUT_MAX_DEVICES; ++i)
        if (broker->devices[i].active && broker->devices[i].id == device_id)
            return &broker->devices[i];
    return NULL;
}

static void note_drop(hios_input_broker_t *broker)
{
    if (broker->dropped_events != UINT64_MAX) ++broker->dropped_events;
}

static hios_input_status_t enqueue(
    hios_input_broker_t *broker, const hios_input_event_t *event)
{
    if (broker->count == HIOS_INPUT_QUEUE_CAPACITY) {
        note_drop(broker);
        return HIOS_INPUT_QUEUE_FULL;
    }
    if (broker->next_sequence == 0u) return HIOS_INPUT_SEQUENCE_EXHAUSTED;

    hios_input_event_t copy = *event;
    copy.sequence = broker->next_sequence;
    broker->events[broker->head] = copy;
    broker->head = (broker->head + 1u) % HIOS_INPUT_QUEUE_CAPACITY;
    ++broker->count;
    if (broker->next_sequence == UINT64_MAX) broker->next_sequence = 0u;
    else ++broker->next_sequence;
    return HIOS_INPUT_OK;
}

static int unicode_scalar_valid(uint32_t codepoint)
{
    return codepoint <= UINT32_C(0x10ffff) &&
        !(codepoint >= UINT32_C(0xd800) && codepoint <= UINT32_C(0xdfff));
}

static uint32_t required_capability(uint16_t type)
{
    switch (type) {
    case HIOS_INPUT_EVENT_POINTER_MOTION:
    case HIOS_INPUT_EVENT_POINTER_BUTTON:
    case HIOS_INPUT_EVENT_POINTER_SCROLL:
        return HIOS_INPUT_CAP_POINTER;
    case HIOS_INPUT_EVENT_KEY:
    case HIOS_INPUT_EVENT_TEXT:
        return HIOS_INPUT_CAP_KEYBOARD;
    case HIOS_INPUT_EVENT_TOUCH:
        return HIOS_INPUT_CAP_TOUCH;
    case HIOS_INPUT_EVENT_PEN:
        return HIOS_INPUT_CAP_PEN;
    case HIOS_INPUT_EVENT_SYSTEM_BUTTON:
        return HIOS_INPUT_CAP_SYSTEM;
    default:
        return 0u;
    }
}

static int event_payload_valid(const hios_input_event_t *event)
{
    if (event->flags != 0u || event->sequence != 0u ||
        event->timestamp_ns == 0u || event->device_id == 0u)
        return 0;

    switch (event->type) {
    case HIOS_INPUT_EVENT_POINTER_MOTION:
    case HIOS_INPUT_EVENT_POINTER_SCROLL:
        return 1;
    case HIOS_INPUT_EVENT_POINTER_BUTTON:
        return event->data.pointer_button.button >= 1u &&
            event->data.pointer_button.button <= 8u &&
            event->data.pointer_button.pressed <= 1u &&
            event->data.pointer_button.reserved == 0u;
    case HIOS_INPUT_EVENT_KEY:
        return event->data.key.usage >= 0x04u &&
            event->data.key.usage <= 0xe7u &&
            event->data.key.pressed <= 1u &&
            event->data.key.reserved == 0u &&
            (event->data.key.modifiers & ~HIOS_INPUT_MODIFIER_MASK) == 0u;
    case HIOS_INPUT_EVENT_TEXT:
        return unicode_scalar_valid(event->data.text.codepoint);
    case HIOS_INPUT_EVENT_TOUCH:
        return event->data.touch.phase <= 2u &&
            event->data.touch.reserved == 0u;
    case HIOS_INPUT_EVENT_PEN:
        return event->data.pen.phase <= 2u &&
            event->data.pen.reserved == 0u;
    case HIOS_INPUT_EVENT_SYSTEM_BUTTON:
        return event->data.system_button.button >= 1u &&
            event->data.system_button.button <= 32u &&
            event->data.system_button.pressed <= 1u &&
            event->data.system_button.reserved == 0u;
    default:
        return 0;
    }
}

hios_input_status_t hios_input_broker_init(hios_input_broker_t *broker)
{
    if (broker == NULL) return HIOS_INPUT_BAD_ARGUMENT;
    memset(broker, 0, sizeof(*broker));
    broker->magic = HIOS_INPUT_MAGIC;
    broker->next_device_id = 1u;
    broker->next_sequence = 1u;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_device_register(
    hios_input_broker_t *broker, uint32_t capabilities,
    uint64_t timestamp_ns, uint32_t *device_id_out)
{
    if (!broker_valid(broker) || device_id_out == NULL ||
        ranges_overlap(broker, sizeof(*broker), device_id_out, sizeof(*device_id_out)))
        return HIOS_INPUT_BAD_ARGUMENT;
    if (capabilities == 0u || (capabilities & ~HIOS_INPUT_CAP_ALL) != 0u ||
        timestamp_ns == 0u)
        return HIOS_INPUT_BAD_CAPABILITY;
    if (broker->active_devices >= HIOS_INPUT_MAX_DEVICES)
        return HIOS_INPUT_DEVICE_LIMIT;
    if (broker->next_device_id == 0u)
        return HIOS_INPUT_SEQUENCE_EXHAUSTED;

    hios_input_device_t *slot = NULL;
    for (uint32_t i = 0u; i < HIOS_INPUT_MAX_DEVICES; ++i) {
        if (!broker->devices[i].active) {
            slot = &broker->devices[i];
            break;
        }
    }
    if (slot == NULL) return HIOS_INPUT_DEVICE_LIMIT;

    const uint32_t id = broker->next_device_id;
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = timestamp_ns;
    event.device_id = id;
    event.type = HIOS_INPUT_EVENT_DEVICE_ADDED;
    event.data.device.capabilities = capabilities;
    const hios_input_status_t status = enqueue(broker, &event);
    if (status != HIOS_INPUT_OK) return status;

    memset(slot, 0, sizeof(*slot));
    slot->id = id;
    slot->capabilities = capabilities;
    slot->last_timestamp_ns = timestamp_ns;
    slot->active = 1u;
    ++broker->active_devices;
    if (broker->next_device_id == UINT32_MAX) broker->next_device_id = 0u;
    else ++broker->next_device_id;
    *device_id_out = id;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_device_remove(
    hios_input_broker_t *broker, uint32_t device_id, uint64_t timestamp_ns)
{
    if (!broker_valid(broker) || device_id == 0u || timestamp_ns == 0u)
        return HIOS_INPUT_BAD_ARGUMENT;
    hios_input_device_t *device = find_device(broker, device_id);
    if (device == NULL) return HIOS_INPUT_NOT_FOUND;
    if (timestamp_ns < device->last_timestamp_ns) return HIOS_INPUT_BAD_EVENT;

    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = timestamp_ns;
    event.device_id = device_id;
    event.type = HIOS_INPUT_EVENT_DEVICE_REMOVED;
    event.data.device.capabilities = device->capabilities;
    const hios_input_status_t status = enqueue(broker, &event);
    if (status != HIOS_INPUT_OK) return status;

    device->active = 0u;
    --broker->active_devices;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_publish_batch(
    hios_input_broker_t *broker, const hios_input_event_t *events, size_t count)
{
    if (!broker_valid(broker) || count > HIOS_INPUT_MAX_BATCH_EVENTS ||
        (count != 0u && events == NULL))
        return HIOS_INPUT_BAD_ARGUMENT;
    if (count == 0u) return HIOS_INPUT_OK;
    if (ranges_overlap(broker, sizeof(*broker), events,
                       count * sizeof(events[0])))
        return HIOS_INPUT_BAD_ARGUMENT;

    uint64_t candidate_timestamps[HIOS_INPUT_MAX_DEVICES];
    for (uint32_t i = 0u; i < HIOS_INPUT_MAX_DEVICES; ++i)
        candidate_timestamps[i] = broker->devices[i].last_timestamp_ns;

    hios_input_event_t copies[HIOS_INPUT_MAX_BATCH_EVENTS];
    for (size_t i = 0u; i < count; ++i) {
        const hios_input_event_t *event = &events[i];
        if (!event_payload_valid(event)) return HIOS_INPUT_BAD_EVENT;
        const uint32_t capability = required_capability(event->type);
        if (capability == 0u) return HIOS_INPUT_BAD_EVENT;

        uint32_t slot = HIOS_INPUT_MAX_DEVICES;
        for (uint32_t j = 0u; j < HIOS_INPUT_MAX_DEVICES; ++j) {
            if (broker->devices[j].active &&
                broker->devices[j].id == event->device_id) {
                slot = j;
                break;
            }
        }
        if (slot == HIOS_INPUT_MAX_DEVICES) return HIOS_INPUT_NOT_FOUND;
        if ((broker->devices[slot].capabilities & capability) == 0u)
            return HIOS_INPUT_BAD_CAPABILITY;
        if (event->timestamp_ns < candidate_timestamps[slot])
            return HIOS_INPUT_BAD_EVENT;
        candidate_timestamps[slot] = event->timestamp_ns;
        copies[i] = *event;
    }

    if (count > (size_t)(HIOS_INPUT_QUEUE_CAPACITY - broker->count)) {
        const uint64_t room = UINT64_MAX - broker->dropped_events;
        broker->dropped_events += count > room ? room : (uint64_t)count;
        return HIOS_INPUT_QUEUE_FULL;
    }
    if (broker->next_sequence == 0u ||
        (uint64_t)(count - 1u) > UINT64_MAX - broker->next_sequence)
        return HIOS_INPUT_SEQUENCE_EXHAUSTED;

    uint64_t sequence = broker->next_sequence;
    for (size_t i = 0u; i < count; ++i) {
        copies[i].sequence = sequence;
        broker->events[broker->head] = copies[i];
        broker->head = (broker->head + 1u) % HIOS_INPUT_QUEUE_CAPACITY;
        ++broker->count;
        if (sequence == UINT64_MAX) sequence = 0u;
        else ++sequence;
    }
    broker->next_sequence = sequence;
    for (uint32_t i = 0u; i < HIOS_INPUT_MAX_DEVICES; ++i)
        if (broker->devices[i].active)
            broker->devices[i].last_timestamp_ns = candidate_timestamps[i];
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_publish(
    hios_input_broker_t *broker, const hios_input_event_t *event)
{
    return hios_input_publish_batch(broker, event, 1u);
}

hios_input_status_t hios_input_pop(
    hios_input_broker_t *broker, hios_input_event_t *event_out)
{
    if (!broker_valid(broker) || event_out == NULL ||
        ranges_overlap(broker, sizeof(*broker), event_out, sizeof(*event_out)))
        return HIOS_INPUT_BAD_ARGUMENT;
    if (broker->count == 0u) return HIOS_INPUT_NOT_FOUND;

    *event_out = broker->events[broker->tail];
    memset(&broker->events[broker->tail], 0, sizeof(broker->events[0]));
    broker->tail = (broker->tail + 1u) % HIOS_INPUT_QUEUE_CAPACITY;
    --broker->count;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_input_device_is_active(
    const hios_input_broker_t *broker, uint32_t device_id, int *active_out)
{
    if (!broker_valid(broker) || device_id == 0u || active_out == NULL ||
        ranges_overlap(broker, sizeof(*broker), active_out, sizeof(*active_out)))
        return HIOS_INPUT_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < HIOS_INPUT_MAX_DEVICES; ++i) {
        if (broker->devices[i].id == device_id) {
            *active_out = broker->devices[i].active != 0u;
            return HIOS_INPUT_OK;
        }
    }
    *active_out = 0;
    return HIOS_INPUT_NOT_FOUND;
}

hios_input_status_t hios_input_device_get_capabilities(
    const hios_input_broker_t *broker, uint32_t device_id,
    uint32_t *capabilities_out)
{
    if (!broker_valid(broker) || device_id == 0u || capabilities_out == NULL ||
        ranges_overlap(broker, sizeof(*broker), capabilities_out,
                       sizeof(*capabilities_out)))
        return HIOS_INPUT_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < HIOS_INPUT_MAX_DEVICES; ++i) {
        if (broker->devices[i].active && broker->devices[i].id == device_id) {
            *capabilities_out = broker->devices[i].capabilities;
            return HIOS_INPUT_OK;
        }
    }
    return HIOS_INPUT_NOT_FOUND;
}
