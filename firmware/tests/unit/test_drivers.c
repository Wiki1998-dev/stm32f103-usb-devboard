/* Drivers with registers in ordinary memory. Effects of the hardware that a
   test needs are added by a function that runs in every waiting loop. */

#include "adc.h"
#include "board.h"
#include "clock.h"
#include "config.h"
#include "crc32.h"
#include "fault.h"
#include "handlers.h"
#include "i2c.h"
#include "image.h"
#include "reset.h"
#include "test.h"
#include "usart.h"

extern uint32_t g_tick_hz;
uint32_t _sstack[64]; /* the stack limits normally come from the linker script */
__asm__(".globl _estack\n.set _estack, _sstack + 256");

static void set_up(void)
{
}

/* ---- Clock ------------------------------------------------------------- */

static bool s_crystal_works, s_pll_works;

static void clock_hardware(void)
{
    uint32_t cr = RCC->CR & ~(RCC_CR_HSERDY | RCC_CR_PLLRDY);
    if (s_crystal_works && ((cr & RCC_CR_HSEON) != 0u)) {
        cr |= RCC_CR_HSERDY;
    }
    if (s_pll_works && ((cr & RCC_CR_PLLON) != 0u)) {
        cr |= RCC_CR_PLLRDY;
    }
    RCC->CR = cr;
    uint32_t sw = RCC->CFGR & RCC_CFGR_SW;
    if ((sw != RCC_CFGR_SW_PLL) || ((cr & RCC_CR_PLLRDY) != 0u)) {
        RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SWS) | (sw << 2);
    }
}

static void clock_uses_the_crystal(void)
{
    s_crystal_works = s_pll_works = true;
    g_host_poll = clock_hardware;
    clock_init();
    CHECK_EQ(clock_info()->source, CLOCK_HSE_PLL_72MHZ);
    CHECK_EQ(clock_info()->sysclk_hz, 72000000);
    CHECK_EQ(clock_info()->pclk1_hz, 36000000);
    CHECK(clock_info()->adc_hz <= 14000000u);
    CHECK(clock_usb_ok());
    CHECK_EQ(g_tick_hz, 72000000);
    CHECK((RCC->CFGR & RCC_CFGR_PLLSRC) != 0u);
    CHECK_EQ(RCC->CFGR & RCC_CFGR_PLLMULL, RCC_CFGR_PLLMULL9);
    CHECK_EQ(FLASH->ACR & FLASH_ACR_LATENCY, 2);
    CHECK((RCC->CR & RCC_CR_CSSON) != 0u);
}

static void clock_falls_back_without_the_crystal(void)
{
    s_crystal_works = false;
    s_pll_works = true;
    g_host_poll = clock_hardware;
    clock_init();
    CHECK_EQ(clock_info()->source, CLOCK_HSI_PLL_64MHZ);
    CHECK_EQ(clock_info()->sysclk_hz, 64000000);
    CHECK(!clock_usb_ok());
    CHECK((RCC->CFGR & RCC_CFGR_PLLSRC) == 0u);
    CHECK((RCC->CR & (RCC_CR_HSEON | RCC_CR_CSSON)) == 0u);
}

static void clock_survives_without_the_pll(void)
{
    s_crystal_works = true;
    s_pll_works = false;
    g_host_poll = clock_hardware;
    clock_init();
    CHECK_EQ(clock_info()->source, CLOCK_HSI_8MHZ);
    CHECK_EQ(clock_info()->pclk1_hz, 8000000);
    CHECK_EQ(RCC->CFGR & (RCC_CFGR_SW | RCC_CFGR_PPRE1), 0);
    CHECK_EQ(g_tick_hz, 8000000);
}

/* ---- Serial port ------------------------------------------------------- */

static void usart_receives_and_counts_errors(void)
{
    uint8_t byte;
    usart_init(72000000u, 115200u);
    CHECK_EQ(USART1->BRR, 625);
    CHECK(host_irq_enabled(USART1_IRQn));
    usart_errors_t before = usart_errors();

    USART1->SR = USART_SR_RXNE;
    USART1->DR = 'A';
    USART1_IRQHandler();
    USART1->SR = USART_SR_RXNE | USART_SR_FE;
    USART1_IRQHandler();
    USART1->SR = USART_SR_RXNE | USART_SR_ORE;
    USART1->DR = 'B';
    USART1_IRQHandler();
    CHECK(usart_read(&byte) && (byte == 'A'));
    CHECK(usart_read(&byte) && (byte == 'B'));
    CHECK(!usart_read(&byte));

    USART1->SR = USART_SR_RXNE;
    for (int i = 0; i < 130; i++) {
        USART1_IRQHandler();
    }
    usart_errors_t after = usart_errors();
    CHECK_EQ(after.framing - before.framing, 1);
    CHECK_EQ(after.overrun - before.overrun, 1);
    CHECK_EQ(after.dropped - before.dropped, 2);
    while (usart_read(&byte)) {
    }
}

