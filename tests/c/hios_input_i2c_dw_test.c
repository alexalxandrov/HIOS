/* HIOS DesignWare I2C PIO host tests. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_dw.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define MODEL_MAX_COMMANDS 5000u
#define MODEL_MAX_READS 4096u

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
    uint32_t intr_mask;
    uint32_t dma_accesses;
    int active;
    int fail_read;
    int fail_write;
    uint32_t abort_on_command;
    uint32_t abort_source_on_command;
} dw_model_t;

static int model_read32(void *context, uint32_t offset, uint32_t *value_out)
{
    dw_model_t *model = (dw_model_t *)context;
    if (model == NULL || value_out == NULL) return -1;
    if (model->fail_read != 0) return -1;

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
    case HIOS_I2C_DW_REG_DMA_CR:
    case HIOS_I2C_DW_REG_DMA_TDLR:
    case HIOS_I2C_DW_REG_DMA_RDLR:
        ++model->dma_accesses;
        return -1;
    default:
        *value_out = 0u;
        return 0;
    }
}

static int model_write32(void *context, uint32_t offset, uint32_t value)
{
    dw_model_t *model = (dw_model_t *)context;
    if (model == NULL) return -1;
    if (model->fail_write != 0) return -1;

    switch (offset) {
    case HIOS_I2C_DW_REG_INTR_MASK:
        model->intr_mask = value;
        return 0;
    case HIOS_I2C_DW_REG_ENABLE:
        model->enabled = value & 1u;
        return 0;
    case HIOS_I2C_DW_REG_TAR:
        model->target = value;
        return 0;
    case HIOS_I2C_DW_REG_DATA_CMD:
        if (model->command_count >= MODEL_MAX_COMMANDS) return -1;
        model->commands[model->command_count++] = value;
        if (model->abort_on_command != 0u &&
            model->command_count == model->abort_on_command) {
            model->raw_interrupts |= HIOS_I2C_DW_RAW_TX_ABRT;
            model->abort_source = model->abort_source_on_command;
            return 0;
        }
        if ((value & HIOS_I2C_DW_CMD_READ) != 0u) {
            ++model->read_requested;
        }
        model->active = (value & HIOS_I2C_DW_CMD_STOP) == 0u;
        if ((value & HIOS_I2C_DW_CMD_STOP) != 0u)
            model->raw_interrupts |= HIOS_I2C_DW_RAW_STOP_DET;
        return 0;
    case HIOS_I2C_DW_REG_DMA_CR:
    case HIOS_I2C_DW_REG_DMA_TDLR:
    case HIOS_I2C_DW_REG_DMA_RDLR:
        ++model->dma_accesses;
        return -1;
    default:
        return 0;
    }
}

static void init_controller(
    hios_i2c_dw_pio_t *controller, dw_model_t *model)
{
    memset(controller, 0, sizeof(*controller));
    controller->context = model;
    controller->read32 = model_read32;
    controller->write32 = model_write32;
    controller->poll_budget = HIOS_I2C_DW_DEFAULT_POLL_BUDGET;
    controller->tx_fifo_depth = 8u;
    controller->rx_fifo_depth = 8u;
    controller->configured = 1u;
}

static void test_scl_timing_calculation(void)
{
    hios_i2c_dw_scl_timing_t timing = {0u, 0u};

    /* 216 MHz LPSS reference clock: standard-mode timing. */
    assert(hios_i2c_dw_calculate_scl_timing(
        216000000u, 4000u, 4700u, 300u, 300u, &timing) ==
        HIOS_I2C_DW_OK);
    assert(timing.hcnt == 926u);
    assert(timing.lcnt == 1079u);

    /* Fast-mode timing values, including 300 ns falling-time margins. */
    assert(hios_i2c_dw_calculate_scl_timing(
        216000000u, 600u, 1300u, 300u, 300u, &timing) ==
        HIOS_I2C_DW_OK);
    assert(timing.hcnt == 191u);
    assert(timing.lcnt == 345u);

    timing.hcnt = 123u;
    timing.lcnt = 456u;
    assert(hios_i2c_dw_calculate_scl_timing(
        0u, 4000u, 4700u, 300u, 300u, &timing) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(timing.hcnt == 123u && timing.lcnt == 456u);
    assert(hios_i2c_dw_calculate_scl_timing(
        216000000u, 0u, 4700u, 300u, 300u, &timing) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(hios_i2c_dw_calculate_scl_timing(
        216000000u, 4000u, 4700u, 1000001u, 300u, &timing) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(hios_i2c_dw_calculate_scl_timing(
        1000000000u, 100000u, 100000u, 0u, 0u, &timing) ==
        HIOS_I2C_DW_LIMIT_EXCEEDED);
    assert(hios_i2c_dw_calculate_scl_timing(
        1000u, 1u, 1u, 0u, 0u, &timing) ==
        HIOS_I2C_DW_LIMIT_EXCEEDED);
}

static void test_write_only_transfer(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_controller(&controller, &model);
    const uint8_t tx[] = {0x20u, 0x01u};

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, tx, sizeof(tx), NULL, 0u) == HIOS_I2C_DW_OK);
    assert(model.target == 0x2cu);
    assert(model.command_count == 2u);
    assert(model.commands[0] == 0x20u);
    assert(model.commands[1] == (0x01u | HIOS_I2C_DW_CMD_STOP));
    assert(model.intr_mask == 0u);
    assert(model.enabled == 1u);
    assert(model.dma_accesses == 0u);
    assert((model.raw_interrupts & HIOS_I2C_DW_RAW_STOP_DET) == 0u);
}

