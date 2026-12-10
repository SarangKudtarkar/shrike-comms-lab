/* Host-side unit tests for the portable firmware core. */
#include "can_sim.h"
#include "cmd.h"
#include "crc16.h"
#include "proto.h"
#include "ringbuf.h"

#include <stdio.h>
#include <string.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void test_crc(void)
{
    CHECK(crc16_ccitt((const uint8_t *)"123456789", 9, 0xFFFF) == 0x29B1);
    uint16_t a = crc16_ccitt((const uint8_t *)"1234", 4, 0xFFFF);
    CHECK(crc16_ccitt((const uint8_t *)"56789", 5, a) == 0x29B1); /* chaining */
}

static void test_ringbuf(void)
{
    uint8_t st[8], b;
    ringbuf_t rb;
    uint8_t bad[6];
    CHECK(!ringbuf_init(&rb, bad, 6));
    CHECK(ringbuf_init(&rb, st, 8));
    CHECK(!ringbuf_pop(&rb, &b));
    for (uint8_t i = 0; i < 8; i++) CHECK(ringbuf_push(&rb, i));
    CHECK(!ringbuf_push(&rb, 99));
    CHECK(ringbuf_count(&rb) == 8);
    for (uint8_t i = 0; i < 8; i++) { CHECK(ringbuf_pop(&rb, &b)); CHECK(b == i); }
    int ok = 1;
    for (int i = 0; i < 1000; i++) { /* wrap-around */
        ok &= ringbuf_push(&rb, (uint8_t)i);
        ok &= ringbuf_pop(&rb, &b) && b == (uint8_t)i;
    }
    CHECK(ok);
}

static int feed_all(proto_parser_t *p, const uint8_t *d, size_t n)
{
    int last = 0;
    for (size_t i = 0; i < n; i++) last = proto_feed(p, d[i]);
    return last;
}

static void test_proto(void)
{
    proto_msg_t m = { .cmd = 0x01, .len = 5 };
    memcpy(m.payload, "hello", 5);
    uint8_t f[PROTO_MAX_FRAME];
    size_t n = proto_encode(&m, f, sizeof f);
    CHECK(n == 10);

    proto_parser_t p;
    proto_parser_init(&p);
    CHECK(feed_all(&p, f, n - 1) == 0);
    CHECK(proto_feed(&p, f[n - 1]) == 1);
    CHECK(p.msg.cmd == 1 && p.msg.len == 5 && !memcmp(p.msg.payload, "hello", 5));

    f[4] ^= 0x10; /* corrupt payload */
    CHECK(feed_all(&p, f, n) == -1);
    CHECK(p.err_crc == 1);
    f[4] ^= 0x10;
    CHECK(feed_all(&p, f, n) == 1); /* recovers on next good frame */

    uint8_t junk[] = { 0x00, 0x11, 0x22 }; /* garbage without SOF is ignored */
    CHECK(feed_all(&p, junk, sizeof junk) == 0);
    CHECK(feed_all(&p, f, n) == 1);

    CHECK(proto_feed(&p, PROTO_SOF) == 0);
    CHECK(proto_feed(&p, 0xFF) == -1); /* length too large */
    CHECK(p.err_len == 1);

    proto_feed(&p, PROTO_SOF); /* half frame, then idle reset */
    proto_feed(&p, 3);
    proto_parser_reset(&p);
    CHECK(feed_all(&p, f, n) == 1);

    proto_msg_t big = { .cmd = 1, .len = 64 };
    CHECK(proto_encode(&big, f, sizeof f) == PROTO_MAX_FRAME);
    CHECK(proto_encode(&big, f, 10) == 0);
    big.len = 65;
    CHECK(proto_encode(&big, f, sizeof f) == 0);
}

static void test_can(void)
{
    uint8_t in5z[5] = { 0, 0, 0, 0, 0 }, out[16];
    CHECK(can_stuff(in5z, 5, out, sizeof out) == 6 && out[5] == 1);
    uint8_t in6o[6] = { 1, 1, 1, 1, 1, 1 };
    size_t n = can_stuff(in6o, 6, out, sizeof out);
    CHECK(n == 7 && out[5] == 0 && out[6] == 1);

    can_frame_t f = { .id = 0x123, .dlc = 3, .data = { 0xDE, 0xAD, 0xBE } };
    uint8_t bits[128];
    uint16_t crc = 0;
    size_t nb = can_frame_bits(&f, bits, sizeof bits, &crc);
    CHECK(nb == 1 + 11 + 3 + 4 + 24 + 15);
    CHECK(can_crc15(bits, nb) == 0); /* CRC residue property: frame + crc -> 0 */

    int ok = 1;
    for (unsigned id = 0; id <= 0x7FF; id += 37) { /* no 6 equal bits in a row */
        can_frame_t g = { .id = (uint16_t)id, .dlc = 8 };
        memset(g.data, id & 1 ? 0xFF : 0x00, 8);
        uint8_t st[160];
        size_t sn = can_encode(&g, st, sizeof st, NULL);
        ok &= sn > 0;
        int run = 1;
        for (size_t i = 1; i < sn; i++) {
            run = st[i] == st[i - 1] ? run + 1 : 1;
            ok &= run <= 5;
        }
    }
    CHECK(ok);
    f.id = 0x800;
    CHECK(can_encode(&f, out, sizeof out, NULL) == 0);

    int lost = -1;
    CHECK(can_arbitrate(0x100, 0x200, &lost) == 0 && lost == 9);
    CHECK(can_arbitrate(0x200, 0x100, &lost) == 1 && lost == 9);
    CHECK(can_arbitrate(0x7FF, 0x7FE, &lost) == 1 && lost == 0);
    CHECK(can_arbitrate(0x123, 0x123, &lost) == -1);
}

static int st_temp(int16_t *o) { *o = -1234; return 0; }
static int st_spi(const uint8_t *tx, uint8_t *rx, size_t n) { memcpy(rx, tx, n); return 0; }

static void test_cmd(void)
{
    static const hal_ops_t ops = { .temp_centi = st_temp, .spi_xfer = st_spi };
    proto_msg_t q = { .cmd = CMD_PING, .len = 3 }, r;
    memcpy(q.payload, "abc", 3);
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.cmd == (CMD_PING | CMD_RESP_FLAG) && r.len == 4 && r.payload[0] == ST_OK);
    CHECK(!memcmp(&r.payload[1], "abc", 3));

    q.len = 64;
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_BAD_ARG);

    q.cmd = 0x7F; q.len = 0;
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_UNKNOWN_CMD);

    q.cmd = CMD_SPI_LOOP; q.len = 0;
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_BAD_ARG);

    q.cmd = CMD_TEMP;
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_OK && (int16_t)((r.payload[1] << 8) | r.payload[2]) == -1234);

    q.cmd = CMD_UART_LOOP; q.len = 2; /* no uart hook -> hardware failure */
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_HW_FAIL);

    q.cmd = CMD_CAN_ARB; q.len = 4;
    q.payload[0] = 1; q.payload[1] = 0; q.payload[2] = 2; q.payload[3] = 0;
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_OK && r.payload[1] == 0 && r.payload[2] == 9);

    q.cmd = CMD_VERSION; q.len = 0;
    cmd_dispatch(&q, &r, &ops);
    CHECK(r.payload[0] == ST_OK && !memcmp(&r.payload[1], "shrike", 6));
}

int main(void)
{
    test_crc();
    test_ringbuf();
    test_proto();
    test_can();
    test_cmd();
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
