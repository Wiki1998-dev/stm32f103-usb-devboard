#ifndef TEST_H
#define TEST_H

/* Minimal test runner. A failed check is reported with its line and ends the
   test function; the program returns the number of failed tests. */

#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *name;
    void (*run)(void);
} test_t;

_Noreturn void test_fail(const char *file, int line, const char *text);
void test_equal(const char *file, int line, const char *text, uint64_t actual, uint64_t expected);
void test_string(const char *file, int line, const char *actual, const char *expected);
int test_main(const test_t *tests, size_t count, void (*set_up)(void));

#define CHECK(condition) \
    do { \
        if (!(condition)) { \
            test_fail(__FILE__, __LINE__, #condition); \
        } \
    } while (0)
#define CHECK_EQ(actual, expected) \
    test_equal(__FILE__, __LINE__, #actual, (uint64_t)(actual), (uint64_t)(expected))
#define CHECK_STR(actual, expected) test_string(__FILE__, __LINE__, (actual), (expected))

#define TEST(function) {#function, function}
#define RUN(tests, set_up) test_main((tests), sizeof(tests) / sizeof((tests)[0]), (set_up))

/* ---- Simulated chip, see host.c ---------------------------------------- */

/* Clears all registers and restarts the time. */
void host_reset(void);

/* Called on every reading of the time, that is in every waiting loop. */
extern void (*g_host_poll)(void);
extern uint32_t g_host_ms;

/* Runs `call` and returns true if it ended in a system reset. */
bool host_resets(void (*call)(void));

bool host_irq_enabled(int irq);

#endif
