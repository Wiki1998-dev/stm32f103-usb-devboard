#ifndef ADC_H
#define ADC_H

#include <stdbool.h>
#include <stdint.h>

bool adc_init(void);

/* Supply voltage, derived from the internal 1.20 V reference (1.16..1.24 V,
   so the result is within about 3.5 %). Returns 0 if the ADC does not respond. */
uint32_t adc_vdda_mv(void);

/* Chip temperature in degrees Celsius; the absolute error can reach 45 degrees
   between chips, so only changes are meaningful. INT32_MIN if unavailable. */
int32_t adc_temperature_c(void);

#endif
