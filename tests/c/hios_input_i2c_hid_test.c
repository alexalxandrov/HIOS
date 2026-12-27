/* HIOS HID-over-I2C host tests. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_hid.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t mouse_report_no_id[] = {
    0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
    0x09u, 0x02u,       /* Usage (Mouse) */
    0xa1u, 0x01u,       /* Collection (Application) */
    0x09u, 0x01u,       /* Usage (Pointer) */
    0xa1u, 0x00u,       /* Collection (Physical) */
    0x05u, 0x09u,       /* Usage Page (Button) */
    0x19u, 0x01u,       /* Usage Minimum */
    0x29u, 0x03u,       /* Usage Maximum */
    0x15u, 0x00u,       /* Logical Minimum */
    0x25u, 0x01u,       /* Logical Maximum */
    0x95u, 0x03u,       /* Report Count */
    0x75u, 0x01u,       /* Report Size */
    0x81u, 0x02u,       /* Input (Data, Variable, Absolute) */
    0x95u, 0x01u,       /* Report Count */
    0x75u, 0x05u,       /* Report Size */
    0x81u, 0x03u,       /* Input (Constant) */
    0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
    0x09u, 0x30u,       /* Usage (X) */
    0x09u, 0x31u,       /* Usage (Y) */
    0x15u, 0x81u,       /* Logical Minimum */
    0x25u, 0x7fu,       /* Logical Maximum */
    0x75u, 0x08u,       /* Report Size */
    0x95u, 0x02u,       /* Report Count */
    0x81u, 0x06u,       /* Input (Data, Variable, Relative) */
    0xc0u,             /* End Collection */
    0xc0u              /* End Collection */
};

static const uint8_t mouse_report_id[] = {
    0x05u, 0x01u,
    0x09u, 0x02u,
    0xa1u, 0x01u,
    0x85u, 0x01u,       /* Report ID (1) */
    0x09u, 0x01u,
    0xa1u, 0x00u,
    0x05u, 0x09u,
    0x19u, 0x01u,
    0x29u, 0x03u,
    0x15u, 0x00u,
    0x25u, 0x01u,
    0x95u, 0x03u,
    0x75u, 0x01u,
    0x81u, 0x02u,
    0x95u, 0x01u,
    0x75u, 0x05u,
    0x81u, 0x03u,
    0x05u, 0x01u,
    0x09u, 0x30u,
    0x09u, 0x31u,
    0x15u, 0x81u,
    0x25u, 0x7fu,
    0x75u, 0x08u,
    0x95u, 0x02u,
    0x81u, 0x06u,
    0xc0u,
    0xc0u
};

static void write_le16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value & 0xffu);
    bytes[1] = (uint8_t)(value >> 8);
}

static void make_device_descriptor(
    uint8_t bytes[HIOS_I2C_HID_DESCRIPTOR_BYTES],
    uint16_t report_length)
{
    memset(bytes, 0, HIOS_I2C_HID_DESCRIPTOR_BYTES);
    write_le16(&bytes[0], HIOS_I2C_HID_DESCRIPTOR_BYTES);
    write_le16(&bytes[2], UINT16_C(0x0100));
    write_le16(&bytes[4], report_length);
    write_le16(&bytes[6], UINT16_C(0x0020));
    write_le16(&bytes[8], UINT16_C(0x0022));
    write_le16(&bytes[10], UINT16_C(0x0010));
    write_le16(&bytes[12], UINT16_C(0x0024));
    write_le16(&bytes[14], UINT16_C(0x0010));
    write_le16(&bytes[16], UINT16_C(0x0026));
    write_le16(&bytes[18], UINT16_C(0x0028));
    write_le16(&bytes[20], UINT16_C(0x06cb));
    write_le16(&bytes[22], UINT16_C(0xcd74));
    write_le16(&bytes[24], UINT16_C(0x0001));
}

