/* HIOS bounded DesignWare I2C PIO master. SPDX-License-Identifier: MIT. */
#ifndef HIOS_INPUT_I2C_DW_H
#define HIOS_INPUT_I2C_DW_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HIOS_I2C_DW_MAX_TRANSFER_BYTES 4096u
#define HIOS_I2C_DW_DEFAULT_POLL_BUDGET 32768u

/* DesignWare APB I2C register offsets used by the PIO master. */
enum {
    HIOS_I2C_DW_REG_CON = 0x00u,
    HIOS_I2C_DW_REG_TAR = 0x04u,
    HIOS_I2C_DW_REG_DATA_CMD = 0x10u,
    HIOS_I2C_DW_REG_SS_SCL_HCNT = 0x14u,
    HIOS_I2C_DW_REG_SS_SCL_LCNT = 0x18u,
    HIOS_I2C_DW_REG_FS_SCL_HCNT = 0x1cu,
    HIOS_I2C_DW_REG_FS_SCL_LCNT = 0x20u,
    HIOS_I2C_DW_REG_INTR_MASK = 0x30u,
    HIOS_I2C_DW_REG_RAW_INTR_STAT = 0x34u,
    HIOS_I2C_DW_REG_TX_TL = 0x38u,
    HIOS_I2C_DW_REG_RX_TL = 0x3cu,
    HIOS_I2C_DW_REG_CLR_INTR = 0x40u,
    HIOS_I2C_DW_REG_CLR_TX_ABRT = 0x54u,
    HIOS_I2C_DW_REG_CLR_STOP_DET = 0x60u,
    HIOS_I2C_DW_REG_ENABLE = 0x6cu,
    HIOS_I2C_DW_REG_STATUS = 0x70u,
    HIOS_I2C_DW_REG_TXFLR = 0x74u,
    HIOS_I2C_DW_REG_RXFLR = 0x78u,
    HIOS_I2C_DW_REG_TX_ABRT_SOURCE = 0x80u,
    HIOS_I2C_DW_REG_ENABLE_STATUS = 0x9cu,
    HIOS_I2C_DW_REG_COMP_PARAM_1 = 0xf4u,
    HIOS_I2C_DW_REG_COMP_TYPE = 0xfcu,
    HIOS_I2C_DW_REG_DMA_CR = 0x88u,
    HIOS_I2C_DW_REG_DMA_TDLR = 0x8cu,
    HIOS_I2C_DW_REG_DMA_RDLR = 0x90u
};

#define HIOS_I2C_DW_ENABLE_BIT (UINT32_C(1) << 0)
#define HIOS_I2C_DW_ENABLE_ABORT_BIT (UINT32_C(1) << 1)

enum {
    HIOS_I2C_DW_STATUS_ACTIVITY = 1u << 0,
    HIOS_I2C_DW_STATUS_TFNF = 1u << 1,
    HIOS_I2C_DW_STATUS_TFE = 1u << 2,
    HIOS_I2C_DW_STATUS_RFNE = 1u << 3,
    HIOS_I2C_DW_STATUS_RFF = 1u << 4,
    HIOS_I2C_DW_STATUS_MASTER_ACTIVITY = 1u << 5,

    HIOS_I2C_DW_RAW_TX_ABRT = 1u << 6,
    HIOS_I2C_DW_RAW_STOP_DET = 1u << 9,

    HIOS_I2C_DW_CMD_READ = 1u << 8,
    HIOS_I2C_DW_CMD_STOP = 1u << 9,
    HIOS_I2C_DW_CMD_RESTART = 1u << 10,

    HIOS_I2C_DW_ABORT_7BIT_ADDR_NOACK = 1u << 0,
    HIOS_I2C_DW_ABORT_TXDATA_NOACK = 1u << 3,
    HIOS_I2C_DW_ABORT_ARBITRATION_LOST = 1u << 12,
    HIOS_I2C_DW_ABORT_USER_REQUEST = 1u << 16,

    HIOS_I2C_DW_CON_MASTER = 1u << 0,
    HIOS_I2C_DW_CON_SPEED_STANDARD = 1u << 1,
    HIOS_I2C_DW_CON_SPEED_FAST = 2u << 1,
    HIOS_I2C_DW_CON_RESTART_ENABLE = 1u << 5,
    HIOS_I2C_DW_CON_SLAVE_DISABLE = 1u << 6
};

