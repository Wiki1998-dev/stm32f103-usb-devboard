#include "selftest.h"

#include <stddef.h>

#include "adc.h"
#include "board.h"
#include "clock.h"
#include "config.h"
#include "gpio.h"
#include "i2c.h"
#include "image.h"
#include "port.h"
#include "tick.h"
#include "usb_dev.h"
#include "watchdog.h"

extern uint32_t _estack[], _ram_end[];

/* ---- Small helpers for the note field ----------------------------------- */

static void note(test_report_t *r, const char *text)
{
    size_t n = 0u;
    while (r->note[n] != '\0') {
        n++;
    }
    while ((*text != '\0') && (n < (sizeof r->note - 1u))) {
        r->note[n++] = *text++;
    }
    r->note[n] = '\0';
}

static void note_number(test_report_t *r, int32_t value)
{
    char text[12];
    size_t n = sizeof text;
    uint32_t magnitude = (value < 0) ? (0u - (uint32_t)value) : (uint32_t)value;

    text[--n] = '\0';
    do {
        text[--n] = (char)('0' + (char)(magnitude % 10u));
        magnitude /= 10u;
    } while (magnitude != 0u);
    if (value < 0) {
        text[--n] = '-';
    }
    note(r, &text[n]);
}

static void expect(test_report_t *r, bool condition)
{
    r->result = condition ? TEST_PASS : TEST_FAIL;
}

/* ---- Tests ------------------------------------------------------------- */

static void test_flash(test_report_t *r)
{
    image_status_t status = image_check();
    expect(r, status == IMAGE_OK);
    note(r, (status == IMAGE_OK)              ? "checksum correct"
            : (status == IMAGE_NOT_FINALIZED) ? "image has no checksum"
                                              : "checksum wrong");
}

static void test_flash_size(test_report_t *r)
{
    uint32_t kb = *(const volatile uint16_t *)FLASHSIZE_BASE;
    expect(r, kb >= TEST_FLASH_KB);
    note_number(r, (int32_t)kb);
    note(r, " KB");
}

#define RAM_BLOCK_WORDS 32u

/* March C- on one block, contents restored. Must run with interrupts off. */
static bool march_block(volatile uint32_t *block)
{
    uint32_t saved[RAM_BLOCK_WORDS];
    bool ok = true;
    uint32_t i;

    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        saved[i] = block[i];
    }
    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        block[i] = 0u;
    }
    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        ok = ok && (block[i] == 0u);
        block[i] = UINT32_MAX;
    }
    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        ok = ok && (block[i] == UINT32_MAX);
        block[i] = 0u;
    }
    for (i = RAM_BLOCK_WORDS; i-- > 0u;) {
        ok = ok && (block[i] == 0u);
        block[i] = UINT32_MAX;
    }
    for (i = RAM_BLOCK_WORDS; i-- > 0u;) {
        ok = ok && (block[i] == UINT32_MAX);
        block[i] = 0u;
    }
    /* Address in address: finds lines that select two cells at once. */
    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        block[i] = (uint32_t)(uintptr_t)&block[i];
    }
    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        ok = ok && (block[i] == (uint32_t)(uintptr_t)&block[i]);
    }
    for (i = 0u; i < RAM_BLOCK_WORDS; i++) {
        block[i] = saved[i];
    }
    return ok;
}

/* Everything above the stack. The stack itself holds the saved words. */
static void test_ram(test_report_t *r)
{
    uint32_t bytes = 0u;
    bool ok = true;

    for (uint32_t *p = _estack; ok && ((p + RAM_BLOCK_WORDS) <= _ram_end); p += RAM_BLOCK_WORDS) {
        __disable_irq();
        ok = march_block(p);
        __enable_irq();
        bytes += RAM_BLOCK_WORDS * 4u;
    }
    expect(r, ok && (bytes > 0u));
    note_number(r, (int32_t)bytes);
    note(r, ok ? " bytes" : " bytes, last block bad");
}

static void test_crystal(test_report_t *r)
{
    const clock_info_t *clock = clock_info();
    expect(r, clock->source == CLOCK_HSE_PLL_72MHZ);
    note_number(r, (int32_t)(clock->sysclk_hz / 1000000u));
    note(r, " MHz, ");
    note(r, clock_source_name());
}

