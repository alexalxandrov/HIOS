/* HIOS bounded HID-over-I2C descriptor and packet parser. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_I2C_HID_H
#define HIOS_INPUT_I2C_HID_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_I2C_HID_DESCRIPTOR_BYTES 30u
#define HIOS_I2C_HID_MAX_REPORT_DESCRIPTOR_BYTES 4096u
#define HIOS_I2C_HID_MAX_REPORT_BYTES 4096u
#define HIOS_I2C_HID_MAX_GLOBAL_STACK 8u
#define HIOS_I2C_HID_MAX_COLLECTION_DEPTH 16u
#define HIOS_I2C_HID_REPORT_ID_COUNT 256u
#define HIOS_I2C_HID_MAX_FIELDS 128u
#define HIOS_I2C_HID_MAX_USAGES_PER_FIELD 16u

typedef enum {
    HIOS_I2C_HID_OK = 0,
    HIOS_I2C_HID_BAD_ARGUMENT = -1,
    HIOS_I2C_HID_BAD_DESCRIPTOR = -2,
    HIOS_I2C_HID_BAD_REPORT_DESCRIPTOR = -3,
    HIOS_I2C_HID_BAD_PACKET = -4,
    HIOS_I2C_HID_LIMIT_EXCEEDED = -5,
    HIOS_I2C_HID_IO_ERROR = -6,
    HIOS_I2C_HID_IO_TIMEOUT = -7,
    HIOS_I2C_HID_DEVICE_BUSY = -8,
    HIOS_I2C_HID_DEVICE_NACK = -9
} hios_input_i2c_hid_status_t;

typedef struct {
    uint16_t descriptor_length;
    uint16_t bcd_version;
    uint16_t report_descriptor_length;
    uint16_t report_descriptor_register;
    uint16_t input_register;
    uint16_t max_input_length;
    uint16_t output_register;
    uint16_t max_output_length;
    uint16_t command_register;
    uint16_t data_register;
    uint16_t vendor_id;
    uint16_t product_id;
    uint16_t version_id;
    uint16_t reserved0;
    uint16_t reserved1;
} hios_i2c_hid_descriptor_t;

typedef struct {
    uint32_t usage_page;
    uint32_t usages[HIOS_I2C_HID_MAX_USAGES_PER_FIELD];
    uint32_t usage_minimum;
    uint32_t usage_maximum;
    int64_t logical_minimum;
    int64_t logical_maximum;
    uint32_t bit_offset;
    uint32_t report_size;
    uint32_t report_count;
    uint32_t collection_usage;
    uint32_t collection_usage_page;
    uint32_t contact_collection_instance;
    uint16_t flags;
    uint8_t report_id;
    uint8_t usage_count;
    uint8_t collection_type;
    uint8_t has_usage_range;
} hios_i2c_hid_report_field_t;

typedef struct {
    /* Wire report length, including a Report ID byte when IDs are used. */
    uint16_t input_report_bytes[HIOS_I2C_HID_REPORT_ID_COUNT];
    hios_i2c_hid_report_field_t fields[HIOS_I2C_HID_MAX_FIELDS];
    uint16_t max_input_report_bytes;
    uint16_t input_report_count;
    uint16_t field_count;
    uint8_t has_report_ids;
    uint8_t reserved;
} hios_i2c_hid_report_layout_t;

/* Resolve a variable field element to its HID Usage Page and Usage. */
hios_input_i2c_hid_status_t hios_i2c_hid_field_usage(
    const hios_i2c_hid_report_field_t *field,
    uint32_t element_index,
    uint32_t *usage_page_out,
    uint32_t *usage_out);


typedef enum {
    HIOS_I2C_HID_PACKET_REPORT = 0,
    HIOS_I2C_HID_PACKET_RESET_COMPLETE = 1,
    HIOS_I2C_HID_PACKET_SPURIOUS_INTERRUPT = 2
} hios_i2c_hid_packet_state_t;

typedef struct {
    const uint8_t *report_data;
    size_t report_length;
    uint8_t report_id;
    uint8_t state;
} hios_i2c_hid_packet_view_t;

/* Extract one little-endian, bit-packed scalar from a validated input report. */
hios_input_i2c_hid_status_t hios_i2c_hid_extract_field_value(
    const hios_i2c_hid_report_field_t *field,
    const hios_i2c_hid_packet_view_t *packet,
    uint32_t element_index,
    int64_t *value_out);

/* Parse and validate the fixed 30-byte HID-over-I2C device descriptor. */
hios_input_i2c_hid_status_t hios_i2c_hid_parse_descriptor(
    const uint8_t *bytes,
    size_t bytes_length,
    hios_i2c_hid_descriptor_t *descriptor_out);

/*
 * Validate the HID report descriptor's bounded item structure and calculate
 * the input report wire lengths for each Report ID. This is structural and
 * length validation only; it does not yet translate HID usages into events.
 */
hios_input_i2c_hid_status_t hios_i2c_hid_parse_report_descriptor(
    const hios_i2c_hid_descriptor_t *device_descriptor,
    const uint8_t *bytes,
    size_t bytes_length,
    hios_i2c_hid_report_layout_t *layout_out);

/*
 * Validate a length-prefixed I2C-HID input packet. The returned report_data
 * points into the caller's packet buffer and remains valid only while that
 * buffer remains valid.
 */
hios_input_i2c_hid_status_t hios_i2c_hid_parse_input_packet(
    const hios_i2c_hid_descriptor_t *device_descriptor,
    const hios_i2c_hid_report_layout_t *layout,
    const uint8_t *packet,
    size_t packet_bytes_available,
    hios_i2c_hid_packet_view_t *view_out);

#ifdef __cplusplus
}
#endif
#endif
