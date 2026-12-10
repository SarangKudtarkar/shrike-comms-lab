/* Linux command-line client: termios serial port + poll() + framed protocol. */
#define _GNU_SOURCE
#include "can_sim.h"
#include "cmd.h"
#include "proto.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

enum { EXIT_OK = 0, EXIT_DEVICE = 2, EXIT_TRANSPORT = 3, EXIT_USAGE = 4, EXIT_OPEN = 5 };

static int64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}

static int hexval(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int hex_parse(const char *s, uint8_t *out, size_t cap)
{
    size_t n = 0;
    while (*s) {
        if (*s == ' ' || *s == ':' || *s == '_') { s++; continue; }
        int hi = hexval(s[0]), lo = hexval(s[1]);
        if (hi < 0 || lo < 0 || n >= cap) return -1;
        out[n++] = (uint8_t)((hi << 4) | lo);
        s += 2;
    }
    return (int)n;
}

static void hex_print(const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++) printf("%02x", d[i]);
}

static int serial_open(const char *path)
{
    int fd = open(path, O_RDWR | O_NOCTTY);
    if (fd < 0) return -1;
    struct termios t;
    if (tcgetattr(fd, &t) == 0) {
        cfmakeraw(&t);
        cfsetispeed(&t, B115200);
        cfsetospeed(&t, B115200);
        t.c_cc[VMIN] = 0;
        t.c_cc[VTIME] = 0;
        tcsetattr(fd, TCSANOW, &t);
        tcflush(fd, TCIOFLUSH);
    }
    return fd;
}

/* returns 0 ok, -1 write/encode error, -3 timeout */
static int transact(int fd, uint8_t cmd, const uint8_t *pl, size_t n,
                    proto_msg_t *resp, int timeout_ms)
{
    proto_msg_t req;
    uint8_t out[PROTO_MAX_FRAME];
    if (n > PROTO_MAX_PAYLOAD) return -1;
    req.cmd = cmd;
    req.len = (uint8_t)n;
    if (n) memcpy(req.payload, pl, n);
    size_t len = proto_encode(&req, out, sizeof out);
    if (!len) return -1;

    tcflush(fd, TCIFLUSH);
    for (size_t off = 0; off < len;) {
        ssize_t w = write(fd, out + off, len - off);
        if (w < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            return -1;
        }
        off += (size_t)w;
    }

    proto_parser_t p;
    proto_parser_init(&p);
    int64_t deadline = now_us() + (int64_t)timeout_ms * 1000;
    for (;;) {
        int64_t left = deadline - now_us();
        if (left <= 0) return -3;
        struct pollfd pf = { .fd = fd, .events = POLLIN, .revents = 0 };
        int pr = poll(&pf, 1, (int)(left / 1000) + 1);
        if (pr < 0 && errno == EINTR) continue;
        if (pr <= 0) continue;
        uint8_t buf[128];
        ssize_t k = read(fd, buf, sizeof buf);
        if (k <= 0) continue;
        for (ssize_t i = 0; i < k; i++) {
            if (proto_feed(&p, buf[i]) == 1 && p.msg.cmd == (uint8_t)(cmd | CMD_RESP_FLAG)) {
                *resp = p.msg;
                return 0;
            }
        }
    }
}

static int call(int fd, const char *name, uint8_t cmd, const uint8_t *pl, size_t n,
                int tmo, proto_msg_t *r)
{
    int rc = transact(fd, cmd, pl, n, r, tmo);
    if (rc == -3) { printf("FAIL %s timeout\n", name); return EXIT_TRANSPORT; }
    if (rc != 0)  { printf("FAIL %s transport_error\n", name); return EXIT_TRANSPORT; }
    if (r->len < 1) { printf("FAIL %s empty_response\n", name); return EXIT_DEVICE; }
    if (r->payload[0] != ST_OK) {
        printf("FAIL %s status=%u data=", name, r->payload[0]);
        hex_print(&r->payload[1], (size_t)r->len - 1);
        printf("\n");
        return EXIT_DEVICE;
    }
    return EXIT_OK;
}

