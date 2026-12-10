#ifndef PROTO_H
#define PROTO_H
#include <stddef.h>
#include <stdint.h>

/* Frame:  SOF(0xA5) | LEN | CMD | PAYLOAD[LEN] | CRC16_HI | CRC16_LO
 * CRC-16/CCITT-FALSE over LEN, CMD and PAYLOAD. LEN is 0..PROTO_MAX_PAYLOAD. */
#define PROTO_SOF 0xA5u
#define PROTO_MAX_PAYLOAD 64u
#define PROTO_MAX_FRAME (PROTO_MAX_PAYLOAD + 5u)

typedef struct {
    uint8_t cmd;
    uint8_t len;
    uint8_t payload[PROTO_MAX_PAYLOAD];
} proto_msg_t;

typedef enum { PS_SOF, PS_LEN, PS_CMD, PS_PAYLOAD, PS_CRC_HI, PS_CRC_LO } proto_state_t;

typedef struct {
    proto_state_t st;
    proto_msg_t msg;
    uint8_t idx;
    uint16_t crc;
    uint16_t crc_rx;
    uint32_t err_crc;
    uint32_t err_len;
} proto_parser_t;

void proto_parser_init(proto_parser_t *p);
/* Drop any half-received frame (call after an inter-byte timeout). */
void proto_parser_reset(proto_parser_t *p);
/* Feed one byte. Returns 1 when a valid frame is in p->msg, -1 when a frame
 * was rejected (bad length or CRC), 0 otherwise. */
int proto_feed(proto_parser_t *p, uint8_t byte);
/* Encode into out; returns bytes written, or 0 if invalid or cap too small. */
size_t proto_encode(const proto_msg_t *m, uint8_t *out, size_t cap);

#endif