static void test_read_only_transfer(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.read_script[0] = 0x5au;
    model.read_script[1] = 0xa5u;
    model.read_script_length = 2u;
    init_controller(&controller, &model);
    uint8_t rx[2] = {0u, 0u};

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x15u, NULL, 0u, rx, sizeof(rx)) == HIOS_I2C_DW_OK);
    assert(model.target == 0x15u);
    assert(model.command_count == 2u);
    assert(model.commands[0] == HIOS_I2C_DW_CMD_READ);
    assert(model.commands[1] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_STOP));
    assert(rx[0] == 0x5au && rx[1] == 0xa5u);
    assert(model.read_consumed == 2u);
    assert(model.dma_accesses == 0u);
}

static void test_combined_write_read_repeated_start(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.read_script[0] = 0x34u;
    model.read_script[1] = 0x12u;
    model.read_script_length = 2u;
    init_controller(&controller, &model);
    const uint8_t register_address[] = {0x20u};
    uint8_t rx[2] = {0u, 0u};

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, register_address, sizeof(register_address),
        rx, sizeof(rx)) == HIOS_I2C_DW_OK);
    assert(model.command_count == 3u);
    assert(model.commands[0] == 0x20u);
    assert(model.commands[1] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_RESTART));
    assert(model.commands[2] ==
           (HIOS_I2C_DW_CMD_READ | HIOS_I2C_DW_CMD_STOP));
    assert(rx[0] == 0x34u && rx[1] == 0x12u);
    assert(model.dma_accesses == 0u);
}

static void test_large_pio_read(void)
{
    static dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.read_script_length = 300u;
    for (size_t i = 0u; i < model.read_script_length; ++i)
        model.read_script[i] = (uint8_t)(i ^ 0x5au);
    init_controller(&controller, &model);
    uint8_t rx[300];
    memset(rx, 0, sizeof(rx));

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, NULL, 0u, rx, sizeof(rx)) == HIOS_I2C_DW_OK);
    assert(model.command_count == sizeof(rx));
    assert(model.read_consumed == sizeof(rx));
    for (size_t i = 0u; i < sizeof(rx); ++i)
        assert(rx[i] == (uint8_t)(i ^ 0x5au));
    assert(model.dma_accesses == 0u);
}

static void test_busy_and_poll_budget(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.active = 1;
    init_controller(&controller, &model);
    const uint8_t tx = 0x01u;

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, &tx, 1u, NULL, 0u) == HIOS_I2C_DW_BUSY);
    assert(model.command_count == 0u);

    model.active = 0;
    controller.poll_budget = 1u;
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, &tx, 1u, NULL, 0u) == HIOS_I2C_DW_TIMEOUT);
    assert(model.command_count == 0u);
}

static void test_abort_mapping(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.abort_on_command = 1u;
    model.abort_source_on_command = HIOS_I2C_DW_ABORT_7BIT_ADDR_NOACK;
    init_controller(&controller, &model);
    const uint8_t tx = 0x01u;

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_ADDRESS_NACK);
    assert(model.command_count == 1u);
    assert(model.dma_accesses == 0u);

    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.abort_on_command = 1u;
    model.abort_source_on_command = HIOS_I2C_DW_ABORT_TXDATA_NOACK;
    init_controller(&controller, &model);
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_DATA_NACK);
}

static void test_io_failures_and_argument_limits(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_controller(&controller, &model);
    const uint8_t tx = 0x01u;

    controller.configured = 0u;
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    controller.configured = 1u;

    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x80u, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x00u, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x78u, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, NULL, 1u, NULL, 0u) ==
        HIOS_I2C_DW_BAD_ARGUMENT);
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, &tx, HIOS_I2C_DW_MAX_TRANSFER_BYTES + 1u,
        NULL, 0u) == HIOS_I2C_DW_BAD_ARGUMENT);

    model.fail_read = 1;
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_IO_ERROR);

    model.fail_read = 0;
    model.fail_write = 1;
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x20u, &tx, 1u, NULL, 0u) ==
        HIOS_I2C_DW_IO_ERROR);
}

int main(void)
{
    test_scl_timing_calculation();
    test_write_only_transfer();
    test_read_only_transfer();
    test_combined_write_read_repeated_start();
    test_large_pio_read();
    test_busy_and_poll_budget();
    test_abort_mapping();
    test_io_failures_and_argument_limits();
    puts("HIOS DesignWare I2C PIO tests: PASS");
    return 0;
}
