#define _GNU_SOURCE
#include <stdlib.h>
#include <sys/mman.h>

#include "stm32f1xx.h"
#include "test.h"

SCB_Type g_scb;
SysTick_Type g_systick;
uint32_t g_primask;

void (*g_host_poll)(void);
uint32_t g_host_ms;

static bool s_irq[64];
static jmp_buf s_reset_jump;
static bool s_reset_expected;
static jmp_buf s_fail_jump;

/* The register addresses of the chip are free in a PC process. Real memory is
   placed there, so that the unmodified device header can be used. */
typedef struct {
    uintptr_t address;
    size_t size;
} region_t;

static const region_t s_regions[] = {
    {FLASH_BASE, 0x20000u},   /* program memory */
    {PERIPH_BASE, 0x24000u},  /* APB1, APB2, AHB */
    {0x1FFFF000u, 0x1000u},   /* chip number and flash size */
};

static void map_regions(void)
{
    for (size_t i = 0; i < sizeof s_regions / sizeof s_regions[0]; i++) {
        void *wanted = (void *)s_regions[i].address;
        void *got = mmap(wanted, s_regions[i].size, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (got != wanted) {
            perror("cannot map the register addresses");
            exit(2);
        }
    }
}

void host_reset(void)
{
    for (size_t i = 0; i < sizeof s_regions / sizeof s_regions[0]; i++) {
        memset((void *)s_regions[i].address, 0, s_regions[i].size);
    }
    memset(&g_scb, 0, sizeof g_scb);
    memset(&g_systick, 0, sizeof g_systick);
    memset(s_irq, 0, sizeof s_irq);
    g_primask = 0u;
    g_host_ms = 0u;
    g_host_poll = NULL;
}

/* Replaces tick.c. Time passes only when somebody looks at the clock. */
uint32_t tick_ms(void);
void tick_delay(uint32_t ms);
void tick_init(uint32_t core_hz);
extern uint32_t g_tick_hz;
uint32_t g_tick_hz;

uint32_t tick_ms(void)
{
    static uint32_t calls;
    if (g_host_poll != NULL) {
        g_host_poll();
    }
    if ((++calls % 4u) == 0u) {
        g_host_ms++;
    }
    return g_host_ms;
}

void tick_delay(uint32_t ms)
{
    g_host_ms += ms + 1u;
}

void tick_init(uint32_t core_hz)
{
    g_tick_hz = core_hz;
}

void NVIC_EnableIRQ(int irq) { s_irq[irq] = true; }
void NVIC_DisableIRQ(int irq) { s_irq[irq] = false; }
void NVIC_SetPriority(int irq, uint32_t priority)
{
    (void)irq;
    (void)priority;
}
bool host_irq_enabled(int irq) { return s_irq[irq]; }

void NVIC_SystemReset(void)
{
    if (!s_reset_expected) {
        test_fail(__FILE__, __LINE__, "unexpected system reset");
    }
    longjmp(s_reset_jump, 1);
}

bool host_resets(void (*call)(void))
{
    volatile bool reset = true;
    s_reset_expected = true;
    if (setjmp(s_reset_jump) == 0) {
        call();
        reset = false;
    }
    s_reset_expected = false;
    return reset;
}

/* ---- Runner ------------------------------------------------------------ */

void test_fail(const char *file, int line, const char *text)
{
    printf("  %s:%d: %s\n", file, line, text);
    longjmp(s_fail_jump, 1);
}

void test_equal(const char *file, int line, const char *text, uint64_t actual, uint64_t expected)
{
    if (actual != expected) {
        char message[200];
        snprintf(message, sizeof message, "%s is %llu (0x%llx), expected %llu (0x%llx)", text,
                 (unsigned long long)actual, (unsigned long long)actual,
                 (unsigned long long)expected, (unsigned long long)expected);
        test_fail(file, line, message);
    }
}

void test_string(const char *file, int line, const char *actual, const char *expected)
{
    if (strcmp(actual, expected) != 0) {
        printf("  got      \"%s\"\n  expected \"%s\"\n", actual, expected);
        test_fail(file, line, "text differs");
    }
}

int test_main(const test_t *tests, size_t count, void (*set_up)(void))
{
    volatile int failed = 0;
    map_regions();
    for (volatile size_t i = 0; i < count; i++) {
        host_reset();
        if (setjmp(s_fail_jump) == 0) {
            set_up();
            tests[i].run();
            printf("ok   %s\n", tests[i].name);
        } else {
            printf("FAIL %s\n", tests[i].name);
            failed++;
        }
    }
    printf("%d of %zu failed\n", failed, count);
    return failed;
}
