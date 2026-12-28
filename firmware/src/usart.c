#include "usart.h"

#include "board.h"
#include "gpio.h"
#include "handlers.h"
#include "ring.h"

static uint8_t s_rx_data[128];
static uint8_t s_tx_data[512];
static ring_t s_rx = RING_INIT(s_rx_data);
static ring_t s_tx = RING_INIT(s_tx_data);
static volatile usart_errors_t s_errors;

void usart_init(uint32_t pclk_hz, uint32_t baud)
{
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_USART1EN;

    gpio_write(GPIOA, PIN_USART_RX, true); /* pull-up keeps an open input idle */
    gpio_mode(GPIOA, PIN_USART_RX, GPIO_INPUT_PULL);
    gpio_mode(GPIOA, PIN_USART_TX, GPIO_AF_10MHZ);

    BOARD_USART->CR1 = 0u;
    BOARD_USART->CR2 = 0u;
    BOARD_USART->CR3 = 0u;
    BOARD_USART->BRR = (pclk_hz + (baud / 2u)) / baud;
    BOARD_USART->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE;

    NVIC_SetPriority(BOARD_USART_IRQn, IRQ_PRIO_USART);
    NVIC_EnableIRQ(BOARD_USART_IRQn);
}

void USART1_IRQHandler(void)
{
    /* Reading SR and then DR clears RXNE and all error flags. */
    uint32_t sr = BOARD_USART->SR;

    if ((sr & (USART_SR_RXNE | USART_SR_ORE)) != 0u) {
        uint8_t byte = (uint8_t)BOARD_USART->DR;
        if ((sr & USART_SR_ORE) != 0u) {
            s_errors.overrun = s_errors.overrun + 1u;
        }
        if ((sr & (USART_SR_FE | USART_SR_NE)) != 0u) {
            s_errors.framing = s_errors.framing + 1u;
        } else if (((sr & USART_SR_RXNE) != 0u) && !ring_put(&s_rx, byte)) {
            s_errors.dropped = s_errors.dropped + 1u;
        }
    }

    if (((sr & USART_SR_TXE) != 0u) && ((BOARD_USART->CR1 & USART_CR1_TXEIE) != 0u)) {
        uint8_t byte;
        if (ring_get(&s_tx, &byte)) {
            BOARD_USART->DR = byte;
        } else {
            BOARD_USART->CR1 &= ~USART_CR1_TXEIE;
        }
    }
}

bool usart_read(uint8_t *byte)
{
    return ring_get(&s_rx, byte);
}

bool usart_write(uint8_t byte)
{
    if (!ring_put(&s_tx, byte)) {
        return false;
    }
    /* CR1 is also changed by the interrupt handler. */
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    BOARD_USART->CR1 |= USART_CR1_TXEIE;
    __set_PRIMASK(primask);
    return true;
}

bool usart_idle(void)
{
    return (ring_used(&s_tx) == 0u) && ((BOARD_USART->SR & USART_SR_TC) != 0u);
}

usart_errors_t usart_errors(void)
{
    usart_errors_t copy = {s_errors.overrun, s_errors.framing, s_errors.dropped};
    return copy;
}
