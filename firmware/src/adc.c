#include "adc.h"

#include "board.h"
#include "tick.h"

#define CHANNEL_TEMPERATURE 16u
#define CHANNEL_REFERENCE 17u

#define FULL_SCALE 4095u
#define VREFINT_MV 1200u

/* STM32F103xB datasheet, temperature sensor characteristics (typical) */
#define V25_UV 1430000
#define SLOPE_UV_PER_C 4300

#define SAMPLES 16u
#define TIMEOUT_MS 5u

static bool s_ready;

static bool wait_clear(uint32_t mask)
{
    uint32_t start = tick_ms();
    while ((ADC1->CR2 & mask) != 0u) {
        if (tick_expired(start, TIMEOUT_MS)) {
            return false;
        }
    }
    return true;
}

bool adc_init(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;

    /* 239.5 cycles: 20 us at 12 MHz, above the 17.1 us the sensor needs. */
    ADC1->SMPR1 = ADC_SMPR1_SMP16 | ADC_SMPR1_SMP17;
    ADC1->SQR1 = 0u;
    ADC1->CR2 = ADC_CR2_ADON | ADC_CR2_TSVREFE;
    tick_delay(1u);

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    s_ready = wait_clear(ADC_CR2_RSTCAL);
    if (s_ready) {
        ADC1->CR2 |= ADC_CR2_CAL;
        s_ready = wait_clear(ADC_CR2_CAL);
    }
    return s_ready;
}

/* Average of several conversions, 0 on failure. */
static uint32_t sample(uint32_t channel)
{
    if (!s_ready) {
        return 0u;
    }
    uint32_t sum = 0u;
    ADC1->SQR3 = channel;
    for (uint32_t i = 0u; i < SAMPLES; i++) {
        ADC1->CR2 |= ADC_CR2_EXTSEL | ADC_CR2_EXTTRIG | ADC_CR2_SWSTART;
        uint32_t start = tick_ms();
        while ((ADC1->SR & ADC_SR_EOC) == 0u) {
            if (tick_expired(start, TIMEOUT_MS)) {
                return 0u;
            }
        }
        sum += ADC1->DR & ADC_DR_DATA;
    }
    return (sum + (SAMPLES / 2u)) / SAMPLES;
}

uint32_t adc_vdda_mv(void)
{
    uint32_t raw = sample(CHANNEL_REFERENCE);
    return (raw == 0u) ? 0u : ((VREFINT_MV * FULL_SCALE) + (raw / 2u)) / raw;
}

int32_t adc_temperature_c(void)
{
    uint32_t vdda = adc_vdda_mv();
    uint32_t raw = sample(CHANNEL_TEMPERATURE);
    if ((vdda == 0u) || (raw == 0u)) {
        return INT32_MIN;
    }
    int32_t sensor_uv = (int32_t)(((raw * vdda) / FULL_SCALE) * 1000u);
    return ((V25_UV - sensor_uv) / SLOPE_UV_PER_C) + 25;
}