static void usart_sends_and_stops(void)
{
    usart_init(72000000u, 115200u);
    CHECK(usart_write('x'));
    CHECK(usart_write('y'));
    CHECK_EQ(g_primask, 0);
    CHECK((USART1->CR1 & USART_CR1_TXEIE) != 0u);
    USART1->SR = USART_SR_TXE | USART_SR_TC;
    CHECK(!usart_idle());
    USART1_IRQHandler();
    CHECK_EQ(USART1->DR, 'x');
    USART1_IRQHandler();
    CHECK_EQ(USART1->DR, 'y');
    USART1_IRQHandler();
    CHECK((USART1->CR1 & USART_CR1_TXEIE) == 0u);
    CHECK(usart_idle());

    int queued = 0;
    while (usart_write('z')) {
        queued++;
    }
    CHECK_EQ(queued, 512);
}

/* ---- I2C --------------------------------------------------------------- */

static uint32_t s_i2c_flags;

static void i2c_hardware(void)
{
    I2C2->SR1 = s_i2c_flags;
}

static void i2c_configuration(void)
{
    i2c_init(36000000u, 100000u);
    CHECK_EQ(I2C2->CR2, 36);
    CHECK_EQ(I2C2->CCR, 180);
    CHECK_EQ(I2C2->TRISE, 37);
    CHECK_EQ(I2C2->CR1, I2C_CR1_PE);
    CHECK_EQ((GPIOB->CRH >> 8) & 0xFFu, 0xEEu); /* PB10, PB11: open drain */
}

static void check_i2c_restarted(void)
{
    CHECK_EQ(I2C2->CR1, I2C_CR1_PE);
    CHECK_EQ(I2C2->CCR, 180);
    CHECK_EQ((GPIOB->CRH >> 8) & 0xFFu, 0xEEu);
    CHECK_EQ(g_primask, 0);
}

static void i2c_recovers_from_a_dead_bus(void)
{
    uint8_t data[4];
    i2c_init(36000000u, 100000u);

    s_i2c_flags = 0u; /* no start condition is ever sent */
    g_host_poll = i2c_hardware;
    CHECK_EQ(i2c_read(0x50, data, 4), I2C_TIMEOUT);
    CHECK(g_host_ms <= (3u * I2C_TIMEOUT_MS));
    check_i2c_restarted();

    I2C2->SR2 = I2C_SR2_BUSY; /* line held low by a device */
    CHECK_EQ(i2c_probe(0x50), I2C_TIMEOUT);
    check_i2c_restarted();
    I2C2->SR2 = 0u;

    I2C2->SR1 = s_i2c_flags = I2C_SR1_SB | I2C_SR1_ARLO;
    CHECK_EQ(i2c_probe(0x50), I2C_BUS_ERROR);
    check_i2c_restarted();
}

static void stop_done(void)
{
    I2C2->CR1 &= ~I2C_CR1_STOP;
}

static void i2c_reports_a_missing_device(void)
{
    i2c_init(36000000u, 100000u);
    I2C2->SR1 = I2C_SR1_AF;
    g_host_poll = stop_done;
    CHECK_EQ(i2c_probe(0x50), I2C_NACK);
    CHECK((I2C2->SR1 & I2C_SR1_AF) == 0u);
    CHECK((I2C2->CR1 & (I2C_CR1_ACK | I2C_CR1_POS | I2C_CR1_STOP)) == 0u);
}

static void i2c_checks_its_arguments(void)
{
    uint8_t byte = 0;
    CHECK_EQ(i2c_write(0x80, &byte, 1), I2C_BAD_ARGUMENT);
    CHECK_EQ(i2c_write(0x50, NULL, 1), I2C_BAD_ARGUMENT);
    CHECK_EQ(i2c_read(0x50, NULL, 1), I2C_BAD_ARGUMENT);
    CHECK_EQ(i2c_read(0x50, &byte, 0), I2C_BAD_ARGUMENT);
    CHECK_STR(i2c_status_name(I2C_TIMEOUT), "timeout");
    CHECK_STR(i2c_status_name((i2c_status_t)77), "unknown");
}

/* ---- ADC --------------------------------------------------------------- */

static uint32_t s_reference, s_sensor;

static void adc_hardware(void)
{
    ADC1->CR2 &= ~(ADC_CR2_RSTCAL | ADC_CR2_CAL);
    ADC1->DR = (ADC1->SQR3 == 17u) ? s_reference : s_sensor;
    ADC1->SR = ADC_SR_EOC;
}

static void adc_measures_supply_and_temperature(void)
{
    s_reference = 1489;
    s_sensor = 1774;
    g_host_poll = adc_hardware;
    CHECK(adc_init());
    CHECK_EQ(adc_vdda_mv(), 3300);
    CHECK_EQ(adc_temperature_c(), 25);
    s_sensor = 1774 - 267; /* 50 degrees more, 4.3 mV each */
    int32_t hot = adc_temperature_c();
    CHECK((hot >= 74) && (hot <= 76));
}

static void adc_reports_a_dead_converter(void)
{
    CHECK(!adc_init()); /* the calibration never ends */
    CHECK_EQ(adc_vdda_mv(), 0);
    CHECK_EQ(adc_temperature_c(), INT32_MIN);
}

