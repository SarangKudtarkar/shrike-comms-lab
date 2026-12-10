#include "hal_rp2040.h"
#include "config.h"
#include "ringbuf.h"

#include <string.h>

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/irq.h"
#include "hardware/spi.h"
#include "hardware/uart.h"
#include "pico/stdlib.h"

/* ---------------- UART0: interrupt-driven receive into a ring buffer ------- */
static uint8_t uart_rx_storage[256];
static ringbuf_t uart_rx;
static volatile uint32_t uart_overruns;

static void on_uart_rx(void)
{
    while (uart_is_readable(UART_ID)) {
        uint8_t c = (uint8_t)uart_getc(UART_ID);
        if (!ringbuf_push(&uart_rx, c))
            uart_overruns++;
    }
}

static void uart_init_irq(void)
{
    ringbuf_init(&uart_rx, uart_rx_storage, sizeof uart_rx_storage);
    uart_init(UART_ID, UART_BAUD);
    gpio_set_function(UART_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(UART_RX_PIN, GPIO_FUNC_UART);
    uart_set_format(UART_ID, 8, 1, UART_PARITY_NONE); /* 8N1 */
    uart_set_fifo_enabled(UART_ID, true);
#if RS485_DE_PIN >= 0
    gpio_init(RS485_DE_PIN);
    gpio_set_dir(RS485_DE_PIN, GPIO_OUT);
    gpio_put(RS485_DE_PIN, 0);
#endif
    irq_set_exclusive_handler(UART_IRQ, on_uart_rx);
    irq_set_enabled(UART_IRQ, true);
    uart_set_irq_enables(UART_ID, true, false);
}

static int hal_uart_loop(const uint8_t *tx, size_t n, uint8_t *rx, size_t *rx_n)
{
    uint8_t d;
    while (ringbuf_pop(&uart_rx, &d)) { /* flush stale bytes */ }
#if RS485_DE_PIN >= 0
    gpio_put(RS485_DE_PIN, 1);
#endif
    uart_write_blocking(UART_ID, tx, n);
    uart_tx_wait_blocking(UART_ID);
#if RS485_DE_PIN >= 0
    gpio_put(RS485_DE_PIN, 0);
#endif
    absolute_time_t deadline = make_timeout_time_ms(50);
    size_t got = 0;
    while (got < n && !time_reached(deadline)) {
        if (ringbuf_pop(&uart_rx, &d))
            rx[got++] = d;
    }
    *rx_n = got;
    return got == n ? 0 : -1;
}

/* ---------------- SPI0 master ---------------------------------------------- */
static void spi_setup(void)
{
    spi_init(SPI_ID, SPI_BAUD);
    spi_set_format(SPI_ID, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST); /* mode 0 */
    gpio_set_function(SPI_MISO_PIN, GPIO_FUNC_SPI);
    gpio_set_function(SPI_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(SPI_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_init(SPI_CS_PIN);
    gpio_set_dir(SPI_CS_PIN, GPIO_OUT);
    gpio_put(SPI_CS_PIN, 1);
}

static int hal_spi_xfer(const uint8_t *tx, uint8_t *rx, size_t n)
{
    gpio_put(SPI_CS_PIN, 0);
    int r = spi_write_read_blocking(SPI_ID, tx, rx, n);
    gpio_put(SPI_CS_PIN, 1);
    return r == (int)n ? 0 : -1;
}

/* ---------------- I2C: master on I2C0, register-file slave on I2C1 --------- */
static uint8_t i2c_regs[256];
static volatile uint8_t i2c_ptr;
static volatile bool i2c_got_ptr;

static void __not_in_flash_func(i2c_slave_irq)(void)
{
    i2c_hw_t *hw = i2c_get_hw(I2C_SLAVE_ID);
    uint32_t st = hw->intr_stat;

    if (st & I2C_IC_INTR_STAT_R_TX_ABRT_BITS)
        (void)hw->clr_tx_abrt;
    if (st & I2C_IC_INTR_STAT_R_START_DET_BITS)
        (void)hw->clr_start_det;
    if (st & I2C_IC_INTR_STAT_R_STOP_DET_BITS) {
        (void)hw->clr_stop_det;
        i2c_got_ptr = false; /* next write starts with a register pointer */
    }
    if (st & I2C_IC_INTR_STAT_R_RX_FULL_BITS) {
        while (i2c_get_read_available(I2C_SLAVE_ID)) {
            uint8_t b = i2c_read_byte_raw(I2C_SLAVE_ID);
            if (!i2c_got_ptr) {
                i2c_ptr = b;
                i2c_got_ptr = true;
            } else {
                i2c_regs[i2c_ptr++] = b;
            }
        }
    }
    if (st & I2C_IC_INTR_STAT_R_RD_REQ_BITS) {
        (void)hw->clr_rd_req;
        i2c_write_byte_raw(I2C_SLAVE_ID, i2c_regs[i2c_ptr++]);
    }
}

static void i2c_setup(void)
{
    i2c_init(I2C_MASTER_ID, I2C_BAUD);
    gpio_set_function(I2C_MASTER_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_MASTER_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_MASTER_SDA);
    gpio_pull_up(I2C_MASTER_SCL);

    i2c_init(I2C_SLAVE_ID, I2C_BAUD);
    i2c_set_slave_mode(I2C_SLAVE_ID, true, I2C_SLAVE_ADDR);
    gpio_set_function(I2C_SLAVE_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SLAVE_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SLAVE_SDA);
    gpio_pull_up(I2C_SLAVE_SCL);

    i2c_hw_t *hw = i2c_get_hw(I2C_SLAVE_ID);
    hw->intr_mask = I2C_IC_INTR_MASK_M_RX_FULL_BITS | I2C_IC_INTR_MASK_M_RD_REQ_BITS |
                    I2C_IC_INTR_MASK_M_TX_ABRT_BITS | I2C_IC_INTR_MASK_M_STOP_DET_BITS |
                    I2C_IC_INTR_MASK_M_START_DET_BITS;
    irq_set_exclusive_handler(I2C_SLAVE_IRQ, i2c_slave_irq);
    irq_set_enabled(I2C_SLAVE_IRQ, true);
}

static int hal_i2c_write_reg(uint8_t reg, const uint8_t *d, size_t n)
{
    uint8_t buf[PROTO_MAX_PAYLOAD + 1];
    if (n + 1 > sizeof buf)
        return -1;
    buf[0] = reg;
    memcpy(buf + 1, d, n);
    int r = i2c_write_timeout_us(I2C_MASTER_ID, I2C_SLAVE_ADDR, buf, n + 1, false, 20000);
    return r == (int)(n + 1) ? 0 : -1;
}

static int hal_i2c_read_reg(uint8_t reg, uint8_t *d, size_t n)
{
    /* write the register pointer, then a repeated START and read */
    int r = i2c_write_timeout_us(I2C_MASTER_ID, I2C_SLAVE_ADDR, &reg, 1, true, 20000);
    if (r != 1)
        return -1;
    r = i2c_read_timeout_us(I2C_MASTER_ID, I2C_SLAVE_ADDR, d, n, false, 20000);
    return r == (int)n ? 0 : -1;
}

/* ---------------- Internal temperature sensor (ADC channel 4) ------------- */
static int hal_temp(int16_t *out)
{
    adc_select_input(4);
    uint16_t raw = adc_read();
    float v = (float)raw * 3.3f / 4096.0f;
    float t = 27.0f - (v - 0.706f) / 0.001721f;
    *out = (int16_t)(t * 100.0f + (t >= 0.0f ? 0.5f : -0.5f));
    return 0;
}

static const hal_ops_t ops = {
    .temp_centi = hal_temp,
    .uart_loop = hal_uart_loop,
    .spi_xfer = hal_spi_xfer,
    .i2c_write_reg = hal_i2c_write_reg,
    .i2c_read_reg = hal_i2c_read_reg,
};

void hal_rp2040_init(void)
{
    adc_init();
    adc_set_temp_sensor_enabled(true);
    uart_init_irq();
    spi_setup();
    i2c_setup();
}

const hal_ops_t *hal_rp2040_ops(void)
{
    return &ops;
}
