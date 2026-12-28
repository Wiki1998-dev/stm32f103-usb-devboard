#include "clock.h"

#include "board.h"
#include "fault.h"
#include "handlers.h"
#include "tick.h"

#define HSE_START_TIMEOUT_MS 100u
#define PLL_LOCK_TIMEOUT_MS 5u

static clock_info_t s_info = {CLOCK_HSI_8MHZ, HSI_HZ, HSI_HZ, HSI_HZ, HSI_HZ / 2u};

static bool wait_set(volatile uint32_t *reg, uint32_t mask, uint32_t value, uint32_t timeout_ms)
{
    uint32_t start = tick_ms();
    while ((*reg & mask) != value) {
        if (tick_expired(start, timeout_ms)) {
            return (*reg & mask) == value;
        }
    }
    return true;
}

static bool start_pll(uint32_t source_and_factor)
{
    /* 2 wait states are required above 48 MHz and must be set before the switch. */
    FLASH->ACR = FLASH_ACR_PRFTBE | FLASH_ACR_LATENCY_1;

    /* APB1 is limited to 36 MHz, the ADC to 14 MHz. USB clock = PLL / 1.5. */
    RCC->CFGR = source_and_factor | RCC_CFGR_PPRE1_DIV2 | RCC_CFGR_ADCPRE_DIV6;

    RCC->CR |= RCC_CR_PLLON;
    if (!wait_set(&RCC->CR, RCC_CR_PLLRDY, RCC_CR_PLLRDY, PLL_LOCK_TIMEOUT_MS)) {
        return false;
    }
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    return wait_set(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_PLL, PLL_LOCK_TIMEOUT_MS);
}

static void back_to_hsi(void)
{
    RCC->CFGR &= ~RCC_CFGR_SW;
    (void)wait_set(&RCC->CFGR, RCC_CFGR_SWS, RCC_CFGR_SWS_HSI, PLL_LOCK_TIMEOUT_MS);
    RCC->CR &= ~RCC_CR_PLLON;
    (void)wait_set(&RCC->CR, RCC_CR_PLLRDY, 0u, PLL_LOCK_TIMEOUT_MS);
}

static void set_info(clock_source_t source, uint32_t sysclk_hz)
{
    bool pll = source != CLOCK_HSI_8MHZ;
    s_info.source = source;
    s_info.sysclk_hz = sysclk_hz;
    s_info.pclk1_hz = pll ? sysclk_hz / 2u : sysclk_hz;
    s_info.pclk2_hz = sysclk_hz;
    s_info.adc_hz = pll ? sysclk_hz / 6u : sysclk_hz / 2u;
}

void clock_init(void)
{
    RCC->CR |= RCC_CR_HSEON;
    bool hse = wait_set(&RCC->CR, RCC_CR_HSERDY, RCC_CR_HSERDY, HSE_START_TIMEOUT_MS);

    if (hse && start_pll(RCC_CFGR_PLLSRC | RCC_CFGR_PLLMULL9)) {
        set_info(CLOCK_HSE_PLL_72MHZ, (HSE_HZ * 9u));
        /* A crystal failure at run time now raises an NMI. */
        RCC->CR |= RCC_CR_CSSON;
    } else {
        back_to_hsi();
        RCC->CR &= ~RCC_CR_HSEON;
        if (start_pll(RCC_CFGR_PLLMULL16)) {
            set_info(CLOCK_HSI_PLL_64MHZ, ((HSI_HZ / 2u) * 16u));
        } else {
            back_to_hsi();
            RCC->CFGR = 0u;
            set_info(CLOCK_HSI_8MHZ, HSI_HZ);
        }
    }
    tick_init(s_info.sysclk_hz);
}

const clock_info_t *clock_info(void)
{
    return &s_info;
}

const char *clock_source_name(void)
{
    switch (s_info.source) {
    case CLOCK_HSE_PLL_72MHZ:
        return "crystal";
    case CLOCK_HSI_PLL_64MHZ:
        return "internal RC (crystal failed)";
    case CLOCK_HSI_8MHZ:
    default:
        return "internal RC, no PLL (crystal and PLL failed)";
    }
}

void NMI_Handler(void)
{
    /* The clock security system has already switched to the 8 MHz HSI. All baud
       rates are wrong now: restart, clock_init() then selects the fallback. */
    if ((RCC->CIR & RCC_CIR_CSSF) != 0u) {
        RCC->CIR |= RCC_CIR_CSSC;
        fault_reset(FAULT_CLOCK_LOST, 0u);
    }
    fault_reset(FAULT_UNEXPECTED_IRQ, 2u);
}
