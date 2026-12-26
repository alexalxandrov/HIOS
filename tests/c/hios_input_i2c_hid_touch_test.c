/* HIOS generic HID multitouch mapper tests. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_hid_touch.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint8_t repeated_finger_report_descriptor[] = {
    0x05u, 0x0du,       /* Usage Page (Digitizers) */
    0x09u, 0x05u,       /* Usage (Touch Pad) */
    0xa1u, 0x01u,       /* Collection (Application) */

    0x09u, 0x22u,       /* Usage (Finger) */
    0xa1u, 0x00u,       /* Collection (Physical) */
    0x09u, 0x51u,       /* Usage (Contact Identifier) */
    0x15u, 0x00u,       /* Logical Minimum (0) */
    0x25u, 0x0fu,       /* Logical Maximum (15) */
    0x75u, 0x08u,       /* Report Size (8) */
    0x95u, 0x01u,       /* Report Count (1) */
    0x81u, 0x02u,       /* Input (Data, Variable, Absolute) */
    0x09u, 0x42u,       /* Usage (Tip Switch) */
    0x25u, 0x01u,
    0x75u, 0x01u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0x75u, 0x07u,       /* Constant pad to byte boundary */
    0x95u, 0x01u,
    0x81u, 0x03u,
    0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
    0x09u, 0x30u,       /* Usage (X) */
    0x15u, 0x00u,
    0x26u, 0xffu, 0x0fu, /* Logical Maximum (4095) */
    0x75u, 0x10u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0x09u, 0x31u,       /* Usage (Y) */
    0x15u, 0x00u,
    0x26u, 0xffu, 0x0fu,
    0x75u, 0x10u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0xc0u,              /* End Finger 1 */

    0x05u, 0x0du,
    0x09u, 0x22u,       /* Usage (Finger), second collection instance */
    0xa1u, 0x00u,
    0x09u, 0x51u,       /* Contact Identifier */
    0x15u, 0x00u,
    0x25u, 0x0fu,
    0x75u, 0x08u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0x09u, 0x42u,       /* Tip Switch */
    0x25u, 0x01u,
    0x75u, 0x01u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0x75u, 0x07u,
    0x95u, 0x01u,
    0x81u, 0x03u,
    0x05u, 0x01u,
    0x09u, 0x30u,       /* X */
    0x15u, 0x00u,
    0x26u, 0xffu, 0x0fu,
    0x75u, 0x10u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0x09u, 0x31u,       /* Y */
    0x15u, 0x00u,
    0x26u, 0xffu, 0x0fu,
    0x75u, 0x10u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0xc0u,              /* End Finger 2 */

    0x05u, 0x0du,
    0x09u, 0x54u,       /* Usage (Contact Count) */
    0x15u, 0x00u,
    0x25u, 0x02u,
    0x75u, 0x08u,
    0x95u, 0x01u,
    0x81u, 0x02u,
    0xc0u               /* End Touch Pad */
};

static void put_le16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value & 0xffu);
    bytes[1] = (uint8_t)(value >> 8);
}

static void build_device_descriptor(uint8_t bytes[30])
{
    memset(bytes, 0, 30u);
    put_le16(&bytes[0], 30u);
    put_le16(&bytes[2], 0x0100u);
    put_le16(&bytes[4], (uint16_t)sizeof(repeated_finger_report_descriptor));
    put_le16(&bytes[6], 0x0020u);
    put_le16(&bytes[8], 0x0030u);
    put_le16(&bytes[10], 15u);
    put_le16(&bytes[16], 0x0040u);
    put_le16(&bytes[18], 0x0042u);
    put_le16(&bytes[20], 0x06cbu);
    put_le16(&bytes[22], 0xcd74u);
    put_le16(&bytes[24], 1u);
}

