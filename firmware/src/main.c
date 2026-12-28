#include "adc.h"
#include "board.h"
#include "clock.h"
#include "commands.h"
#include "config.h"
#include "console.h"
#include "fault.h"
#include "gpio.h"
#include "i2c.h"
#include "reset.h"
#include "tick.h"
#include "usart.h"
#include "usb_dev.h"
#include "watchdog.h"

#define RESET_TIMEOUT_MS 200u

static bool always_connected(void)
{
    return true;
}

static const port_t s_usart_port = {"usart", usart_read, usart_write, always_connected};
static const port_t s_usb_port = {"usb", usb_serial_read, usb_serial_write, usb_serial_open};

static console_t s_usart_console;
static console_t s_usb_console;

/* Open pins float and waste power; analog mode switches their input off. */
static void park_unused_pins(void)
{
    RCC->APB2ENR |= RCC_APB2ENR_AFIOEN | RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN | RCC_APB2ENR_IOPCEN;

    /* SWD stays on, JTAG is switched off to release PA15, PB3 and PB4. */
    AFIO->MAPR = AFIO_MAPR_SWJ_CFG_JTAGDISABLE;

    for (uint32_t pin = 0u; pin < 16u; pin++) {
        if ((UNUSED_PINS_A & (1u << pin)) != 0u) {
            gpio_mode(GPIOA, pin, GPIO_ANALOG);
        }
        if ((UNUSED_PINS_B & (1u << pin)) != 0u) {
            gpio_mode(GPIOB, pin, GPIO_ANALOG);
        }
        if ((SENSE_PINS_C & (1u << pin)) != 0u) {
            gpio_mode(GPIOC, pin, GPIO_ANALOG);
        }
    }
}

/* Lets the last answer leave the serial port, then restarts. */
static void restart(void)
{
    uint32_t start = tick_ms();
    while (!usart_idle() && !tick_expired(start, RESET_TIMEOUT_MS)) {
    }
    tick_delay(20u); /* USB needs a few frames */
    NVIC_SystemReset();
}

int main(void)
{
    tick_init(HSI_HZ);
    fault_init();
    reset_init();
    clock_init();
    (void)watchdog_start(WATCHDOG_PERIOD_MS);

    park_unused_pins();
    usart_init(clock_info()->pclk2_hz, CONSOLE_BAUD);
    i2c_init(clock_info()->pclk1_hz, I2C_SPEED_HZ);
    (void)adc_init();
    if (clock_usb_ok()) {
        usb_dev_start();
    }

    console_init(&s_usart_console, &s_usart_port);
    console_init(&s_usb_console, &s_usb_port);

    for (;;) {
        watchdog_feed();
        console_poll(&s_usart_console);
        console_poll(&s_usb_console);
        usb_serial_flush();
        if (commands_reset_requested()) {
            restart();
        }
        __WFI(); /* any interrupt wakes, the tick at the latest after 1 ms */
    }
}
