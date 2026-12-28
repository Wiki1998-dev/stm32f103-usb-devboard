#include "reset.h"

#include "board.h"

static uint32_t s_flags;

void reset_init(void)
{
    s_flags = RCC->CSR;
    RCC->CSR |= RCC_CSR_RMVF;
}

const char *reset_cause(void)
{
    /* The pin flag is set together with all others, because every internal
       reset also pulls NRST low. It is therefore checked last. */
    if ((s_flags & RCC_CSR_PORRSTF) != 0u) {
        return "power on";
    }
    if ((s_flags & RCC_CSR_IWDGRSTF) != 0u) {
        return "watchdog";
    }
    if ((s_flags & RCC_CSR_WWDGRSTF) != 0u) {
        return "window watchdog";
    }
    if ((s_flags & RCC_CSR_SFTRSTF) != 0u) {
        return "software";
    }
    if ((s_flags & RCC_CSR_LPWRRSTF) != 0u) {
        return "low power";
    }
    if ((s_flags & RCC_CSR_PINRSTF) != 0u) {
        return "reset button";
    }
    return "unknown";
}