static void build_packet(
    uint8_t packet[15],
    uint8_t first_id, uint8_t first_tip, uint16_t first_x, uint16_t first_y,
    uint8_t second_id, uint8_t second_tip, uint16_t second_x, uint16_t second_y,
    uint8_t contact_count)
{
    memset(packet, 0, 15u);
    put_le16(&packet[0], 15u);
    packet[2] = first_id;
    packet[3] = first_tip;
    put_le16(&packet[4], first_x);
    put_le16(&packet[6], first_y);
    packet[8] = second_id;
    packet[9] = second_tip;
    put_le16(&packet[10], second_x);
    put_le16(&packet[12], second_y);
    packet[14] = contact_count;
}

static void test_repeated_finger_collections_and_contact_lifecycle(void)
{
    uint8_t raw_descriptor[30];
    hios_i2c_hid_descriptor_t device;
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t packet_view;
    hios_i2c_hid_touch_mapper_t mapper;
    hios_input_event_t events[HIOS_I2C_HID_TOUCH_EVENT_CAPACITY];
    size_t event_count = 0u;

    build_device_descriptor(raw_descriptor);
    assert(hios_i2c_hid_parse_descriptor(
        raw_descriptor, sizeof(raw_descriptor), &device) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, repeated_finger_report_descriptor,
        sizeof(repeated_finger_report_descriptor), &layout) ==
        HIOS_I2C_HID_OK);

    uint32_t finger_instances[2] = {0u, 0u};
    size_t finger_count = 0u;
    for (uint32_t i = 0u; i < layout.field_count; ++i) {
        const hios_i2c_hid_report_field_t *field = &layout.fields[i];
        uint32_t page = 0u, usage = 0u;
        assert(hios_i2c_hid_field_usage(
            field, 0u, &page, &usage) == HIOS_I2C_HID_OK);
        if (page == 0x0du && usage == 0x51u) {
            assert(field->contact_collection_instance != 0u);
            if (finger_count < 2u)
                finger_instances[finger_count++] =
                    field->contact_collection_instance;
        }
    }
    assert(finger_count == 2u);
    assert(finger_instances[0] != finger_instances[1]);

    assert(hios_i2c_hid_touch_mapper_init(&mapper, 100u, 50u) ==
           HIOS_I2C_HID_OK);

    uint8_t packet[15];
    build_packet(packet, 3u, 1u, 2048u, 1024u,
                 7u, 1u, 4095u, 0u, 2u);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &packet_view) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_decode_touch_frame(
        &mapper, &layout, &packet_view, 9u, 100u,
        events, HIOS_I2C_HID_TOUCH_EVENT_CAPACITY,
        &event_count) == HIOS_I2C_HID_OK);
    assert(event_count == 2u);
    assert(events[0].type == HIOS_INPUT_EVENT_TOUCH);
    assert(events[0].data.touch.phase == HIOS_INPUT_TOUCH_DOWN);
    assert(events[0].data.touch.contact_id == 3u);
    assert(events[1].data.touch.phase == HIOS_INPUT_TOUCH_DOWN);
    assert(events[1].data.touch.contact_id == 7u);
    assert(events[1].data.touch.x_16_16 == (99 * 65536));
    assert(events[1].data.touch.y_16_16 == 0);
    assert(mapper.slots[0].active != 0u && mapper.slots[1].active != 0u);

    /* A one-contact frame moves ID 3 and implicitly releases missing ID 7. */
    build_packet(packet, 3u, 1u, 3072u, 2048u,
                 7u, 0u, 4095u, 0u, 1u);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &packet_view) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_decode_touch_frame(
        &mapper, &layout, &packet_view, 9u, 200u,
        events, HIOS_I2C_HID_TOUCH_EVENT_CAPACITY,
        &event_count) == HIOS_I2C_HID_OK);
    assert(event_count == 2u);
    assert(events[0].data.touch.phase == HIOS_INPUT_TOUCH_MOVE);
    assert(events[0].data.touch.contact_id == 3u);
    assert(events[1].data.touch.phase == HIOS_INPUT_TOUCH_UP);
    assert(events[1].data.touch.contact_id == 7u);

    /* An empty frame releases the remaining contact deterministically. */
    build_packet(packet, 3u, 0u, 3072u, 2048u,
                 7u, 0u, 4095u, 0u, 0u);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &packet_view) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_decode_touch_frame(
        &mapper, &layout, &packet_view, 9u, 300u,
        events, HIOS_I2C_HID_TOUCH_EVENT_CAPACITY,
        &event_count) == HIOS_I2C_HID_OK);
    assert(event_count == 1u);
    assert(events[0].data.touch.phase == HIOS_INPUT_TOUCH_UP);
    assert(events[0].data.touch.contact_id == 3u);
    assert(mapper.slots[0].active == 0u);
    assert(mapper.slots[1].active == 0u);
}

