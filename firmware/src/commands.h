#ifndef COMMANDS_H
#define COMMANDS_H

#include <stdbool.h>
#include <stdint.h>

void commands_banner(void);
void commands_run(uint32_t argc, const char *const argv[]);

/* True after the "reset" command. The main loop restarts once the answer has
   been sent. */
bool commands_reset_requested(void);

#endif
