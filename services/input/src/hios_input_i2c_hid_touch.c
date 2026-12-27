/* HIOS generic HID multitouch event mapper. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_hid_touch.h"

#include <limits.h>
#include <string.h>

typedef struct {
    const hios_i2c_hid_report_field_t *field;
    uint32_t element_index;
    uint32_t collection_instance;
} hios_touch_contact_source_t;

typedef struct {
    const hios_i2c_hid_report_field_t *field;
    uint32_t element_index;
} hios_touch_field_ref_t;

static hios_input_i2c_hid_status_t find_usage_field(
    const hios_i2c_hid_report_layout_t *layout,
    uint8_t report_id,
    uint32_t usage_page,
    uint32_t usage,
    uint32_t collection_instance,
    uint32_t element_index,
    hios_touch_field_ref_t *field_out)
{
    for (uint32_t i = 0u; i < layout->field_count; ++i) {
        const hios_i2c_hid_report_field_t *field = &layout->fields[i];
        if (field->report_id != report_id ||
            field->contact_collection_instance != collection_instance ||
            element_index >= field->report_count ||
            (field->flags & UINT16_C(0x02)) == 0u)
            continue;

        uint32_t page = 0u, field_usage = 0u;
        if (hios_i2c_hid_field_usage(
                field, element_index, &page, &field_usage) != HIOS_I2C_HID_OK)
            continue;
        if (page == usage_page && field_usage == usage) {
            field_out->field = field;
            field_out->element_index = element_index;
            return HIOS_I2C_HID_OK;
        }
    }
    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
}

static hios_input_i2c_hid_status_t extract_value(
    const hios_touch_field_ref_t *field,
    const hios_i2c_hid_packet_view_t *packet,
    int64_t *value_out)
{
    if (field == NULL || field->field == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;
    return hios_i2c_hid_extract_field_value(
        field->field, packet, field->element_index, value_out);
}

static hios_input_i2c_hid_status_t find_contact_count(
    const hios_i2c_hid_report_layout_t *layout,
    const hios_i2c_hid_packet_view_t *packet,
    uint32_t *count_out)
{
    hios_touch_field_ref_t ref;
    if (find_usage_field(
            layout, packet->report_id, UINT32_C(0x0d), UINT32_C(0x54),
            0u, 0u, &ref) != HIOS_I2C_HID_OK)
        return HIOS_I2C_HID_BAD_ARGUMENT; /* optional field */

    int64_t value = 0;
    const hios_input_i2c_hid_status_t result =
        extract_value(&ref, packet, &value);
    if (result != HIOS_I2C_HID_OK || value < 0 ||
        value > HIOS_I2C_HID_MAX_TOUCH_CONTACTS)
        return HIOS_I2C_HID_BAD_PACKET;
    *count_out = (uint32_t)value;
    return HIOS_I2C_HID_OK;
}

static hios_input_i2c_hid_status_t collect_contact_sources(
    const hios_i2c_hid_report_layout_t *layout,
    uint8_t report_id,
    hios_touch_contact_source_t *sources,
    size_t source_capacity,
    size_t *source_count_out)
{
    size_t count = 0u;
    for (uint32_t i = 0u; i < layout->field_count; ++i) {
        const hios_i2c_hid_report_field_t *field = &layout->fields[i];
        if (field->report_id != report_id ||
            (field->flags & UINT16_C(0x02)) == 0u)
            continue;

        for (uint32_t element = 0u; element < field->report_count; ++element) {
            uint32_t page = 0u, usage = 0u;
            if (hios_i2c_hid_field_usage(
                    field, element, &page, &usage) != HIOS_I2C_HID_OK)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            if (page != UINT32_C(0x0d) || usage != UINT32_C(0x51))
                continue;

            if (count >= source_capacity)
                return HIOS_I2C_HID_LIMIT_EXCEEDED;
            sources[count].field = field;
            sources[count].element_index = element;
            sources[count].collection_instance =
                field->contact_collection_instance;
            ++count;
        }
    }

    *source_count_out = count;
    return HIOS_I2C_HID_OK;
}