static void test_supply(test_report_t *r)
{
    uint32_t mv = adc_vdda_mv();
    expect(r, (mv >= TEST_VDDA_MIN_MV) && (mv <= TEST_VDDA_MAX_MV));
    note_number(r, (int32_t)mv);
    note(r, " mV");
}

static void test_temperature(test_report_t *r)
{
    int32_t celsius = adc_temperature_c();
    expect(r, (celsius >= TEST_TEMP_MIN_C) && (celsius <= TEST_TEMP_MAX_C));
    if (celsius == INT32_MIN) {
        note(r, "ADC does not respond");
    } else {
        note_number(r, celsius);
        note(r, " C");
    }
}

/* Reads a pin against the internal pull resistor (30..50 kohm). The external
   resistors are at least three times stronger and win if they are fitted. */
static bool level_against_pull(GPIO_TypeDef *port, uint32_t pin, bool pull_up)
{
    gpio_write(port, pin, pull_up);
    gpio_mode(port, pin, GPIO_INPUT_PULL);
    tick_delay(1u);
    return gpio_read(port, pin);
}

static void test_boot1(test_report_t *r)
{
    bool high = level_against_pull(GPIOB, PIN_BOOT1, true);
    expect(r, !high);
    note(r, high ? "R6 missing or open" : "pulled low");
    gpio_mode(GPIOB, PIN_BOOT1, GPIO_INPUT_FLOATING);
}

static void test_i2c_pullups(test_report_t *r)
{
    /* Low is reported for a missing resistor as well as for a short to GND. */
    bool scl = level_against_pull(GPIOB, PIN_I2C_SCL, false);
    bool sda = level_against_pull(GPIOB, PIN_I2C_SDA, false);
    expect(r, scl && sda);
    note(r, (scl && sda) ? "SCL and SDA high" : scl ? "SDA low, check R5" : sda ? "SCL low, check R4" : "SCL and SDA low");
    i2c_init(clock_info()->pclk1_hz, I2C_SPEED_HZ);
}

static void test_i2c_bus(test_report_t *r)
{
    /* No device may use address 0x7F, so silence is the right answer. It
       proves that start, address, acknowledge and stop work on the bus. */
    i2c_status_t status = i2c_probe(0x7Fu);
    expect(r, status == I2C_NACK);
    note(r, (status == I2C_NACK) ? "bus free and working" : i2c_status_name(status));
}

#define USB_WAIT_MS 1000u /* below the shortest watchdog period of 1.3 s */

static void test_usb_pullup(test_report_t *r)
{
    /* Right after the start the host may still be busy with the device. */
    uint32_t start = tick_ms();
    while ((usb_dev_state() != USB_DETACHED) && (usb_dev_state() != USB_CONFIGURED) &&
           !tick_expired(start, USB_WAIT_MS)) {
        __WFI();
    }

    /* A device that is configured by a host has proven that the lines work. */
    if (usb_dev_state() == USB_CONFIGURED) {
        r->result = TEST_PASS;
        note(r, "configured by host");
        return;
    }
    if (usb_dev_state() != USB_DETACHED) {
        r->result = TEST_FAIL;
        note(r, "host found, not configured");
        return;
    }
    bool dp = gpio_read(GPIOA, PIN_USB_DP);
    expect(r, dp);
    note(r, dp ? "D+ high, no host" : "D+ low, check R3");
}

/* ---- Solder bridges ---------------------------------------------------- */

typedef struct {
    GPIO_TypeDef *port;
    uint32_t mask;
} pin_group_t;

static uint32_t read_group(const pin_group_t *group)
{
    return group->port->IDR & group->mask;
}

static void pull_group(const pin_group_t *group, bool up)
{
    for (uint32_t pin = 0u; pin < 16u; pin++) {
        if ((group->mask & (1u << pin)) != 0u) {
            gpio_write(group->port, pin, up);
            gpio_mode(group->port, pin, GPIO_INPUT_PULL);
        }
    }
}

