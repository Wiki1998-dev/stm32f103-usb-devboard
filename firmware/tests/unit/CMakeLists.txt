# Host tests, with the address and undefined-behaviour sanitizers.
set(SRC ${CMAKE_SOURCE_DIR}/src)
set(CMAKE_BUILD_TYPE Debug)

function(unit_test name)
  add_executable(${name} ${name}.c host.c ${ARGN})
  target_include_directories(${name} PRIVATE ${SRC} .)
  target_include_directories(${name} SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/cmsis/include)
  target_compile_definitions(${name} PRIVATE UNIT_TEST STM32F103xB
    __CORE_CM3_H_GENERIC __CORE_CM3_H_DEPENDANT)
  target_compile_options(${name} PRIVATE
    -include ${CMAKE_CURRENT_SOURCE_DIR}/core_host.h -Wall -Wextra -Werror -Wshadow
    -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast -g -O1
    -fsanitize=address,undefined -fno-sanitize-recover=undefined)
  target_link_options(${name} PRIVATE -fsanitize=address,undefined)
  if(COVERAGE)
    target_compile_options(${name} PRIVATE --coverage)
    target_link_options(${name} PRIVATE --coverage)
  endif()
  add_test(NAME ${name} COMMAND ${name})
endfunction()

unit_test(test_logic ${SRC}/console.c ${SRC}/crc32.c ${SRC}/port.c)
unit_test(test_drivers ${SRC}/adc.c ${SRC}/clock.c ${SRC}/crc32.c ${SRC}/fault.c
  ${SRC}/i2c.c ${SRC}/image.c ${SRC}/reset.c ${SRC}/usart.c)
unit_test(test_usb ${SRC}/uid.c ${SRC}/usb_dev.c ${SRC}/usb_hw.c)
