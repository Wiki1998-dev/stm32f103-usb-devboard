#include "tick.h"

#include "board.h"
#include "handlers.h"

static volatile uint32_t s_ms;

void tick_init(uint32_t core_hz)
{
    SysTick->CTRL = 0u;
    SysTick->LOAD = (core_hz / 1000u) - 1u;
    SysTick->VAL = 0u;
    NVIC_SetPriority(SysTick_IRQn, IRQ_PRIO_TICK);
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}

void SysTick_Handler(void)
{
    s_ms = s_ms + 1u;
}

uint32_t tick_ms(void)
{
    return s_ms;
}

void tick_delay(uint32_t ms)
{
    uint32_t start = tick_ms();
    /* One extra tick: the current millisecond is already partly over. */
    while (!tick_expired(start, ms + 1u)) {
        __WFI();
    }
}
