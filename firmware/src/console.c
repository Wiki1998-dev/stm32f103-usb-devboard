#include "console.h"

#include <stddef.h>
#include <string.h>

#include "commands.h"

#define PROMPT "> "

#define KEY_BACKSPACE 0x08u
#define KEY_DELETE 0x7Fu
#define KEY_CTRL_C 0x03u

void console_init(console_t *console, const port_t *port)
{
    (void)memset(console, 0, sizeof *console);
    console->port = port;
}

bool console_parse(const char *text, uint32_t max, uint32_t *value)
{
    uint32_t base = 10u;
    uint32_t result = 0u;

    if ((text[0] == '0') && ((text[1] == 'x') || (text[1] == 'X'))) {
        base = 16u;
        text += 2;
    }
    if (*text == '\0') {
        return false;
    }
    for (; *text != '\0'; text++) {
        uint32_t digit;
        if ((*text >= '0') && (*text <= '9')) {
            digit = (uint32_t)(*text - '0');
        } else if ((*text >= 'a') && (*text <= 'f')) {
            digit = (uint32_t)(*text - 'a') + 10u;
        } else if ((*text >= 'A') && (*text <= 'F')) {
            digit = (uint32_t)(*text - 'A') + 10u;
        } else {
            return false;
        }
        if ((digit >= base) || (digit > max) || (result > ((max - digit) / base))) {
            return false;
        }
        result = (result * base) + digit;
    }
    *value = result;
    return true;
}

static void execute(char *line)
{
    const char *argv[CONSOLE_MAX_ARGS];
    uint32_t argc = 0u;

    for (char *p = line; *p != '\0';) {
        while (*p == ' ') {
            *p++ = '\0';
        }
        if (*p == '\0') {
            break;
        }
        if (argc == CONSOLE_MAX_ARGS) {
            put_text("error: too many arguments\n");
            return;
        }
        argv[argc++] = p;
        while ((*p != ' ') && (*p != '\0')) {
            p++;
        }
    }
    if (argc > 0u) {
        commands_run(argc, argv);
    }
}

static void line_complete(console_t *c)
{
    put_char('\n');
    if (c->overflow) {
        put_text("error: line too long\n");
    } else {
        c->line[c->length] = '\0';
        execute(c->line);
    }
    c->length = 0u;
    c->overflow = false;
    put_text(PROMPT);
}

static void handle_byte(console_t *c, uint8_t byte)
{
    uint8_t previous = c->previous;
    c->previous = byte;

    if ((byte == (uint8_t)'\r') || (byte == (uint8_t)'\n')) {
        /* Count CR LF as one line end. */
        if (!((byte == (uint8_t)'\n') && (previous == (uint8_t)'\r'))) {
            line_complete(c);
        }
    } else if ((byte == KEY_BACKSPACE) || (byte == KEY_DELETE)) {
        if (c->length > 0u) {
            c->length--;
            put_text("\b \b");
        }
    } else if (byte == KEY_CTRL_C) {
        c->length = 0u;
        c->overflow = false;
        put_text("^C\n" PROMPT);
    } else if ((byte >= 0x20u) && (byte < 0x7Fu)) {
        if (c->length < (CONSOLE_LINE_SIZE - 1u)) {
            c->line[c->length++] = (char)byte;
            put_char((char)byte);
        } else {
            c->overflow = true;
        }
    } else {
        /* Other control characters are ignored. */
    }
}

void console_poll(console_t *console)
{
    bool connected = console->port->connected();
    uint8_t byte;

    if (connected && !console->was_connected) {
        console->length = 0u;
        console->overflow = false;
        port_select(console->port);
        commands_banner();
        put_text(PROMPT);
    }
    console->was_connected = connected;

    for (uint32_t i = 0u; (i < CONSOLE_POLL_BYTES) && console->port->read(&byte); i++) {
        port_select(console->port);
        handle_byte(console, byte);
    }
}
