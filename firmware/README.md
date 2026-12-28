# Devboard firmware

Firmware for the STM32F103CB devboard, revision 0.3: a command line on the serial header and on USB, an I2C master, and a self-test for production. It is written in C11 directly on the registers. There is no vendor library, no operating system and no dynamic memory; only the register definitions in `third_party/cmsis` come from ST and ARM.

> **Status:** tested on a PC and in a simulator, as described under [Tests](#tests). It has **not yet run on a real board**. See [Before the first series](#before-the-first-series).

## Build

Needed: CMake 3.20, Ninja, Python 3 and the GNU Arm toolchain (`gcc-arm-none-eabi`, tested with 13.2).

```sh
cd firmware
cmake -G Ninja -B build/target -DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake
cmake --build build/target
```

The result is `build/target/devboard.bin` and `devboard.hex` (about 14 KB flash, 6 KB RAM including a 3 KB stack, of which 0.4 KB were used in the simulator, without USB). Size and checksum are written into the image after linking, so use these two files rather than the `.elf` for programming; an image from the `.elf` fails the flash test.

## Program the board

**SWD (J2)** with an ST-Link:

```sh
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg \
        -c "program build/target/devboard.bin 0x08000000 verify reset exit"
```

**Serial (J3)** with a 3.3 V USB-serial adapter: set SW1 to BOOT0 high, press RESET, then

```sh
stm32flash -w build/target/devboard.bin -v /dev/ttyUSB0
```

Set SW1 back to low and press RESET. The bootloader of this chip does not work over USB.

## Command line

Serial header J3 with 115200 baud, 8N1, or the USB serial port. Both can be used at the same time.

| Command | Purpose |
|---|---|
| `help` | list of commands |
| `info` | version, serial number, clock, supply voltage, reset cause, error counters |
| `selftest` | checks the hardware, see below |
| `scan` | finds I2C devices on J4 |
| `read <addr> <reg> [count]` | reads up to 32 bytes from an I2C device |
| `write <addr> <reg> <data...>` | writes to an I2C device |
| `fault` | registers of the last crash |
| `crash fault\|hang\|record` | provokes a crash to check the fault handling |
| `reset` | restarts the board |

Numbers are decimal or hexadecimal with `0x`.

## Behaviour on errors

| Event | Reaction |
|---|---|
| Crystal does not start | runs from the internal oscillator at 64 MHz; everything but USB works, `info` and the self-test report it |
| Crystal stops while running | restart, then as above |
| Program hangs | watchdog restarts the board after 2 s (1.3 to 2.7 s, the oscillator is not precise) |
| CPU fault, stack overflow, unexpected interrupt | registers are saved in RAM, the board restarts and announces the crash |
| I2C bus blocked or device silent | the call ends after 25 ms per step and the bus is freed with clock pulses |
| USB cable pulled, terminal closed | output is discarded, nothing waits |

The stack is at the lower end of the RAM: an overflow causes a fault instead of overwriting variables.

## Production test

`tools/factory_test.py` runs on the PC of the test station and needs Python 3.9 and `pyserial`.

1. Connect the serial adapter to J3 (GND, TX, RX) and the USB connector to the PC. Nothing may be connected to J4.
2. Program the board and verify it.
3. Run the test:

   ```sh
   python3 tools/factory_test.py /dev/ttyUSB0 --firmware 1.0.0 --usb --operator NAME --log factory_log.csv
   ```

4. Exit code 0: passed. 1: failed, the output names the test. 2: the test could not be carried out, for example because the cable is loose; repeat it.

Each run adds a line with time, operator, chip serial number and all measured values to the CSV file.

| Test | Checks | Limit |
|---|---|---|
| `flash` | checksum of the program | exact |
| `flash_size` | memory size reported by the chip | at least 128 KB |
| `ram` | March C- and address test of everything above the stack | no error |
| `crystal` | Y1, C11, C12 | runs at 72 MHz |
| `supply` | 3.3 V, measured against the internal reference | 3.1 to 3.5 V |
| `temperature` | internal sensor and ADC | -20 to 85 °C |
| `boot1` | R6 | pulls low |
| `i2c_pullups` | R4, R5 | pull high |
| `i2c_bus` | an address without a device is not acknowledged | no answer |
| `usb` | R3, or a completed USB connection | D+ high |
| `bridges` | solder bridges between unused pins, to 3.3 V and to GND | none |
| `usb_link` | with `--usb`: the board answers on its own USB port | same serial number |

Not covered: the reset button, switch SW1, the LED, the contacts of J2 and J4, and the 5 V input unless the board is powered through USB. These need a look or a test adapter.

## Tests

| What | Command | Tools |
|---|---|---|
| Drivers and logic on the PC, with address and undefined-behaviour sanitizers | `cmake -G Ninja -B build/host && cmake --build build/host && ctest --test-dir build/host --output-on-failure` | GCC on x86-64 Linux |
| Python tools | `python3 -m unittest discover -s tests/tools` | Python 3 |
| The finished binary in a simulated board | `renode-test tests/renode/devboard.robot` | [Renode](https://renode.io) 1.15.3 |
| Static analysis | `cppcheck --enable=warning,style,performance,portability --std=c11 -DSTM32F103xB -Isrc -Ithird_party/cmsis/include src` | cppcheck 2.13 |

- **USB** is tested against a model of the peripheral and of a host: enumeration, malformed and random requests, flow control, halt, suspend and reset. The simulator does not include USB.
- **I2C** is tested in the simulator with reads of every length from 1 to 32 bytes. The model in `tests/renode/i2c.py` counts protocol violations and bytes that were read too many.
- **The self-test** is run on a good board and on boards with missing resistors, a solder bridge, a short to GND, damaged program memory and a dead crystal.

The models are written from the reference manual (RM0008). They show that the firmware follows the manual, not that the board works.

## Before the first series

- [ ] Run the production test and a day of continuous operation on real boards, including `crash fault`, `crash hang` and a shorted crystal.
- [ ] Check USB with Windows, Linux and macOS, on a direct port and through a hub.
- [ ] Check SCL and SDA with an oscilloscope: 100 kHz, rise time below 1 µs.
- [ ] Replace `USB_VID` and `USB_PID` in `src/config.h`. The present pair 1209:0001 is reserved for private tests and must not be distributed.
- [ ] Compare the limits in `src/config.h` with the measured values of the first boards.
- [ ] Read the current errata sheet of the STM32F103xB for the chip revision on the boards.
- [ ] Decide whether read-out protection is to be set. The firmware does not change the option bytes.

## Source files

| File | Content |
|---|---|
| `main.c`, `startup.c`, `linker/` | start, main loop, memory layout |
| `config.h`, `board.h` | settings and test limits; pin assignment |
| `clock.c`, `tick.c`, `watchdog.c`, `reset.c`, `fault.c` | clock with fallback, 1 ms time base, supervision |
| `usart.c`, `i2c.c`, `adc.c`, `gpio.h`, `uid.c` | drivers |
| `usb_hw.c`, `usb_dev.c` | USB registers; USB protocol and serial port |
| `port.c`, `console.c`, `commands.c` | text output, line input, commands |
| `selftest.c`, `image.c`, `crc32.c` | self-test and program checksum |