static void settle(void)
{
    /* The weak pulls charge about 10 pF per pin in less than 2 us. */
    for (uint32_t i = 0u; i < 100u; i++) {
        __NOP();
    }
}

/*
 * One pin at a time is driven against the pull resistors of all others. A
 * second pin that follows, or a driven pin that does not move, is bridged.
 * Both polarities are needed to see shorts to 3.3 V as well as to GND.
 */
uint32_t selftest_bridges(uint32_t *first_pin)
{
    const pin_group_t groups[3] = {
        {GPIOA, UNUSED_PINS_A}, {GPIOB, UNUSED_PINS_B}, {GPIOC, SENSE_PINS_C}};
    uint32_t faults = 0u;

    for (uint32_t level = 0u; level < 2u; level++) {
        bool high = level == 1u;
        for (uint32_t g = 0u; g < 3u; g++) {
            pull_group(&groups[g], !high);
        }
        settle();

        for (uint32_t g = 0u; g < 2u; g++) { /* PC13..PC15 are not driven */
            for (uint32_t pin = 0u; pin < 16u; pin++) {
                if ((groups[g].mask & (1u << pin)) == 0u) {
                    continue;
                }
                gpio_write(groups[g].port, pin, high);
                gpio_mode(groups[g].port, pin, GPIO_OUTPUT_2MHZ);
                settle();

                bool bad = false;
                for (uint32_t k = 0u; k < 3u; k++) {
                    uint32_t expected = high ? 0u : groups[k].mask;
                    if (k == g) {
                        expected ^= 1u << pin;
                    }
                    bad = bad || (read_group(&groups[k]) != expected);
                }

                gpio_write(groups[g].port, pin, !high);
                gpio_mode(groups[g].port, pin, GPIO_INPUT_PULL);
                settle();
                if (bad) {
                    if (faults == 0u) {
                        *first_pin = (g * 16u) + pin;
                    }
                    faults++;
                }
            }
        }
    }

    /* Analog mode is the lowest-power state for an open pin. */
    for (uint32_t g = 0u; g < 3u; g++) {
        for (uint32_t pin = 0u; pin < 16u; pin++) {
            if ((groups[g].mask & (1u << pin)) != 0u) {
                gpio_mode(groups[g].port, pin, GPIO_ANALOG);
            }
        }
    }
    return faults;
}

static void test_bridges(test_report_t *r)
{
    uint32_t pin = 0u;
    uint32_t faults = selftest_bridges(&pin);
    expect(r, faults == 0u);
    if (faults == 0u) {
        note(r, "no bridges");
    } else {
        note(r, (pin < 16u) ? "first at PA" : "first at PB");
        note_number(r, (int32_t)(pin % 16u));
    }
}

/* ---- Runner ------------------------------------------------------------ */

static const test_case_t s_cases[] = {
    {"flash", test_flash},
    {"flash_size", test_flash_size},
    {"ram", test_ram},
    {"crystal", test_crystal},
    {"supply", test_supply},
    {"temperature", test_temperature},
    {"boot1", test_boot1},
    {"i2c_pullups", test_i2c_pullups},
    {"i2c_bus", test_i2c_bus},
    {"usb", test_usb_pullup},
    {"bridges", test_bridges},
};

const test_case_t *selftest_cases(uint32_t *count)
{
    *count = sizeof s_cases / sizeof s_cases[0];
    return s_cases;
}

bool selftest_run(void)
{
    uint32_t count;
    uint32_t failed = 0u;
    const test_case_t *cases = selftest_cases(&count);

    for (uint32_t i = 0u; i < count; i++) {
        test_report_t report = {.result = TEST_FAIL, .note = ""};
        watchdog_feed();
        cases[i].run(&report);
        if (report.result != TEST_PASS) {
            failed++;
        }
        put_format("TEST %s %s %s\n", cases[i].name, (report.result == TEST_PASS) ? "PASS" : "FAIL",
                   report.note);
    }
    put_format("RESULT %s %u/%u\n", (failed == 0u) ? "PASS" : "FAIL", (unsigned)failed,
               (unsigned)count);
    return failed == 0u;
}