static void test_bad_frame_does_not_mutate_mapper(void)
{
    uint8_t raw_descriptor[30];
    hios_i2c_hid_descriptor_t device;
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t packet_view;
    hios_i2c_hid_touch_mapper_t mapper;
    hios_input_event_t events[HIOS_I2C_HID_TOUCH_EVENT_CAPACITY];
    size_t event_count = 77u;

    build_device_descriptor(raw_descriptor);
    assert(hios_i2c_hid_parse_descriptor(
        raw_descriptor, sizeof(raw_descriptor), &device) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &device, repeated_finger_report_descriptor,
        sizeof(repeated_finger_report_descriptor), &layout) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_touch_mapper_init(&mapper, 100u, 50u) ==
           HIOS_I2C_HID_OK);

    uint8_t packet[15];
    build_packet(packet, 3u, 1u, 1000u, 1000u,
                 3u, 1u, 2000u, 2000u, 2u);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &packet_view) ==
        HIOS_I2C_HID_OK);

    assert(hios_i2c_hid_decode_touch_frame(
        &mapper, &layout, &packet_view, 9u, 100u,
        events, HIOS_I2C_HID_TOUCH_EVENT_CAPACITY,
        &event_count) == HIOS_I2C_HID_BAD_PACKET);
    assert(event_count == 77u);
    for (size_t i = 0u; i < HIOS_I2C_HID_MAX_TOUCH_CONTACTS; ++i)
        assert(mapper.slots[i].active == 0u);

    build_packet(packet, 3u, 1u, 1000u, 1000u,
                 7u, 1u, 2000u, 2000u, 2u);
    assert(hios_i2c_hid_parse_input_packet(
        &device, &layout, packet, sizeof(packet), &packet_view) ==
        HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_decode_touch_frame(
        &mapper, &layout, &packet_view, 9u, 100u,
        events, 1u, &event_count) == HIOS_I2C_HID_LIMIT_EXCEEDED);
    for (size_t i = 0u; i < HIOS_I2C_HID_MAX_TOUCH_CONTACTS; ++i)
        assert(mapper.slots[i].active == 0u);
}

static void test_mapper_configuration_bounds(void)
{
    hios_i2c_hid_touch_mapper_t mapper;
    assert(hios_i2c_hid_touch_mapper_init(&mapper, 0u, 50u) ==
           HIOS_I2C_HID_BAD_ARGUMENT);
    assert(hios_i2c_hid_touch_mapper_init(&mapper, 100u, 0u) ==
           HIOS_I2C_HID_BAD_ARGUMENT);
    assert(hios_i2c_hid_touch_mapper_init(&mapper, 32769u, 50u) ==
           HIOS_I2C_HID_BAD_ARGUMENT);
    assert(hios_i2c_hid_touch_mapper_init(&mapper, 100u, 50u) ==
           HIOS_I2C_HID_OK);
}

int main(void)
{
    test_repeated_finger_collections_and_contact_lifecycle();
    test_bad_frame_does_not_mutate_mapper();
    test_mapper_configuration_bounds();
    puts("HIOS HID multitouch mapper tests: PASS");
    return 0;
}
