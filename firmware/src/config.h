#ifndef CONFIG_H
#define CONFIG_H

/* Product-level settings. Hardware wiring is in board.h. */

#define FW_VERSION_MAJOR 1u
#define FW_VERSION_MINOR 0u
#define FW_VERSION_PATCH 0u

#define BOARD_NAME "stm32f103-usb-devboard"
#define BOARD_REVISION "0.3"

#define CONSOLE_BAUD 115200u

#define I2C_SPEED_HZ 100000u
#define I2C_TIMEOUT_MS 25u

/* Nominal watchdog period. The LSI runs at 30..60 kHz (40 kHz nominal), so the
   real period is 0.67x to 1.33x of this value. */
#define WATCHDOG_PERIOD_MS 2000u

/* 0x1209:0x0001 is the pid.codes identifier for private testing. It must be
   replaced by an assigned VID/PID before boards are given to anyone else. */
#define USB_VID 0x1209u
#define USB_PID 0x0001u
#define USB_MANUFACTURER "Waqar"
#define USB_PRODUCT "STM32F103 Devboard"

/* Acceptance limits of the board self-test */
#define TEST_VDDA_MIN_MV 3100u
#define TEST_VDDA_MAX_MV 3500u
#define TEST_TEMP_MIN_C (-20)
#define TEST_TEMP_MAX_C 85
#define TEST_FLASH_KB 128u

#endif
