/* Software stand-in for the board: a pseudo-terminal running the SAME protocol
 * parser and command dispatcher as the firmware, with fake hardware behind it.
 * Lets you run the whole host toolchain and regression before flashing. */
#define _GNU_SOURCE
#include "cmd.h"
#include "proto.h"

#include <pty.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static volatile sig_atomic_t stop;
static int bug_spi;
static uint8_t regs[256];

static void on_sig(int s) { (void)s; stop = 1; }

static int sim_temp(int16_t *o) { *o = 2512; return 0; }
static int sim_uart(const uint8_t *tx, size_t n, uint8_t *rx, size_t *rn)
{
    memcpy(rx, tx, n);
    *rn = n;
    return 0;
}
static int sim_spi(const uint8_t *tx, uint8_t *rx, size_t n)
{
    memcpy(rx, tx, n);
    if (bug_spi && n) rx[n - 1] ^= 0x01; /* injected fault for the defect-report demo */
    return 0;
}
static int sim_i2c_w(uint8_t reg, const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++) regs[(uint8_t)(reg + i)] = d[i];
    return 0;
}
static int sim_i2c_r(uint8_t reg, uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++) d[i] = regs[(uint8_t)(reg + i)];
    return 0;
}

int main(int argc, char **argv)
{
    const char *link = "/tmp/shrike_sim_tty";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--link") && i + 1 < argc) link = argv[++i];
        else if (!strcmp(argv[i], "--bug-spi")) bug_spi = 1;
        else { fprintf(stderr, "usage: device_sim [--link path] [--bug-spi]\n"); return 4; }
    }

    int m, s;
    char name[128];
    if (openpty(&m, &s, name, NULL, NULL) < 0) { perror("openpty"); return 1; }
    struct termios t;
    tcgetattr(s, &t);
    cfmakeraw(&t);
    tcsetattr(s, TCSANOW, &t);
    unlink(link);
    if (symlink(name, link) < 0) { perror("symlink"); return 1; }

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sig; /* no SA_RESTART: read() must return on a signal */
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    static const hal_ops_t ops = { sim_temp, sim_uart, sim_spi, sim_i2c_w, sim_i2c_r };
    proto_parser_t p;
    proto_msg_t resp;
    uint8_t out[PROTO_MAX_FRAME], c;
    proto_parser_init(&p);
    printf("sim ready: %s -> %s%s\n", link, name, bug_spi ? " (bug-spi injected)" : "");
    fflush(stdout);

    while (!stop) {
        ssize_t k = read(m, &c, 1);
        if (k <= 0) continue;
        if (proto_feed(&p, c) == 1) {
            cmd_dispatch(&p.msg, &resp, &ops);
            size_t n = proto_encode(&resp, out, sizeof out);
            if (n && write(m, out, n) < 0) { /* client gone */ }
        }
    }
    unlink(link);
    return 0;
}
