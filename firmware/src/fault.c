#include "fault.h"

#include <stddef.h>
#include <string.h>

#include "board.h"
#include "crc32.h"
#include "handlers.h"
#include "tick.h"

#define FAULT_MAGIC 0xFA17C0DEu
#define FRAME_SIZE 32u

extern uint32_t _sstack[], _estack[];

__attribute__((section(".noinit"))) static fault_record_t s_stored;
static fault_record_t s_last;

/* The handler gets its own stack because the fault may be a stack overflow. */
__attribute__((used, aligned(8))) uint32_t g_fault_stack[96];

static uint32_t record_crc(const fault_record_t *r)
{
    return crc32(CRC32_INIT, r, offsetof(fault_record_t, crc));
}

void fault_init(void)
{
    if ((s_stored.magic == FAULT_MAGIC) && (s_stored.crc == record_crc(&s_stored))) {
        s_last = s_stored;
    }
    s_stored.magic = 0u;

    SCB->CCR |= SCB_CCR_DIV_0_TRP_Msk;
}

const fault_record_t *fault_last(void)
{
    return (s_last.magic == FAULT_MAGIC) ? &s_last : NULL;
}

const char *fault_name(uint32_t kind)
{
    switch (kind) {
    case FAULT_CPU:
        return "cpu fault";
    case FAULT_UNEXPECTED_IRQ:
        return "unexpected interrupt";
    case FAULT_CLOCK_LOST:
        return "crystal stopped";
    case FAULT_REQUESTED:
        return "requested by command";
    default:
        return "unknown";
    }
}

__attribute__((noreturn)) static void store_and_reset(void)
{
    s_stored.uptime_ms = tick_ms();
    s_stored.magic = FAULT_MAGIC;
    s_stored.crc = record_crc(&s_stored);
    __DSB();
    NVIC_SystemReset();
}

void fault_reset(fault_kind_t kind, uint32_t detail)
{
    __disable_irq();
    (void)memset(&s_stored, 0, sizeof s_stored);
    s_stored.kind = (uint32_t)kind;
    s_stored.detail = detail;
    store_and_reset();
}

__attribute__((noreturn, used)) void fault_capture(const uint32_t *frame)
{
    (void)memset(&s_stored, 0, sizeof s_stored);
    s_stored.kind = FAULT_CPU;
    s_stored.cfsr = SCB->CFSR;
    s_stored.hfsr = SCB->HFSR;
    s_stored.mmfar = SCB->MMFAR;
    s_stored.bfar = SCB->BFAR;

    /* After a stack overflow the frame was never written and must not be read. */
    uintptr_t address = (uintptr_t)frame;
    if ((address >= (uintptr_t)_sstack) && (address <= ((uintptr_t)_estack - FRAME_SIZE)) &&
        ((address & 3u) == 0u)) {
        s_stored.r0 = frame[0];
        s_stored.r1 = frame[1];
        s_stored.r2 = frame[2];
        s_stored.r3 = frame[3];
        s_stored.r12 = frame[4];
        s_stored.lr = frame[5];
        s_stored.pc = frame[6];
        s_stored.psr = frame[7];
    }
    store_and_reset();
}

#ifndef UNIT_TEST
/* Only the main stack is used, so the exception frame is always at MSP. */
__attribute__((naked)) void HardFault_Handler(void)
{
    __asm volatile("mrs r0, msp            \n"
                   "ldr r1, =g_fault_stack \n"
                   "add r1, r1, %0         \n"
                   "msr msp, r1            \n"
                   "b   fault_capture      \n"
                   :
                   : "i"(sizeof g_fault_stack));
}

void Default_Handler(void)
{
    fault_reset(FAULT_UNEXPECTED_IRQ, __get_IPSR());
}
#endif
