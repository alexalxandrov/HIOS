/* HIOS HID-over-I2C transport host tests. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_hid_transport.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define MODEL_MAX_COMMANDS 128u
#define MODEL_MAX_READS 128u

static const uint8_t report_descriptor[] = {
    0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
    0x09u, 0x02u,       /* Usage (Mouse) */
    0xa1u, 0x01u,       /* Collection (Application) */
    0x09u, 0x01u,       /* Usage (Pointer) */
    0xa1u, 0x00u,       /* Collection (Physical) */
    0x09u, 0x30u,       /* Usage (X) */
    0x09u, 0x31u,       /* Usage (Y) */
    0x15u, 0x81u,       /* Logical Minimum (-127) */
    0x25u, 0x7fu,       /* Logical Maximum (127) */
    0x75u, 0x08u,       /* Report Size (8) */
    0x95u, 0x02u,       /* Report Count (2) */
    0x81u, 0x06u,       /* Input (Data, Variable, Relative) */
    0xc0u,
    0xc0u
};

typedef struct {
    uint32_t raw_interrupts;
    uint32_t abort_source;
    uint32_t enabled;
    uint32_t target;
    uint32_t commands[MODEL_MAX_COMMANDS];
    size_t command_count;
    uint8_t read_script[MODEL_MAX_READS];
    size_t read_script_length;
    size_t read_requested;
    size_t read_consumed;
    int active;
} hid_i2c_model_t;

static void put_le16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value & 0xffu);
    bytes[1] = (uint8_t)(value >> 8);
}

static int model_read32(void *context, uint32_t offset, uint32_t *value_out)
{
    hid_i2c_model_t *model = (hid_i2c_model_t *)context;
    if (model == NULL || value_out == NULL) return -1;
    switch (offset) {
    case HIOS_I2C_DW_REG_RAW_INTR_STAT:
        *value_out = model->raw_interrupts;
        return 0;
    case HIOS_I2C_DW_REG_TX_ABRT_SOURCE:
        *value_out = model->abort_source;
        return 0;
    case HIOS_I2C_DW_REG_CLR_INTR:
        *value_out = model->raw_interrupts;
        model->raw_interrupts = 0u;
        return 0;
    case HIOS_I2C_DW_REG_CLR_TX_ABRT:
        *value_out = model->abort_source;
        model->raw_interrupts &= ~HIOS_I2C_DW_RAW_TX_ABRT;
        model->abort_source = 0u;
        return 0;
    case HIOS_I2C_DW_REG_CLR_STOP_DET:
        *value_out = 1u;
        model->raw_interrupts &= ~HIOS_I2C_DW_RAW_STOP_DET;
        return 0;
    case HIOS_I2C_DW_REG_ENABLE_STATUS:
        *value_out = model->enabled;
        return 0;
    case HIOS_I2C_DW_REG_STATUS: {
        uint32_t status = HIOS_I2C_DW_STATUS_TFNF |
                          HIOS_I2C_DW_STATUS_TFE;
        if (model->read_consumed < model->read_requested)
            status |= HIOS_I2C_DW_STATUS_RFNE;
        if (model->active)
            status |= HIOS_I2C_DW_STATUS_ACTIVITY |
                      HIOS_I2C_DW_STATUS_MASTER_ACTIVITY;
        *value_out = status;
        return 0;
    }
    case HIOS_I2C_DW_REG_DATA_CMD:
        if (model->read_consumed >= model->read_requested ||
            model->read_consumed >= model->read_script_length)
            return -1;
        *value_out = model->read_script[model->read_consumed++];
        return 0;
    default:
        *value_out = 0u;
        return 0;
    }
}

static int model_write32(void *context, uint32_t offset, uint32_t value)
{
    hid_i2c_model_t *model = (hid_i2c_model_t *)context;
    if (model == NULL) return -1;
    switch (offset) {
    case HIOS_I2C_DW_REG_ENABLE:
        model->enabled = value & 1u;
        return 0;
    case HIOS_I2C_DW_REG_TAR:
        model->target = value;
        return 0;
    case HIOS_I2C_DW_REG_DATA_CMD:
        if (model->command_count >= MODEL_MAX_COMMANDS) return -1;
        model->commands[model->command_count++] = value;
        if ((value & HIOS_I2C_DW_CMD_READ) != 0u)
            ++model->read_requested;
        model->active = (value & HIOS_I2C_DW_CMD_STOP) == 0u;
        if ((value & HIOS_I2C_DW_CMD_STOP) != 0u)
            model->raw_interrupts |= HIOS_I2C_DW_RAW_STOP_DET;
        return 0;
    default:
        return 0;
    }
}

