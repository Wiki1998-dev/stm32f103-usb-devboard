#ifndef USART_H
#define USART_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t overrun; /* received faster than the interrupt could read */
    uint32_t framing; /* wrong baud rate, noise or a break */
    uint32_t dropped; /* receive queue full */
} usart_errors_t;

/* 8 data bits, no parity, 1 stop bit. */
void usart_init(uint32_t pclk_hz, uint32_t baud);

bool usart_read(uint8_t *byte);

/* Queues one byte; false if the queue is full. */
bool usart_write(uint8_t byte);

/* True when everything has left the shift register. */
bool usart_idle(void);

usart_errors_t usart_errors(void);

#endif
