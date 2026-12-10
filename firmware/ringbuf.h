#ifndef RINGBUF_H
#define RINGBUF_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Single-producer / single-consumer byte ring buffer, safe between one ISR
 * (producer) and the main loop (consumer) on a single core.
 * Size must be a power of two. Indices run freely; count = head - tail. */
typedef struct {
    uint8_t *buf;
    size_t mask;
    volatile size_t head; /* written by producer only */
    volatile size_t tail; /* written by consumer only */
} ringbuf_t;

bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, size_t size);
bool ringbuf_push(ringbuf_t *rb, uint8_t b);
bool ringbuf_pop(ringbuf_t *rb, uint8_t *b);
size_t ringbuf_count(const ringbuf_t *rb);

#endif
