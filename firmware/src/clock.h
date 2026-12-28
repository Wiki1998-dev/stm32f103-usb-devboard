#ifndef CLOCK_H
#define CLOCK_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    CLOCK_HSE_PLL_72MHZ, /* normal operation, USB available */
    CLOCK_HSI_PLL_64MHZ, /* crystal failed, USB not available */
    CLOCK_HSI_8MHZ       /* PLL failed as well */
} clock_source_t;

typedef struct {
    clock_source_t source;
    uint32_t sysclk_hz;
    uint32_t pclk1_hz;
    uint32_t pclk2_hz;
    uint32_t adc_hz;
} clock_info_t;

/* Runs from the crystal if it starts, otherwise from the internal oscillator.
   Needs a running tick; retunes it to the new clock. */
void clock_init(void);

const clock_info_t *clock_info(void);
const char *clock_source_name(void);

static inline bool clock_usb_ok(void)
{
    return clock_info()->source == CLOCK_HSE_PLL_72MHZ;
}

#endif
