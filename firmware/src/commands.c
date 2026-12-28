#include "commands.h"

#include <stddef.h>
#include <string.h>

#include "adc.h"
#include "board.h"
#include "clock.h"
#include "config.h"
#include "console.h"
#include "fault.h"
#include "i2c.h"
#include "image.h"
#include "port.h"
#include "reset.h"
#include "selftest.h"
#include "tick.h"
#include "uid.h"
#include "usart.h"
#include "usb_dev.h"
#include "watchdog.h"

/* 0x00..0x07 and 0x78..0x7F are reserved by the I2C specification. */
#define I2C_FIRST_ADDRESS 0x08u
#define I2C_LAST_ADDRESS 0x77u
#define I2C_MAX_TRANSFER 32u

typedef struct {
    const char *name;
    const char *usage;
    const char *help;
    void (*run)(uint32_t argc, const char *const argv[]);
    uint32_t min_args;
    uint32_t max_args;
} command_t;

static bool s_reset_requested;

static void print_version(void)
{
    const image_header_t *h = image_header();
    put_format("%u.%u.%u (%s)", (unsigned)(h->version >> 16), (unsigned)((h->version >> 8) & 0xFFu),
               (unsigned)(h->version & 0xFFu), h->revision);
}

static void print_fault(const fault_record_t *f)
{
    put_format("reason   %s", fault_name(f->kind));
    if (f->kind == FAULT_UNEXPECTED_IRQ) {
        put_format(" %u", (unsigned)f->detail);
    }
    put_format("\nuptime   %u ms\n", (unsigned)f->uptime_ms);
    if (f->kind == FAULT_CPU) {
        put_format("pc       %08x\nlr       %08x\npsr      %08x\n", (unsigned)f->pc, (unsigned)f->lr,
                   (unsigned)f->psr);
        put_format("r0..r3   %08x %08x %08x %08x\nr12      %08x\n", (unsigned)f->r0,
                   (unsigned)f->r1, (unsigned)f->r2, (unsigned)f->r3, (unsigned)f->r12);
        put_format("cfsr     %08x\nhfsr     %08x\n", (unsigned)f->cfsr, (unsigned)f->hfsr);
        if ((f->cfsr & SCB_CFSR_BFARVALID_Msk) != 0u) {
            put_format("address  %08x\n", (unsigned)f->bfar);
        }
    }
}

static void cmd_info(uint32_t argc, const char *const argv[])
{
    (void)argc;
    (void)argv;
    char uid[UID_STRING_SIZE];
    const clock_info_t *clock = clock_info();
    usart_errors_t errors = usart_errors();
    uint32_t seconds = tick_ms() / 1000u;

    uid_string(uid);
    put_text("board    " BOARD_NAME " rev " BOARD_REVISION "\nfirmware ");
    print_version();
    put_format("\nserial   %s\n", uid);
    put_format("clock    %u MHz, %s\n", (unsigned)(clock->sysclk_hz / 1000000u), clock_source_name());
    put_format("supply   %u mV\n", (unsigned)adc_vdda_mv());
    put_format("usb      %s\n", usb_dev_state_name());
    put_format("uptime   %u s\n", (unsigned)seconds);
    put_format("reset    %s\n", reset_cause());
    put_format("usart    overrun %u, framing %u, dropped %u\n", (unsigned)errors.overrun,
               (unsigned)errors.framing, (unsigned)errors.dropped);
    put_format("fault    %s\n", (fault_last() == NULL) ? "none" : fault_name(fault_last()->kind));
}

static void cmd_selftest(uint32_t argc, const char *const argv[])
{
    (void)argc;
    (void)argv;
    (void)selftest_run();
}

static void cmd_fault(uint32_t argc, const char *const argv[])
{
    (void)argc;
    (void)argv;
    if (fault_last() == NULL) {
        put_text("none\n");
    } else {
        print_fault(fault_last());
    }
}

static void cmd_scan(uint32_t argc, const char *const argv[])
{
    (void)argc;
    (void)argv;
    uint32_t found = 0u;
    for (uint32_t address = I2C_FIRST_ADDRESS; address <= I2C_LAST_ADDRESS; address++) {
        watchdog_feed(); /* a slow bus may take up to 100 ms per address */
        i2c_status_t status = i2c_probe((uint8_t)address);
        if (status == I2C_OK) {
            put_format("0x%02x\n", (unsigned)address);
            found++;
        } else if (status != I2C_NACK) {
            put_format("error: %s\n", i2c_status_name(status));
            return;
        } else {
            /* Nobody at this address. */
        }
    }
    put_format("%u found\n", (unsigned)found);
}

