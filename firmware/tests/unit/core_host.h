#ifndef CORE_HOST_H
#define CORE_HOST_H

/* Replaces the CMSIS core header when the firmware is built for a PC. Only
   what the tested modules use; the bit definitions are from ARMv7-M. The build
   includes this file first and disables the original by its include guards. */

#include <stdint.h>

#define __I volatile const
#define __O volatile
#define __IO volatile
#define __IM volatile const
#define __OM volatile
#define __IOM volatile

typedef struct {
    volatile uint32_t CCR, CFSR, HFSR, MMFAR, BFAR;
} SCB_Type;
typedef struct {
    volatile uint32_t CTRL, LOAD, VAL;
} SysTick_Type;

extern SCB_Type g_scb;
extern SysTick_Type g_systick;
#define SCB (&g_scb)
#define SysTick (&g_systick)

#define SCB_CCR_DIV_0_TRP_Msk (1UL << 4)
#define SCB_CFSR_BFARVALID_Msk (1UL << 15)
#define SysTick_CTRL_CLKSOURCE_Msk (1UL << 2)
#define SysTick_CTRL_TICKINT_Msk (1UL << 1)
#define SysTick_CTRL_ENABLE_Msk 1UL

void NVIC_EnableIRQ(int irq);
void NVIC_DisableIRQ(int irq);
void NVIC_SetPriority(int irq, uint32_t priority);
_Noreturn void NVIC_SystemReset(void);

/* Interrupt mask, checked by the tests to be balanced. */
extern uint32_t g_primask;
static inline void __disable_irq(void) { g_primask = 1u; }
static inline void __enable_irq(void) { g_primask = 0u; }
static inline uint32_t __get_PRIMASK(void) { return g_primask; }
static inline void __set_PRIMASK(uint32_t value) { g_primask = value; }

#define __DMB() __sync_synchronize()
#define __DSB() __sync_synchronize()
#define __ISB() __sync_synchronize()
#define __NOP() ((void)0)
#define __WFI() ((void)0)

#endif
