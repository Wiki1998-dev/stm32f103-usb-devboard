#ifndef CONSOLE_H
#define CONSOLE_H

#include <stdbool.h>
#include <stdint.h>

#include "port.h"

#define CONSOLE_LINE_SIZE 96u
#define CONSOLE_MAX_ARGS 20u
/* Limit per call, so that a flood of input cannot hold up the main loop. */
#define CONSOLE_POLL_BYTES 64u

typedef struct {
    const port_t *port;
    char line[CONSOLE_LINE_SIZE];
    uint32_t length;
    bool overflow;
    bool was_connected;
    uint8_t previous;
} console_t;

void console_init(console_t *console, const port_t *port);

/* Handles received characters and runs complete lines. Never waits for input. */
void console_poll(console_t *console);

/* Accepts decimal and 0x-prefixed hexadecimal numbers up to `max`. */
bool console_parse(const char *text, uint32_t max, uint32_t *value);

#endif
