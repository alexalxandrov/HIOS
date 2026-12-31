/* HIOS bounded DesignWare I2C PIO master. SPDX-License-Identifier: MIT. */
#include "hios_input_i2c_dw.h"

#include <string.h>

#define HIOS_I2C_DW_NANOSECONDS_PER_SECOND UINT64_C(1000000000)
#define HIOS_I2C_DW_MAX_CLOCK_HZ UINT32_C(1000000000)
#define HIOS_I2C_DW_MAX_TIMING_NS UINT32_C(1000000)

static hios_input_i2c_dw_status_t calculate_cycles(
    uint32_t input_clock_hz,
    uint64_t period_ns,
    uint32_t subtract,
    uint16_t *cycles_out)
{
    if (input_clock_hz == 0u || input_clock_hz > HIOS_I2C_DW_MAX_CLOCK_HZ ||
        period_ns == 0u || period_ns > HIOS_I2C_DW_MAX_TIMING_NS ||
        cycles_out == NULL)
        return HIOS_I2C_DW_BAD_ARGUMENT;

    /* Round to nearest, matching Linux DIV_ROUND_CLOSEST_ULL. */
    const uint64_t numerator = (uint64_t)input_clock_hz * period_ns;
    const uint64_t rounded =
        (numerator + HIOS_I2C_DW_NANOSECONDS_PER_SECOND / 2u) /
        HIOS_I2C_DW_NANOSECONDS_PER_SECOND;
    if (rounded <= subtract)
        return HIOS_I2C_DW_LIMIT_EXCEEDED;

    const uint64_t adjusted = rounded - subtract;
    if (adjusted > UINT16_MAX)
        return HIOS_I2C_DW_LIMIT_EXCEEDED;

    *cycles_out = (uint16_t)adjusted;
    return HIOS_I2C_DW_OK;
}

hios_input_i2c_dw_status_t hios_i2c_dw_calculate_scl_timing(
    uint32_t input_clock_hz,
    uint32_t t_high_ns,
    uint32_t t_low_ns,
    uint32_t sda_fall_time_ns,
    uint32_t scl_fall_time_ns,
    hios_i2c_dw_scl_timing_t *timing_out)
{
    if (timing_out == NULL || t_high_ns == 0u || t_low_ns == 0u)
        return HIOS_I2C_DW_BAD_ARGUMENT;

    const uint64_t high_period =
        (uint64_t)t_high_ns + (uint64_t)sda_fall_time_ns;
    const uint64_t low_period =
        (uint64_t)t_low_ns + (uint64_t)scl_fall_time_ns;

    hios_i2c_dw_scl_timing_t calculated;
    hios_input_i2c_dw_status_t result = calculate_cycles(
        input_clock_hz, high_period, 3u, &calculated.hcnt);
    if (result != HIOS_I2C_DW_OK)
        return result;

    result = calculate_cycles(
        input_clock_hz, low_period, 1u, &calculated.lcnt);
    if (result != HIOS_I2C_DW_OK)
        return result;

    *timing_out = calculated;
    return HIOS_I2C_DW_OK;
}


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

#define HIOS_I2C_DW_COMPONENT_TYPE UINT32_C(0x44570140)
#define HIOS_I2C_DW_FIFO_TX_SHIFT 16u
#define HIOS_I2C_DW_FIFO_RX_SHIFT 8u
#define HIOS_I2C_DW_FIFO_FIELD_MASK UINT32_C(0xff)
#define HIOS_I2C_DW_MAX_INIT_POLL_BUDGET UINT32_C(131072)

static void best_effort_disable(hios_i2c_dw_pio_t *controller)
{
    (void)controller->write32(
        controller->context, HIOS_I2C_DW_REG_INTR_MASK, 0u);
    (void)controller->write32(
        controller->context, HIOS_I2C_DW_REG_ENABLE, 0u);
}