static void usage(void)
{
    puts("usage: shrike_cli [-p port] [-t timeout_ms] <command> [args]\n"
         "  ping [text]            echo test\n"
         "  version                firmware version\n"
         "  temp                   RP2040 internal temperature\n"
         "  uart <text>            UART0 loopback (wire TX to RX)\n"
         "  spi <hex>              SPI loopback (wire MOSI to MISO)\n"
         "  i2c <reg_hex> <hex>    I2C write then read back (master I2C0 -> slave I2C1)\n"
         "  can-crc <id_hex> <data_hex>   CAN frame CRC-15, checked against the host\n"
         "  can-arb <idA_hex> <idB_hex>   CAN arbitration model\n"
         "  raw <cmd_hex> [hex]    send any command\n"
         "  bench [n]              round-trip timing of n pings\n"
         "exit: 0 ok, 2 device error/mismatch, 3 transport/timeout, 4 usage, 5 open failed");
}

int main(int argc, char **argv)
{
    const char *port = "/dev/ttyACM0";
    int tmo = 500, i = 1;
    for (; i < argc; i++) {
        if (!strcmp(argv[i], "-p") && i + 1 < argc) port = argv[++i];
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) tmo = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { usage(); return 0; }
        else break;
    }
    if (i >= argc) { usage(); return EXIT_USAGE; }
    const char *cmd = argv[i++];
    int nargs = argc - i;
    char **a = argv + i;

    int fd = serial_open(port);
    if (fd < 0) { fprintf(stderr, "cannot open %s: %s\n", port, strerror(errno)); return EXIT_OPEN; }

    proto_msg_t r;
    uint8_t pl[PROTO_MAX_PAYLOAD];
    int rc;

    if (!strcmp(cmd, "ping")) {
        const char *txt = nargs >= 1 ? a[0] : "ping";
        size_t n = strlen(txt);
        if (n > PROTO_MAX_PAYLOAD) return EXIT_USAGE;
        memcpy(pl, txt, n);
        if ((rc = call(fd, "ping", CMD_PING, pl, n, tmo, &r))) return rc;
        printf("OK ping data="); hex_print(&r.payload[1], (size_t)r.len - 1); printf("\n");
    } else if (!strcmp(cmd, "version")) {
        if ((rc = call(fd, "version", CMD_VERSION, NULL, 0, tmo, &r))) return rc;
        printf("OK version text=%.*s\n", r.len - 1, (const char *)&r.payload[1]);
    } else if (!strcmp(cmd, "temp")) {
        if ((rc = call(fd, "temp", CMD_TEMP, NULL, 0, tmo, &r))) return rc;
        int16_t c = (int16_t)(((uint16_t)r.payload[1] << 8) | r.payload[2]);
        printf("OK temp centi=%d temp_c=%.2f\n", c, c / 100.0);
    } else if (!strcmp(cmd, "uart")) {
        if (nargs < 1) return EXIT_USAGE;
        size_t n = strlen(a[0]);
        if (n > PROTO_MAX_PAYLOAD) return EXIT_USAGE;
        memcpy(pl, a[0], n);
        if ((rc = call(fd, "uart", CMD_UART_LOOP, pl, n, tmo, &r))) return rc;
        size_t got = (size_t)r.len - 1;
        int match = got == n && !memcmp(&r.payload[1], pl, n);
        printf("%s uart tx=", match ? "OK" : "FAIL"); hex_print(pl, n);
        printf(" rx="); hex_print(&r.payload[1], got); printf(" match=%d\n", match);
        return match ? EXIT_OK : EXIT_DEVICE;
    } else if (!strcmp(cmd, "spi")) {
        if (nargs < 1) return EXIT_USAGE;
        int n = hex_parse(a[0], pl, sizeof pl);
        if (n < 0) return EXIT_USAGE;
        if ((rc = call(fd, "spi", CMD_SPI_LOOP, pl, (size_t)n, tmo, &r))) return rc;
        int match = (size_t)(r.len - 1) == (size_t)n && !memcmp(&r.payload[1], pl, (size_t)n);
        printf("%s spi tx=", match ? "OK" : "FAIL"); hex_print(pl, (size_t)n);
        printf(" rx="); hex_print(&r.payload[1], (size_t)r.len - 1); printf(" match=%d\n", match);
        return match ? EXIT_OK : EXIT_DEVICE;
    } else if (!strcmp(cmd, "i2c")) {
        if (nargs < 2) return EXIT_USAGE;
        uint8_t reg;
        uint8_t d[PROTO_MAX_PAYLOAD];
        if (hex_parse(a[0], &reg, 1) != 1) return EXIT_USAGE;
        int n = hex_parse(a[1], d, sizeof d - 1);
        if (n < 1) return EXIT_USAGE;
        pl[0] = reg;
        memcpy(pl + 1, d, (size_t)n);
        if ((rc = call(fd, "i2c", CMD_I2C_SELFTEST, pl, (size_t)n + 1, tmo, &r))) return rc;
        int match = (size_t)(r.len - 1) == (size_t)n && !memcmp(&r.payload[1], d, (size_t)n);
        printf("%s i2c reg=%02x wrote=", match ? "OK" : "FAIL", reg); hex_print(d, (size_t)n);
        printf(" read="); hex_print(&r.payload[1], (size_t)r.len - 1); printf(" match=%d\n", match);
        return match ? EXIT_OK : EXIT_DEVICE;
    } else if (!strcmp(cmd, "can-crc")) {
        if (nargs < 2) return EXIT_USAGE;
        uint8_t d[8];
        int n = hex_parse(a[1], d, sizeof d);
        unsigned id = (unsigned)strtoul(a[0], NULL, 16);
        if (n < 0) return EXIT_USAGE;
        pl[0] = (uint8_t)(id >> 8); pl[1] = (uint8_t)id; pl[2] = (uint8_t)n;
        memcpy(pl + 3, d, (size_t)n);
        if ((rc = call(fd, "can-crc", CMD_CAN_CRC, pl, 3 + (size_t)n, tmo, &r))) return rc;
        unsigned crc = ((unsigned)r.payload[1] << 8) | r.payload[2];
        unsigned bits = r.payload[3];
        can_frame_t f = { .id = (uint16_t)id, .dlc = (uint8_t)n };
        uint8_t st[160];
        uint16_t lcrc = 0;
        memcpy(f.data, d, (size_t)n);
        size_t lb = can_encode(&f, st, sizeof st, &lcrc);
        int match = lb && lcrc == crc && lb == bits;
        printf("%s can-crc id=%03x dlc=%d crc15=%04x stuffed_bits=%u local_match=%d\n",
               match ? "OK" : "FAIL", id, n, crc, bits, match);
        return match ? EXIT_OK : EXIT_DEVICE;
    } else if (!strcmp(cmd, "can-arb")) {
        if (nargs < 2) return EXIT_USAGE;
        unsigned x = (unsigned)strtoul(a[0], NULL, 16), y = (unsigned)strtoul(a[1], NULL, 16);
        pl[0] = (uint8_t)(x >> 8); pl[1] = (uint8_t)x; pl[2] = (uint8_t)(y >> 8); pl[3] = (uint8_t)y;
        if ((rc = call(fd, "can-arb", CMD_CAN_ARB, pl, 4, tmo, &r))) return rc;
        printf("OK can-arb winner=%c lost_bit=%u\n", r.payload[1] ? 'B' : 'A', r.payload[2]);
    } else if (!strcmp(cmd, "raw")) {
        if (nargs < 1) return EXIT_USAGE;
        uint8_t c;
        if (hex_parse(a[0], &c, 1) != 1) return EXIT_USAGE;
        int n = nargs >= 2 ? hex_parse(a[1], pl, sizeof pl) : 0;
        if (n < 0) return EXIT_USAGE;
        if ((rc = call(fd, "raw", c, pl, (size_t)n, tmo, &r))) return rc;
        printf("OK raw status=0 data="); hex_print(&r.payload[1], (size_t)r.len - 1); printf("\n");
    } else if (!strcmp(cmd, "bench")) {
        int n = nargs >= 1 ? atoi(a[0]) : 100, ok = 0;
        int64_t mn = INT64_MAX, mx = 0, sum = 0;
        memcpy(pl, "benchmark", 9);
        for (int k = 0; k < n; k++) {
            int64_t t0 = now_us();
            if (transact(fd, CMD_PING, pl, 9, &r, tmo) == 0 && r.payload[0] == ST_OK) {
                int64_t dt = now_us() - t0;
                ok++; sum += dt;
                if (dt < mn) mn = dt;
                if (dt > mx) mx = dt;
            }
        }
        printf("%s bench n=%d ok=%d min_us=%lld avg_us=%lld max_us=%lld\n",
               ok == n && n > 0 ? "OK" : "FAIL", n, ok, (long long)(ok ? mn : 0),
               (long long)(ok ? sum / ok : 0), (long long)mx);
        return ok == n && n > 0 ? EXIT_OK : EXIT_DEVICE;
    } else {
        usage();
        return EXIT_USAGE;
    }
    close(fd);
    return EXIT_OK;
}
