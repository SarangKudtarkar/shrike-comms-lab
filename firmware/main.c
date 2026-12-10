/* shrike-comms-lab firmware: framed command protocol over USB CDC.
 * Host <-> board link is the USB-C port (shows up as /dev/ttyACM0 on Linux).
 * No printf: stdout carries binary frames only. */
#include "cmd.h"
#include "hal_rp2040.h"
#include "proto.h"

#include "pico/stdlib.h"

#define IDLE_RESET_US 50000u

int main(void)
{
    stdio_init_all();
    hal_rp2040_init();

    proto_parser_t parser;
    proto_msg_t resp;
    uint8_t out[PROTO_MAX_FRAME];
    uint32_t last_rx_us = time_us_32();

    proto_parser_init(&parser);

    for (;;) {
        int c = getchar_timeout_us(200);
        if (c == PICO_ERROR_TIMEOUT) {
            /* drop a half-received frame after 50 ms of silence */
            if (parser.st != PS_SOF && (time_us_32() - last_rx_us) > IDLE_RESET_US)
                proto_parser_reset(&parser);
            continue;
        }
        last_rx_us = time_us_32();
        if (proto_feed(&parser, (uint8_t)c) == 1) {
            cmd_dispatch(&parser.msg, &resp, hal_rp2040_ops());
            size_t n = proto_encode(&resp, out, sizeof out);
            for (size_t i = 0; i < n; i++)
                putchar_raw(out[i]);
            stdio_flush();
        }
    }
}
