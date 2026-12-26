/* HIOS HID-over-I2C transport on bounded DesignWare PIO. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_hid_transport.h"

#include <string.h>

static hios_input_i2c_hid_status_t map_pio_status(
    hios_input_i2c_dw_status_t status)
{
    switch (status) {
    case HIOS_I2C_DW_OK:
        return HIOS_I2C_HID_OK;
    case HIOS_I2C_DW_BAD_ARGUMENT:
        return HIOS_I2C_HID_BAD_ARGUMENT;
    case HIOS_I2C_DW_TIMEOUT:
        return HIOS_I2C_HID_IO_TIMEOUT;
    case HIOS_I2C_DW_BUSY:
        return HIOS_I2C_HID_DEVICE_BUSY;
    case HIOS_I2C_DW_ADDRESS_NACK:
    case HIOS_I2C_DW_DATA_NACK:
        return HIOS_I2C_HID_DEVICE_NACK;
    default:
        return HIOS_I2C_HID_IO_ERROR;
    }
}

static int valid_transport(const hios_i2c_hid_transport_t *transport)
{
    return transport != NULL &&
           transport->controller != NULL &&
           transport->controller->configured != 0u &&
           transport->target_address > 0u &&
           transport->target_address < UINT16_C(0x0078) &&
           transport->hid_descriptor_register != 0u;
}

static hios_input_i2c_hid_status_t read_register(
    hios_i2c_hid_transport_t *transport,
    uint16_t register_address,
    uint8_t *buffer,
    size_t length)
{
    if (!valid_transport(transport) || buffer == NULL || length == 0u ||
        length > HIOS_I2C_DW_MAX_TRANSFER_BYTES)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    const uint8_t address_bytes[2] = {
        (uint8_t)(register_address & UINT16_C(0x00ff)),
        (uint8_t)(register_address >> 8)
    };
    return map_pio_status(hios_i2c_dw_pio_transfer(
        transport->controller, transport->target_address,
        address_bytes, sizeof(address_bytes), buffer, length));
}

static hios_input_i2c_hid_status_t send_command(
    hios_i2c_hid_transport_t *transport,
    uint8_t opcode,
    uint8_t report_type,
    uint8_t report_id)
{
    if (!valid_transport(transport) || transport->descriptor_valid == 0u ||
        transport->descriptor.command_register == 0u ||
        report_type > 3u || report_id > 0x0fu)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    const uint8_t command[4] = {
        (uint8_t)(transport->descriptor.command_register & UINT16_C(0x00ff)),
        (uint8_t)(transport->descriptor.command_register >> 8),
        (uint8_t)((report_type << 4) | report_id),
        opcode
    };
    return map_pio_status(hios_i2c_dw_pio_transfer(
        transport->controller, transport->target_address,
        command, sizeof(command), NULL, 0u));
}

hios_input_i2c_hid_status_t hios_i2c_hid_transport_init(
    hios_i2c_hid_transport_t *transport,
    hios_i2c_dw_pio_t *controller,
    uint16_t target_address,
    uint16_t hid_descriptor_register)
{
    if (transport == NULL || controller == NULL ||
        controller->configured == 0u || controller->read32 == NULL ||
        controller->write32 == NULL ||
        target_address == 0u || target_address >= UINT16_C(0x0078) ||
        hid_descriptor_register == 0u)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    memset(transport, 0, sizeof(*transport));
    transport->controller = controller;
    transport->target_address = target_address;
    transport->hid_descriptor_register = hid_descriptor_register;
    return HIOS_I2C_HID_OK;
}

hios_input_i2c_hid_status_t hios_i2c_hid_transport_read_descriptor(
    hios_i2c_hid_transport_t *transport)
{
    if (!valid_transport(transport))
        return HIOS_I2C_HID_BAD_ARGUMENT;

    uint8_t raw[HIOS_I2C_HID_DESCRIPTOR_BYTES];
    const hios_input_i2c_hid_status_t result = read_register(
        transport, transport->hid_descriptor_register,
        raw, sizeof(raw));
    if (result != HIOS_I2C_HID_OK) {
        transport->descriptor_valid = 0u;
        return result;
    }

    hios_i2c_hid_descriptor_t parsed;
    const hios_input_i2c_hid_status_t parsed_result =
        hios_i2c_hid_parse_descriptor(raw, sizeof(raw), &parsed);
    if (parsed_result != HIOS_I2C_HID_OK) {
        transport->descriptor_valid = 0u;
        return parsed_result;
    }

    transport->descriptor = parsed;
    transport->descriptor_valid = 1u;
    return HIOS_I2C_HID_OK;
}

hios_input_i2c_hid_status_t hios_i2c_hid_transport_read_report_descriptor(
    hios_i2c_hid_transport_t *transport,
    uint8_t *buffer,
    size_t buffer_capacity,
    size_t *length_out)
{
    if (!valid_transport(transport) || transport->descriptor_valid == 0u ||
        buffer == NULL || length_out == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    const size_t length = transport->descriptor.report_descriptor_length;
    if (length == 0u || length > HIOS_I2C_HID_MAX_REPORT_DESCRIPTOR_BYTES ||
        length > buffer_capacity || length > HIOS_I2C_DW_MAX_TRANSFER_BYTES)
        return HIOS_I2C_HID_LIMIT_EXCEEDED;

    const hios_input_i2c_hid_status_t result = read_register(
        transport, transport->descriptor.report_descriptor_register,
        buffer, length);
    if (result != HIOS_I2C_HID_OK)
        return result;

    *length_out = length;
    return HIOS_I2C_HID_OK;
}

hios_input_i2c_hid_status_t hios_i2c_hid_transport_read_input(
    hios_i2c_hid_transport_t *transport,
    const hios_i2c_hid_report_layout_t *layout,
    uint8_t *packet_buffer,
    size_t packet_capacity,
    hios_i2c_hid_packet_view_t *view_out)
{
    if (!valid_transport(transport) || transport->descriptor_valid == 0u ||
        layout == NULL || packet_buffer == NULL || view_out == NULL)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    const size_t length = transport->descriptor.max_input_length;
    if (length < 2u || length > packet_capacity ||
        length > HIOS_I2C_DW_MAX_TRANSFER_BYTES)
        return HIOS_I2C_HID_LIMIT_EXCEEDED;

    const hios_input_i2c_dw_status_t transfer_result =
        hios_i2c_dw_pio_transfer(
            transport->controller, transport->target_address,
            NULL, 0u, packet_buffer, length);
    const hios_input_i2c_hid_status_t result =
        map_pio_status(transfer_result);
    if (result != HIOS_I2C_HID_OK)
        return result;

    return hios_i2c_hid_parse_input_packet(
        &transport->descriptor, layout, packet_buffer,
        length, view_out);
}

hios_input_i2c_hid_status_t hios_i2c_hid_transport_set_power(
    hios_i2c_hid_transport_t *transport,
    hios_i2c_hid_power_state_t power_state)
{
    if (power_state != HIOS_I2C_HID_POWER_ON &&
        power_state != HIOS_I2C_HID_POWER_SLEEP)
        return HIOS_I2C_HID_BAD_ARGUMENT;

    /* HID-over-I2C: SET_POWER opcode 0x08, report type 0, state in low nibble. */
    return send_command(
        transport, UINT8_C(0x08), 0u, (uint8_t)power_state);
}

hios_input_i2c_hid_status_t hios_i2c_hid_transport_reset(
    hios_i2c_hid_transport_t *transport)
{
    hios_input_i2c_hid_status_t result =
        hios_i2c_hid_transport_set_power(
            transport, HIOS_I2C_HID_POWER_ON);
    if (result != HIOS_I2C_HID_OK)
        return result;

    /* RESET opcode 0x01. Completion is asynchronous and arrives as length 0. */
    return send_command(transport, UINT8_C(0x01), 0u, 0u);
}
