# STM32F103CBTx PCB

A compact carrier/development board for the STM32F103CBTx microcontroller (ARM Cortex-M3, LQFP48 package), featuring USB power and communication, SWD debug access, and USART/I2C breakout headers. The board is designed for manufacture at JLCPCB using their standard two-layer prototype process.

| | |
|---|---|
| **MCU** | STM32F103CBTx (Cortex-M3, LQFP48) |
| **Layers** | 2 |
| **Interfaces** | USB (Micro-USB), USART, SWD, I2C |
| **Revision** | 0.1 |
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
- Reset push-button with pull-up and decoupling
- BOOT0 control (switch/jumper) for entering the system bootloader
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
The STM32F103CBTx (U2) is supported by an HSE crystal oscillator (Y1) with load capacitors, a reset circuit (push-button, pull-up resistor, and decoupling capacitor), and a BOOT0 pull-down with a switch to force bootloader entry. The VDD and VDDA supply pins are decoupled per standard ST reference design practice, with a ferrite bead isolating the VDDA analog rail. USB D+/D- lines are routed from the Micro-USB connector to PA11/PA12, with a pull-up resistor on D+ for USB full-speed device enumeration. General-purpose I/O is broken out to labeled 2.54 mm pitch headers for USART, SWD, and I2C.

## 4. Schematic

![Schematic](docs/images/schematic.png)

## 5. PCB Layout

The board is a two-layer design with top-layer routing shown below. Connectors (USART, SWD, USB, I2C) are placed along the board edges for external access, while the microcontroller, crystal, and decoupling capacitors are centrally located to minimize trace length on clock and power-critical nets.

![PCB Layout](docs/images/pcb-layout.png)

**3D Render**

![3D Render](docs/images/pcb-3d-render.png)

## 6. Connector Pinout

Pin assignments below are derived from the schematic and PCB silkscreen. Verify against the source design files prior to integration.

**SWD Header (4-pin)**

| Pin | Signal |
|-----|--------|
| 1 | SWDIO |
| 2 | GND |
| 3 | SWCLK |
| 4 | 3.3V |

**USART Header (4-pin)**

| Pin | Signal |
|-----|--------|
| 1 | GND |
| 2 | RX |
| 3 | TX |
| 4 | 3.3V |

**I2C Header (4-pin)**

| Pin | Signal |
|-----|--------|
| 1 | GND |
| 2 | SCL |
| 3 | SDA |
| 4 | 3.3V |

**USB (Micro-USB)**

| Pin | Signal |
|-----|--------|
| VBUS | 5V input |
| D- | PA11 |
| D+ | PA12 |
| GND | GND |

**BOOT0**

A switch or jumper pulls BOOT0 high to force the STM32 into the system bootloader (for USB or UART DFU flashing). BOOT0 should remain low for normal boot from flash memory.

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
| Minimum trace width / spacing | 6 mil (0.153 mm) |
| Minimum drill size | 0.3 mm |
| Minimum annular ring | 0.13 mm (5 mil) |
| Minimum via | 0.3 mm drill / 0.6 mm pad |
| Board thickness | 1.6 mm (standard) |
| Copper weight | 1 oz |
| Surface finish | HASL or ENIG (ENIG recommended for the LQFP48 fine-pitch footprint) |
| Outline tolerance | ±0.2 mm |

These values reflect JLCPCB's standard capability limits at the time of design and should be reconfirmed against the current [JLCPCB capabilities documentation](https://jlcpcb.com/capabilities/pcb-capabilities) prior to fabrication, as fab-house design rules are subject to change.

## 9. Getting Started

1. **Power:** Connect a Micro-USB cable to supply 5 V to the board.
2. **Programming via SWD:** Connect an ST-Link or compatible debug probe to the 4-pin SWD header and flash using STM32CubeProgrammer, OpenOCD, or an equivalent toolchain.
3. **Programming via bootloader:** Set BOOT0 high, reset the board, and flash via the STM32 system bootloader (USB DFU or UART, depending on wiring).
4. **Serial communication:** Use the USART header (TX/RX, 3.3 V logic) for UART-based debugging or communication.
5. **I2C peripherals:** Connect external I2C devices to the I2C header (SDA, SCL, 3.3V, GND).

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
│   │   ├── stm32pcb.kicad_dru
│   │   └── Stm32pcb-backups/   # Automatic KiCad project backups
│   ├── gerbers/          # Fabrication-ready Gerber, drill, pick-and-place, and job files
│   ├── step/             # Exported 3D STEP model of the assembled board
│   └── bom.csv           # Bill of materials for assembly
├── libraries/            # Reference 3D-model downloads not used by the current design
├── README.md
└── LICENSE
```

The schematic and PCB live together under `hardware/kicad/` because KiCad expects the `.kicad_pro`, `.kicad_sch`, and `.kicad_pcb` files to sit in the same directory to open correctly; splitting them into separate folders would break the project.

## 11. Bill of Materials

| Reference | Component | Description |
|---|---|---|
| U1 | AMS1117-3.3 | 3.3 V LDO regulator |
| U2 | STM32F103CBTx | LQFP48 microcontroller |
| Y1 | Crystal | HSE oscillator, with load capacitors C11/C12 |
| D1 | LED (red) | Power indicator |
| FB1 | Ferrite bead | VDDA supply filtering |
| — | Decoupling capacitors | Distributed across VDD/VDDA per ST reference design |
| — | Micro-USB connector | USB power and data |
| — | Tactile switches | RESET and BOOT0 |
| — | Pin headers (4-pin, ×3) | USART, SWD, I2C |

The table above is a summary; the exported CAD bill of materials with quantities and footprints is included as [`hardware/bom.csv`](hardware/bom.csv). Add manufacturer part numbers and LCSC/Digi-Key codes to that file before ordering JLCPCB SMT assembly.

## 12. Revision History

| Revision | Date | Notes |
|---|---|---|
| 0.1 | 2026-07-29 | Initial release |

## 13. License

This project is released under the [MIT License](LICENSE).

---

**Author:** Waqar