static hios_i2c_hid_descriptor_t valid_device_descriptor(
    const uint8_t *report, size_t report_length)
{
    uint8_t raw[HIOS_I2C_HID_DESCRIPTOR_BYTES];
    hios_i2c_hid_descriptor_t descriptor;
    make_device_descriptor(raw, (uint16_t)report_length);
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &descriptor) ==
           HIOS_I2C_HID_OK);
    (void)report;
    return descriptor;
}

static void test_device_descriptor_validation(void)
{
    uint8_t raw[HIOS_I2C_HID_DESCRIPTOR_BYTES];
    hios_i2c_hid_descriptor_t descriptor;
    make_device_descriptor(raw, (uint16_t)sizeof(mouse_report_no_id));

    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw), &descriptor) == HIOS_I2C_HID_OK);
    assert(descriptor.descriptor_length == 30u);
    assert(descriptor.bcd_version == UINT16_C(0x0100));
    assert(descriptor.vendor_id == UINT16_C(0x06cb));
    assert(descriptor.product_id == UINT16_C(0xcd74));
    assert(descriptor.report_descriptor_register == UINT16_C(0x0020));
    assert(descriptor.input_register == UINT16_C(0x0022));
    assert(descriptor.max_input_length == 16u);

    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw) - 1u, &descriptor) ==
        HIOS_I2C_HID_BAD_DESCRIPTOR);

    write_le16(&raw[0], 29u);
    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw), &descriptor) == HIOS_I2C_HID_BAD_DESCRIPTOR);

    make_device_descriptor(raw, (uint16_t)sizeof(mouse_report_no_id));
    write_le16(&raw[2], UINT16_C(0x0110));
    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw), &descriptor) == HIOS_I2C_HID_BAD_DESCRIPTOR);

    make_device_descriptor(raw, (uint16_t)sizeof(mouse_report_no_id));
    write_le16(&raw[10], 1u);
    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw), &descriptor) == HIOS_I2C_HID_BAD_DESCRIPTOR);

    make_device_descriptor(raw, (uint16_t)sizeof(mouse_report_no_id));
    write_le16(&raw[4], HIOS_I2C_HID_MAX_REPORT_DESCRIPTOR_BYTES + 1u);
    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw), &descriptor) == HIOS_I2C_HID_BAD_DESCRIPTOR);
}

static void test_report_descriptor_without_report_id(void)
{
    hios_i2c_hid_descriptor_t device = valid_device_descriptor(
        mouse_report_no_id, sizeof(mouse_report_no_id));
    hios_i2c_hid_report_layout_t layout;
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_no_id, sizeof(mouse_report_no_id), &layout) ==
        HIOS_I2C_HID_OK);
    assert(layout.has_report_ids == 0u);
    assert(layout.input_report_count == 1u);
    assert(layout.input_report_bytes[0] == 3u);
    assert(layout.max_input_report_bytes == 3u);
    assert(layout.field_count == 3u);

    const hios_i2c_hid_report_field_t *buttons = &layout.fields[0];
    assert(buttons->usage_page == 9u);
    assert(buttons->has_usage_range == 1u);
    assert(buttons->usage_minimum == 1u && buttons->usage_maximum == 3u);
    assert(buttons->bit_offset == 0u);
    assert(buttons->report_size == 1u && buttons->report_count == 3u);
    assert(buttons->collection_usage_page == 1u);
    assert(buttons->collection_usage == 1u);

    uint32_t usage_page = 0u, usage = 0u;
    assert(hios_i2c_hid_field_usage(
        buttons, 2u, &usage_page, &usage) == HIOS_I2C_HID_OK);
    assert(usage_page == 9u && usage == 3u);

    const hios_i2c_hid_report_field_t *x_y = &layout.fields[2];
    assert(x_y->bit_offset == 8u);
    assert(x_y->report_size == 8u && x_y->report_count == 2u);
    assert(x_y->logical_minimum == -127 && x_y->logical_maximum == 127);
    assert(x_y->usage_count == 2u);
    assert(hios_i2c_hid_field_usage(
        x_y, 0u, &usage_page, &usage) == HIOS_I2C_HID_OK);
    assert(usage_page == 1u && usage == 0x30u);
    assert(hios_i2c_hid_field_usage(
        x_y, 1u, &usage_page, &usage) == HIOS_I2C_HID_OK);
    assert(usage_page == 1u && usage == 0x31u);
}

