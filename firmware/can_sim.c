#include "can_sim.h"

uint16_t can_crc15(const uint8_t *bits, size_t n)
{
    uint16_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        uint16_t nxt = (uint16_t)((bits[i] & 1u) ^ ((crc >> 14) & 1u));
        crc = (uint16_t)((crc << 1) & 0x7FFFu);
        if (nxt)
            crc ^= 0x4599u;
    }
    return crc;
}

size_t can_frame_bits(const can_frame_t *f, uint8_t *bits, size_t cap, uint16_t *crc_out)
{
    if (f->dlc > 8 || f->id > 0x7FF || cap < 98)
        return 0;
    size_t n = 0;
    bits[n++] = 0; /* SOF (dominant) */
    for (int i = 10; i >= 0; i--)
        bits[n++] = (uint8_t)((f->id >> i) & 1u);
    bits[n++] = 0; /* RTR */
    bits[n++] = 0; /* IDE */
    bits[n++] = 0; /* r0 */
    for (int i = 3; i >= 0; i--)
        bits[n++] = (uint8_t)((f->dlc >> i) & 1u);
    for (unsigned b = 0; b < f->dlc; b++)
        for (int i = 7; i >= 0; i--)
            bits[n++] = (uint8_t)((f->data[b] >> i) & 1u);
    uint16_t crc = can_crc15(bits, n);
    for (int i = 14; i >= 0; i--)
        bits[n++] = (uint8_t)((crc >> i) & 1u);
    if (crc_out)
        *crc_out = crc;
    return n;
}

size_t can_stuff(const uint8_t *in, size_t n, uint8_t *out, size_t cap)
{
    size_t o = 0;
    int run = 0;
    uint8_t last = 2;
    for (size_t i = 0; i < n; i++) {
        if (o >= cap)
            return 0;
        out[o++] = in[i];
        if (in[i] == last) {
            run++;
        } else {
            run = 1;
            last = in[i];
        }
        if (run == 5) {
            if (o >= cap)
                return 0;
            out[o++] = (uint8_t)!in[i];
            last = (uint8_t)!in[i];
            run = 1;
        }
    }
    return o;
}

size_t can_encode(const can_frame_t *f, uint8_t *out, size_t cap, uint16_t *crc_out)
{
    uint8_t raw[128];
    size_t n = can_frame_bits(f, raw, sizeof raw, crc_out);
    if (n == 0)
        return 0;
    return can_stuff(raw, n, out, cap);
}

int can_arbitrate(uint16_t a, uint16_t b, int *lost_bit)
{
    for (int i = 10; i >= 0; i--) {
        int ba = (a >> i) & 1, bb = (b >> i) & 1;
        if (ba != bb) {
            if (lost_bit)
                *lost_bit = i;
            return ba == 0 ? 0 : 1;
        }
    }
    return -1;
}