static hios_input_i2c_hid_status_t extract_coordinate(
    const hios_touch_field_ref_t *field,
    const hios_i2c_hid_packet_view_t *packet,
    uint16_t pixel_extent,
    int32_t *coordinate_out)
{
    int64_t value = 0;
    const hios_input_i2c_hid_status_t result =
        extract_value(field, packet, &value);
    if (result != HIOS_I2C_HID_OK)
        return result;
    const int64_t minimum = field->field->logical_minimum;
    const int64_t maximum = field->field->logical_maximum;
    if (maximum <= minimum || pixel_extent == 0u)
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

    if (value < minimum) value = minimum;
    if (value > maximum) value = maximum;

    const uint64_t range = (uint64_t)(maximum - minimum);
    const uint64_t offset = (uint64_t)(value - minimum);
    const uint64_t scale = (uint64_t)(pixel_extent - 1u) * UINT64_C(65536);
    const uint64_t mapped = (offset * scale + range / 2u) / range;
    if (mapped > INT32_MAX)
        return HIOS_I2C_HID_LIMIT_EXCEEDED;
    *coordinate_out = (int32_t)mapped;
    return HIOS_I2C_HID_OK;
}

static hios_input_i2c_hid_status_t extract_pressure(
    const hios_touch_field_ref_t *field,
    const hios_i2c_hid_packet_view_t *packet,
    uint16_t *pressure_out)
{
    int64_t value = 0;
    const hios_input_i2c_hid_status_t result =
        extract_value(field, packet, &value);
    if (result != HIOS_I2C_HID_OK)
        return result;
    const int64_t minimum = field->field->logical_minimum;
    const int64_t maximum = field->field->logical_maximum;
    if (maximum <= minimum)
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
    if (value < minimum) value = minimum;
    if (value > maximum) value = maximum;
    const uint64_t range = (uint64_t)(maximum - minimum);
    const uint64_t offset = (uint64_t)(value - minimum);
    const uint64_t mapped =
        (offset * UINT64_C(65535) + range / 2u) / range;
    *pressure_out = (uint16_t)mapped;
    return HIOS_I2C_HID_OK;
}

static int find_slot(
    const hios_i2c_hid_touch_slot_t *slots, uint32_t contact_id)
{
    for (size_t i = 0u; i < HIOS_I2C_HID_MAX_TOUCH_CONTACTS; ++i)
        if (slots[i].active != 0u &&
            slots[i].contact_id == contact_id)
            return (int)i;
    return -1;
}

static int find_free_slot(const hios_i2c_hid_touch_slot_t *slots)
{
    for (size_t i = 0u; i < HIOS_I2C_HID_MAX_TOUCH_CONTACTS; ++i)
        if (slots[i].active == 0u)
            return (int)i;
    return -1;
}

static int id_seen(const uint32_t *ids, size_t count, uint32_t id)
{
    for (size_t i = 0u; i < count; ++i)
        if (ids[i] == id)
            return 1;
    return 0;
}

static hios_input_event_t make_event(
    uint32_t device_id,
    uint64_t timestamp_ns,
    uint32_t contact_id,
    int32_t x,
    int32_t y,
    uint16_t pressure,
    uint8_t phase)
{
    hios_input_event_t event;
    memset(&event, 0, sizeof(event));
    event.timestamp_ns = timestamp_ns;
    event.device_id = device_id;
    event.type = HIOS_INPUT_EVENT_TOUCH;
    event.data.touch.contact_id = contact_id;
    event.data.touch.x_16_16 = x;
    event.data.touch.y_16_16 = y;
    event.data.touch.pressure = pressure;
    event.data.touch.phase = phase;
    return event;
}