static void test_report_descriptor_with_report_id(void)
{
    hios_i2c_hid_descriptor_t device = valid_device_descriptor(
        mouse_report_id, sizeof(mouse_report_id));
    hios_i2c_hid_report_layout_t layout;
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_id, sizeof(mouse_report_id), &layout) ==
        HIOS_I2C_HID_OK);
    assert(layout.has_report_ids == 1u);
    assert(layout.input_report_count == 1u);
    assert(layout.input_report_bytes[1] == 4u);
    assert(layout.max_input_report_bytes == 4u);
    assert(layout.field_count == 3u);
    assert(layout.fields[0].report_id == 1u);
    assert(layout.fields[0].bit_offset == 0u);
}

static void test_field_value_extraction(void)
{
    hios_i2c_hid_descriptor_t device = valid_device_descriptor(
        mouse_report_no_id, sizeof(mouse_report_no_id));
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t packet_view;
    int64_t value = 0;
    const uint8_t positive_packet[] = {5u, 0u, 0x05u, 0x01u, 0x02u};

    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_no_id, sizeof(mouse_report_no_id), &layout) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, positive_packet, sizeof(positive_packet),
        &packet_view) == HIOS_I2C_HID_OK);

    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[0], &packet_view, 0u, &value) == HIOS_I2C_HID_OK);
    assert(value == 1);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[0], &packet_view, 1u, &value) == HIOS_I2C_HID_OK);
    assert(value == 0);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[0], &packet_view, 2u, &value) == HIOS_I2C_HID_OK);
    assert(value == 1);

    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 0u, &value) == HIOS_I2C_HID_OK);
    assert(value == 1);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 1u, &value) == HIOS_I2C_HID_OK);
    assert(value == 2);

    const uint8_t negative_packet[] = {5u, 0u, 0x01u, 0xffu, 0x80u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, negative_packet, sizeof(negative_packet),
        &packet_view) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 0u, &value) == HIOS_I2C_HID_OK);
    assert(value == -1);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 1u, &value) == HIOS_I2C_HID_OK);
    assert(value == -128);

    device = valid_device_descriptor(mouse_report_id, sizeof(mouse_report_id));
    const uint8_t report_id_packet[] = {6u, 0u, 1u, 0x01u, 0x02u, 0x03u};
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_id, sizeof(mouse_report_id), &layout) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, report_id_packet, sizeof(report_id_packet),
        &packet_view) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 0u, &value) == HIOS_I2C_HID_OK);
    assert(value == 2);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 1u, &value) == HIOS_I2C_HID_OK);
    assert(value == 3);

    packet_view.state = HIOS_I2C_HID_PACKET_RESET_COMPLETE;
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[2], &packet_view, 0u, &value) ==
        HIOS_I2C_HID_BAD_ARGUMENT);
}

