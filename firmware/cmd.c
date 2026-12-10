#include "cmd.h"
#include "can_sim.h"
#include <string.h>

static void set_status(proto_msg_t *r, uint8_t st)
{
    r->payload[0] = st;
}

void cmd_dispatch(const proto_msg_t *q, proto_msg_t *r, const hal_ops_t *h)
{
    r->cmd = (uint8_t)(q->cmd | CMD_RESP_FLAG);
    r->len = 1;
    set_status(r, ST_OK);

    switch (q->cmd) {
    case CMD_PING:
        if (q->len > PROTO_MAX_PAYLOAD - 1) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        memcpy(&r->payload[1], q->payload, q->len);
        r->len = (uint8_t)(1 + q->len);
        break;

    case CMD_VERSION: {
        size_t n = strlen(CMD_VERSION_STR);
        memcpy(&r->payload[1], CMD_VERSION_STR, n);
        r->len = (uint8_t)(1 + n);
        break;
    }

    case CMD_TEMP: {
        int16_t t = 0;
        if (!h->temp_centi || h->temp_centi(&t) != 0) {
            set_status(r, ST_HW_FAIL);
            break;
        }
        r->payload[1] = (uint8_t)((uint16_t)t >> 8);
        r->payload[2] = (uint8_t)((uint16_t)t & 0xFFu);
        r->len = 3;
        break;
    }

    case CMD_UART_LOOP: {
        uint8_t rx[32];
        size_t got = 0;
        if (q->len == 0 || q->len > sizeof rx) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        if (!h->uart_loop) {
            set_status(r, ST_HW_FAIL);
            break;
        }
        int rc = h->uart_loop(q->payload, q->len, rx, &got);
        if (got > sizeof rx)
            got = sizeof rx;
        memcpy(&r->payload[1], rx, got);
        r->len = (uint8_t)(1 + got);
        set_status(r, rc == 0 ? ST_OK : ST_TIMEOUT);
        break;
    }

    case CMD_SPI_LOOP: {
        uint8_t rx[PROTO_MAX_PAYLOAD - 1];
        if (q->len == 0 || q->len > sizeof rx) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        if (!h->spi_xfer || h->spi_xfer(q->payload, rx, q->len) != 0) {
            set_status(r, ST_HW_FAIL);
            break;
        }
        memcpy(&r->payload[1], rx, q->len);
        r->len = (uint8_t)(1 + q->len);
        break;
    }

    case CMD_I2C_SELFTEST: {
        uint8_t rb[32];
        size_t n = (size_t)q->len - 1u;
        if (q->len < 2 || n > sizeof rb) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        if (!h->i2c_write_reg || !h->i2c_read_reg ||
            h->i2c_write_reg(q->payload[0], &q->payload[1], n) != 0 ||
            h->i2c_read_reg(q->payload[0], rb, n) != 0) {
            set_status(r, ST_HW_FAIL);
            break;
        }
        memcpy(&r->payload[1], rb, n);
        r->len = (uint8_t)(1 + n);
        break;
    }

    case CMD_CAN_CRC: {
        can_frame_t f;
        uint8_t bits[160];
        uint16_t crc = 0;
        if (q->len < 3) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        f.id = (uint16_t)(((uint16_t)q->payload[0] << 8) | q->payload[1]);
        f.dlc = q->payload[2];
        if (f.dlc > 8 || q->len != 3u + f.dlc || f.id > 0x7FF) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        memset(f.data, 0, sizeof f.data);
        memcpy(f.data, &q->payload[3], f.dlc);
        size_t nb = can_encode(&f, bits, sizeof bits, &crc);
        if (nb == 0) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        r->payload[1] = (uint8_t)(crc >> 8);
        r->payload[2] = (uint8_t)(crc & 0xFFu);
        r->payload[3] = (uint8_t)nb;
        r->len = 4;
        break;
    }

    case CMD_CAN_ARB: {
        int lost = 0;
        if (q->len != 4) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        uint16_t a = (uint16_t)(((uint16_t)q->payload[0] << 8) | q->payload[1]);
        uint16_t b = (uint16_t)(((uint16_t)q->payload[2] << 8) | q->payload[3]);
        int w = (a > 0x7FF || b > 0x7FF) ? -1 : can_arbitrate(a, b, &lost);
        if (w < 0) {
            set_status(r, ST_BAD_ARG);
            break;
        }
        r->payload[1] = (uint8_t)w;
        r->payload[2] = (uint8_t)lost;
        r->len = 3;
        break;
    }

    default:
        set_status(r, ST_UNKNOWN_CMD);
        break;
    }
}
