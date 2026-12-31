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
    uint32_t component_type;
    uint32_t component_parameters;
    uint32_t control;
    uint32_t ss_hcnt;
    uint32_t ss_lcnt;
    uint32_t fs_hcnt;
    uint32_t fs_lcnt;
    uint32_t tx_threshold;
    uint32_t rx_threshold;
    uint32_t enable_write_count;
    int ignore_enable_writes;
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
    int fail_data_read_once;
    uint32_t abort_requests;
    uint32_t abort_on_command;
    uint32_t abort_source_on_command;
} dw_model_t;

static int model_read32(void *context, uint32_t offset, uint32_t *value_out)
{
    dw_model_t *model = (dw_model_t *)context;
    if (model == NULL || value_out == NULL) return -1;
    if (model->fail_read != 0) return -1;

    switch (offset) {
    case HIOS_I2C_DW_REG_COMP_TYPE:
        *value_out = model->component_type;
        return 0;
    case HIOS_I2C_DW_REG_COMP_PARAM_1:
        *value_out = model->component_parameters;
        return 0;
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
        if (model->fail_data_read_once != 0) {
            model->fail_data_read_once = 0;
            return -1;
        }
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
        ++model->enable_write_count;
        if ((value & HIOS_I2C_DW_ENABLE_ABORT_BIT) != 0u) {
            ++model->abort_requests;
            model->enabled = 1u;
            model->active = 0;
            model->raw_interrupts |= HIOS_I2C_DW_RAW_TX_ABRT |
                                     HIOS_I2C_DW_RAW_STOP_DET;
            model->abort_source = HIOS_I2C_DW_ABORT_USER_REQUEST;
        } else if (model->ignore_enable_writes == 0) {
            model->enabled = value & HIOS_I2C_DW_ENABLE_BIT;
        }
        return 0;
    case HIOS_I2C_DW_REG_CON:
        model->control = value;
        return 0;
    case HIOS_I2C_DW_REG_SS_SCL_HCNT:
        model->ss_hcnt = value;
        return 0;
    case HIOS_I2C_DW_REG_SS_SCL_LCNT:
        model->ss_lcnt = value;
        return 0;
    case HIOS_I2C_DW_REG_FS_SCL_HCNT:
        model->fs_hcnt = value;
        return 0;
    case HIOS_I2C_DW_REG_FS_SCL_LCNT:
        model->fs_lcnt = value;
        return 0;
    case HIOS_I2C_DW_REG_TX_TL:
        model->tx_threshold = value;
        return 0;
    case HIOS_I2C_DW_REG_RX_TL:
        model->rx_threshold = value;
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

static void init_dw_component(dw_model_t *model,
                               uint16_t tx_depth, uint16_t rx_depth)
{
    model->component_type = UINT32_C(0x44570140);
    model->component_parameters =
        ((uint32_t)(tx_depth - 1u) << 16) |
        ((uint32_t)(rx_depth - 1u) << 8);
}

static hios_i2c_dw_master_config_t standard_master_config(void)
{
    hios_i2c_dw_master_config_t config = {
        .input_clock_hz = 216000000u,
        .t_high_ns = 4000u,
        .t_low_ns = 4700u,
        .sda_fall_time_ns = 300u,
        .scl_fall_time_ns = 300u,
        .poll_budget = 256u,
        .speed = HIOS_I2C_DW_SPEED_STANDARD
    };
    return config;
}

static void test_master_configure_standard_and_fast(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    hios_i2c_dw_master_config_t config = standard_master_config();
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    init_dw_component(&model, 16u, 8u);
    memset(&controller, 0, sizeof(controller));

    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_OK);
    assert(controller.configured == 1u);
    assert(controller.input_clock_hz == 216000000u);
    assert(controller.tx_fifo_depth == 16u);
    assert(controller.rx_fifo_depth == 8u);
    assert(controller.hcnt == 926u && controller.lcnt == 1079u);
    assert(controller.speed == HIOS_I2C_DW_SPEED_STANDARD);
    assert(model.enabled == 1u);
    assert(model.ss_hcnt == 926u && model.ss_lcnt == 1079u);
    assert(model.fs_hcnt == 0u && model.fs_lcnt == 0u);
    assert(model.tx_threshold == 8u && model.rx_threshold == 0u);
    assert(model.control == (HIOS_I2C_DW_CON_MASTER |
                              HIOS_I2C_DW_CON_SLAVE_DISABLE |
                              HIOS_I2C_DW_CON_RESTART_ENABLE |
                              HIOS_I2C_DW_CON_SPEED_STANDARD));
    assert(model.intr_mask == 0u);
    assert(model.dma_accesses == 0u);

    /* Fast mode programs the fast timing registers and leaves SS untouched. */
    memset(&model, 0, sizeof(model));
    model.enabled = 0u;
    init_dw_component(&model, 32u, 32u);
    memset(&controller, 0, sizeof(controller));
    config.speed = HIOS_I2C_DW_SPEED_FAST;
    config.t_high_ns = 600u;
    config.t_low_ns = 1300u;
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_OK);
    assert(controller.configured == 1u);
    assert(controller.hcnt == 191u && controller.lcnt == 345u);
    assert(controller.speed == HIOS_I2C_DW_SPEED_FAST);
    assert(model.fs_hcnt == 191u && model.fs_lcnt == 345u);
    assert(model.ss_hcnt == 0u && model.ss_lcnt == 0u);
    assert(model.tx_threshold == 16u && model.rx_threshold == 0u);
    assert(model.control == (HIOS_I2C_DW_CON_MASTER |
                              HIOS_I2C_DW_CON_SLAVE_DISABLE |
                              HIOS_I2C_DW_CON_RESTART_ENABLE |
                              HIOS_I2C_DW_CON_SPEED_FAST));
    assert(model.enabled == 1u);
    assert(model.dma_accesses == 0u);
}