static void cmd_read(uint32_t argc, const char *const argv[])
{
    uint8_t data[I2C_MAX_TRANSFER];
    uint32_t address;
    uint32_t reg = 0u;
    uint32_t count = 1u;

    if (!console_parse(argv[1], 0x7Fu, &address) || !console_parse(argv[2], 0xFFu, &reg) ||
        ((argc > 3u) && !console_parse(argv[3], I2C_MAX_TRANSFER, &count)) || (count == 0u)) {
        put_text("error: bad number\n");
        return;
    }
    uint8_t out = (uint8_t)reg;
    i2c_status_t status = i2c_write_read((uint8_t)address, &out, 1u, data, count);
    if (status != I2C_OK) {
        put_format("error: %s\n", i2c_status_name(status));
        return;
    }
    for (uint32_t i = 0u; i < count; i++) {
        put_format("%02x%c", data[i], (((i % 16u) == 15u) || (i == (count - 1u))) ? '\n' : ' ');
    }
}

static void cmd_write(uint32_t argc, const char *const argv[])
{
    uint8_t data[CONSOLE_MAX_ARGS];
    uint32_t value;
    uint32_t address;

    if (!console_parse(argv[1], 0x7Fu, &address)) {
        put_text("error: bad number\n");
        return;
    }
    for (uint32_t i = 2u; i < argc; i++) {
        if (!console_parse(argv[i], 0xFFu, &value)) {
            put_text("error: bad number\n");
            return;
        }
        data[i - 2u] = (uint8_t)value;
    }
    i2c_status_t status = i2c_write((uint8_t)address, data, argc - 2u);
    if (status == I2C_OK) {
        put_text("ok\n");
    } else {
        put_format("error: %s\n", i2c_status_name(status));
    }
}

static void cmd_reset(uint32_t argc, const char *const argv[])
{
    (void)argc;
    (void)argv;
    put_text("restarting\n");
    s_reset_requested = true;
}

static void cmd_crash(uint32_t argc, const char *const argv[])
{
    (void)argc;
    if (strcmp(argv[1], "fault") == 0) {
        __builtin_trap(); /* undefined instruction */
    } else if (strcmp(argv[1], "hang") == 0) {
        for (;;) {
            __NOP();
        }
    } else if (strcmp(argv[1], "record") == 0) {
        fault_reset(FAULT_REQUESTED, 0u);
    } else {
        put_text("error: fault, hang or record\n");
    }
}

static void cmd_help(uint32_t argc, const char *const argv[]);

static const command_t s_commands[] = {
    {"help", "", "this list", cmd_help, 0u, 0u},
    {"info", "", "board, firmware and state", cmd_info, 0u, 0u},
    {"selftest", "", "check the hardware", cmd_selftest, 0u, 0u},
    {"scan", "", "find I2C devices", cmd_scan, 0u, 0u},
    {"read", "<addr> <reg> [count]", "read I2C registers", cmd_read, 2u, 3u},
    {"write", "<addr> <reg> <data...>", "write I2C registers", cmd_write, 2u, CONSOLE_MAX_ARGS - 1u},
    {"fault", "", "details of the last crash", cmd_fault, 0u, 0u},
    {"crash", "fault|hang|record", "test the fault handling", cmd_crash, 1u, 1u},
    {"reset", "", "restart", cmd_reset, 0u, 0u},
};

#define COMMAND_COUNT (sizeof s_commands / sizeof s_commands[0])

static void print_usage(const command_t *c)
{
    put_format("%s%s%s", c->name, (c->usage[0] != '\0') ? " " : "", c->usage);
}

static void cmd_help(uint32_t argc, const char *const argv[])
{
    (void)argc;
    (void)argv;
    for (size_t i = 0u; i < COMMAND_COUNT; i++) {
        const command_t *c = &s_commands[i];
        print_usage(c);
        size_t length = strlen(c->name) + strlen(c->usage) + ((c->usage[0] != '\0') ? 1u : 0u);
        for (; length < 32u; length++) {
            put_char(' ');
        }
        put_format("%s\n", c->help);
    }
}

void commands_banner(void)
{
    put_text("\n" BOARD_NAME " rev " BOARD_REVISION ", firmware ");
    print_version();
    put_format("\nreset by %s", reset_cause());
    if (fault_last() != NULL) {
        put_format(", last crash: %s (type 'fault')", fault_name(fault_last()->kind));
    }
    put_text("\ntype 'help' for commands\n");
}

void commands_run(uint32_t argc, const char *const argv[])
{
    for (size_t i = 0u; i < COMMAND_COUNT; i++) {
        const command_t *c = &s_commands[i];
        if (strcmp(argv[0], c->name) == 0) {
            if (((argc - 1u) < c->min_args) || ((argc - 1u) > c->max_args)) {
                put_text("usage: ");
                print_usage(c);
                put_char('\n');
            } else {
                c->run(argc, argv);
            }
            return;
        }
    }
    put_format("error: unknown command '%s'\n", argv[0]);
}

bool commands_reset_requested(void)
{
    return s_reset_requested;
}
