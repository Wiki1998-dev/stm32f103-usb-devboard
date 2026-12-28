/* Modules without hardware: checksum, queue, text output and command line. */

#include "commands.h"
#include "console.h"
#include "crc32.h"
#include "port.h"
#include "ring.h"
#include "test.h"
#include "watchdog.h"

/* ---- Surroundings ------------------------------------------------------ */

static char s_out[4096];
static uint32_t s_out_length;
static uint32_t s_out_limit;
static const char *s_in;
static bool s_connected;
static char s_command[200];
static uint32_t s_feeds;

static bool fake_read(uint8_t *byte)
{
    if (*s_in == '\0') {
        return false;
    }
    *byte = (uint8_t)*s_in++;
    return true;
}

static bool fake_write(uint8_t byte)
{
    if (s_out_length >= s_out_limit) {
        return false;
    }
    s_out[s_out_length++] = (char)byte;
    s_out[s_out_length] = '\0';
    return true;
}

static bool fake_connected(void)
{
    return s_connected;
}

static const port_t s_port = {"fake", fake_read, fake_write, fake_connected};

void watchdog_feed(void) { s_feeds++; }
void commands_banner(void) { put_text("banner\n"); }
void commands_run(uint32_t argc, const char *const argv[])
{
    s_command[0] = '\0';
    for (uint32_t i = 0; i < argc; i++) {
        strcat(s_command, argv[i]);
        strcat(s_command, "|");
    }
}

static void set_up(void)
{
    s_out[0] = '\0';
    s_out_length = 0;
    s_out_limit = sizeof s_out - 1u;
    s_in = "";
    s_connected = true;
    s_feeds = 0;
    strcpy(s_command, "none");
    port_select(&s_port);
}

/* ---- Tests ------------------------------------------------------------- */

static void crc32_matches_the_standard_check_value(void)
{
    CHECK_EQ(crc32(CRC32_INIT, "123456789", 9), 0xCBF43926u);
    CHECK_EQ(crc32(CRC32_INIT, "", 0), 0u);
    CHECK_EQ(crc32(crc32(CRC32_INIT, "1234", 4), "56789", 5), 0xCBF43926u);
}

static void ring_keeps_order_across_the_wrap(void)
{
    uint8_t data[8], byte;
    ring_t r = RING_INIT(data);
    uint8_t next_in = 0, next_out = 0;

    r.head = r.tail = UINT32_MAX - 3u; /* the indices overflow in this test */
    CHECK(!ring_get(&r, &byte));
    for (int round = 0; round < 50; round++) {
        while (ring_put(&r, next_in)) {
            next_in++;
        }
        CHECK_EQ(ring_used(&r), 8);
        CHECK_EQ(ring_free(&r), 0);
        for (int i = 0; i < (round % 8) + 1; i++) {
            CHECK(ring_get(&r, &byte));
            CHECK_EQ(byte, next_out);
            next_out++;
        }
    }
}

static void formats_numbers_and_text(void)
{
    put_format("%u %d %d %x|%08x|%4u|", 4294967295u, -5, INT32_MIN, 0xBEEFu, 0x1Au, 7u);
    CHECK_STR(s_out, "4294967295 -5 -2147483648 beef|0000001a|   7|");
    s_out_length = 0;
    put_format("%s %c %% %04d %5s\n", "abc", 'x', -12, "ab");
    CHECK_STR(s_out, "abc x % -012    ab\r\n");
}

static void output_gives_up_on_a_stuck_port(void)
{
    s_out_limit = 3;
    put_text("abcdef");
    CHECK_STR(s_out, "abc");
    uint32_t after = g_host_ms;
    CHECK(after >= PORT_STALL_MS);
    CHECK(s_feeds > 0);
    put_text("more"); /* dropped at once, without another delay */
    CHECK_EQ(g_host_ms, after);
    s_out_limit = 100;
    port_select(&s_port);
    put_text("ok");
    CHECK_STR(s_out, "abcok");
}

