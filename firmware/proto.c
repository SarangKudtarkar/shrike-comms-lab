#include "proto.h"
#include "crc16.h"
#include <string.h>

void proto_parser_init(proto_parser_t *p)
{
    memset(p, 0, sizeof *p);
    p->st = PS_SOF;
}

void proto_parser_reset(proto_parser_t *p)
{
    p->st = PS_SOF;
    p->idx = 0;
}

int proto_feed(proto_parser_t *p, uint8_t b)
{
    switch (p->st) {
    case PS_SOF:
        if (b == PROTO_SOF)
            p->st = PS_LEN;
        return 0;
    case PS_LEN:
        if (b > PROTO_MAX_PAYLOAD) {
            p->err_len++;
            p->st = PS_SOF;
            return -1;
        }
        p->msg.len = b;
        p->crc = crc16_ccitt(&b, 1, 0xFFFFu);
        p->st = PS_CMD;
        return 0;
    case PS_CMD:
        p->msg.cmd = b;
        p->crc = crc16_ccitt(&b, 1, p->crc);
        p->idx = 0;
        p->st = p->msg.len ? PS_PAYLOAD : PS_CRC_HI;
        return 0;
    case PS_PAYLOAD:
        p->msg.payload[p->idx++] = b;
        p->crc = crc16_ccitt(&b, 1, p->crc);
        if (p->idx == p->msg.len)
            p->st = PS_CRC_HI;
        return 0;
    case PS_CRC_HI:
        p->crc_rx = (uint16_t)((uint16_t)b << 8);
        p->st = PS_CRC_LO;
        return 0;
    case PS_CRC_LO:
        p->crc_rx |= b;
        p->st = PS_SOF;
        if (p->crc_rx == p->crc)
            return 1;
        p->err_crc++;
        return -1;
    }
    p->st = PS_SOF;
    return -1;
}

size_t proto_encode(const proto_msg_t *m, uint8_t *out, size_t cap)
{
    size_t need = (size_t)m->len + 5u;
    if (m->len > PROTO_MAX_PAYLOAD || cap < need)
        return 0;
    out[0] = PROTO_SOF;
    out[1] = m->len;
    out[2] = m->cmd;
    memcpy(out + 3, m->payload, m->len);
    uint16_t crc = crc16_ccitt(out + 1, (size_t)m->len + 2u, 0xFFFFu);
    out[3 + m->len] = (uint8_t)(crc >> 8);
    out[4 + m->len] = (uint8_t)(crc & 0xFFu);
    return need;
}
