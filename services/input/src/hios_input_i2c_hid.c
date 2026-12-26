/* HIOS bounded HID-over-I2C descriptor and packet parser. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_hid.h"

#include <string.h>

static uint32_t read_le_item(const uint8_t *bytes, size_t length);

typedef struct {
    uint32_t report_size;
    uint32_t report_count;
    uint32_t usage_page;
    int64_t logical_minimum;
    int64_t logical_maximum;
    uint8_t report_id;
} hios_hid_global_state_t;

typedef struct {
    uint32_t explicit_usages[HIOS_I2C_HID_MAX_USAGES_PER_FIELD];
    uint32_t usage_minimum;
    uint32_t usage_maximum;
    uint8_t explicit_usage_count;
    uint8_t has_usage_minimum;
    uint8_t has_usage_maximum;
} hios_hid_local_state_t;

typedef struct {
    uint32_t usage;
    uint32_t usage_page;
    uint32_t instance_id;
    uint8_t type;
} hios_hid_collection_t;

static int32_t read_signed_item(const uint8_t *bytes, size_t length)
{
    const uint32_t value = read_le_item(bytes, length);
    if (length == 0u) return 0;
    if (length == 1u) return (int8_t)value;
    if (length == 2u) return (int16_t)value;
    return (int32_t)value;
}

static uint32_t make_usage(uint32_t value, size_t length,
                           uint32_t usage_page)
{
    if (length == 4u) return value;
    return ((usage_page & UINT32_C(0xffff)) << 16) |
           (value & UINT32_C(0xffff));
}

static void clear_local_state(hios_hid_local_state_t *local)
{
    memset(local, 0, sizeof(*local));
}

static hios_input_i2c_hid_status_t validate_local_usages(
    const hios_hid_local_state_t *local)
{
    if (local->has_usage_minimum != local->has_usage_maximum)
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
    if (local->has_usage_minimum != 0u) {
        if (local->explicit_usage_count != 0u ||
            (local->usage_minimum >> 16) != (local->usage_maximum >> 16) ||
            (local->usage_minimum & UINT32_C(0xffff)) >
                (local->usage_maximum & UINT32_C(0xffff)))
            return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
    }
    return HIOS_I2C_HID_OK;
}

static void copy_local_usages(
    hios_i2c_hid_report_field_t *field,
    const hios_hid_global_state_t *global,
    const hios_hid_local_state_t *local)
{
    field->usage_page = global->usage_page;
    field->usage_count = local->explicit_usage_count;
    for (size_t i = 0u; i < local->explicit_usage_count; ++i) {
        field->usages[i] = local->explicit_usages[i];
        if (i == 0u && (field->usages[i] >> 16) != 0u)
            field->usage_page = field->usages[i] >> 16;
    }

    if (local->has_usage_minimum != 0u) {
        field->has_usage_range = 1u;
        field->usage_minimum = local->usage_minimum & UINT32_C(0xffff);
        field->usage_maximum = local->usage_maximum & UINT32_C(0xffff);
        field->usage_page = local->usage_minimum >> 16;
    }
}

static uint16_t read_le16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] |
                      ((uint16_t)bytes[1] << 8));
}

static uint32_t read_le_item(const uint8_t *bytes, size_t length)
{
    uint32_t value = 0u;
    for (size_t i = 0u; i < length; ++i)
        value |= (uint32_t)bytes[i] << (8u * i);
    return value;
}

hios_input_i2c_hid_status_t hios_i2c_hid_parse_descriptor(
    const uint8_t *bytes,
    size_t bytes_length,
    hios_i2c_hid_descriptor_t *descriptor_out)
{
    if (bytes == NULL || descriptor_out == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;
    if (bytes_length != HIOS_I2C_HID_DESCRIPTOR_BYTES)
        return HIOS_I2C_HID_BAD_DESCRIPTOR;

    hios_i2c_hid_descriptor_t descriptor;
    descriptor.descriptor_length = read_le16(&bytes[0]);
    descriptor.bcd_version = read_le16(&bytes[2]);
    descriptor.report_descriptor_length = read_le16(&bytes[4]);
    descriptor.report_descriptor_register = read_le16(&bytes[6]);
    descriptor.input_register = read_le16(&bytes[8]);
    descriptor.max_input_length = read_le16(&bytes[10]);
    descriptor.output_register = read_le16(&bytes[12]);
    descriptor.max_output_length = read_le16(&bytes[14]);
    descriptor.command_register = read_le16(&bytes[16]);
    descriptor.data_register = read_le16(&bytes[18]);
    descriptor.vendor_id = read_le16(&bytes[20]);
    descriptor.product_id = read_le16(&bytes[22]);
    descriptor.version_id = read_le16(&bytes[24]);
    descriptor.reserved0 = read_le16(&bytes[26]);
    descriptor.reserved1 = read_le16(&bytes[28]);

    if (descriptor.descriptor_length != HIOS_I2C_HID_DESCRIPTOR_BYTES ||
        descriptor.bcd_version != UINT16_C(0x0100) ||
        descriptor.report_descriptor_length == 0u ||
        descriptor.report_descriptor_length >
            HIOS_I2C_HID_MAX_REPORT_DESCRIPTOR_BYTES ||
        descriptor.report_descriptor_register == 0u ||
        descriptor.input_register == 0u ||
        descriptor.command_register == 0u ||
        descriptor.data_register == 0u ||
        descriptor.max_input_length < 2u ||
        descriptor.max_input_length > HIOS_I2C_HID_MAX_REPORT_BYTES ||
        descriptor.max_output_length > HIOS_I2C_HID_MAX_REPORT_BYTES)
        return HIOS_I2C_HID_BAD_DESCRIPTOR;

    *descriptor_out = descriptor;
    return HIOS_I2C_HID_OK;
}

static int add_report_bits(
    uint32_t *bits_out, uint32_t report_size, uint32_t report_count)
{
    if (bits_out == NULL || report_size == 0u || report_count == 0u)
        return -1;

    const uint64_t addition = (uint64_t)report_size * report_count;
    const uint64_t total = (uint64_t)*bits_out + addition;
    const uint64_t maximum =
        (uint64_t)HIOS_I2C_HID_MAX_REPORT_BYTES * 8u;
    if (addition > maximum || total > maximum)
        return -1;
    *bits_out = (uint32_t)total;
    return 0;
}

hios_input_i2c_hid_status_t hios_i2c_hid_parse_report_descriptor(
    const hios_i2c_hid_descriptor_t *device_descriptor,
    const uint8_t *bytes,
    size_t bytes_length,
    hios_i2c_hid_report_layout_t *layout_out)
{
    if (device_descriptor == NULL || bytes == NULL || layout_out == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;
    if (bytes_length != device_descriptor->report_descriptor_length ||
        bytes_length == 0u ||
        bytes_length > HIOS_I2C_HID_MAX_REPORT_DESCRIPTOR_BYTES)
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

    hios_i2c_hid_report_layout_t layout;
    memset(&layout, 0, sizeof(layout));
    uint32_t input_bits[HIOS_I2C_HID_REPORT_ID_COUNT] = {0u};
    hios_hid_global_state_t global = {0u, 0u, 0u, 0, 0, 0u};
    hios_hid_global_state_t global_stack[HIOS_I2C_HID_MAX_GLOBAL_STACK];
    hios_hid_collection_t collection_stack[HIOS_I2C_HID_MAX_COLLECTION_DEPTH];
    hios_hid_local_state_t local;
    size_t global_depth = 0u;
    size_t collection_depth = 0u;
    uint32_t next_collection_instance = 1u;
    int saw_input_without_id = 0;
    int saw_input_with_id = 0;
    size_t offset = 0u;

    memset(global_stack, 0, sizeof(global_stack));
    memset(collection_stack, 0, sizeof(collection_stack));
    clear_local_state(&local);

    while (offset < bytes_length) {
        const uint8_t prefix = bytes[offset++];
        if (prefix == UINT8_C(0xfe)) {
            if (bytes_length - offset < 2u)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            const size_t long_length = bytes[offset++];
            (void)bytes[offset++]; /* Long-item tag. */
            if (long_length > bytes_length - offset)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            offset += long_length;
            continue;
        }

        const uint8_t size_code = prefix & UINT8_C(0x03);
        const size_t item_size = size_code == 3u ? 4u : size_code;
        const uint8_t item_type = (prefix >> 2) & UINT8_C(0x03);
        const uint8_t item_tag = (prefix >> 4) & UINT8_C(0x0f);
        if (item_size > bytes_length - offset)
            return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

        const uint32_t value = read_le_item(&bytes[offset], item_size);
        offset += item_size;

        if (item_type == 3u)
            return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

        if (item_type == 1u) {
            switch (item_tag) {
            case 0u: /* Usage Page */
                global.usage_page = item_size == 4u
                    ? value : (value & UINT32_C(0xffff));
                break;
            case 1u: /* Logical Minimum */
                global.logical_minimum = read_signed_item(
                    &bytes[offset - item_size], item_size);
                break;
            case 2u: /* Logical Maximum */
                global.logical_maximum = global.logical_minimum < 0
                    ? read_signed_item(&bytes[offset - item_size], item_size)
                    : (int64_t)value;
                if (global.logical_maximum < global.logical_minimum)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                break;
            case 7u: /* Report Size */
                if (value == 0u || value > 32u)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                global.report_size = value;
                break;
            case 8u: /* Report ID */
                if (item_size != 1u || value == 0u || value > UINT8_MAX)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                global.report_id = (uint8_t)value;
                break;
            case 9u: /* Report Count */
                if (value == 0u ||
                    value > HIOS_I2C_HID_MAX_REPORT_BYTES * 8u)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                global.report_count = value;
                break;
            case 10u: /* Push */
                if (item_size != 0u)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                if (global_depth >= HIOS_I2C_HID_MAX_GLOBAL_STACK)
                    return HIOS_I2C_HID_LIMIT_EXCEEDED;
                global_stack[global_depth++] = global;
                break;
            case 11u: /* Pop */
                if (item_size != 0u || global_depth == 0u)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                global = global_stack[--global_depth];
                break;
            default:
                break;
            }
            continue;
        }

        if (item_type == 2u) {
            const uint32_t usage = make_usage(
                value, item_size, global.usage_page);
            switch (item_tag) {
            case 0u: /* Usage */
                if (local.explicit_usage_count >=
                    HIOS_I2C_HID_MAX_USAGES_PER_FIELD)
                    return HIOS_I2C_HID_LIMIT_EXCEEDED;
                local.explicit_usages[local.explicit_usage_count++] = usage;
                break;
            case 1u: /* Usage Minimum */
                if (local.has_usage_minimum != 0u)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                local.usage_minimum = usage;
                local.has_usage_minimum = 1u;
                break;
            case 2u: /* Usage Maximum */
                if (local.has_usage_maximum != 0u)
                    return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
                local.usage_maximum = usage;
                local.has_usage_maximum = 1u;
                break;
            case 10u: /* Delimiter sets are intentionally unsupported. */
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            default:
                break;
            }
            continue;
        }

        if (item_type != 0u)
            return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

        switch (item_tag) {
        case 8u:  /* Input */
        case 9u:  /* Output */
        case 11u: { /* Feature */
            if (item_size == 0u || value > UINT16_MAX)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            const hios_input_i2c_hid_status_t local_status =
                validate_local_usages(&local);
            if (local_status != HIOS_I2C_HID_OK) return local_status;

            uint32_t checked_bits = 0u;
            if (add_report_bits(
                    &checked_bits, global.report_size,
                    global.report_count) != 0)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

            if (item_tag == 8u) {
                uint32_t *report_bits = &input_bits[global.report_id];
                if (add_report_bits(
                        report_bits, global.report_size,
                        global.report_count) != 0)
                    return HIOS_I2C_HID_LIMIT_EXCEEDED;
                if (global.report_id == 0u)
                    saw_input_without_id = 1;
                else
                    saw_input_with_id = 1;

                if (layout.field_count >= HIOS_I2C_HID_MAX_FIELDS)
                    return HIOS_I2C_HID_LIMIT_EXCEEDED;
                hios_i2c_hid_report_field_t *field =
                    &layout.fields[layout.field_count++];
                memset(field, 0, sizeof(*field));
                copy_local_usages(field, &global, &local);
                field->logical_minimum = global.logical_minimum;
                field->logical_maximum = global.logical_maximum;
                field->bit_offset = *report_bits - checked_bits;
                field->report_size = global.report_size;
                field->report_count = global.report_count;
                field->report_id = global.report_id;
                field->flags = (uint16_t)value;
                if (collection_depth != 0u) {
                    const hios_hid_collection_t *collection =
                        &collection_stack[collection_depth - 1u];
                    field->collection_usage = collection->usage;
                    field->collection_usage_page = collection->usage_page;
                    field->collection_type = collection->type;
                    for (size_t depth = collection_depth; depth > 0u; --depth) {
                        const hios_hid_collection_t *ancestor =
                            &collection_stack[depth - 1u];
                        if (ancestor->usage_page == UINT32_C(0x0d) &&
                            ancestor->usage == UINT32_C(0x22)) {
                            field->contact_collection_instance =
                                ancestor->instance_id;
                            break;
                        }
                    }
                }
            }
            clear_local_state(&local);
            break;
        }
        case 10u: { /* Collection */
            if (item_size == 0u ||
                validate_local_usages(&local) != HIOS_I2C_HID_OK)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            if (collection_depth >= HIOS_I2C_HID_MAX_COLLECTION_DEPTH)
                return HIOS_I2C_HID_LIMIT_EXCEEDED;
            hios_hid_collection_t *collection =
                &collection_stack[collection_depth++];
            memset(collection, 0, sizeof(*collection));
            if (next_collection_instance == 0u ||
                next_collection_instance == UINT32_MAX)
                return HIOS_I2C_HID_LIMIT_EXCEEDED;
            collection->instance_id = next_collection_instance++;
            collection->type = (uint8_t)value;
            if (local.explicit_usage_count != 0u) {
                collection->usage = local.explicit_usages[0] & UINT32_C(0xffff);
                collection->usage_page =
                    local.explicit_usages[0] >> 16;
            } else if (local.has_usage_minimum != 0u) {
                collection->usage = local.usage_minimum & UINT32_C(0xffff);
                collection->usage_page = local.usage_minimum >> 16;
            } else {
                collection->usage_page = global.usage_page;
            }
            clear_local_state(&local);
            break;
        }
        case 12u: /* End Collection */
            if (item_size != 0u || collection_depth == 0u)
                return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
            --collection_depth;
            clear_local_state(&local);
            break;
        default:
            clear_local_state(&local);
            break;
        }
    }

    if (collection_depth != 0u || global_depth != 0u ||
        local.explicit_usage_count != 0u ||
        local.has_usage_minimum != 0u || local.has_usage_maximum != 0u ||
        (saw_input_without_id && saw_input_with_id) ||
        (!saw_input_without_id && !saw_input_with_id))
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

    layout.has_report_ids = saw_input_with_id != 0 ? 1u : 0u;

    for (size_t id = 0u; id < HIOS_I2C_HID_REPORT_ID_COUNT; ++id) {
        if (input_bits[id] == 0u) continue;
        if (layout.has_report_ids != 0u && id == 0u)
            return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;
        if (layout.has_report_ids == 0u && id != 0u)
            return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

        const uint32_t payload_bytes = (input_bits[id] + 7u) / 8u;
        const uint32_t wire_bytes = payload_bytes +
            (layout.has_report_ids != 0u ? 1u : 0u);
        if (wire_bytes == 0u || wire_bytes > UINT16_MAX ||
            wire_bytes > HIOS_I2C_HID_MAX_REPORT_BYTES)
            return HIOS_I2C_HID_LIMIT_EXCEEDED;
        layout.input_report_bytes[id] = (uint16_t)wire_bytes;
        ++layout.input_report_count;
        if (wire_bytes > layout.max_input_report_bytes)
            layout.max_input_report_bytes = (uint16_t)wire_bytes;
    }

    if (layout.input_report_count == 0u ||
        (uint32_t)layout.max_input_report_bytes + 2u >
            device_descriptor->max_input_length)
        return HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR;

    *layout_out = layout;
    return HIOS_I2C_HID_OK;
}

