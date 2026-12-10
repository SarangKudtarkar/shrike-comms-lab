#ifndef CAN_SIM_H
#define CAN_SIM_H
#include <stddef.h>
#include <stdint.h>

/* Software model of a classic CAN 2.0A data frame (11-bit ID, up to 8 bytes).
 * The RP2040 has no CAN controller; this models what one does on the wire:
 * frame layout, CRC-15, bit stuffing and bitwise arbitration. */
typedef struct {
    uint16_t id;      /* 11 bit */
    uint8_t dlc;      /* 0..8 */
    uint8_t data[8];
} can_frame_t;

/* CRC-15 (poly 0x4599) over one bit per byte (values 0/1). */
uint16_t can_crc15(const uint8_t *bits, size_t n);
/* Frame bits SOF..CRC sequence, before stuffing. Returns bit count or 0. */
size_t can_frame_bits(const can_frame_t *f, uint8_t *bits, size_t cap, uint16_t *crc_out);
/* After 5 equal bits insert one opposite bit. Returns output count or 0. */
size_t can_stuff(const uint8_t *in, size_t n, uint8_t *out, size_t cap);
/* frame_bits + stuff. Returns stuffed bit count or 0. */
size_t can_encode(const can_frame_t *f, uint8_t *out, size_t cap, uint16_t *crc_out);
/* Bitwise arbitration on 11-bit IDs: dominant (0) wins.
 * Returns 0 if A wins, 1 if B wins, -1 if IDs are identical.
 * *lost_bit receives the ID bit index (10..0) where the loser dropped out. */
int can_arbitrate(uint16_t a, uint16_t b, int *lost_bit);

#endif
