#ifndef CMD_H
#define CMD_H
#include "proto.h"
#include <stddef.h>
#include <stdint.h>

#define CMD_VERSION_STR "shrike-comms-lab 1.0.0"
#define CMD_RESP_FLAG 0x80u

enum {
    CMD_PING = 0x01,        /* payload echoed back (max 63 bytes)            */
    CMD_VERSION = 0x02,     /* firmware version string                       */
    CMD_TEMP = 0x03,        /* RP2040 internal sensor, int16 centi-degC      */
    CMD_UART_LOOP = 0x10,   /* send via UART0, read back (TX wired to RX)    */
    CMD_SPI_LOOP = 0x11,    /* full-duplex SPI transfer (MOSI wired to MISO) */
    CMD_I2C_SELFTEST = 0x12,/* payload: reg, data... -> write then read back */
    CMD_CAN_CRC = 0x20,     /* payload: id_hi id_lo dlc data...              */
    CMD_CAN_ARB = 0x21      /* payload: idA_hi idA_lo idB_hi idB_lo          */
};

enum { ST_OK = 0, ST_BAD_ARG = 1, ST_HW_FAIL = 2, ST_UNKNOWN_CMD = 3, ST_TIMEOUT = 4 };

/* Hardware abstraction: the RP2040 build and the Linux simulator each supply
 * their own implementation, so the command logic is identical in both. */
typedef struct {
    int (*temp_centi)(int16_t *out);
    int (*uart_loop)(const uint8_t *tx, size_t n, uint8_t *rx, size_t *rx_n);
    int (*spi_xfer)(const uint8_t *tx, uint8_t *rx, size_t n);
    int (*i2c_write_reg)(uint8_t reg, const uint8_t *d, size_t n);
    int (*i2c_read_reg)(uint8_t reg, uint8_t *d, size_t n);
} hal_ops_t;

/* Response payload is always: status byte, then command-specific data. */
void cmd_dispatch(const proto_msg_t *req, proto_msg_t *resp, const hal_ops_t *hal);

#endif
