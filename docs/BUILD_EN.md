English · [Русская версия](BUILD.md) · [Українська](BUILD_UK.md)

# Building and flashing

## Prebuilt firmware

[release/PC_AT_v0.04.hex](../release/PC_AT_v0.04.hex) is a build of the
`Testing` configuration, the same one used for all screenshots in the
documentation. It can be flashed without installing the compiler (see
"Flashing" below).

## Requirements

| Tool | Version | Where to get it |
|---|---|---|
| MPLAB X IDE (includes IPE, `make`, device packs) | 6.20 | microchip.com |
| XC32 compiler | 4.21 | microchip.com (the free edition is sufficient) |
| PIC32MZ-EF_DFP device pack | 1.4.168 | installed from MPLAB X (Tools → Packs) |
| Programmer | PICkit 4, PICkit 5, ICD 4/5 or MPLAB Snap | — |
| Python 3 | 3.8+ | for `pcat_link.py` and the demo program generators |

The project is built with `-O3 -funroll-loops -fomit-frame-pointer`. Make
sure your XC32 license allows -O3: with weaker optimization the firmware
will still build, but the emulation will be noticeably slower.

Other XC32 versions have not been tested. XC32 4.21 has a code generation
bug in short interrupt handlers with the `IPLnAUTO` attribute. For this
reason four handlers are declared as `IPLnSOFT`; details are in the
comments on them in the sources and in [INTERNALS_EN.md](INTERNALS_EN.md). If you
move to a different compiler version, check the disassembly of the
handlers: none of them may save registers below `sp`.

## Building in MPLAB X

1. File → Open Project → `firmware/PC_AT.X`.
2. If MPLAB X asks you to choose a compiler or device pack, select
   XC32 4.21 and PIC32MZ-EF_DFP.
3. Configuration: `Testing` (the only one).
4. Production → Clean and Build Main Project.
5. Output: `firmware/PC_AT.X/dist/Testing/production/PC_AT.X.production.hex`.

After editing header files, use **Clean and Build**. Some files in the
MPLAB makefile have no dependencies on headers, and a plain build may
leave stale object files.

## Building from the command line

MPLAB X stores the compiler paths in `nbproject/Makefile-local-Testing.mk`.
This file is machine-specific, so it is not included in the repository.
Create it once in one of these ways:

- open the project in MPLAB X (the file is created automatically);
- or run the makefile generator shipped with MPLAB X:

```powershell
& "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\bin\prjMakefilesGenerator.bat" firmware\PC_AT.X
```

Without this step `make` stops with the error
`No rule to make target '.generated_files/flags/Testing/…'`: the generator
also creates these auxiliary files. Tested on a clean copy of the repository:
after running the generator the build succeeds, and the firmware is
byte-for-byte identical to `release/PC_AT_v0.04.hex`.

Then build the project with the `make` shipped with MPLAB X:

```powershell
cd firmware\PC_AT.X
$env:PATH = "C:\Program Files\Microchip\MPLABX\v6.20\gnuBins\GnuWin32\bin;" + $env:PATH
make -f nbproject/Makefile-Testing.mk CONF=Testing build
```

The same from Git Bash:

```bash
cd firmware/PC_AT.X
export PATH="/c/Program Files/Microchip/MPLABX/v6.20/gnuBins/GnuWin32/bin:$PATH"
make -f nbproject/Makefile-Testing.mk CONF=Testing build
```

## Flashing

### With MPLAB IPE (GUI)

1. Start MPLAB IPE, device: PIC32MZ2048EFH100.
2. Select the programmer, click Connect.
3. Browse → select the `.hex`, click Program.

### From the command line (PICkit 5)

```powershell
& "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\mplab_ipe\ipecmd.exe" -P32MZ2048EFH100 -TPPK5 -F"release\PC_AT_v0.04.hex" -M -OL
```

- `-TPPK5` — PICkit 5 (`-TPPK4` — PICkit 4, `-TPICD4` — ICD 4);
- `-M` — erase and program the entire memory;
- `-OL` — release reset after programming, the program starts immediately.

A programmer connected to the board resets it on every flashing.
Reflashing the same file is the most reliable way to restart the board
if it has stopped responding.

## Build settings

| Where | What | Default |
|---|---|---|
| `Source/AT/sblaster.h` | `SB_FM` — OPL2 FM synthesizer (0 disables it, Sound Blaster stays digital-only) | 1 |
| `Source/AT/pc_at.h` | `AT_INTERNAL_RAM`, `AT_TOTAL_RAM` — how much conventional memory is in internal RAM, and the total | 256 KB, 640 KB |
| `Source/AT/pc_at.h` | `AT_TRACE` — detailed INT 13h/21h tracing to the UART | off |
| `Source/AT/bios_hle.c` | `BOOT_PACE_PCT` — pace of the POST emulation and floppy boot (100 — as on a real PC) | 42 |
| `Source/AT/opl2.h` | `OPL_RATE`, `OPL_SHIFT` — FM sample rate and volume | 11025 Hz, 6 |
| `Source/Board.c` | `POSC_HZ` — external oscillator frequency, `TURBO_MULT` — PLL multiplier for overclocking (the СС key of the built-in Micro-80 keyboard held at power-on, see [USAGE_EN.md](USAGE_EN.md)) | 40 MHz, 300 MHz |

