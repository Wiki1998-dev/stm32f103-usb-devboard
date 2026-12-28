#include "i2c.h"

#include <stdbool.h>

#include "board.h"
#include "config.h"
#include "gpio.h"
#include "tick.h"

#define ERROR_FLAGS (I2C_SR1_AF | I2C_SR1_BERR | I2C_SR1_ARLO)
/* All SR1 flags that are cleared by writing 0; the others are read-only. */
#define CLEARABLE_FLAGS \
    (ERROR_FLAGS | I2C_SR1_OVR | I2C_SR1_PECERR | I2C_SR1_TIMEOUT | I2C_SR1_SMBALERT)
#define MAX_ADDRESS 0x7Fu

static uint32_t s_pclk_hz;
static uint32_t s_speed_hz;

static void configure(void)
{
    uint32_t mhz = s_pclk_hz / 1000000u;

    BOARD_I2C->CR1 = I2C_CR1_SWRST;
    BOARD_I2C->CR1 = 0u;
    BOARD_I2C->CR2 = mhz;
    /* Standard mode: equal high and low times, 1000 ns maximum rise time. */
    BOARD_I2C->CCR = s_pclk_hz / (2u * s_speed_hz);
    BOARD_I2C->TRISE = mhz + 1u;
    BOARD_I2C->CR1 = I2C_CR1_PE;
}

static void half_bit_delay(void)
{
    /* At least 5 us at 72 MHz, longer at lower clocks. */
    for (uint32_t i = 0u; i < 120u; i++) {
        __NOP();
    }
}

/* A device that was reset in the middle of a transfer can hold SDA low for
   ever. Up to 9 clock pulses let it finish the byte, then a stop is sent. */
static void release_bus(void)
{
    gpio_write(GPIOB, PIN_I2C_SCL, true);
    gpio_write(GPIOB, PIN_I2C_SDA, true);
    gpio_mode(GPIOB, PIN_I2C_SCL, GPIO_OUTPUT_OD_2MHZ);
    gpio_mode(GPIOB, PIN_I2C_SDA, GPIO_OUTPUT_OD_2MHZ);
    half_bit_delay();

    for (uint32_t i = 0u; (i < 9u) && !gpio_read(GPIOB, PIN_I2C_SDA); i++) {
        gpio_write(GPIOB, PIN_I2C_SCL, false);
        half_bit_delay();
        gpio_write(GPIOB, PIN_I2C_SCL, true);
        half_bit_delay();
    }
    gpio_write(GPIOB, PIN_I2C_SCL, false);
    half_bit_delay();
    gpio_write(GPIOB, PIN_I2C_SDA, false);
    half_bit_delay();
    gpio_write(GPIOB, PIN_I2C_SCL, true);
    half_bit_delay();
    gpio_write(GPIOB, PIN_I2C_SDA, true);
    half_bit_delay();

    gpio_mode(GPIOB, PIN_I2C_SCL, GPIO_AF_OD_2MHZ);
    gpio_mode(GPIOB, PIN_I2C_SDA, GPIO_AF_OD_2MHZ);
}

void i2c_init(uint32_t pclk_hz, uint32_t speed_hz)
{
    s_pclk_hz = pclk_hz;
    s_speed_hz = speed_hz;
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C2EN;
    release_bus();
    configure();
}

/* Waits for a flag in SR1 while watching for errors. */
static i2c_status_t wait_flag(uint32_t flag)
{
    uint32_t start = tick_ms();
    for (;;) {
        uint32_t sr1 = BOARD_I2C->SR1;
        if ((sr1 & I2C_SR1_AF) != 0u) {
            return I2C_NACK;
        }
        if ((sr1 & (I2C_SR1_BERR | I2C_SR1_ARLO)) != 0u) {
            return I2C_BUS_ERROR;
        }
        if ((sr1 & flag) != 0u) {
            return I2C_OK;
        }
        if (tick_expired(start, I2C_TIMEOUT_MS)) {
            return I2C_TIMEOUT;
        }
    }
}

static i2c_status_t wait_not_busy(void)
{
    uint32_t start = tick_ms();
    while ((BOARD_I2C->SR2 & I2C_SR2_BUSY) != 0u) {
        if (tick_expired(start, I2C_TIMEOUT_MS)) {
            return I2C_TIMEOUT;
        }
    }
    return I2C_OK;
}

static void clear_addr(void)
{
    (void)BOARD_I2C->SR1;
    (void)BOARD_I2C->SR2;
}

/* Start condition and address byte. ADDR stays set and stretches the clock
   until the caller has prepared ACK and STOP. */
static i2c_status_t start(uint8_t address, bool read)
{
    BOARD_I2C->CR1 |= I2C_CR1_START;
    i2c_status_t status = wait_flag(I2C_SR1_SB);
    if (status != I2C_OK) {
        return status;
    }
    BOARD_I2C->DR = ((uint32_t)address << 1) | (read ? 1u : 0u);
    return wait_flag(I2C_SR1_ADDR);
}

