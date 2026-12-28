#include <stdint.h>

#include "handlers.h"
#include "stm32f1xx.h"

extern uint32_t _sidata[], _sdata[], _edata[], _sbss[], _ebss[], _estack[];

int main(void);

typedef void (*vector_t)(void);

#define VECTOR_COUNT (16u + 43u)
#define IRQ(n) (16u + (uint32_t)(n))

/* Interrupts without a driver end in Default_Handler (fault.c), which records
   the vector number and resets. */
__attribute__((section(".isr_vector"), used)) const vector_t g_vectors[VECTOR_COUNT] = {
    [0] = (vector_t)(uintptr_t)_estack,
    [1] = Reset_Handler,
    [2] = NMI_Handler,
    [3] = HardFault_Handler,
    /* Memory, bus and usage faults end in the HardFault handler as long as they
       are not enabled; should that change, the crash record still works. */
    [4] = HardFault_Handler,
    [5] = HardFault_Handler,
    [6] = HardFault_Handler,
    [11] = Default_Handler,
    [12] = Default_Handler,
    [14] = Default_Handler,
    [15] = SysTick_Handler,
    [IRQ(WWDG_IRQn)] = Default_Handler,
    [IRQ(PVD_IRQn)] = Default_Handler,
    [IRQ(TAMPER_IRQn)] = Default_Handler,
    [IRQ(RTC_IRQn)] = Default_Handler,
    [IRQ(FLASH_IRQn)] = Default_Handler,
    [IRQ(RCC_IRQn)] = Default_Handler,
    [IRQ(EXTI0_IRQn)] = Default_Handler,
    [IRQ(EXTI1_IRQn)] = Default_Handler,
    [IRQ(EXTI2_IRQn)] = Default_Handler,
    [IRQ(EXTI3_IRQn)] = Default_Handler,
    [IRQ(EXTI4_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel1_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel2_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel3_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel4_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel5_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel6_IRQn)] = Default_Handler,
    [IRQ(DMA1_Channel7_IRQn)] = Default_Handler,
    [IRQ(ADC1_2_IRQn)] = Default_Handler,
    [IRQ(USB_HP_CAN1_TX_IRQn)] = Default_Handler,
    [IRQ(USB_LP_CAN1_RX0_IRQn)] = USB_LP_CAN1_RX0_IRQHandler,
    [IRQ(CAN1_RX1_IRQn)] = Default_Handler,
    [IRQ(CAN1_SCE_IRQn)] = Default_Handler,
    [IRQ(EXTI9_5_IRQn)] = Default_Handler,
    [IRQ(TIM1_BRK_IRQn)] = Default_Handler,
    [IRQ(TIM1_UP_IRQn)] = Default_Handler,
    [IRQ(TIM1_TRG_COM_IRQn)] = Default_Handler,
    [IRQ(TIM1_CC_IRQn)] = Default_Handler,
    [IRQ(TIM2_IRQn)] = Default_Handler,
    [IRQ(TIM3_IRQn)] = Default_Handler,
    [IRQ(TIM4_IRQn)] = Default_Handler,
    [IRQ(I2C1_EV_IRQn)] = Default_Handler,
    [IRQ(I2C1_ER_IRQn)] = Default_Handler,
    [IRQ(I2C2_EV_IRQn)] = Default_Handler,
    [IRQ(I2C2_ER_IRQn)] = Default_Handler,
    [IRQ(SPI1_IRQn)] = Default_Handler,
    [IRQ(SPI2_IRQn)] = Default_Handler,
    [IRQ(USART1_IRQn)] = USART1_IRQHandler,
    [IRQ(USART2_IRQn)] = Default_Handler,
    [IRQ(USART3_IRQn)] = Default_Handler,
    [IRQ(EXTI15_10_IRQn)] = Default_Handler,
    [IRQ(RTC_Alarm_IRQn)] = Default_Handler,
    [IRQ(USBWakeUp_IRQn)] = Default_Handler,
};

__attribute__((noreturn)) void Reset_Handler(void)
{
    /* The ROM bootloader may start the program with a remapped vector table. */
    SCB->VTOR = FLASH_BASE;

    const uint32_t *src = _sidata;
    for (uint32_t *dst = _sdata; dst < _edata; dst++) {
        *dst = *src++;
    }
    for (uint32_t *dst = _sbss; dst < _ebss; dst++) {
        *dst = 0u;
    }

    (void)main();
    NVIC_SystemReset();
}