static void init_pio(hios_i2c_dw_pio_t *pio, hid_i2c_model_t *model)
{
    memset(pio, 0, sizeof(*pio));
    pio->context = model;
    pio->read32 = model_read32;
    pio->write32 = model_write32;
    pio->poll_budget = HIOS_I2C_DW_DEFAULT_POLL_BUDGET;
    pio->tx_fifo_depth = 8u;
    pio->rx_fifo_depth = 8u;
    pio->configured = 1u;
}

static void reset_transfer_model(
    hid_i2c_model_t *model,
    const uint8_t *read_data,
    size_t read_length)
{
    model->raw_interrupts = 0u;
    model->abort_source = 0u;
    model->command_count = 0u;
    model->read_requested = 0u;
    model->read_consumed = 0u;
    model->read_script_length = read_length;
    model->active = 0;
    if (read_length != 0u)
        memcpy(model->read_script, read_data, read_length);
}

static void build_device_descriptor(uint8_t bytes[30])
{
    memset(bytes, 0, 30u);
    put_le16(&bytes[0], 30u);
    put_le16(&bytes[2], 0x0100u);
    put_le16(&bytes[4], (uint16_t)sizeof(report_descriptor));
    put_le16(&bytes[6], 0x0030u);
    put_le16(&bytes[8], 0x0040u);
    put_le16(&bytes[10], 16u);
    put_le16(&bytes[12], 0u);
    put_le16(&bytes[14], 0u);
    put_le16(&bytes[16], 0x0050u);
    put_le16(&bytes[18], 0x0052u);
    put_le16(&bytes[20], 0x06cbu);
    put_le16(&bytes[22], 0xcd74u);
    put_le16(&bytes[24], 1u);
}

static void test_transport_init_and_descriptor_read(void)
{
    hid_i2c_model_t model;
    hios_i2c_dw_pio_t pio;
    hios_i2c_hid_transport_t transport;
    uint8_t raw_descriptor[30];
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_pio(&pio, &model);
    build_device_descriptor(raw_descriptor);
    reset_transfer_model(&model, raw_descriptor, sizeof(raw_descriptor));

    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x2cu, 0x0020u) == HIOS_I2C_HID_OK);
    assert(transport.descriptor_valid == 0u);
    assert(model.command_count == 0u); /* init performs no device I/O */

    assert(hios_i2c_hid_transport_read_descriptor(&transport) ==
           HIOS_I2C_HID_OK);
    assert(transport.descriptor_valid == 1u);
    assert(transport.descriptor.vendor_id == 0x06cbu);
    assert(transport.descriptor.product_id == 0xcd74u);
    assert(model.target == 0x2cu);
    assert(model.command_count == 32u);
    assert(model.commands[0] == 0x20u);
    assert(model.commands[1] == 0x00u);
    assert(model.commands[2] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_RESTART));
    assert(model.commands[31] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_STOP));
}

static void test_report_descriptor_read(void)
{
    hid_i2c_model_t model;
    hios_i2c_dw_pio_t pio;
    hios_i2c_hid_transport_t transport;
    uint8_t raw_descriptor[30];
    uint8_t report_buffer[128];
    size_t report_length = 0u;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_pio(&pio, &model);
    build_device_descriptor(raw_descriptor);
    reset_transfer_model(&model, raw_descriptor, sizeof(raw_descriptor));
    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x2cu, 0x0020u) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_transport_read_descriptor(&transport) ==
           HIOS_I2C_HID_OK);

    reset_transfer_model(&model, report_descriptor, sizeof(report_descriptor));
    assert(hios_i2c_hid_transport_read_report_descriptor(
        &transport, report_buffer, sizeof(report_buffer),
        &report_length) == HIOS_I2C_HID_OK);
    assert(report_length == sizeof(report_descriptor));
    assert(memcmp(report_buffer, report_descriptor, report_length) == 0);
    assert(model.commands[0] == 0x30u);
    assert(model.commands[1] == 0x00u);
    assert(model.commands[2] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_RESTART));
    assert(model.commands[model.command_count - 1u] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_STOP));
}