hios_input_i2c_dw_status_t hios_i2c_dw_master_configure(
    hios_i2c_dw_pio_t *controller,
    void *context,
    hios_i2c_dw_read32_fn read32,
    hios_i2c_dw_write32_fn write32,
    const hios_i2c_dw_master_config_t *config)
{
    if (controller == NULL || read32 == NULL || write32 == NULL ||
        config == NULL ||
        (config->speed != HIOS_I2C_DW_SPEED_STANDARD &&
         config->speed != HIOS_I2C_DW_SPEED_FAST))
        return HIOS_I2C_DW_BAD_ARGUMENT;

    const uint32_t poll_budget = config->poll_budget == 0u
        ? HIOS_I2C_DW_DEFAULT_POLL_BUDGET : config->poll_budget;
    if (poll_budget > HIOS_I2C_DW_MAX_INIT_POLL_BUDGET)
        return HIOS_I2C_DW_BAD_ARGUMENT;

    hios_i2c_dw_scl_timing_t timing;
    hios_input_i2c_dw_status_t result =
        hios_i2c_dw_calculate_scl_timing(
            config->input_clock_hz,
            config->t_high_ns,
            config->t_low_ns,
            config->sda_fall_time_ns,
            config->scl_fall_time_ns,
            &timing);
    if (result != HIOS_I2C_DW_OK)
        return result;

    hios_i2c_dw_pio_t candidate;
    memset(&candidate, 0, sizeof(candidate));
    candidate.context = context;
    candidate.read32 = read32;
    candidate.write32 = write32;
    candidate.poll_budget = poll_budget;

    uint32_t budget = poll_budget;
    uint32_t component_type = 0u;
    result = read_register(
        &candidate, HIOS_I2C_DW_REG_COMP_TYPE, &component_type, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;
    if (component_type != HIOS_I2C_DW_COMPONENT_TYPE)
        return HIOS_I2C_DW_UNSUPPORTED;

    uint32_t component_parameters = 0u;
    result = read_register(
        &candidate, HIOS_I2C_DW_REG_COMP_PARAM_1,
        &component_parameters, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;

    const uint16_t tx_fifo_depth = (uint16_t)(
        ((component_parameters >> HIOS_I2C_DW_FIFO_TX_SHIFT) &
         HIOS_I2C_DW_FIFO_FIELD_MASK) + 1u);
    const uint16_t rx_fifo_depth = (uint16_t)(
        ((component_parameters >> HIOS_I2C_DW_FIFO_RX_SHIFT) &
         HIOS_I2C_DW_FIFO_FIELD_MASK) + 1u);
    if (tx_fifo_depth < 2u || rx_fifo_depth < 2u)
        return HIOS_I2C_DW_UNSUPPORTED;

    uint32_t status = 0u;
    result = read_register(
        &candidate, HIOS_I2C_DW_REG_STATUS, &status, &budget);
    if (result != HIOS_I2C_DW_OK)
        return result;
    if ((status & (HIOS_I2C_DW_STATUS_ACTIVITY |
                   HIOS_I2C_DW_STATUS_MASTER_ACTIVITY)) != 0u)
        return HIOS_I2C_DW_BUSY;

    /* From here onward, any failure leaves the block disabled where possible. */
    result = write_register(
        &candidate, HIOS_I2C_DW_REG_INTR_MASK, 0u);
    if (result != HIOS_I2C_DW_OK)
        return result;

    uint32_t ignored = 0u;
    result = read_register(
        &candidate, HIOS_I2C_DW_REG_CLR_INTR, &ignored, &budget);
    if (result != HIOS_I2C_DW_OK) {
        best_effort_disable(&candidate);
        return result;
    }

    result = write_register(
        &candidate, HIOS_I2C_DW_REG_ENABLE, 0u);
    if (result != HIOS_I2C_DW_OK) {
        best_effort_disable(&candidate);
        return result;
    }
    result = wait_enable_state(&candidate, 0, &budget);
    if (result != HIOS_I2C_DW_OK) {
        best_effort_disable(&candidate);
        return result;
    }

    uint32_t master_control =
        HIOS_I2C_DW_CON_MASTER |
        HIOS_I2C_DW_CON_SLAVE_DISABLE |
        HIOS_I2C_DW_CON_RESTART_ENABLE;
    uint32_t high_count_register = HIOS_I2C_DW_REG_SS_SCL_HCNT;
    uint32_t low_count_register = HIOS_I2C_DW_REG_SS_SCL_LCNT;
    if (config->speed == HIOS_I2C_DW_SPEED_STANDARD) {
        master_control |= HIOS_I2C_DW_CON_SPEED_STANDARD;
    } else {
        master_control |= HIOS_I2C_DW_CON_SPEED_FAST;
        high_count_register = HIOS_I2C_DW_REG_FS_SCL_HCNT;
        low_count_register = HIOS_I2C_DW_REG_FS_SCL_LCNT;
    }

    result = write_register(
        &candidate, HIOS_I2C_DW_REG_CON, master_control);
    if (result == HIOS_I2C_DW_OK)
        result = write_register(
            &candidate, high_count_register, timing.hcnt);
    if (result == HIOS_I2C_DW_OK)
        result = write_register(
            &candidate, low_count_register, timing.lcnt);
    if (result == HIOS_I2C_DW_OK)
        result = write_register(
            &candidate, HIOS_I2C_DW_REG_TX_TL,
            (uint32_t)(tx_fifo_depth / 2u));
    if (result == HIOS_I2C_DW_OK)
        result = write_register(
            &candidate, HIOS_I2C_DW_REG_RX_TL, 0u);
    if (result != HIOS_I2C_DW_OK) {
        best_effort_disable(&candidate);
        return result;
    }

    /* PIO mode: interrupts remain disabled and DMA registers are untouched. */
    result = write_register(
        &candidate, HIOS_I2C_DW_REG_INTR_MASK, 0u);
    if (result == HIOS_I2C_DW_OK)
        result = write_register(
            &candidate, HIOS_I2C_DW_REG_ENABLE, 1u);
    if (result == HIOS_I2C_DW_OK)
        result = wait_enable_state(&candidate, 1, &budget);
    if (result != HIOS_I2C_DW_OK) {
        best_effort_disable(&candidate);
        return result;
    }

    status = 0u;
    result = read_register(
        &candidate, HIOS_I2C_DW_REG_STATUS, &status, &budget);
    if (result != HIOS_I2C_DW_OK ||
        (status & (HIOS_I2C_DW_STATUS_ACTIVITY |
                   HIOS_I2C_DW_STATUS_MASTER_ACTIVITY)) != 0u) {
        best_effort_disable(&candidate);
        return result != HIOS_I2C_DW_OK ? result : HIOS_I2C_DW_BUSY;
    }

    candidate.tx_fifo_depth = tx_fifo_depth;
    candidate.rx_fifo_depth = rx_fifo_depth;
    candidate.hcnt = timing.hcnt;
    candidate.lcnt = timing.lcnt;
    candidate.input_clock_hz = config->input_clock_hz;
    candidate.speed = (uint8_t)config->speed;
    candidate.configured = 1u;
    *controller = candidate;
    return HIOS_I2C_DW_OK;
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

static int abort_status_is_acknowledged(hios_input_i2c_dw_status_t status)
{
    return status == HIOS_I2C_DW_CONTROLLER_ABORT ||
           status == HIOS_I2C_DW_ADDRESS_NACK ||
           status == HIOS_I2C_DW_DATA_NACK ||
           status == HIOS_I2C_DW_ARBITRATION_LOST;
}

/*
 * Recover only through the controller's documented master-mode ABORT path.
 * ABORT completes with STOP and TX FIFO flush. Disable only after the abort
 * acknowledgement, then prove disabled + idle before keeping the controller
 * usable. If any step cannot be verified, mark it unconfigured: the caller
 * must reinitialize/reset the platform block before another transfer.
 */
static int recover_failed_transfer(
    hios_i2c_dw_pio_t *controller,
    int transfer_started,
    int request_abort,
    uint32_t *budget)
{
    if (write_register(
            controller, HIOS_I2C_DW_REG_INTR_MASK, 0u) != HIOS_I2C_DW_OK)
        goto failed;

    if (transfer_started && request_abort) {
        if (write_register(
                controller, HIOS_I2C_DW_REG_ENABLE,
                HIOS_I2C_DW_ENABLE_BIT |
                    HIOS_I2C_DW_ENABLE_ABORT_BIT) != HIOS_I2C_DW_OK)
            goto failed;

        int abort_acknowledged = 0;
        while (*budget != 0u) {
            uint32_t raw = 0u;
            if (read_register(
                    controller, HIOS_I2C_DW_REG_RAW_INTR_STAT,
                    &raw, budget) != HIOS_I2C_DW_OK)
                goto failed;
            if ((raw & HIOS_I2C_DW_RAW_TX_ABRT) == 0u)
                continue;

            const hios_input_i2c_dw_status_t abort_status =
                check_abort(controller, budget);
            if (!abort_status_is_acknowledged(abort_status))
                goto failed;
            abort_acknowledged = 1;
            break;
        }
        if (!abort_acknowledged)
            goto failed;
    }

    if (write_register(
            controller, HIOS_I2C_DW_REG_ENABLE, 0u) != HIOS_I2C_DW_OK)
        goto failed;
    if (wait_enable_state(controller, 0, budget) != HIOS_I2C_DW_OK)
        goto failed;

    int idle = 0;
    while (*budget != 0u) {
        uint32_t status = 0u;
        if (read_register(
                controller, HIOS_I2C_DW_REG_STATUS,
                &status, budget) != HIOS_I2C_DW_OK)
            goto failed;
        if ((status & (HIOS_I2C_DW_STATUS_ACTIVITY |
                       HIOS_I2C_DW_STATUS_MASTER_ACTIVITY)) == 0u) {
            idle = 1;
            break;
        }
    }
    if (!idle)
        goto failed;

    uint32_t ignored = 0u;
    if (read_register(
            controller, HIOS_I2C_DW_REG_CLR_INTR,
            &ignored, budget) != HIOS_I2C_DW_OK)
        goto failed;
    if (read_register(
            controller, HIOS_I2C_DW_REG_CLR_STOP_DET,
            &ignored, budget) != HIOS_I2C_DW_OK)
        goto failed;

    if (read_register(
            controller, HIOS_I2C_DW_REG_STATUS,
            &ignored, budget) != HIOS_I2C_DW_OK)
        goto failed;
    if ((ignored & (HIOS_I2C_DW_STATUS_ACTIVITY |
                    HIOS_I2C_DW_STATUS_MASTER_ACTIVITY)) != 0u)
        goto failed;

    /* Leave the block disabled; the next transfer re-enables it cleanly. */
    return 0;

failed:
    controller->configured = 0u;
    return -1;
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

    /*
     * Reserve one quarter of the caller's total read budget for bounded
     * failure cleanup. Recovery therefore cannot extend the advertised
     * per-transfer polling bound.
     */
    uint32_t recovery_budget = controller->poll_budget / 4u;
    if (recovery_budget == 0u)
        recovery_budget = 1u;
    uint32_t budget = controller->poll_budget - recovery_budget;
    if (budget == 0u)
        return HIOS_I2C_DW_TIMEOUT;

    int controller_touched = 0;
    int transfer_started = 0;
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
    controller_touched = 1;

    uint32_t ignored = 0u;
    result = read_register(
        controller, HIOS_I2C_DW_REG_CLR_INTR, &ignored, &budget);
    if (result != HIOS_I2C_DW_OK)
        goto failed;

    /* TAR can only be updated while the DesignWare master is disabled. */
    result = write_register(controller, HIOS_I2C_DW_REG_ENABLE, 0u);
    if (result != HIOS_I2C_DW_OK)
        goto failed;
    result = wait_enable_state(controller, 0, &budget);
    if (result != HIOS_I2C_DW_OK)
        goto failed;

    result = write_register(
        controller, HIOS_I2C_DW_REG_TAR, (uint32_t)target_address);
    if (result != HIOS_I2C_DW_OK)
        goto failed;

    result = write_register(
        controller, HIOS_I2C_DW_REG_ENABLE, HIOS_I2C_DW_ENABLE_BIT);
    if (result != HIOS_I2C_DW_OK)
        goto failed;
    result = wait_enable_state(controller, 1, &budget);
    if (result != HIOS_I2C_DW_OK)
        goto failed;

    for (size_t i = 0u; i < tx_length; ++i) {
        result = wait_status(
            controller, HIOS_I2C_DW_STATUS_TFNF, 0u, &budget);
        if (result != HIOS_I2C_DW_OK)
            goto failed;

        uint32_t command = tx_data[i];
        if (i + 1u == tx_length && rx_length == 0u)
            command |= HIOS_I2C_DW_CMD_STOP;
        transfer_started = 1;
        result = write_register(
            controller, HIOS_I2C_DW_REG_DATA_CMD, command);
        if (result != HIOS_I2C_DW_OK)
            goto failed;
    }

    for (size_t i = 0u; i < rx_length; ++i) {
        result = wait_status(
            controller, HIOS_I2C_DW_STATUS_TFNF, 0u, &budget);
        if (result != HIOS_I2C_DW_OK)
            goto failed;

        uint32_t command = HIOS_I2C_DW_CMD_READ;
        if (i == 0u && tx_length != 0u)
            command |= HIOS_I2C_DW_CMD_RESTART;
        if (i + 1u == rx_length)
            command |= HIOS_I2C_DW_CMD_STOP;

        transfer_started = 1;
        result = write_register(
            controller, HIOS_I2C_DW_REG_DATA_CMD, command);
        if (result != HIOS_I2C_DW_OK)
            goto failed;

        result = wait_status(
            controller, HIOS_I2C_DW_STATUS_RFNE, 0u, &budget);
        if (result != HIOS_I2C_DW_OK)
            goto failed;

        uint32_t data = 0u;
        result = read_register(
            controller, HIOS_I2C_DW_REG_DATA_CMD, &data, &budget);
        if (result != HIOS_I2C_DW_OK)
            goto failed;
        rx_data[i] = (uint8_t)(data & UINT32_C(0xff));
    }

    result = wait_stop(controller, &budget);
    if (result != HIOS_I2C_DW_OK)
        goto failed;

    result = wait_status(
        controller, HIOS_I2C_DW_STATUS_TFE,
        HIOS_I2C_DW_STATUS_ACTIVITY |
            HIOS_I2C_DW_STATUS_MASTER_ACTIVITY,
        &budget);
    if (result != HIOS_I2C_DW_OK)
        goto failed;

    return HIOS_I2C_DW_OK;

failed:
    if (controller_touched) {
        const int request_abort =
            transfer_started &&
            (result == HIOS_I2C_DW_IO_ERROR ||
             result == HIOS_I2C_DW_TIMEOUT);
        (void)recover_failed_transfer(
            controller, transfer_started, request_abort, &recovery_budget);
    }
    return result;
}
