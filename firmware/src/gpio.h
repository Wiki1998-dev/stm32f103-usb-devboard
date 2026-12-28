#ifndef GPIO_H
#define GPIO_H

#include <stdbool.h>
#include <stdint.h>

#include "stm32f1xx.h"

/* CNF and MODE bits of one pin (RM0008, port configuration register) */
typedef enum {
    GPIO_ANALOG = 0x0,
    GPIO_INPUT_FLOATING = 0x4,
    GPIO_INPUT_PULL = 0x8, /* direction selected with gpio_write() */
    GPIO_OUTPUT_2MHZ = 0x2,
    GPIO_OUTPUT_OD_2MHZ = 0x6,
    GPIO_AF_10MHZ = 0x9,
    GPIO_AF_OD_2MHZ = 0xE
} gpio_mode_t;

static inline void gpio_mode(GPIO_TypeDef *port, uint32_t pin, gpio_mode_t mode)
{
    volatile uint32_t *cr = (pin < 8u) ? &port->CRL : &port->CRH;
    uint32_t shift = (pin % 8u) * 4u;
    *cr = (*cr & ~(0xFu << shift)) | ((uint32_t)mode << shift);
}

static inline void gpio_write(GPIO_TypeDef *port, uint32_t pin, bool high)
{
    port->BSRR = high ? (1u << pin) : (1u << (pin + 16u));
}

static inline bool gpio_read(const GPIO_TypeDef *port, uint32_t pin)
{
    return ((port->IDR >> pin) & 1u) != 0u;
}

#endif