static void test_cross_byte_12_bit_values(void)
{
    static const uint8_t descriptor_bytes[] = {
        0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
        0x09u, 0x02u,       /* Usage (Mouse) */
        0xa1u, 0x01u,       /* Collection (Application) */
        0x09u, 0x30u,       /* Usage (X) */
        0x15u, 0x00u,       /* Logical Minimum */
        0x26u, 0xffu, 0x0fu, /* Logical Maximum (4095) */
        0x75u, 0x0cu,       /* Report Size (12) */
        0x95u, 0x02u,       /* Report Count (2) */
        0x81u, 0x02u,       /* Input (Data, Variable, Absolute) */
        0xc0u
    };
    uint8_t raw[HIOS_I2C_HID_DESCRIPTOR_BYTES];
    hios_i2c_hid_descriptor_t device;
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t view;
    int64_t value = 0;
    make_device_descriptor(raw, (uint16_t)sizeof(descriptor_bytes));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, descriptor_bytes, sizeof(descriptor_bytes), &layout) ==
        HIOS_I2C_HID_OK);
    assert(layout.field_count == 1u);
    assert(layout.fields[0].report_size == 12u);
    assert(layout.fields[0].report_count == 2u);
    assert(layout.fields[0].bit_offset == 0u);

    /* Two packed 12-bit values: X=0xABC, Y=0x123. */
    const uint8_t packet[] = {5u, 0u, 0xbcu, 0x3au, 0x12u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &view) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[0], &view, 0u, &value) == HIOS_I2C_HID_OK);
    assert(value == 0xabcu);
    assert(hios_i2c_hid_extract_field_value(
        &layout.fields[0], &view, 1u, &value) == HIOS_I2C_HID_OK);
    assert(value == 0x123u);
}

static void test_field_usage_bounds(void)
{
    hios_i2c_hid_report_field_t field;
    uint32_t page = 0u, usage = 0u;
    memset(&field, 0, sizeof(field));
    field.report_count = 2u;
    field.usage_page = 1u;
    field.usage_count = 2u;
    field.usages[0] = (1u << 16) | 0x30u;
    field.usages[1] = (1u << 16) | 0x31u;

    assert(hios_i2c_hid_field_usage(
        &field, 0u, &page, &usage) == HIOS_I2C_HID_OK);
    assert(page == 1u && usage == 0x30u);
    assert(hios_i2c_hid_field_usage(
        &field, 1u, &page, &usage) == HIOS_I2C_HID_OK);
    assert(page == 1u && usage == 0x31u);
    assert(hios_i2c_hid_field_usage(
        &field, 2u, &page, &usage) == HIOS_I2C_HID_BAD_ARGUMENT);
}

static void test_input_packet_framing(void)
{
    hios_i2c_hid_descriptor_t device = valid_device_descriptor(
        mouse_report_no_id, sizeof(mouse_report_no_id));
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t view;
    const uint8_t packet[] = {5u, 0u, 0x05u, 0x01u, 0x02u};

    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_no_id, sizeof(mouse_report_no_id), &layout) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &view) == HIOS_I2C_HID_OK);
    assert(view.state == HIOS_I2C_HID_PACKET_REPORT);
    assert(view.report_id == 0u);
    assert(view.report_length == 3u);
    assert(view.report_data == &packet[2]);
    assert(view.report_data[0] == 0x05u);

    const uint8_t reset_packet[] = {0u, 0u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, reset_packet, sizeof(reset_packet), &view) ==
        HIOS_I2C_HID_OK);
    assert(view.state == HIOS_I2C_HID_PACKET_RESET_COMPLETE);

    const uint8_t spurious_packet[] = {0xffu, 0xffu};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, spurious_packet, sizeof(spurious_packet), &view) ==
        HIOS_I2C_HID_OK);
    assert(view.state == HIOS_I2C_HID_PACKET_SPURIOUS_INTERRUPT);
}

static void test_input_packet_report_id_and_rejection(void)
{
    hios_i2c_hid_descriptor_t device = valid_device_descriptor(
        mouse_report_id, sizeof(mouse_report_id));
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t view;
    const uint8_t packet[] = {6u, 0u, 1u, 0x01u, 0x02u, 0x03u};

    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_id, sizeof(mouse_report_id), &layout) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &view) == HIOS_I2C_HID_OK);
    assert(view.report_id == 1u);
    assert(view.report_length == 4u);

    const uint8_t unknown_id[] = {6u, 0u, 2u, 0x01u, 0x02u, 0x03u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, unknown_id, sizeof(unknown_id), &view) ==
        HIOS_I2C_HID_BAD_PACKET);

    const uint8_t truncated[] = {6u, 0u, 1u, 0x01u, 0x02u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, truncated, sizeof(truncated), &view) ==
        HIOS_I2C_HID_BAD_PACKET);

    const uint8_t short_length[] = {1u, 0u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, short_length, sizeof(short_length), &view) ==
        HIOS_I2C_HID_BAD_PACKET);

    const uint8_t oversized[] = {17u, 0u};
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, oversized, sizeof(oversized), &view) ==
        HIOS_I2C_HID_BAD_PACKET);
}