hios_input_i2c_hid_status_t hios_i2c_hid_field_usage(
    const hios_i2c_hid_report_field_t *field,
    uint32_t element_index,
    uint32_t *usage_page_out,
    uint32_t *usage_out)
{
    if (field == NULL || usage_page_out == NULL || usage_out == NULL ||
        element_index >= field->report_count)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    *usage_page_out = field->usage_page;
    *usage_out = 0u;
    if (field->usage_count != 0u) {
        const uint32_t index = element_index < field->usage_count
            ? element_index : (uint32_t)field->usage_count - 1u;
        const uint32_t packed = field->usages[index];
        if ((packed >> 16) != 0u)
            *usage_page_out = packed >> 16;
        *usage_out = packed & UINT32_C(0xffff);
    } else if (field->has_usage_range != 0u) {
        const uint32_t last = field->usage_maximum;
        const uint32_t range_length = last - field->usage_minimum;
        const uint32_t value = element_index < range_length
            ? field->usage_minimum + element_index : last;
        *usage_out = value;
    }
    return HIOS_I2C_HID_OK;
}


hios_input_i2c_hid_status_t hios_i2c_hid_extract_field_value(
    const hios_i2c_hid_report_field_t *field,
    const hios_i2c_hid_packet_view_t *packet,
    uint32_t element_index,
    int64_t *value_out)
{
    if (field == NULL || packet == NULL || value_out == NULL ||
        packet->state != HIOS_I2C_HID_PACKET_REPORT ||
        packet->report_data == NULL ||
        field->report_id != packet->report_id ||
        field->report_size == 0u || field->report_size > 32u ||
        field->report_count == 0u ||
        element_index >= field->report_count)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    const size_t report_id_bytes = field->report_id != 0u ? 1u : 0u;
    if (packet->report_length < report_id_bytes)
        return HIOS_I2C_HID_BAD_PACKET;

    const uint64_t payload_bits =
        (uint64_t)(packet->report_length - report_id_bytes) * 8u;
    const uint64_t bit_offset =
        (uint64_t)field->bit_offset +
        (uint64_t)element_index * field->report_size;
    const uint64_t bit_end = bit_offset + field->report_size;
    if (bit_end > payload_bits)
        return HIOS_I2C_HID_BAD_PACKET;

    uint64_t raw_value = 0u;
    for (uint32_t bit = 0u; bit < field->report_size; ++bit) {
        const uint64_t source_bit = bit_offset + bit;
        const size_t byte_index = report_id_bytes + (size_t)(source_bit / 8u);
        const uint8_t bit_index = (uint8_t)(source_bit % 8u);
        const uint64_t set =
            ((uint64_t)(packet->report_data[byte_index] >> bit_index)) & 1u;
        raw_value |= set << bit;
    }

    int64_t value = (int64_t)raw_value;
    if (field->logical_minimum < 0) {
        const uint32_t sign_bit = field->report_size - 1u;
        if ((raw_value & (UINT64_C(1) << sign_bit)) != 0u) {
            const uint64_t sign_extension =
                ~((UINT64_C(1) << field->report_size) - 1u);
            value = (int64_t)(raw_value | sign_extension);
        }
    }
    *value_out = value;
    return HIOS_I2C_HID_OK;
}

