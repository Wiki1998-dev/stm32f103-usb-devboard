#ifndef PORT_H
#define PORT_H

#include <stdbool.h>
#include <stdint.h>

/* A byte stream with a command line on it: the serial header or USB. */
typedef struct {
    const char *name;
    bool (*read)(uint8_t *byte);
    bool (*write)(uint8_t byte);
    bool (*connected)(void);
} port_t;

/* Text output. Waits for space in the queue; if nothing is taken off it for
   PORT_STALL_MS the text is dropped until the port is selected again. */
#define PORT_STALL_MS 100u

void port_select(const port_t *port);

void put_char(char c);
void put_text(const char *text);

/* Supports %s %c %u %d %x %%, a width and leading zeros, for example %08x.
   Integer arguments are 32 bits wide. */
void put_format(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
