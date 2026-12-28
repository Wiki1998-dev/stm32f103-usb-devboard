#include "watchdog.h"

#include "board.h"
#include "tick.h"

#define LSI_KHZ 40u
#define PRESCALER 64u
#define PRESCALER_BITS IWDG_PR_PR_2 /* /64 */

#define KEY_START 0xCCCCu
#define KEY_UNLOCK 0x5555u
#define KEY_FEED 0xAAAAu

/* A register update takes up to 5 LSI/prescaler cycles. */
#define UPDATE_TIMEOUT_MS 50u

bool watchdog_start(uint32_t period_ms)
{
    uint32_t reload = (period_ms * LSI_KHZ) / PRESCALER;
    if ((reload == 0u) || (reload > IWDG_RLR_RL)) {
        return false;
    }

    /* Hold the watchdog while a debugger has stopped the CPU. */
    DBGMCU->CR |= DBGMCU_CR_DBG_IWDG_STOP;

    IWDG->KR = KEY_START;
    IWDG->KR = KEY_UNLOCK;
    IWDG->PR = PRESCALER_BITS;
    IWDG->RLR = reload;

    uint32_t start = tick_ms();
    while ((IWDG->SR & (IWDG_SR_PVU | IWDG_SR_RVU)) != 0u) {
        if (tick_expired(start, UPDATE_TIMEOUT_MS)) {
            return false;
        }
    }
    IWDG->KR = KEY_FEED;
    return true;
}

void watchdog_feed(void)
{
    IWDG->KR = KEY_FEED;
}