static void parses_numbers_strictly(void)
{
    uint32_t v = 99;
    CHECK(console_parse("0", 255, &v) && (v == 0));
    CHECK(console_parse("255", 255, &v) && (v == 255));
    CHECK(console_parse("0xfF", 255, &v) && (v == 255));
    CHECK(console_parse("4294967295", UINT32_MAX, &v) && (v == UINT32_MAX));
    v = 99;
    const char *const bad[] = {"", "0x", "256", "0x100", "12a", "-1", "4294967296", " 1", "1 ",
                               "0xg", "99999999999999999999"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(!console_parse(bad[i], 255, &v));
    }
    CHECK(!console_parse("4294967296", UINT32_MAX, &v));
    CHECK_EQ(v, 99);
}

static void type(console_t *c, const char *text)
{
    s_in = text;
    while (*s_in != '\0') {
        console_poll(c);
    }
}

static void console_edits_and_splits_a_line(void)
{
    console_t c;
    console_init(&c, &s_port);
    console_poll(&c);
    CHECK_STR(s_out, "banner\r\n> ");
    s_out_length = 0;

    type(&c, "  reax\bd  0x50\t 1 \r\n");
    CHECK_STR(s_command, "read|0x50|1|");
    CHECK_STR(s_out, "  reax\b \bd  0x50 1 \r\n> "); /* CR LF counts once */

    strcpy(s_command, "none");
    type(&c, "\b\b\bhalf\x03\n   \n");
    CHECK_STR(s_command, "none");
    type(&c, "ok\n");
    CHECK_STR(s_command, "ok|");
}

static void console_rejects_what_does_not_fit(void)
{
    console_t c;
    char line[CONSOLE_LINE_SIZE + 10u];
    console_init(&c, &s_port);

    memset(line, 'a', sizeof line);
    line[sizeof line - 1u] = '\0';
    type(&c, line);
    type(&c, "\n");
    CHECK_STR(s_command, "none");
    CHECK(strstr(s_out, "line too long") != NULL);

    line[CONSOLE_LINE_SIZE - 1u] = '\0'; /* the longest possible line */
    type(&c, line);
    type(&c, "\n");
    CHECK_EQ(strlen(s_command), CONSOLE_LINE_SIZE);

    strcpy(s_command, "none");
    type(&c, "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21\n");
    CHECK_STR(s_command, "none");
    CHECK(strstr(s_out, "too many arguments") != NULL);
}

static void console_returns_to_the_main_loop_during_a_flood(void)
{
    console_t c;
    static char flood[1000];
    console_init(&c, &s_port);
    memset(flood, 0x01, sizeof flood - 1u);
    s_in = flood;
    console_poll(&c);
    CHECK_EQ(s_in - flood, CONSOLE_POLL_BYTES);
}

static void console_greets_after_every_connection(void)
{
    console_t c;
    console_init(&c, &s_port);
    s_connected = false;
    console_poll(&c);
    CHECK_STR(s_out, "");
    s_connected = true;
    type(&c, "half");
    s_connected = false;
    console_poll(&c);
    s_out_length = 0;
    s_connected = true;
    type(&c, "ok\n");
    CHECK_STR(s_out, "banner\r\n> ok\r\n> ");
    CHECK_STR(s_command, "ok|");
}

int main(void)
{
    static const test_t tests[] = {
        TEST(crc32_matches_the_standard_check_value),
        TEST(ring_keeps_order_across_the_wrap),
        TEST(formats_numbers_and_text),
        TEST(output_gives_up_on_a_stuck_port),
        TEST(parses_numbers_strictly),
        TEST(console_edits_and_splits_a_line),
        TEST(console_rejects_what_does_not_fit),
        TEST(console_returns_to_the_main_loop_during_a_flood),
        TEST(console_greets_after_every_connection),
    };
    return RUN(tests, set_up);
}