static i2c_status_t send(uint8_t address, const uint8_t *data, size_t length)
{
    i2c_status_t status = start(address, false);
    if (status != I2C_OK) {
        return status;
    }
    clear_addr();
    for (size_t i = 0u; i < length; i++) {
        status = wait_flag(I2C_SR1_TXE);
        if (status != I2C_OK) {
            return status;
        }
        BOARD_I2C->DR = data[i];
    }
    return (length > 0u) ? wait_flag(I2C_SR1_BTF) : I2C_OK;
}

static uint8_t read_dr(void)
{
    return (uint8_t)BOARD_I2C->DR;
}

/* The peripheral acknowledges a byte before software sees it, so the end of a
   reception must be announced early. The sequences for 1, 2 and more bytes are
   those of RM0008, "Master receiver", and AN2824. Interrupts are blocked where
   a delay would let an extra byte through. */
static i2c_status_t receive(uint8_t address, uint8_t *data, size_t length)
{
    BOARD_I2C->CR1 |= I2C_CR1_ACK;
    if (length == 2u) {
        BOARD_I2C->CR1 |= I2C_CR1_POS;
    }
    i2c_status_t status = start(address, true);
    if (status != I2C_OK) {
        return status;
    }

    if (length == 1u) {
        BOARD_I2C->CR1 &= ~I2C_CR1_ACK;
        __disable_irq();
        clear_addr();
        BOARD_I2C->CR1 |= I2C_CR1_STOP;
        __enable_irq();
        status = wait_flag(I2C_SR1_RXNE);
        if (status == I2C_OK) {
            data[0] = read_dr();
        }
        return status;
    }

    if (length == 2u) {
        __disable_irq();
        clear_addr();
        BOARD_I2C->CR1 &= ~I2C_CR1_ACK;
        __enable_irq();
    } else {
        clear_addr();
        while (length > 3u) {
            status = wait_flag(I2C_SR1_RXNE);
            if (status != I2C_OK) {
                return status;
            }
            *data++ = read_dr();
            length--;
        }
        status = wait_flag(I2C_SR1_BTF);
        if (status != I2C_OK) {
            return status;
        }
        BOARD_I2C->CR1 &= ~I2C_CR1_ACK;
        *data++ = read_dr();
    }

    /* Two bytes left: one in DR, one in the shift register. */
    status = wait_flag(I2C_SR1_BTF);
    if (status != I2C_OK) {
        return status;
    }
    __disable_irq();
    BOARD_I2C->CR1 |= I2C_CR1_STOP;
    data[0] = read_dr();
    __enable_irq();
    data[1] = read_dr();
    return I2C_OK;
}

static i2c_status_t finish(i2c_status_t status, bool stop_sent)
{
    if ((status == I2C_TIMEOUT) || (status == I2C_BUS_ERROR)) {
        BOARD_I2C->CR1 = 0u;
        release_bus();
        configure();
        return status;
    }
    if (!stop_sent) {
        BOARD_I2C->CR1 |= I2C_CR1_STOP;
    }
    BOARD_I2C->SR1 = CLEARABLE_FLAGS & ~ERROR_FLAGS;

    /* CR1 must not be written again before the stop has been sent. */
    uint32_t begin = tick_ms();
    while ((BOARD_I2C->CR1 & I2C_CR1_STOP) != 0u) {
        if (tick_expired(begin, I2C_TIMEOUT_MS)) {
            BOARD_I2C->CR1 = 0u;
            release_bus();
            configure();
            return I2C_TIMEOUT;
        }
    }
    BOARD_I2C->CR1 &= ~(I2C_CR1_POS | I2C_CR1_ACK);
    return status;
}

i2c_status_t i2c_write_read(uint8_t address, const uint8_t *out, size_t out_length, uint8_t *in,
                            size_t in_length)
{
    if ((address > MAX_ADDRESS) || ((out == NULL) && (out_length > 0u)) ||
        ((in == NULL) && (in_length > 0u))) {
        return I2C_BAD_ARGUMENT;
    }

    i2c_status_t status = wait_not_busy();
    if (status != I2C_OK) {
        return finish(status, false);
    }
    if ((out_length > 0u) || (in_length == 0u)) {
        status = send(address, out, out_length);
    }
    if ((status == I2C_OK) && (in_length > 0u)) {
        status = receive(address, in, in_length);
        return finish(status, status == I2C_OK);
    }
    return finish(status, false);
}

i2c_status_t i2c_write(uint8_t address, const uint8_t *data, size_t length)
{
    return i2c_write_read(address, data, length, NULL, 0u);
}

i2c_status_t i2c_read(uint8_t address, uint8_t *data, size_t length)
{
    return (length == 0u) ? I2C_BAD_ARGUMENT : i2c_write_read(address, NULL, 0u, data, length);
}

i2c_status_t i2c_probe(uint8_t address)
{
    return i2c_write_read(address, NULL, 0u, NULL, 0u);
}

const char *i2c_status_name(i2c_status_t status)
{
    static const char *const names[] = {"ok", "no answer", "timeout", "bus error", "bad argument"};
    return ((uint32_t)status < (sizeof names / sizeof names[0])) ? names[status] : "unknown";
}
