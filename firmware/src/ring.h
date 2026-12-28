#ifndef RING_H
#define RING_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f1xx.h"

/* Byte queue for exactly one producer and one consumer, for example an
   interrupt handler and the main loop. The indices run freely and wrap. */
typedef struct {
    uint8_t *data;
    uint32_t size; /* power of two */
    volatile uint32_t head;
    volatile uint32_t tail;
} ring_t;

#define RING_INIT(buffer) {(buffer), sizeof(buffer), 0u, 0u}

static inline uint32_t ring_used(const ring_t *r)
{
    return r->head - r->tail;
}

static inline uint32_t ring_free(const ring_t *r)
{
    return r->size - ring_used(r);
}

static inline bool ring_put(ring_t *r, uint8_t byte)
{
    uint32_t head = r->head;
    if ((head - r->tail) == r->size) {
        return false;
    }
    r->data[head & (r->size - 1u)] = byte;
    __DMB(); /* the byte must be visible before the index */
    r->head = head + 1u;
    return true;
}

static inline bool ring_get(ring_t *r, uint8_t *byte)
{
    uint32_t tail = r->tail;
    if (r->head == tail) {
        return false;
    }
    __DMB();
    *byte = r->data[tail & (r->size - 1u)];
    __DMB();
    r->tail = tail + 1u;
    return true;
}

#endif
