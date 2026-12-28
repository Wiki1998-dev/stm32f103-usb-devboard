#ifndef FAULT_H
#define FAULT_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    FAULT_NONE,
    FAULT_CPU,            /* HardFault, details in the register fields */
    FAULT_UNEXPECTED_IRQ, /* detail = exception number */
    FAULT_CLOCK_LOST,     /* crystal stopped while running */
    FAULT_REQUESTED       /* "crash" command */
} fault_kind_t;

typedef struct {
    uint32_t magic;
    uint32_t kind;
    uint32_t detail;
    uint32_t uptime_ms;
    uint32_t r0, r1, r2, r3, r12, lr, pc, psr; /* stacked by the CPU */
    uint32_t cfsr, hfsr, mmfar, bfar;
    uint32_t crc;
} fault_record_t;

/* Enables the individual fault status bits and traps on division by zero. */
void fault_init(void);

/* Record of the crash before this start, or NULL. Read once at start-up;
   the stored copy is erased so that it is reported a single time. */
const fault_record_t *fault_last(void);

const char *fault_name(uint32_t kind);

/* Stores the reason in RAM that survives the reset, then restarts. */
__attribute__((noreturn)) void fault_reset(fault_kind_t kind, uint32_t detail);

/* Second half of the HardFault handler; `frame` is the stacked register set. */
__attribute__((noreturn)) void fault_capture(const uint32_t *frame);

#endif
