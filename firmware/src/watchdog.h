#ifndef WATCHDOG_H
#define WATCHDOG_H

#include <stdbool.h>
#include <stdint.h>

/* Starts the independent watchdog. It cannot be stopped again. */
bool watchdog_start(uint32_t period_ms);

void watchdog_feed(void);

#endif
