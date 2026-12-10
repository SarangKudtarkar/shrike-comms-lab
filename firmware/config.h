#ifndef CONFIG_H
#define CONFIG_H
/*
 * PIN MAP. These are generic RP2040 defaults chosen because each pin supports
 * the needed function. The Shrike Lite wires several RP2040 GPIOs to its FPGA,
 * so CHECK the Shrike Lite pinout and change any pin below that is not
 * broken out or is used by the FPGA link. Nothing else needs to change.
 *
 * Jumper wires for the self tests:
 *   UART : UART_TX_PIN  <-> UART_RX_PIN
 *   SPI  : SPI_MOSI_PIN <-> SPI_MISO_PIN
 *   I2C  : I2C_MASTER_SDA <-> I2C_SLAVE_SDA, I2C_MASTER_SCL <-> I2C_SLAVE_SCL
 */
#define UART_ID        uart0
#define UART_IRQ       UART0_IRQ
#define UART_BAUD      115200
#define UART_TX_PIN    0
#define UART_RX_PIN    1

/* RS485/RS422 transceiver driver-enable pin; -1 = not used. */
#define RS485_DE_PIN   (-1)

#define SPI_ID         spi0
#define SPI_BAUD       1000000
#define SPI_MISO_PIN   16
#define SPI_CS_PIN     17
#define SPI_SCK_PIN    18
#define SPI_MOSI_PIN   19

#define I2C_BAUD       100000
#define I2C_MASTER_ID  i2c0
#define I2C_MASTER_SDA 4
#define I2C_MASTER_SCL 5
#define I2C_SLAVE_ID   i2c1
#define I2C_SLAVE_IRQ  I2C1_IRQ
#define I2C_SLAVE_SDA  6
#define I2C_SLAVE_SCL  7
#define I2C_SLAVE_ADDR 0x42

#endif
