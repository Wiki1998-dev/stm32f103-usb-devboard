# STM32F103CBTx PCB

A compact carrier/development board for the STM32F103CBTx microcontroller (ARM Cortex-M3, LQFP48 package), featuring USB power and communication, SWD debug access, and USART/I2C breakout headers. The board is designed for manufacture at JLCPCB using their standard two-layer prototype process.

| | |
|---|---|
| **MCU** | STM32F103CBTx (Cortex-M3, LQFP48) |
| **Layers** | 2 |
| **Interfaces** | USB (Micro-USB), USART, SWD, I2C |
| **Revision** | 0.3 |
| **Status** | In development |

---

## Table of Contents

1. [Overview](#1-overview)
2. [Features](#2-features)
3. [Hardware Description](#3-hardware-description)
4. [Schematic](#4-schematic)
5. [PCB Layout](#5-pcb-layout)
6. [Connector Pinout](#6-connector-pinout)
7. [Power Supply](#7-power-supply)
8. [Manufacturing Specification (JLCPCB)](#8-manufacturing-specification-jlcpcb)
9. [Getting Started](#9-getting-started)
10. [Repository Structure](#10-repository-structure)
11. [Bill of Materials](#11-bill-of-materials)
12. [Revision History](#12-revision-history)
13. [License](#13-license)

---

## 1. Overview

This repository contains the schematic, PCB layout, and manufacturing files for a minimal STM32F103CBTx development board. The design provides USB-powered 3.3 V regulation, an HSE crystal oscillator, standard debug/programming access via SWD, and header breakouts for USART and I2C peripherals. It is intended as a reusable base board for embedded projects built around the STM32F103 series.

## 2. Features

- STM32F103CBTx microcontroller (Cortex-M3, LQFP48)
- Micro-USB connector for 5 V power input and USB D+/D- signal routing (PA11/PA12)
- On-board 3.3 V regulation via AMS1117-3.3 linear regulator, with power-on LED indicator
- External HSE crystal (Y1) with associated load capacitors
- Reset button (SW2) with 100 nF on NRST
- BOOT0 slide switch (SW1) for the built-in serial bootloader
- 4-pin SWD header for debugging and firmware programming
- 4-pin USART header for serial communication
- 4-pin I2C header for peripheral connectivity
- Ferrite bead (FB1) filtering on the VDDA analog supply rail
- Four mounting holes for enclosure or standoff installation
- Two-layer PCB compatible with JLCPCB standard prototyping capabilities

## 3. Hardware Description

The schematic is organized into two functional sections:

**Power Supply**
5 V is supplied from the Micro-USB VBUS line and regulated to 3.3 V by an AMS1117-3.3 linear regulator (U1). Input and output decoupling capacitors are placed adjacent to the regulator, and a red LED (D1) with a current-limiting resistor provides a visual power-on indication.

**Microcontroller and USB**
The STM32F103CBTx (U2) is supported by an HSE crystal oscillator (Y1) with load capacitors, a reset button with a 100 nF capacitor on NRST (the chip has an internal pull-up), and a slide switch that connects BOOT0 to GND or 3.3 V through a 10 k resistor. The VDD and VDDA supply pins are decoupled per standard ST reference design practice, with a ferrite bead isolating the VDDA analog rail. USB D+/D- lines are routed from the Micro-USB connector to PA11/PA12, with a pull-up resistor on D+ for USB full-speed device enumeration. General-purpose I/O is broken out to labeled 2.54 mm pitch headers for USART, SWD, and I2C.

## 4. Schematic

![Schematic](docs/images/schematic.png)

## 5. PCB Layout

The board is a two-layer design with top-layer routing shown below. Connectors (USART, SWD, USB, I2C) are placed along the board edges for external access, while the microcontroller, crystal, and decoupling capacitors are centrally located to minimize trace length on clock and power-critical nets.

![PCB Layout](docs/images/pcb-layout.png)

**3D Render**

![3D Render](docs/images/pcb-3d-render.png)

## 6. Connector Pinout

Pin 1 is the square pad. **3.3 V is on pin 1 and GND on pin 4 of every header**; check your cable against the pin names printed on the board.

**SWD Header (4-pin)**

| Pin | Signal |
|-----|--------|
| 1 | 3.3V |
| 2 | SWDIO (PA13) |
| 3 | SWCLK (PA14) |
| 4 | GND |

**USART Header (4-pin)**

| Pin | Signal |
|-----|--------|
| 1 | 3.3V |
| 2 | TX (PA9, output of the STM32) |
| 3 | RX (PA10, input of the STM32) |
| 4 | GND |

These are the default USART1 pins, also used by the bootloader (revisions 0.1 and 0.2 used PB6/PB7). Connect TX to the RX of the other device and RX to its TX.

**I2C Header (4-pin)**

| Pin | Signal |
|-----|--------|
| 1 | 3.3V |
| 2 | SCL (PB10, I2C2) |
| 3 | SDA (PB11, I2C2) |
| 4 | GND |

SCL and SDA have 2.2 k pull-ups to 3.3 V on the board.

**USB (Micro-USB)**

| Pin | Signal |
|-----|--------|
| VBUS | 5V input |
| D- | PA11 |
| D+ | PA12 |
| GND | GND |

**BOOT0**

SW1 selects BOOT0. Low (GND) boots from flash; high starts the built-in bootloader after a reset. BOOT1 (PB2) is held low by R6, as the bootloader requires. The STM32F103 bootloader works over USART1 only (the USART header); it has no USB DFU mode.

## 7. Power Supply

| Parameter | Value |
|---|---|
| Input | 5 V, via Micro-USB VBUS |
| Regulator | AMS1117-3.3 (U1) |
| Output | 3.3 V regulated rail |
| Indicator | Red LED (D1) with series resistor |
| Filtering | Input/output bulk and decoupling capacitors; ferrite bead (FB1) isolating VDDA |

## 8. Manufacturing Specification (JLCPCB)

The PCB was designed to comply with JLCPCB's standard two-layer prototyping design rules.

| Parameter | Value Used |
|---|---|
| Layers | 2 |
| Minimum trace width / spacing | 0.2 mm / 0.2 mm (8 mil) |
| Minimum drill size | 0.3 mm |
| Minimum annular ring | 0.15 mm (vias) |
| Minimum via | 0.3 mm drill / 0.6 mm pad |
| Board size | 35.4 mm x 38.15 mm |
| Board thickness | 1.6 mm (standard) |
| Copper weight | 1 oz |
| Surface finish | HASL or ENIG (ENIG recommended for the LQFP48 fine-pitch footprint) |
| Outline tolerance | ±0.2 mm |

These values reflect JLCPCB's standard capability limits at the time of design and should be reconfirmed against the current [JLCPCB capabilities documentation](https://jlcpcb.com/capabilities/pcb-capabilities) prior to fabrication, as fab-house design rules are subject to change.

## 9. Getting Started

1. **Power:** Connect a Micro-USB cable to supply 5 V to the board.
2. **Programming via SWD:** Connect an ST-Link or compatible debug probe to the 4-pin SWD header and flash using STM32CubeProgrammer, OpenOCD, or an equivalent toolchain.
3. **Programming via USART:** Connect a 3.3 V USB-to-serial adapter to the USART header, set SW1 to BOOT0 high, press RESET, and flash with STM32CubeProgrammer (UART). Set SW1 back to low and press RESET to run the program.
4. **Serial communication:** Use the USART header (USART1 on PA9/PA10, 3.3 V logic) for UART-based debugging or communication.
5. **I2C peripherals:** Connect external I2C devices to the I2C header (SDA, SCL, 3.3V, GND).
6. **Firmware:** [`firmware/`](firmware/README.md) contains firmware for this board with a command line on USART and USB, a hardware self-test and a production test program. It has been tested in simulation, not yet on a real board.

## 10. Repository Structure

```
.
├── docs/
│   └── images/
│       ├── schematic.png
│       ├── pcb-layout.png
│       └── pcb-3d-render.png
├── hardware/
│   ├── kicad/            # Native KiCad project (open Stm32pcb.kicad_pro here)
│   │   ├── Stm32pcb.kicad_pro
│   │   ├── Stm32pcb.kicad_sch
│   │   ├── Stm32pcb.kicad_pcb
│   │   ├── Stm32pcb.kicad_prl
│   │   ├── Stm32pcb.kicad_dru      # JLCPCB rules; the name must match the project
│   │   └── Stm32pcb-backups/   # Automatic KiCad project backups
│   ├── gerbers/          # Fabrication-ready Gerber, drill, pick-and-place, and job files
│   ├── step/             # Exported 3D STEP model of the assembled board
│   └── bom.csv           # Bill of materials for assembly
├── firmware/             # Firmware, its tests and the production test program
├── libraries/            # 3D models; the board links to the USB connector model here
├── README.md
└── LICENSE
```

The schematic and PCB live together under `hardware/kicad/` because KiCad expects the `.kicad_pro`, `.kicad_sch`, and `.kicad_pcb` files to sit in the same directory to open correctly; splitting them into separate folders would break the project.

## 11. Bill of Materials

| Reference | Component | Description |
|---|---|---|
| U1 | AMS1117-3.3 | 3.3 V LDO regulator |
| U2 | STM32F103CBTx | LQFP48 microcontroller, 128 KB flash. The C8 (64 KB) is pin-compatible |
| Y1 | 8 MHz crystal, 3225 | HSE oscillator. Choose a part with 10 pF load capacitance to match C11/C12 (10 pF) |
| D1 | LED (red) | Power indicator |
| FB1 | Ferrite bead | VDDA supply filtering |
| — | Decoupling capacitors | Distributed across VDD/VDDA per ST reference design |
| — | Micro-USB connector | USB power and data |
| SW1 | PCM12 slide switch | BOOT0 |
| SW2 | Omron B3U-1000P push button | RESET |
| C9 | 10 µF, 0805 | 5 V input capacitor; USB allows at most 10 µF on VBUS |
| — | Pin headers (4-pin, ×3) | USART, SWD, I2C |

The table above is a summary; the exported CAD bill of materials with quantities and footprints is included as [`hardware/bom.csv`](hardware/bom.csv). Add manufacturer part numbers and LCSC/Digi-Key codes to that file before ordering JLCPCB SMT assembly.

## 12. Revision History

| Revision | Date | Notes |
|---|---|---|
| 0.1 | 2026-07-29 | Initial release |
| 0.2 | 2026-12-28 | USART1 TX/RX labels corrected (PB6 is TX, PB7 is RX); board edge moved so the USB connector overhangs it as Würth specifies; stray copper removed; JLCPCB rule file and USB 3D model load again; connector tables in this README corrected; manufacturing files regenerated |
| 0.3 | 2026-12-28 | Reset button; USART header moved to PA9/PA10 and BOOT1 pulled down, so the serial bootloader works; USB shield grounded; C9 reduced to 10 µF; pin names on the silkscreen; MCU set to CBTx and crystal to 8 MHz |

## 13. License

This project is released under the [MIT License](LICENSE).

---

**Author:** Waqar