static void test_malformed_report_descriptors(void)
{
    hios_i2c_hid_report_layout_t layout;
    uint8_t raw[HIOS_I2C_HID_DESCRIPTOR_BYTES];
    hios_i2c_hid_descriptor_t device;

    make_device_descriptor(raw, (uint16_t)(sizeof(mouse_report_no_id) - 1u));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_no_id, sizeof(mouse_report_no_id) - 1u,
        &layout) == HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR);

    make_device_descriptor(raw, (uint16_t)(sizeof(mouse_report_no_id) - 1u));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, mouse_report_no_id, sizeof(mouse_report_no_id) - 1u,
        &layout) == HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR);

    const uint8_t truncated_item[] = {0x05u};
    make_device_descriptor(raw, (uint16_t)sizeof(truncated_item));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, truncated_item, sizeof(truncated_item), &layout) ==
        HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR);

    const uint8_t zero_report_id[] = {
        0x85u, 0x00u, 0x75u, 0x08u, 0x95u, 0x01u, 0x81u, 0x02u
    };
    make_device_descriptor(raw, (uint16_t)sizeof(zero_report_id));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, zero_report_id, sizeof(zero_report_id), &layout) ==
        HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR);

    const uint8_t unbalanced_collection[] = {
        0xa1u, 0x01u, 0x75u, 0x08u, 0x95u, 0x01u, 0x81u, 0x02u
    };
    make_device_descriptor(raw, (uint16_t)sizeof(unbalanced_collection));
    assert(hios_i2c_hid_parse_descriptor(
        raw, sizeof(raw), &device) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, unbalanced_collection, sizeof(unbalanced_collection),
        &layout) == HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR);
}

static void test_report_descriptor_complexity_limits(void)
{
    hios_i2c_hid_report_layout_t layout;
    uint8_t raw[HIOS_I2C_HID_DESCRIPTOR_BYTES];
    hios_i2c_hid_descriptor_t device;
    uint8_t push_items[HIOS_I2C_HID_MAX_GLOBAL_STACK + 1u];
    memset(push_items, 0xa4, sizeof(push_items));
    make_device_descriptor(raw, (uint16_t)sizeof(push_items));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, push_items, sizeof(push_items), &layout) ==
        HIOS_I2C_HID_LIMIT_EXCEEDED);

    uint8_t deep_collections[(HIOS_I2C_HID_MAX_COLLECTION_DEPTH + 1u) * 2u];
    for (size_t i = 0u; i < sizeof(deep_collections); i += 2u) {
        deep_collections[i] = 0xa1u;
        deep_collections[i + 1u] = 0x01u;
    }
    make_device_descriptor(raw, (uint16_t)sizeof(deep_collections));
    assert(hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &device) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, deep_collections, sizeof(deep_collections), &layout) ==
        HIOS_I2C_HID_LIMIT_EXCEEDED);
}

int main(void)
{
    test_device_descriptor_validation();
    test_report_descriptor_without_report_id();
    test_report_descriptor_with_report_id();
    test_field_usage_bounds();
    test_field_value_extraction();
    test_cross_byte_12_bit_values();
    test_input_packet_framing();
    test_input_packet_report_id_and_rejection();
    test_malformed_report_descriptors();
    test_report_descriptor_complexity_limits();
    puts("HIOS HID-over-I2C tests: PASS");
    return 0;
}