typedef enum {
    HIOS_I2C_DW_OK = 0,
    HIOS_I2C_DW_BAD_ARGUMENT = -1,
    HIOS_I2C_DW_IO_ERROR = -2,
    HIOS_I2C_DW_BUSY = -3,
    HIOS_I2C_DW_TIMEOUT = -4,
    HIOS_I2C_DW_ADDRESS_NACK = -5,
    HIOS_I2C_DW_DATA_NACK = -6,
    HIOS_I2C_DW_ARBITRATION_LOST = -7,
    HIOS_I2C_DW_CONTROLLER_ABORT = -8,
    HIOS_I2C_DW_RX_OVERFLOW = -9,
    HIOS_I2C_DW_LIMIT_EXCEEDED = -10,
    HIOS_I2C_DW_UNSUPPORTED = -11
} hios_input_i2c_dw_status_t;

typedef struct {
    uint16_t hcnt;
    uint16_t lcnt;
} hios_i2c_dw_scl_timing_t;

typedef enum {
    HIOS_I2C_DW_SPEED_STANDARD = 0,
    HIOS_I2C_DW_SPEED_FAST = 1
} hios_i2c_dw_speed_t;

typedef struct {
    uint32_t input_clock_hz;
    uint32_t t_high_ns;
    uint32_t t_low_ns;
    uint32_t sda_fall_time_ns;
    uint32_t scl_fall_time_ns;
    uint32_t poll_budget;
    hios_i2c_dw_speed_t speed;
} hios_i2c_dw_master_config_t;

/*
 * Compute DesignWare HCNT/LCNT using the Linux DesignWare timing formula.
 * Times are nanoseconds; input clock is Hz. SDA falling time is added to
 * tHIGH and SCL falling time to tLOW. This is a pure function: no MMIO.
 */
hios_input_i2c_dw_status_t hios_i2c_dw_calculate_scl_timing(
    uint32_t input_clock_hz,
    uint32_t t_high_ns,
    uint32_t t_low_ns,
    uint32_t sda_fall_time_ns,
    uint32_t scl_fall_time_ns,
    hios_i2c_dw_scl_timing_t *timing_out);

typedef int (*hios_i2c_dw_read32_fn)(
    void *context, uint32_t register_offset, uint32_t *value_out);
typedef int (*hios_i2c_dw_write32_fn)(
    void *context, uint32_t register_offset, uint32_t value);

typedef struct {
    void *context;
    hios_i2c_dw_read32_fn read32;
    hios_i2c_dw_write32_fn write32;
    uint32_t poll_budget;
    uint16_t tx_fifo_depth;
    uint16_t rx_fifo_depth;
    uint16_t hcnt;
    uint16_t lcnt;
    uint32_t input_clock_hz;
    uint8_t speed;
    uint8_t configured;
} hios_i2c_dw_pio_t;

/*
 * Configure an already powered, clocked, reset-deasserted DesignWare master.
 * Validates component identity/FIFO parameters, computes SCL timing, keeps
 * interrupts disabled, configures master/restart mode and enables the block
 * with a bounded status handshake. It does not map BARs, enable clocks,
 * release LPSS reset, touch GPIO, or access DMA registers.
 */
hios_input_i2c_dw_status_t hios_i2c_dw_master_configure(
    hios_i2c_dw_pio_t *controller,
    void *context,
    hios_i2c_dw_read32_fn read32,
    hios_i2c_dw_write32_fn write32,
    const hios_i2c_dw_master_config_t *config);

/*
 * This module owns no MMIO mapping and does not initialize clocks, LPSS
 * resets, pins, GPIO interrupts or PCI. The caller must have positively
 * identified and powered the DesignWare block, deasserted its platform reset,
 * and provide a bounded MMIO mapping. hios_i2c_dw_master_configure() then
 * validates the component, configures timing and enables PIO master mode.
 *
 * Transfers are 7-bit only, bounded to 4096 bytes per direction, use PIO
 * only, and never touch DMA registers. Every poll consumes from one total
 * per-transfer register-read budget. No interrupt handler or DMA authority
 * is required.
 */
hios_input_i2c_dw_status_t hios_i2c_dw_pio_transfer(
    hios_i2c_dw_pio_t *controller,
    uint16_t target_address,
    const uint8_t *tx_data,
    size_t tx_length,
    uint8_t *rx_data,
    size_t rx_length);

#ifdef __cplusplus
}
#endif
#endif
