English · [Русская версия](HARDWARE.md) · [Українська](HARDWARE_UK.md)

# Hardware

The firmware is written for a specific board, but its peripherals are
standard: everything can be assembled on a breadboard from modules. Below
is what the firmware expects from the hardware, pin by pin. The pinout is
taken from the source code; if your board is routed differently, edit the
files listed in the tables.

Contents:

1. [Components](#components)
2. [Schematic](#schematic)
3. [Microcontroller pins](#microcontroller-pins)
4. [Clocking and power](#clocking-and-power)
5. [Display](#display)
6. [PSRAM](#psram)
7. [SD card](#sd-card)
8. [PS/2](#ps2)
9. [Touch panel](#touch-panel)
10. [Built-in Micro-80 keyboard](#built-in-micro-80-keyboard)
11. [UART](#uart)
12. [Sound output](#sound-output)
13. [Microcontroller memory map](#microcontroller-memory-map)
14. [Minimal build](#minimal-build)
15. [Porting to another board](#porting-to-another-board)

---

## Components

| Block | Chip | Required | Where in the code |
|---|---|---|---|
| Microcontroller | PIC32MZ2048EFH100 (TQFP-100): MIPS32 M5150 core with FPU, 2 MB Flash, 512 KB RAM | yes | `Source/Config_Bits.c`, `Source/Board.c` |
| Oscillator | 40 MHz, CMOS output (EC mode) | yes | `Source/Config_Bits.c`, `POSC_HZ` in `Source/Board.c` |
| Display | TFT KD035HVFBA062, 3.5", 480×320, 8-bit parallel bus | yes | `Source/EBI/`, `Source/Graphics/KD035HVFBA062.c` |
| PSRAM | APS6404L (AP Memory), 8 MB, SPI, 3.3 V | strongly recommended | `Source/PSRAM/aps6404l.c` |
| SD card | microSD slot with a card-detect contact | yes | `Source/fatfs/` |
| PS/2 | mini-DIN 6 connector | one of the input devices | `Source/KeyBoard.c` |
| Touch panel | FT6336U (capacitive, I2C) | no | `Source/Touch/` |
| Micro-80 keyboard | 8×7 matrix + 3 buttons + 3 LEDs | no | `Source/KeyBoard.c` |
| USB-UART | any 3.3 V adapter that supports 921600 baud | strongly recommended | `Source/UART.c`, `Source/HostLink.c` |
| Sound | low-pass filter + amplifier + speaker | no | `Source/Sound.c`, `Source/AT/sblaster.c` |
| Programmer | PICkit 4 / PICkit 5 / ICD 4 / MPLAB Snap, ICSP connector | for flashing | — |

---

## Schematic

The schematic of the original board: [schematic/micro80.pdf](schematic/micro80.pdf)
(8 sheets). The board is called "Micro-80": it was made for an emulator of
that computer, and the PC/AT came to it later (see
[README](../README.md#project-history)). So the schematic has parts the
PC emulator does not need.

| Sheet | What is on it | Picture |
|---|---|---|
| 1 | PIC32MZ, oscillator, ICSP, keyboard matrix with diodes, LEDs, PS/2, VGA and composite video connectors | [sheet1_mcu.png](schematic/sheet1_mcu.png) |
| 2 | Sound output: two-stage RC filter and a TDA2822 amplifier in bridge mode | [sheet2_sound.png](schematic/sheet2_sound.png) |
| 3 | APS6404L PSRAM and MX25L25645G flash on a shared SPI bus | [sheet3_psram_flash.png](schematic/sheet3_psram_flash.png) |
| 4 | Power: battery, TP4056 charger, MAX1701 (3.3 V) and NCP1402 (5 V) boost converters | [sheet4_power.png](schematic/sheet4_power.png) |
| 5 | microSD slot | [sheet5_sd.png](schematic/sheet5_sd.png) |
| 6 | TFT connector, MAX8631 backlight, touch panel pull-ups | [sheet6_tft.png](schematic/sheet6_tft.png) |
| 7 | Tape recorder input and output (MCP601, 7400) — from the Micro-80 | [sheet7_tape.png](schematic/sheet7_tape.png) |
| 8 | USB-C and CP2104 USB-UART | [sheet8_usb_uart.png](schematic/sheet8_usb_uart.png) |

![Sheet 1: microcontroller, keyboard, connectors](schematic/sheet1_mcu.png)

![Sheet 2: TDA2822 sound output](schematic/sheet2_sound.png)

Where the schematic differs from what the firmware expects:

- **Oscillator.** On sheet 1, Y1 is marked 24 MHz, but the firmware is
  written for 40 MHz (`POSC_HZ`, PLL input divider 5). The board has a
  40 MHz part: with 24 MHz the UART rates would be wrong and the 921600
  baud log would be unreadable. If you fit the oscillator from the
  schematic, see [Clocking and power](#clocking-and-power).
- **Display.** On sheet 6 the connector is marked KD035HVFMA035, while the
  firmware driver is written for the KD035HVFBA062. Check the connector and
  the controller before using another module.
- **Pins the PC/AT firmware does not use:** RA6 and RA14 (tape recorder),
  RA9 (battery voltage through the R13/R14 divider), RB8–RB10, RB14, RB15
  (Micro-80 VGA and composite video). The MX25L25645G flash on sheet 3 is
  not used either: the firmware only keeps its CS (RA15) high.
- **SD card pull-ups** on the schematic are 1 kΩ (R34, R35) on DO and CLK;
  the 10–47 kΩ given in [SD card](#sd-card) also work.
- **RF13** is a debug pin with LED D12 (`TEST_PIN` in `Source/Board.h`).
- **The backlight** (RD13) is controlled over one wire: the MAX8631 counts
  pulses on its enable input, and their number sets the brightness
  (`Set_BackLight` in `Source/Graphics/KD035HVFBA062.c`).

This is the original schematic by the board designer and may contain
inaccuracies. When building your own board, rely first on the pin table
below — it is taken from the firmware sources.

---

## Microcontroller pins

| Pin | Direction | Function |
|---|---|---|
| RA0 | output | touch panel reset |
| RA4 | output | PSRAM CS (active low) |
| RA5 | input/output, open drain | PS/2 DATA |
| RA7 | output | TFT reset (active low) |
| RA15 | output, always 1 | CS of the second SPI chip on the original board (flash). Held at 1 so that it does not interfere on the bus; if that chip is absent, the pin is free |
| RB2, RB3, RB4 | outputs, 0 = lit | УС (control), СС (shift), РУС (Russian/Latin layout) LEDs of the built-in keyboard |
| RC14 | output | SD card CS |
| RD0 | output | SDO4 → PSRAM SI (MOSI) |
| RD1 | output | SCK1 → SD card SCK |
| RD2 | input | SDI1 ← SD card DO (MISO) |
| RD3 | output | SDO1 → SD card DI (MOSI) |
| RD4 | output | U4TX → USB-UART adapter RX |
| RD5 | input | U4RX ← USB-UART adapter TX |
| RD9 | input | SD card detect (1 = card inserted) |
| RD10 | output | SCK4 → PSRAM SCLK |
| RD11 | input | SDI4 ← PSRAM SO (MISO) |
| RD12 | output | sound: PC Speaker (level) and Sound Blaster (OC8 PWM) |
| RD13 | output | TFT backlight: MAX8631 enable input, brightness set by the number of pulses |
| RE8 | input, INT1 | touch panel interrupt |
| RE9 | input, INT2 | PS/2 CLK |
| RF0–RF5, RF8, RF12 | outputs, open drain | Micro-80 keyboard columns |
| RG0, RG1, RG6–RG9, RG12 | inputs with pull-up | Micro-80 keyboard rows |
| RF13 | output | debug pin, LED D12 |
| RG13, RG14, RG15 | inputs with pull-up | РУС, УС, СС buttons (СС held at power-on = overclock) |
| SCL2, SDA2 | I2C2 | touch panel |
| EBID0–EBID7 | bus | TFT data |
| EBIA6 | output | TFT D/C (0 = command, 1 = data) |
| EBIA12 | output | TFT CS (active low) |
| EBIOE, EBIWE | outputs | TFT RD and WR |
| MCLR, PGEC/PGED | — | ICSP |

Package pin numbers for the EBI and I2C2 signals are in the PIC32MZ EF
datasheet (Pin Diagrams and Pin Tables sections): these modules have
fixed pins.

---

## Clocking and power

- **Oscillator:** 40 MHz is fed to the OSC1 input (POSC in EC mode, an
  external clock signal; no crystal is used). PLL: 40 MHz → 252 MHz
  (`Source/Config_Bits.c`). The peripheral bus clocks (PBCLK) are set up in
  `Source/Board.c`.
- **Overclock:** if СС (RG15 = 0) is held at power-on, the PLL is
  reconfigured to 300 MHz (`TURBO_MULT` in `Source/Board.c`). This is above
  the rated 252 MHz: operation is not guaranteed.
- If you have a different oscillator or a crystal, change the PLL dividers
  in `Config_Bits.c` and `POSC_HZ` in `Board.c`: the UART, SPI and timer
  frequencies are calculated from this constant.
- **Power:** 3.3 V for all chips. Consumption is dominated by the display
  backlight; a 500 mA supply is more than enough.

---

## Display

- KD035HVFBA062 module: 3.5", 480×320, 8-bit parallel bus;
  16 bits per pixel (RGB565). The initialization sequence is in
  `Source/Graphics/KD035HVFBA062.c`.
- Connected through the EBI module: the display is mapped into the address
  space, and writing a byte to the display is a single memory write. Address
  0xE0000000 is the command register (EBIA6 = 0), 0xE0000040 is data
  (EBIA6 = 1). EBIA12 = 0 selects the display; with EBIA12 = 1 another
  device is selected on the original board.
- EBI timings are in `Source/EBI/EBI.c`; when overclocked to 300 MHz the
  write pulse is longer.
- Display reset is RA7.

If your display has an SPI interface, the output code will have to be
rewritten: without DMA, SPI is not fast enough for 50 frames per second in
EGA modes.

---

## PSRAM

- APS6404L: 64 Mbit (8 MB), 3.3 V supply, SPI mode (no QPI).
- SPI4: SCK4 — RD10, SDO4 — RD0, SDI4 — RD11, CS — RA4.
- SPI clock is 63 MHz (in the log: `PSRAM SPI 63.0 MHz`). This is above the
  rated value for the PIC32MZ SPI module: it works on the original board,
  measurements are in [INTERNALS_EN.md](INTERNALS_EN.md). If memory errors
  appear on your board (the PSRAM test fails, programs crash), lower the
  clock in `Source/PSRAM/aps6404l.c`.
- Short traces, a 0.1 µF capacitor at the chip's supply pin.
- A quirk of the APS6404L: CS must not be held low for longer than 8 µs
  (tCEM). The driver transfers data in bursts that fit within this time.

Without PSRAM the startup test fails, and the emulator continues with
256 KB of conventional memory, without XMS and EMS. SD card access over
UART will also be unavailable: it needs buffers that are taken from the
PSRAM cache.

---

## SD card

- SPI1: SCK1 — RD1, SDO1 — RD3 (to the card's DI), SDI1 — RD2 (from the
  card's DO), CS — RC14.
- The card-detect contact is RD9: 1 = card inserted. If your slot has no
  such contact, pull RD9 up to the supply: the card will always be
  considered inserted, but hot swapping will not work.
- A 10–47 kΩ pull-up to 3.3 V on the card's DO (MISO).
- SPI clock: 21 MHz during initialization, 31 MHz after the card switches
  to High Speed mode (in the log: `SD: High Speed, SPI 31 MHz`).

---

## PS/2

- CLK — RE9 (external interrupt INT2), DATA — RA5.
- Both lines are open drain with pull-ups to the supply (4.7–10 kΩ).
- PS/2 devices are powered from **5 V**. It is better to pull CLK and DATA
  up to **3.3 V**: the device only pulls the lines to ground, so the
  microcontroller pins will never see more than 3.3 V. Most keyboards and
  mice work with such pull-ups.
- A keyboard or a mouse can be connected to the port; the type is detected
  at power-on and on hot plug.

---

## Touch panel

- FT6336U (capacitive, up to two touches), I2C address 38h.
- I2C2 at ~400 kHz, interrupt — INT1 on RE8.
- The interrupt only sets a flag; the panel is read in the main loop, and
  every 10 ms while a finger is on the screen.
- If your panel is rotated or mirrored relative to the display, adjust the
  coordinate transform in `Source/Touch/TouchScreen.c`.

---

## Built-in Micro-80 keyboard

An optional keyboard with the layout of the Micro-80 computer (a Soviet
hobby computer published in Radio magazine in 1983, based on the
KR580VM80A, an 8080 clone). It is left over from the first version of the
firmware for this board, a Micro-80 emulator (see
[README](../README.md#project-history)); for the PC, the missing keys
are typed via РУС (the Russian/Latin layout key).


- 8 columns × 7 rows matrix;
- columns RF0–RF5, RF8, RF12 are open-drain outputs, 0 = column
  selected;
- rows RG0, RG1, RG6–RG9, RG12 are inputs with internal pull-ups, 0 =
  key pressed;
- РУС, УС (control), СС (shift) buttons — RG13, RG14, RG15 (0 = pressed);
- УС, СС, РУС LEDs — RB2, RB3, RB4 (0 = lit).

The layout is in the tables in `Source/KeyBoard.c`; how to use it is in
[USAGE_EN.md](USAGE_EN.md#built-in-micro-80-keyboard). If there is no
keyboard, the pins can be left unconnected: floating inputs with pull-ups
read as "not pressed".

---

## UART

- UART4: TX — RD4, RX — RD5. 921600 baud, 8N1, no hardware flow
  control.
- It carries the firmware log and control from the PC
  ([HOSTLINK_EN.md](HOSTLINK_EN.md)).
- The adapter must support 921600 baud — for example, CP2102, CP2104,
  CH340, FT232R. Levels are 3.3 V (not RS-232).

---

## Sound output

All sound goes through a single pin, RD12:

- **PC Speaker** — the pin level is toggled by a hardware timer at the
  tone frequency (a square wave, as on a PC);
- **Sound Blaster and OPL2** — 8-bit PWM from the OC8 module with a carrier
  of about 490 kHz and a sample rate of 22 050 Hz. When the Sound Blaster
  has been silent for longer than 0.5 s, the pin is handed back to the
  PC Speaker.

Recommended output circuit:

```
RD12 ──[R 1 kΩ]──┬──[C 1 µF]──► amplifier input (class D or AB) ──► speaker
                 │
              [C 10 nF]
                 │
                GND
```

- The 1 kΩ / 10 nF RC filter has a cutoff frequency of about 16 kHz: the
  490 kHz PWM carrier is suppressed, audio up to 11 kHz passes.
- The 1 µF capacitor removes the DC component (the PWM midpoint is
  1.65 V).
- A piezo buzzer can be connected to the pin through a 100–220 Ω resistor:
  the PC Speaker will be clearly audible, PWM sound will be quiet and
  distorted.
- Do not connect a speaker directly to the pin: the pin is not rated for
  that current.

On the original board (sheet 2 of the [schematic](#schematic)) the filter
has two stages — 1 kΩ / 10 nF and 10 kΩ / 1 nF, both cutting off at about
16 kHz — followed by 1 µF, a 10 kΩ / 10 kΩ divider and a TDA2822 in
bridge mode powered from the battery.

---

## Microcontroller memory map

| Resource | Size | Contents |
|---|---|---|
| MCU RAM | 512 KB | first 256 KB of PC memory; lower halves of the four EGA planes (4 × 32 KB); 64 KB PSRAM cache; 16 KB CGA video memory; 16 KB stack; sound, FatFs and keyboard buffers |
| PSRAM | 8 MB | PC memory 256–640 KB; upper halves of the EGA planes; 4 MB XMS (addresses 1–5 MB); 3 MB of EMS pages |
| Flash | 2 MB | firmware together with fonts and OPL2 tables |

Build 0.04 uses 476 KB of Flash and 506 KB of RAM; 18 KB of RAM is free.
Exact figures for your build are in `dist/Testing/production/memoryfile.xml`.

---

## Minimal build

1. PIC32MZ2048EFH100 with a 40 MHz oscillator and power circuitry.
2. 480×320 TFT on the EBI bus.
3. APS6404L on SPI4 (without it, only 256 KB of conventional memory, no XMS
   or EMS).
4. microSD slot on SPI1 with a card-detect contact (or RD9 tied to the supply).
5. USB-UART on UART4 — log, control, keyboard from the PC.
6. PS/2 keyboard or input over UART.
7. RC filter and amplifier on RD12 — if you need sound.

The touch panel and the matrix keyboard are optional by design, but a
build without them has not been tested. If a board without them hangs at
startup, check which line the UART log stopped at (`Init I2C touch`,
`Touch`), and the initialization in `Source/Touch/` and `Source/KeyBoard.c`.

---

## Porting to another board

| What changes | Where to edit |
|---|---|
| Oscillator frequency, PLL | `Source/Config_Bits.c`, `POSC_HZ` in `Source/Board.c` |
| PSRAM CS pin, SPI number | `Source/PSRAM/aps6404l.c` |
| SD card pins, SPI number | `Source/fatfs/mmcPIC32.c`, `Source/fatfs/fatFS_Service.c` |
| PS/2 pins | `Source/KeyBoard.c` (CLK must be an external interrupt input) |
| Display, bus | `Source/EBI/EBI.c`, `Source/Graphics/KD035HVFBA062.c` |
| Touch panel | `Source/Touch/` |
| Sound pin | `Source/Sound.c`, `Source/AT/sblaster.c` (the pin must be mappable to OC8 via PPS) |
| UART | `Source/UART.c` |
| A different PIC32MZ model | 512 KB of RAM is required; on models without EBI the display will have to be moved to SPI or PMP |
