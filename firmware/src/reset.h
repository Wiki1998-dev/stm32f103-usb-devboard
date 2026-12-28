#ifndef RESET_H
#define RESET_H

#include <stdint.h>

/* Reads and clears the reset flags. Call once at start-up. */
void reset_init(void);

/* Reason for the last start, for example "power on" or "watchdog". */
const char *reset_cause(void);

#endif
