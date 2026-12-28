#ifndef HANDLERS_H
#define HANDLERS_H

/* Exception and interrupt handlers, referenced by the vector table. */
void Reset_Handler(void);
void Default_Handler(void);
void NMI_Handler(void);
void HardFault_Handler(void);
void SysTick_Handler(void);
void USB_LP_CAN1_RX0_IRQHandler(void);
void USART1_IRQHandler(void);

#endif