## Checking after flashing

1. Connect a terminal to UART4 (921600 8N1). At startup the log shows
   initialization of the peripherals, the PSRAM test, the 286 CPU and EGA
   self-tests, POST and the disk images found.
2. The screen shows the POST splash with the configuration table, then
   booting from A:.
3. If something is wrong, the `STATUS` command in the terminal (or
   `python pcat_link.py -p COMx info`) shows the state of the emulator and the SD card.

## Source layout

All paths are relative to `firmware/PC_AT.X/Source/`.

| File | Lines | What it does |
|---|---|---|
| `PC_AT.c` | 205 | `main`: initialization and main loop (block of 286 instructions, screen line, keyboard, mouse, SD, HostLink) |
| `Board.c`, `Config_Bits.c` | 243 | clocks, PLL, overclocking, configuration bits |
| `286/i286.c` | 2661 | 80286 interpreter: decoder, ALU, string instructions, fast memory and PSRAM access |
| `286/i286_pm.c` | 1300 | protected mode: descriptors, gates, rings, TSS, exceptions, instruction restart |
| `AT/bios_hle.c` | 2132 | BIOS: POST, INT 10h/13h/15h/16h/19h/1Ah, boot |
| `AT/pc_at.c` | 1036 | AT ports: 8259, 8253, 8042, CMOS, port 92h, CPU reset, port 61h |
| `AT/ega.c` | 1114 | EGA: planes, latches, write/read modes, palette, output to the TFT |
| `AT/cga.c` | 374 | CGA and text modes, output to the TFT |
| `AT/disk_at.c` | 463 | disk images: lookup on the card, geometry, sector read and write |
| `AT/ems.c` | 908 | EMS 4.0 (INT 67h) in PSRAM |
| `AT/mouse.c` | 1049 | INT 33h, Microsoft Serial Mouse on COM1, touchscreen gestures |
| `AT/sblaster.c` | 955 | Sound Blaster 2.0, 8237 DMA controller, PWM output |
| `AT/opl2.c`, `opl2_tab.h` | 460 | OPL2 FM synthesizer |
| `AT/cpu_selftest.c` | 392 | interpreter self-test at startup |
| `AT/font_cp437_8x8.inc`, `font_cp437_8x14.inc` | — | ROM fonts |
| `PSRAM/aps6404l.c` | 867 | APS6404L driver and 64 KB PSRAM cache |
| `KeyBoard.c` | 811 | PS/2 (keyboard and mouse), Micro-80 key matrix |
| `Touch/` | 263 | FT6336U over I2C |
| `Sound.c` | 172 | PC Speaker |
| `UART.c` | 310 | UART4, log, command input |
| `HostLink.c` | 1175 | control and SD card access protocol |
| `EBI/`, `Graphics/` | ~1040 | EBI bus, TFT driver, graphics primitives |
| `fatfs/` | — | FatFs R0.13c (ChaN), SD driver over SPI |

In total, about 20,000 lines of the project's own C code and 22,000 lines of FatFs.

## If the build fails

| Message | Cause | What to do |
|---|---|---|
| `No rule to make target '.generated_files/…'` | `Makefile-local-Testing.mk` and the auxiliary files have not been created | run `prjMakefilesGenerator.bat` or open the project in MPLAB X |
| `xc32-gcc: not found`, wrong compiler path | `Makefile-local-Testing.mk` contains a path from another computer | regenerate the file on your own computer |
| `Device pack not found` | the PIC32MZ-EF_DFP pack is missing | MPLAB X → Tools → Packs, install 1.4.168 (or newer — the project will build, but this is untested) |
| warnings `IPLnSOFT … consider IPLnSRS` | — | expected, they do not affect the result (see above) |
| linker: `region … overflowed` | out of RAM: you enlarged buffers | restore the sizes; only ~18 KB is free |
| `-O3 is not supported in Free mode` (or similar) | the XC32 license does not allow -O3 | build with `-O2` (slower) or get a license |
| the firmware built, but the board behaves strangely after a header edit | some files have no dependencies on headers | Clean and Build |

## Measuring core speed in the simulator

[tools/bench/run_bench.ps1](../tools/bench/run_bench.ps1) builds the 286 core
separately from the board and runs a set of x86 instructions in the MPLAB simulator.
The result is CP0 cycles per test, including with PSRAM: a model of the SPI chip
is in `psram_sim.c`. [tools/bench/run_pmtest.ps1](../tools/bench/run_pmtest.ps1)
tests protected mode the same way: instruction restart after #NP, error
codes, ring switching, XMS. The path to XC32 is set with the `XC32_BIN` variable.

```powershell
$env:XC32_BIN = "C:\Program Files\Microchip\xc32\v4.21\bin"
powershell -ExecutionPolicy Bypass -File tools\bench\run_pmtest.ps1
```
