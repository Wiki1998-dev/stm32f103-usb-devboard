#include "port.h"

#include <stdarg.h>
#include <stddef.h>

#include "tick.h"
#include "watchdog.h"

static const port_t *s_port;
static bool s_stalled;

void port_select(const port_t *port)
{
    s_port = port;
    s_stalled = false;
}

static void put_raw(uint8_t byte)
{
    if ((s_port == NULL) || s_stalled || !s_port->connected()) {
        return;
    }
    uint32_t start = tick_ms();
    while (!s_port->write(byte)) {
        if (!s_port->connected() || tick_expired(start, PORT_STALL_MS)) {
            s_stalled = true;
            return;
        }
        watchdog_feed();
    }
}

void put_char(char c)
{
    if (c == '\n') {
        put_raw((uint8_t)'\r');
    }
    put_raw((uint8_t)c);
}

void put_text(const char *text)
{
    while (*text != '\0') {
        put_char(*text++);
    }
}

static void put_padded(const char *text, uint32_t length, uint32_t width, char pad)
{
    for (; width > length; width--) {
        put_char(pad);
    }
    while (length-- > 0u) {
        put_char(*text++);
    }
}

static void put_number(uint32_t value, uint32_t base, bool negative, uint32_t width, char pad)
{
    char digits[11];
    uint32_t n = sizeof digits;
    do {
        digits[--n] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0u);

    if (negative && (pad == '0')) {
        put_char('-');
        width = (width > 0u) ? (width - 1u) : 0u;
    } else if (negative) {
        digits[--n] = '-';
    }
    put_padded(&digits[n], (uint32_t)(sizeof digits) - n, width, pad);
}

void put_format(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    while (*format != '\0') {
        char c = *format++;
        if (c != '%') {
            put_char(c);
            continue;
        }

        char pad = ' ';
        uint32_t width = 0u;
        if (*format == '0') {
            pad = '0';
            format++;
        }
        while ((*format >= '0') && (*format <= '9')) {
            width = (width * 10u) + (uint32_t)(*format++ - '0');
        }

        c = *format;
        if (c == '\0') {
            break;
        }
        format++;
        switch (c) {
        case 's': {
            const char *text = va_arg(args, const char *);
            uint32_t length = 0u;
            while (text[length] != '\0') {
                length++;
            }
            put_padded(text, length, width, ' ');
            break;
        }
        case 'c':
            put_char((char)va_arg(args, int));
            break;
        case 'u':
            put_number(va_arg(args, unsigned int), 10u, false, width, pad);
            break;
        case 'x':
            put_number(va_arg(args, unsigned int), 16u, false, width, pad);
            break;
        case 'd': {
            int value = va_arg(args, int);
            bool negative = value < 0;
            uint32_t magnitude = negative ? (0u - (uint32_t)value) : (uint32_t)value;
            put_number(magnitude, 10u, negative, width, pad);
            break;
        }
        default:
            put_char(c);
            break;
        }
    }
    va_end(args);
}
