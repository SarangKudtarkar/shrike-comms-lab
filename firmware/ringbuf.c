#include "ringbuf.h"

/* Compiler barrier: the element must be written before the index moves. */
#define RB_BARRIER() __asm__ volatile("" ::: "memory")

bool ringbuf_init(ringbuf_t *rb, uint8_t *storage, size_t size)
{
    if (!rb || !storage || size < 2 || (size & (size - 1)) != 0)
        return false;
    rb->buf = storage;
    rb->mask = size - 1;
    rb->head = 0;
    rb->tail = 0;
    return true;
}

bool ringbuf_push(ringbuf_t *rb, uint8_t b)
{
    size_t h = rb->head;
    if (h - rb->tail > rb->mask)
        return false; /* full */
    rb->buf[h & rb->mask] = b;
    RB_BARRIER();
    rb->head = h + 1;
    return true;
}

bool ringbuf_pop(ringbuf_t *rb, uint8_t *b)
{
    size_t t = rb->tail;
    if (t == rb->head)
        return false; /* empty */
    *b = rb->buf[t & rb->mask];
    RB_BARRIER();
    rb->tail = t + 1;
    return true;
}

size_t ringbuf_count(const ringbuf_t *rb)
{
    return rb->head - rb->tail;
}
