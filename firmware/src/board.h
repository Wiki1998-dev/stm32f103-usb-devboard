#ifndef BOARD_H
#define BOARD_H

#include "stm32f1xx.h"

/*
 * Wiring of the devboard, revision 0.3
 *
 *   PA9   USART1_TX   J3 pin 2        PB10  I2C2_SCL  J4 pin 2, 2k2 to 3.3 V
 *   PA10  USART1_RX   J3 pin 3        PB11  I2C2_SDA  J4 pin 3, 2k2 to 3.3 V
 *   PA11  USB D-      J1              PB2   BOOT1     10k to GND
 *   PA12  USB D+      J1, 1k5 to 3.3 V
 *   PA13  SWDIO       J2 pin 2        PD0/PD1  8 MHz crystal
 *   PA14  SWCLK       J2 pin 3
 *
 * All other pins are not connected.
 */

#define HSE_HZ 8000000u
#define HSI_HZ 8000000u

#define BOARD_USART USART1
#define BOARD_USART_IRQn USART1_IRQn
#define BOARD_I2C I2C2

#define PIN_USART_TX 9u  /* GPIOA */
#define PIN_USART_RX 10u /* GPIOA */
#define PIN_USB_DM 11u   /* GPIOA */
#define PIN_USB_DP 12u   /* GPIOA */
#define PIN_BOOT1 2u     /* GPIOB */
#define PIN_I2C_SCL 10u  /* GPIOB */
#define PIN_I2C_SDA 11u  /* GPIOB */

/* Unconnected pins, checked for solder bridges by the self-test.
   PC13..PC15 can only drive 3 mA and are therefore sensed but never driven. */
#define UNUSED_PINS_A 0x81FFu /* PA0..PA8, PA15 */
#define UNUSED_PINS_B 0xF3FBu /* PB0, PB1, PB3..PB9, PB12..PB15 */
#define SENSE_PINS_C 0xE000u  /* PC13..PC15 */

/* Interrupt priorities, 0 is the most urgent. 4 bits are implemented. */
#define IRQ_PRIO_USART 2u
#define IRQ_PRIO_USB 3u
#define IRQ_PRIO_TICK 4u

#endif