static void test_master_configure_rejects_unknown_or_busy_device(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    hios_i2c_dw_master_config_t config = standard_master_config();
    memset(&model, 0, sizeof(model));
    init_dw_component(&model, 16u, 16u);
    memset(&controller, 0, sizeof(controller));
    model.component_type ^= 1u;
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_UNSUPPORTED);
    assert(model.enable_write_count == 0u);
    assert(controller.configured == 0u);

    memset(&model, 0, sizeof(model));
    init_dw_component(&model, 16u, 16u);
    model.active = 1;
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_BUSY);
    assert(model.enable_write_count == 0u);
    assert(controller.configured == 0u);

    memset(&model, 0, sizeof(model));
    init_dw_component(&model, 1u, 16u); /* invalid hardware FIFO depth */
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_UNSUPPORTED);
    assert(model.enable_write_count == 0u);
}

static void test_master_configure_bounded_enable_and_io_failure(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    hios_i2c_dw_master_config_t config = standard_master_config();
    memset(&model, 0, sizeof(model));
    model.enabled = 0u;
    model.ignore_enable_writes = 1;
    init_dw_component(&model, 16u, 16u);
    memset(&controller, 0, sizeof(controller));
    config.poll_budget = 12u;
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_TIMEOUT);
    assert(controller.configured == 0u);
    assert(model.intr_mask == 0u);
    assert(model.enable_write_count >= 2u); /* enable then best-effort disable */
    assert(model.dma_accesses == 0u);

    memset(&model, 0, sizeof(model));
    init_dw_component(&model, 16u, 16u);
    model.fail_read = 1;
    memset(&controller, 0, sizeof(controller));
    config.poll_budget = 256u;
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_IO_ERROR);
    assert(controller.configured == 0u);

    memset(&model, 0, sizeof(model));
    init_dw_component(&model, 16u, 16u);
    model.fail_write = 1;
    assert(hios_i2c_dw_master_configure(
        &controller, &model, model_read32, model_write32, &config) ==
        HIOS_I2C_DW_IO_ERROR);
    assert(controller.configured == 0u);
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

static void test_post_start_failure_is_recovered_and_next_transfer_runs(void)
{
    dw_model_t model;
    hios_i2c_dw_pio_t controller;
    memset(&model, 0, sizeof(model));
    model.enabled = 1u;
    model.read_script[0] = 0x5au;
    model.read_script[1] = 0xa5u;
    model.read_script_length = 2u;
    model.fail_data_read_once = 1;
    init_controller(&controller, &model);

    uint8_t failed_rx[2] = {0u, 0u};
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, NULL, 0u, failed_rx, 2u) == HIOS_I2C_DW_IO_ERROR);
    assert(model.abort_requests == 1u);
    assert(model.commands[0] == HIOS_I2C_DW_CMD_READ);
    assert(model.active == 0);
    assert(model.enabled == 0u);
    assert(model.active == 0);
    assert(controller.configured == 1u);
    assert((model.raw_interrupts & HIOS_I2C_DW_RAW_TX_ABRT) == 0u);
    assert((model.raw_interrupts & HIOS_I2C_DW_RAW_STOP_DET) == 0u);

    /* The first error must not strand the controller: a fresh transfer works. */
    uint8_t rx = 0u;
    assert(hios_i2c_dw_pio_transfer(
        &controller, 0x2cu, NULL, 0u, &rx, 1u) == HIOS_I2C_DW_OK);
    assert(rx == 0x5au);
    assert(model.abort_requests == 1u);
    assert(model.enabled == 1u);
    assert(model.active == 0);
    assert(model.dma_accesses == 0u);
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
    test_master_configure_standard_and_fast();
    test_master_configure_rejects_unknown_or_busy_device();
    test_master_configure_bounded_enable_and_io_failure();
    test_write_only_transfer();
    test_read_only_transfer();
    test_combined_write_read_repeated_start();
    test_large_pio_read();
    test_busy_and_poll_budget();
    test_abort_mapping();
    test_post_start_failure_is_recovered_and_next_transfer_runs();
    test_io_failures_and_argument_limits();
    puts("HIOS DesignWare I2C PIO tests: PASS");
    return 0;
}
