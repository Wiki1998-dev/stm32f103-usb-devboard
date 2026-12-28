#ifndef TICK_H
#define TICK_H

#include <stdbool.h>
#include <stdint.h>

/* Starts the 1 ms time base. Call again after every change of the core clock. */
void tick_init(uint32_t core_hz);

/* Milliseconds since start, wraps after 49.7 days. */
uint32_t tick_ms(void);

void tick_delay(uint32_t ms);

/* True once `ms` milliseconds have passed since `start`; safe across the wrap. */
static inline bool tick_expired(uint32_t start, uint32_t ms)
{
    return (uint32_t)(tick_ms() - start) >= ms;
}

#endif