hios_input_i2c_hid_status_t hios_i2c_hid_parse_input_packet(
    const hios_i2c_hid_descriptor_t *device_descriptor,
    const hios_i2c_hid_report_layout_t *layout,
    const uint8_t *packet,
    size_t packet_bytes_available,
    hios_i2c_hid_packet_view_t *view_out)
{
    if (device_descriptor == NULL || layout == NULL ||
        packet == NULL || view_out == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    memset(view_out, 0, sizeof(*view_out));
    if (packet_bytes_available < 2u)
        return HIOS_I2C_HID_BAD_PACKET;

    const uint16_t packet_length = read_le16(packet);
    if (packet_length == 0u) {
        view_out->state = HIOS_I2C_HID_PACKET_RESET_COMPLETE;
        return HIOS_I2C_HID_OK;
    }
    if (packet_length == UINT16_MAX) {
        view_out->state = HIOS_I2C_HID_PACKET_SPURIOUS_INTERRUPT;
        return HIOS_I2C_HID_OK;
    }
    if (packet_length < 2u ||
        packet_length > packet_bytes_available ||
        packet_length > device_descriptor->max_input_length)
        return HIOS_I2C_HID_BAD_PACKET;

    const size_t report_length = (size_t)packet_length - 2u;
    if (report_length == 0u)
        return HIOS_I2C_HID_BAD_PACKET;

    const uint8_t report_id = layout->has_report_ids != 0u
        ? packet[2] : 0u;
    if (layout->input_report_bytes[report_id] == 0u ||
        report_length != layout->input_report_bytes[report_id])
        return HIOS_I2C_HID_BAD_PACKET;

    view_out->state = HIOS_I2C_HID_PACKET_REPORT;
    view_out->report_data = &packet[2];
    view_out->report_length = report_length;
    view_out->report_id = report_id;
    return HIOS_I2C_HID_OK;
}
