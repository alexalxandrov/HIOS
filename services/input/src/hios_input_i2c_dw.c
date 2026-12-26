/* HIOS bounded DesignWare I2C PIO master. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_dw.h"

static hios_input_i2c_dw_status_t read_register(
    hios_i2c_dw_pio_t *controller,
    uint32_t offset,
    uint32_t *value_out,
    uint32_t *budget)
{
    if (budget == NULL || *budget == 0u)
        return HIOS_I2C_DW_TIMEOUT;
    --(*budget);
    if (controller->read32(controller->context, offset, value_out) != 0)
        return HIOS_I2C_DW_IO_ERROR;
    return HIOS_I2C_DW_OK;
}

static hios_input_i2c_dw_status_t write_register(
    hios_i2c_dw_pio_t *controller,
    uint32_t offset,
    uint32_t value)
{
    if (controller->write32(controller->context, offset, value) != 0)
        return HIOS_I2C_DW_IO_ERROR;
    return HIOS_I2C_DW_OK;
}

static hios_input_i2c_dw_status_t check_abort(
    hios_i2c_dw_pio_t *controller,
    uint32_t *budget)
{
    uint32_t interrupt_status = 0u;
    hios_input_i2c_dw_status_t result = read_register(
        controller, HIOS_I2C_DW_REG_RAW_INTR_STAT,
        &interrupt_status, budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    if ((interrupt_status & HIOS_I2C_DW_RAW_TX_ABRT) == 0u)
        return HIOS_I2C_DW_OK;

    uint32_t abort_source = 0u;
    result = read_register(
        controller, HIOS_I2C_DW_REG_TX_ABRT_SOURCE,
        &abort_source, budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    /* Reading CLR_TX_ABRT acknowledges the sticky abort condition. */
    uint32_t ignored = 0u;
    result = read_register(
        controller, HIOS_I2C_DW_REG_CLR_TX_ABRT, &ignored, budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    if ((abort_source & HIOS_I2C_DW_ABORT_7BIT_ADDR_NOACK) != 0u)
        return HIOS_I2C_DW_ADDRESS_NACK;
    if ((abort_source & HIOS_I2C_DW_ABORT_TXDATA_NOACK) != 0u)
        return HIOS_I2C_DW_DATA_NACK;
    if ((abort_source & HIOS_I2C_DW_ABORT_ARBITRATION_LOST) != 0u)
        return HIOS_I2C_DW_ARBITRATION_LOST;
    return HIOS_I2C_DW_CONTROLLER_ABORT;
}

static hios_input_i2c_dw_status_t wait_enable_state(
    hios_i2c_dw_pio_t *controller,
    int enabled,
    uint32_t *budget)
{
    while (*budget != 0u) {
        uint32_t status = 0u;
        hios_input_i2c_dw_status_t result = read_register(
            controller, HIOS_I2C_DW_REG_ENABLE_STATUS,
            &status, budget);
        if (result != HIOS_I2C_DW_OK)
            return result;
        result = check_abort(controller, budget);
        if (result != HIOS_I2C_DW_OK)
            return result;
        if (((status & 1u) != 0u) == (enabled != 0))
            return HIOS_I2C_DW_OK;
    }
    return HIOS_I2C_DW_TIMEOUT;
}

