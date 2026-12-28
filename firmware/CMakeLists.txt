cmake_minimum_required(VERSION 3.20)
project(devboard C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(WARNINGS -Wall -Wextra -Werror -Wconversion -Wsign-conversion -Wshadow
    -Wstrict-prototypes -Wmissing-prototypes -Wundef -Wformat=2 -Wswitch-enum
    -Wdouble-promotion -Wcast-align -Wwrite-strings)

# Without the ARM toolchain file the unit tests are built for this computer.
if(NOT CMAKE_CROSSCOMPILING)
  enable_testing()
  add_subdirectory(tests/unit)
  return()
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
# Determined at every build, so that an image never carries an old revision.
add_custom_target(revision
  COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
          -DOUTPUT=${CMAKE_BINARY_DIR}/generated/revision.h
          -P ${CMAKE_SOURCE_DIR}/cmake/revision.cmake
  BYPRODUCTS ${CMAKE_BINARY_DIR}/generated/revision.h)

add_executable(devboard
  src/adc.c src/clock.c src/commands.c src/console.c src/crc32.c src/fault.c
  src/i2c.c src/image.c src/main.c src/port.c src/reset.c src/selftest.c
  src/startup.c src/tick.c src/uid.c src/usart.c src/usb_dev.c src/usb_hw.c
  src/watchdog.c)
set_target_properties(devboard PROPERTIES SUFFIX .elf)
add_dependencies(devboard revision)

target_include_directories(devboard PRIVATE src ${CMAKE_BINARY_DIR}/generated)
target_include_directories(devboard SYSTEM PRIVATE third_party/cmsis/include)
target_compile_definitions(devboard PRIVATE STM32F103xB)
target_compile_options(devboard PRIVATE ${WARNINGS} -Os -g3 -ffunction-sections
  -fdata-sections -fno-common -fstack-usage -Wstack-usage=512)

set(LD_SCRIPT ${CMAKE_SOURCE_DIR}/linker/stm32f103xb.ld)
set_target_properties(devboard PROPERTIES LINK_DEPENDS ${LD_SCRIPT})
target_link_options(devboard PRIVATE -T${LD_SCRIPT} -nostartfiles --specs=nano.specs
  -Wl,--gc-sections -Wl,--fatal-warnings -Wl,-Map=devboard.map -Wl,--print-memory-usage)

add_custom_command(TARGET devboard POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O binary devboard.elf devboard.raw
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/finalize_image.py
          devboard.raw devboard.bin devboard.hex
  COMMAND ${CMAKE_SIZE} devboard.elf
  BYPRODUCTS devboard.raw devboard.bin devboard.hex devboard.map)