static void test_input_report_read(void)
{
    hid_i2c_model_t model;
    hios_i2c_dw_pio_t pio;
    hios_i2c_hid_transport_t transport;
    uint8_t raw_descriptor[30];
    hios_i2c_hid_report_layout_t layout;
    hios_i2c_hid_packet_view_t view;
    uint8_t packet[16] = {4u, 0u, 0xfeu, 0x7fu};
    uint8_t received[16];

    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_pio(&pio, &model);
    build_device_descriptor(raw_descriptor);
    reset_transfer_model(&model, raw_descriptor, sizeof(raw_descriptor));
    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x2cu, 0x0020u) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_transport_read_descriptor(&transport) ==
           HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_parse_report_descriptor(
        &transport.descriptor, report_descriptor,
        sizeof(report_descriptor), &layout) == HIOS_I2C_HID_OK);

    reset_transfer_model(&model, packet, sizeof(packet));
    assert(hios_i2c_hid_transport_read_input(
        &transport, &layout, received, sizeof(received), &view) ==
        HIOS_I2C_HID_OK);
    assert(view.state == HIOS_I2C_HID_PACKET_REPORT);
    assert(view.report_length == 2u);
    assert(view.report_data[0] == 0xfeu);
    assert(model.command_count == 16u);
    assert(model.commands[0] == HIOS_I2C_DW_CMD_READ);
    assert(model.commands[15] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_STOP));
}

static void test_power_and_reset_command_framing(void)
{
    hid_i2c_model_t model;
    hios_i2c_dw_pio_t pio;
    hios_i2c_hid_transport_t transport;
    uint8_t raw_descriptor[30];
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_pio(&pio, &model);
    build_device_descriptor(raw_descriptor);
    reset_transfer_model(&model, raw_descriptor, sizeof(raw_descriptor));
    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x2cu, 0x0020u) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_transport_read_descriptor(&transport) ==
           HIOS_I2C_HID_OK);

    reset_transfer_model(&model, NULL, 0u);
    assert(hios_i2c_hid_transport_set_power(
        &transport, HIOS_I2C_HID_POWER_ON) == HIOS_I2C_HID_OK);
    assert(model.command_count == 4u);
    /* SET_POWER(ON): command register 0x0050, command bytes 00 08. */
    assert(model.commands[0] == 0x50u);
    assert(model.commands[1] == 0x00u);
    assert(model.commands[2] == 0x00u);
    assert(model.commands[3] == (0x08u | HIOS_I2C_DW_CMD_STOP));

    /* RESET is a separate I2C write, allowing a device-specific wake delay. */
    reset_transfer_model(&model, NULL, 0u);
    assert(hios_i2c_hid_transport_reset(&transport) == HIOS_I2C_HID_OK);
    assert(model.command_count == 4u);
    assert(model.commands[0] == 0x50u);
    assert(model.commands[1] == 0x00u);
    assert(model.commands[2] == 0x00u);
    assert(model.commands[3] == (0x01u | HIOS_I2C_DW_CMD_STOP));
}


static void test_transport_rejects_invalid_setup(void)
{
    hios_i2c_hid_transport_t transport;
    hios_i2c_dw_pio_t pio;
    hid_i2c_model_t model;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_pio(&pio, &model);

    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0u, 0x0020u) == HIOS_I2C_HID_BAD_ARGUMENT);
    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x78u, 0x0020u) == HIOS_I2C_HID_BAD_ARGUMENT);
    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x2cu, 0u) == HIOS_I2C_HID_BAD_ARGUMENT);
    assert(hios_i2c_hid_transport_init(
        &transport, &pio, 0x2cu, 0x0020u) == HIOS_I2C_HID_OK);
    assert(hios_i2c_hid_transport_set_power(
        &transport, HIOS_I2C_HID_POWER_ON) == HIOS_I2C_HID_BAD_ARGUMENT);
}

int main(void)
{
    test_transport_init_and_descriptor_read();
    test_report_descriptor_read();
    test_input_report_read();
    test_power_and_reset_command_framing();
    test_transport_rejects_invalid_setup();
    puts("HIOS HID-over-I2C transport tests: PASS");
    return 0;
}