static hios_input_i2c_dw_status_t wait_status(
    hios_i2c_dw_pio_t *controller,
    uint32_t required_set,
    uint32_t required_clear,
    uint32_t *budget)
{
    while (*budget != 0u) {
        hios_input_i2c_dw_status_t result = check_abort(controller, budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        uint32_t status = 0u;
        result = read_register(
            controller, HIOS_I2C_DW_REG_STATUS, &status, budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        if ((status & required_set) == required_set &&
            (status & required_clear) == 0u)
            return HIOS_I2C_DW_OK;
    }
    return HIOS_I2C_DW_TIMEOUT;
}

static hios_input_i2c_dw_status_t wait_stop(
    hios_i2c_dw_pio_t *controller,
    uint32_t *budget)
{
    while (*budget != 0u) {
        hios_input_i2c_dw_status_t result = check_abort(controller, budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        uint32_t raw = 0u;
        result = read_register(
            controller, HIOS_I2C_DW_REG_RAW_INTR_STAT, &raw, budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        if ((raw & HIOS_I2C_DW_RAW_STOP_DET) != 0u) {
            uint32_t ignored = 0u;
            return read_register(
                controller, HIOS_I2C_DW_REG_CLR_STOP_DET,
                &ignored, budget);
        }
    }
    return HIOS_I2C_DW_TIMEOUT;
}

hios_input_i2c_dw_status_t hios_i2c_dw_pio_transfer(
    hios_i2c_dw_pio_t *controller,
    uint16_t target_address,
    const uint8_t *tx_data,
    size_t tx_length,
    uint8_t *rx_data,
    size_t rx_length)
{
    if (controller == NULL || controller->read32 == NULL ||
        controller->write32 == NULL || controller->configured == 0u ||
        controller->poll_budget == 0u ||
        controller->tx_fifo_depth == 0u ||
        controller->rx_fifo_depth == 0u ||
        (target_address == 0u || target_address >= UINT16_C(0x0078)) ||
        tx_length > HIOS_I2C_DW_MAX_TRANSFER_BYTES ||
        rx_length > HIOS_I2C_DW_MAX_TRANSFER_BYTES ||
        (tx_length == 0u && rx_length == 0u) ||
        (tx_length != 0u && tx_data == NULL) ||
        (rx_length != 0u && rx_data == NULL))
        return HIOS_I2C_DW_BAD_ARGUMENT;

    uint32_t budget = controller->poll_budget;
    uint32_t status = 0u;
    hios_input_i2c_dw_status_t result = read_register(
        controller, HIOS_I2C_DW_REG_STATUS, &status, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;
    if ((status & (HIOS_I2C_DW_STATUS_ACTIVITY |
                   HIOS_I2C_DW_STATUS_MASTER_ACTIVITY)) != 0u)
        return HIOS_I2C_DW_BUSY;

    /* PIO polling is the only completion path in this implementation. */
    result = write_register(
        controller, HIOS_I2C_DW_REG_INTR_MASK, 0u);
    if (result != HIOS_I2C_DW_OK)
        return result;

    uint32_t ignored = 0u;
    result = read_register(
        controller, HIOS_I2C_DW_REG_CLR_INTR, &ignored, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    /* TAR can only be updated while the DesignWare master is disabled. */
    result = write_register(controller, HIOS_I2C_DW_REG_ENABLE, 0u);
    if (result != HIOS_I2C_DW_OK)
        return result;
    result = wait_enable_state(controller, 0, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    result = write_register(
        controller, HIOS_I2C_DW_REG_TAR, (uint32_t)target_address);
    if (result != HIOS_I2C_DW_OK)
        return result;

    result = write_register(controller, HIOS_I2C_DW_REG_ENABLE, 1u);
    if (result != HIOS_I2C_DW_OK)
        return result;
    result = wait_enable_state(controller, 1, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    for (size_t i = 0u; i < tx_length; ++i) {
        result = wait_status(
            controller, HIOS_I2C_DW_STATUS_TFNF, 0u, &budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        uint32_t command = tx_data[i];
        if (i + 1u == tx_length && rx_length == 0u)
            command |= HIOS_I2C_DW_CMD_STOP;
        result = write_register(
            controller, HIOS_I2C_DW_REG_DATA_CMD, command);
        if (result != HIOS_I2C_DW_OK)
            return result;
    }

    for (size_t i = 0u; i < rx_length; ++i) {
        result = wait_status(
            controller, HIOS_I2C_DW_STATUS_TFNF, 0u, &budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        uint32_t command = HIOS_I2C_DW_CMD_READ;
        if (i == 0u && tx_length != 0u)
            command |= HIOS_I2C_DW_CMD_RESTART;
        if (i + 1u == rx_length)
            command |= HIOS_I2C_DW_CMD_STOP;

        result = write_register(
            controller, HIOS_I2C_DW_REG_DATA_CMD, command);
        if (result != HIOS_I2C_DW_OK)
            return result;

        result = wait_status(
            controller, HIOS_I2C_DW_STATUS_RFNE, 0u, &budget);
        if (result != HIOS_I2C_DW_OK)
            return result;

        uint32_t data = 0u;
        result = read_register(
            controller, HIOS_I2C_DW_REG_DATA_CMD, &data, &budget);
        if (result != HIOS_I2C_DW_OK)
            return result;
        rx_data[i] = (uint8_t)(data & UINT32_C(0xff));
    }

    result = wait_stop(controller, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    return wait_status(
        controller, HIOS_I2C_DW_STATUS_TFE,
        HIOS_I2C_DW_STATUS_ACTIVITY |
            HIOS_I2C_DW_STATUS_MASTER_ACTIVITY,
        &budget);
}