/* ---- Reset cause and crash record -------------------------------------- */

static const char *cause(uint32_t flags)
{
    RCC->CSR = flags;
    reset_init();
    CHECK((RCC->CSR & RCC_CSR_RMVF) != 0u);
    return reset_cause();
}

static void reset_cause_is_the_most_specific_flag(void)
{
    CHECK_STR(cause(RCC_CSR_PORRSTF | RCC_CSR_PINRSTF), "power on");
    CHECK_STR(cause(RCC_CSR_IWDGRSTF | RCC_CSR_PINRSTF), "watchdog");
    CHECK_STR(cause(RCC_CSR_SFTRSTF | RCC_CSR_PINRSTF), "software");
    CHECK_STR(cause(RCC_CSR_PINRSTF), "reset button");
    CHECK_STR(cause(0), "unknown");
}

static void crash_on_request(void) { fault_reset(FAULT_REQUESTED, 5u); }
static void crash_with_frame(void)
{
    static const uint32_t frame[8] = {1, 2, 3, 4, 5, 6, 0x08001234, 8};
    memcpy(&_sstack[8], frame, sizeof frame);
    fault_capture(&_sstack[8]);
}
static void crash_with_bad_frame(void) { fault_capture((const uint32_t *)8); }

static void crash_record_survives_the_reset(void)
{
    fault_init();
    CHECK(fault_last() == NULL);
    g_host_ms = 1000;
    CHECK(host_resets(crash_on_request));
    fault_init(); /* next start */
    CHECK(fault_last() != NULL);
    CHECK_EQ(fault_last()->kind, FAULT_REQUESTED);
    CHECK_EQ(fault_last()->detail, 5);
    CHECK(fault_last()->uptime_ms >= 1000u);
}

static void cpu_fault_keeps_the_registers(void)
{
    SCB->CFSR = 0x8200u;
    SCB->BFAR = 0x30000000u;
    CHECK(host_resets(crash_with_frame));
    fault_init();
    CHECK_EQ(fault_last()->kind, FAULT_CPU);
    CHECK_EQ(fault_last()->pc, 0x08001234);
    CHECK_EQ(fault_last()->cfsr, 0x8200);
    CHECK_EQ(fault_last()->bfar, 0x30000000);
}

static void stack_overflow_frame_is_not_read(void)
{
    CHECK(host_resets(crash_with_bad_frame));
    fault_init();
    CHECK_EQ(fault_last()->kind, FAULT_CPU);
    CHECK_EQ(fault_last()->pc, 0);
}

static void lost_crystal_restarts(void)
{
    RCC->CIR = RCC_CIR_CSSF;
    CHECK(host_resets(NMI_Handler));
    CHECK((RCC->CIR & RCC_CIR_CSSC) != 0u);
    fault_init();
    CHECK_EQ(fault_last()->kind, FAULT_CLOCK_LOST);
    CHECK_STR(fault_name(FAULT_CLOCK_LOST), "crystal stopped");
}

/* ---- Program memory ---------------------------------------------------- */

static void image_check_finds_a_flipped_bit(void)
{
    uint8_t *flash = (uint8_t *)FLASH_BASE;
    image_header_t *header = (image_header_t *)(FLASH_BASE + 0x100u);

    for (uint32_t i = 0; i < 5000u; i++) {
        flash[i] = (uint8_t)(i * 31u);
    }
    header->size = 0u;
    CHECK_EQ(image_check(), IMAGE_NOT_FINALIZED);
    header->size = 5000u;
    header->crc = 0u;
    header->crc = crc32(CRC32_INIT, flash, 5000u);
    CHECK_EQ(image_check(), IMAGE_OK);
    flash[4999] ^= 1u;
    CHECK_EQ(image_check(), IMAGE_CORRUPT);
    flash[4999] ^= 1u;
    flash[0] ^= 0x80u;
    CHECK_EQ(image_check(), IMAGE_CORRUPT);
    header->size = 0x20001u;
    CHECK_EQ(image_check(), IMAGE_CORRUPT);
    header->size = 4u;
    CHECK_EQ(image_check(), IMAGE_CORRUPT);
}

int main(void)
{
    static const test_t tests[] = {
        TEST(clock_uses_the_crystal),
        TEST(clock_falls_back_without_the_crystal),
        TEST(clock_survives_without_the_pll),
        TEST(usart_receives_and_counts_errors),
        TEST(usart_sends_and_stops),
        TEST(i2c_configuration),
        TEST(i2c_recovers_from_a_dead_bus),
        TEST(i2c_reports_a_missing_device),
        TEST(i2c_checks_its_arguments),
        TEST(adc_measures_supply_and_temperature),
        TEST(adc_reports_a_dead_converter),
        TEST(reset_cause_is_the_most_specific_flag),
        TEST(crash_record_survives_the_reset),
        TEST(cpu_fault_keeps_the_registers),
        TEST(stack_overflow_frame_is_not_read),
        TEST(lost_crystal_restarts),
        TEST(image_check_finds_a_flipped_bit),
    };
    return RUN(tests, set_up);
}