hios_input_i2c_hid_status_t hios_i2c_hid_touch_mapper_init(
    hios_i2c_hid_touch_mapper_t *mapper,
    uint16_t screen_width,
    uint16_t screen_height)
{
    if (mapper == NULL || screen_width == 0u || screen_height == 0u ||
        screen_width > 32768u || screen_height > 32768u)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    memset(mapper, 0, sizeof(*mapper));
    mapper->screen_width = screen_width;
    mapper->screen_height = screen_height;
    mapper->initialized = 1u;
    return HIOS_I2C_HID_OK;
}

hios_input_i2c_hid_status_t hios_i2c_hid_decode_touch_frame(
    hios_i2c_hid_touch_mapper_t *mapper,
    const hios_i2c_hid_report_layout_t *layout,
    const hios_i2c_hid_packet_view_t *packet,
    uint32_t device_id,
    uint64_t timestamp_ns,
    hios_input_event_t *events,
    size_t event_capacity,
    size_t *event_count_out)
{
    if (mapper == NULL || mapper->initialized == 0u ||
        layout == NULL || packet == NULL ||
        packet->state != HIOS_I2C_HID_PACKET_REPORT ||
        packet->report_data == NULL || device_id == 0u ||
        timestamp_ns == 0u || events == NULL || event_count_out == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    hios_touch_contact_source_t sources[HIOS_I2C_HID_MAX_TOUCH_CONTACTS];
    size_t source_count = 0u;
    hios_input_i2c_hid_status_t result = collect_contact_sources(
        layout, packet->report_id, sources,
        HIOS_I2C_HID_MAX_TOUCH_CONTACTS, &source_count);
    if (result != HIOS_I2C_HID_OK)
        return result;

    if (source_count == 0u)
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

    int has_finger_instances = 0;
    for (size_t i = 0u; i < source_count; ++i)
        if (sources[i].collection_instance != 0u)
            has_finger_instances = 1;

    uint32_t frame_count = (uint32_t)source_count;
    uint32_t reported_count = 0u;
    int has_reported_count = 0;
    const hios_input_i2c_hid_status_t count_result =
        find_contact_count(layout, packet, &reported_count);
    if (count_result == HIOS_I2C_HID_OK) {
        if (reported_count > source_count)
            return HIOS_I2C_HID_BAD_PACKET;
        has_reported_count = 1;
        if (!has_finger_instances)
            frame_count = reported_count;
    } else if (count_result != HIOS_I2C_HID_BAD_ARGUMENT) {
        return count_result;
    }
    if (frame_count > HIOS_I2C_HID_MAX_TOUCH_CONTACTS)
        return HIOS_I2C_HID_LIMIT_EXCEEDED;

    hios_i2c_hid_touch_slot_t next_slots[HIOS_I2C_HID_MAX_TOUCH_CONTACTS];
    memcpy(next_slots, mapper->slots, sizeof(next_slots));
    hios_input_event_t pending[HIOS_I2C_HID_TOUCH_EVENT_CAPACITY];
    size_t pending_count = 0u;
    uint32_t seen_ids[HIOS_I2C_HID_MAX_TOUCH_CONTACTS];
    size_t seen_count = 0u;
    uint32_t active_contact_count = 0u;

    for (uint32_t contact = 0u; contact < frame_count; ++contact) {
        const hios_touch_contact_source_t *source = &sources[contact];
        const uint32_t instance = source->collection_instance;
        const uint32_t element = source->element_index;

        hios_touch_field_ref_t id_ref = {
            source->field, source->element_index
        };
        hios_touch_field_ref_t tip_ref, x_ref, y_ref, pressure_ref;
        result = find_usage_field(
            layout, packet->report_id, UINT32_C(0x0d), UINT32_C(0x42),
            instance, element, &tip_ref);
        if (result != HIOS_I2C_HID_OK)
            return result;
        result = find_usage_field(
            layout, packet->report_id, UINT32_C(0x01), UINT32_C(0x30),
            instance, element, &x_ref);
        if (result != HIOS_I2C_HID_OK)
            return result;
        result = find_usage_field(
            layout, packet->report_id, UINT32_C(0x01), UINT32_C(0x31),
            instance, element, &y_ref);
        if (result != HIOS_I2C_HID_OK)
            return result;

        int64_t id_value = 0, tip_value = 0;
        result = extract_value(&id_ref, packet, &id_value);
        if (result != HIOS_I2C_HID_OK || id_value < 0 ||
            id_value > UINT32_MAX)
            return HIOS_I2C_HID_BAD_PACKET;
        result = extract_value(&tip_ref, packet, &tip_value);
        if (result != HIOS_I2C_HID_OK)
            return result;
        const uint32_t contact_id = (uint32_t)id_value;
        if (id_seen(seen_ids, seen_count, contact_id))
            return HIOS_I2C_HID_BAD_PACKET;
        seen_ids[seen_count++] = contact_id;

        int32_t x = 0, y = 0;
        result = extract_coordinate(
            &x_ref, packet, mapper->screen_width, &x);
        if (result != HIOS_I2C_HID_OK)
            return result;
        result = extract_coordinate(
            &y_ref, packet, mapper->screen_height, &y);
        if (result != HIOS_I2C_HID_OK)
            return result;

        uint16_t pressure = 0u;
        if (find_usage_field(
                layout, packet->report_id, UINT32_C(0x0d), UINT32_C(0x30),
                instance, element, &pressure_ref) == HIOS_I2C_HID_OK) {
            result = extract_pressure(&pressure_ref, packet, &pressure);
            if (result != HIOS_I2C_HID_OK)
                return result;
        }

        const int slot_index = find_slot(next_slots, contact_id);
        if (tip_value != 0) {
            ++active_contact_count;
            const int selected = slot_index >= 0
                ? slot_index : find_free_slot(next_slots);
            if (selected < 0)
                return HIOS_I2C_HID_LIMIT_EXCEEDED;
            const uint8_t phase = slot_index >= 0
                ? HIOS_INPUT_TOUCH_MOVE : HIOS_INPUT_TOUCH_DOWN;
            pending[pending_count++] = make_event(
                device_id, timestamp_ns, contact_id,
                x, y, pressure, phase);
            next_slots[selected].contact_id = contact_id;
            next_slots[selected].x_16_16 = x;
            next_slots[selected].y_16_16 = y;
            next_slots[selected].pressure = pressure;
            next_slots[selected].active = 1u;
        } else if (slot_index >= 0) {
            pending[pending_count++] = make_event(
                device_id, timestamp_ns, contact_id,
                x, y, pressure, HIOS_INPUT_TOUCH_UP);
            memset(&next_slots[slot_index], 0,
                   sizeof(next_slots[slot_index]));
        }
    }

    if (has_reported_count && has_finger_instances &&
        active_contact_count != reported_count)
        return HIOS_I2C_HID_BAD_PACKET;

    for (size_t slot = 0u; slot < HIOS_I2C_HID_MAX_TOUCH_CONTACTS; ++slot) {
        if (next_slots[slot].active == 0u ||
            id_seen(seen_ids, seen_count, next_slots[slot].contact_id))
            continue;
        pending[pending_count++] = make_event(
            device_id, timestamp_ns, next_slots[slot].contact_id,
            next_slots[slot].x_16_16, next_slots[slot].y_16_16,
            next_slots[slot].pressure, HIOS_INPUT_TOUCH_UP);
        memset(&next_slots[slot], 0, sizeof(next_slots[slot]));
    }

    if (pending_count > HIOS_I2C_HID_TOUCH_EVENT_CAPACITY ||
        pending_count > event_capacity)
        return HIOS_I2C_HID_LIMIT_EXCEEDED;

    memcpy(events, pending, pending_count * sizeof(pending[0]));
    memcpy(mapper->slots, next_slots, sizeof(next_slots));
    *event_count_out = pending_count;
    return HIOS_I2C_HID_OK;
}
