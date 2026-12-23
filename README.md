English · [Русская версия](README_RU.md) · [Українська](README_UK.md)

# PIC32-PC-AT — an IBM PC/AT 286 emulator on a PIC32MZ microcontroller

> 🤖 **Developed together with AI:** this project was written by
> [SGGura](https://github.com/SGGura) together with the AI model
> **Claude Opus 5.5** (`claude-opus-5-5`) by Anthropic, in Claude Code.
> Every change was checked on the real board.

Firmware for a board based on the **PIC32MZ2048EFH100** (252 MHz, 512 KB
RAM) with 8 MB of external PSRAM, a 480×320 TFT screen and an SD card. The
board works as an IBM PC/AT personal computer: an 80286 CPU (real and
protected mode), an EGA video adapter, 640 KB of conventional memory plus
4 MB XMS and 3 MB EMS, floppy and hard disks as image files on the SD card,
a PS/2 keyboard and mouse, the touch screen as a mouse, the PC speaker and a
Sound Blaster 2.0 with an OPL2 (AdLib) FM synthesizer.

It runs MS-DOS 3.30, Windows 3.1 in standard mode, Volkov Commander,
Norton SI, P-CAD 4.x, and EGA and CGA games (for example Prince of Persia
with Sound Blaster sound and AdLib music).

## Video

[![Video: the board running](docs/video/demo_poster.jpg)](docs/video/demo.mp4)

[Video of the board](docs/video/demo.mp4) (3 min, 9 MB): boot, Volkov
Commander, Prince of Persia with its intro and music, Windows 3.1 with
Solitaire.

## Screenshots

All screenshots below were taken from the running board with
`pcat_link.py shot`, which reads the emulator's video memory over the UART.

| | |
|---|---|
| ![POST](docs/img/01_post.png) | ![Volkov Commander](docs/img/02_vc.png) |
| POST screen: configuration and the disk images found | Volkov Commander: drive C: on the left, D: on the right |
| ![Norton SI](docs/img/21_si45.png) | ![Windows 3.1](docs/img/40_win31_progman.png) |
| Norton SI 4.5: 80286, EGA 256 KB, 4 MB XMS, 3 MB EMS, index 14.7 | Windows 3.1, 286 standard mode |
| ![EGA demo](docs/img/10_egademo_1.png) | ![3D test](docs/img/11_3dtest_3.png) |
| EGADEMO: palette-cycling plasma, EGA 640×350×16 | 3DTEST: flat-shaded icosahedron, 18 frames/s |
| ![Prince of Persia](docs/img/30_prince_title.png) | ![Prince of Persia](docs/img/32_prince_game.png) |
| Prince of Persia 1.3, EGA, music through the OPL2 | Prince of Persia, in game |

More screenshots: [docs/SCREENSHOTS_EN.md](docs/SCREENSHOTS_EN.md).

---

## Features

| Part | What is emulated |
|---|---|
| CPU | 80286, an interpreter written in C: real and protected mode (descriptors, LOADALL, the A20 line). About 1.6 million instructions/s in DOS, 0.4–0.7 million in Windows 3.1. There is no 8087/80287 coprocessor |
| Memory | 640 KB of conventional memory (256 KB in the MCU's internal RAM, the rest in PSRAM behind a 64 KB cache), 4 MB XMS (INT 15h, HIMEM.SYS), 3 MB LIM EMS 4.0 (built-in driver, page frame at D000h) |
| BIOS | Our own, emulated at the function level (HLE): INT 08h–1Ah, 33h; a POST screen with a configuration table, a memory test, boot from A: |
| Video | EGA 256 KB: text 80×25 / 40×25, graphics 320×200, 640×200, 640×350 in 16 colours; CGA 320×200×4 and 640×200×2. Shown on the 480×320 TFT with 4→3 averaging |
| Disks | A: and B: are floppies from 360 KB to 1.44 MB, C: and D: are hard disks up to 32 MB (FAT16). The images live on the SD card |
| Keyboard | PS/2 (set 2 → XT), the built-in Micro-80 matrix keyboard, typing from a PC over the UART |
| Mouse | A built-in INT 33h driver and a Microsoft Serial Mouse on COM1. Sources: a PS/2 mouse, the FT6336U touch panel ("touchpad" and "pen" modes), UART commands |
| Sound | PC speaker; Sound Blaster 2.0 (DSP 2.01, 8237 DMA channel 1, IRQ 7, port 220h); OPL2/AdLib FM synthesizer (ports 388h/389h). Output is PWM on a single pin |
| System devices | 8253 running in real time (independent of the interpreter's speed); 8259; 8042 with the A20 line and CPU reset; MC146818 CMOS (the time counts from power-on and the date is fixed — the board has no battery-backed clock) |
| Control from a PC | UART at 921600: start/stop/reset, key input, mouse, reading the screen and PNG screenshots, files on the SD card and inside disk images |

## Documentation

Every document exists in English (`X_EN.md`), Russian (`X.md`) and
Ukrainian (`X_UK.md`); the link at the top of each file switches the
language.

| Document | What it covers |
|---|---|
| [docs/HARDWARE_EN.md](docs/HARDWARE_EN.md) | The board: schematic (PDF and PNG), chips, every pin, power, the sound output circuit, porting to another board |
| [docs/BUILD_EN.md](docs/BUILD_EN.md) | Building the firmware in MPLAB X and from the command line, flashing with a PICkit, settings, source map, build errors |
| [docs/DISKS_EN.md](docs/DISKS_EN.md) | The SD card and images: three ways to make a bootable MS-DOS floppy, hard disks, moving files, installing Windows 3.1 and games, what to do if DOS does not boot |
| [docs/USAGE_EN.md](docs/USAGE_EN.md) | Using the emulator: booting, the POST screen, restarting, keyboards, mouse and touch screen, the display, memory, the UART log |
| [docs/HOSTLINK_EN.md](docs/HOSTLINK_EN.md) | UART control and the `pcat_link.py` utility: keys, screen, screenshots, files |
| [docs/SOUND_EN.md](docs/SOUND_EN.md) | PC speaker, Sound Blaster 2.0, OPL2: setting up programs, testing, how it works |
| [docs/COMPATIBILITY_EN.md](docs/COMPATIBILITY_EN.md) | What has been tested, speed, known limitations |
| [docs/SCREENSHOTS_EN.md](docs/SCREENSHOTS_EN.md) | Screenshots taken from the board |
| [docs/FAQ_EN.md](docs/FAQ_EN.md) | Questions and troubleshooting |
| [docs/ARCHITECTURE_EN.md](docs/ARCHITECTURE_EN.md) | How the emulator works: main loop, CPU, memory, BIOS, video, sound — for changing the code |
| [docs/INTERNALS_EN.md](docs/INTERNALS_EN.md) | Developer's log: decisions, measurements and bugs found |
| [THIRD_PARTY_EN.md](THIRD_PARTY_EN.md) | Third-party code in the project and its licenses |

## Quick start

1. Build the board as described in [docs/HARDWARE_EN.md](docs/HARDWARE_EN.md)
   or use a compatible one.
2. Flash the ready-made [release/PC_AT_v0.04.hex](release/PC_AT_v0.04.hex)
   with a PICkit 4/5 or MPLAB IPE ([docs/BUILD_EN.md](docs/BUILD_EN.md)).
3. Prepare a FAT32 SD card with the disk images `DOS.IMG` (a bootable
   MS-DOS floppy) and, optionally, `HDD.IMG`
   ([docs/DISKS_EN.md](docs/DISKS_EN.md)). The repository contains no
   images with third-party software — you need your own copies of DOS and
   the programs. The scripts in [tools/disk](tools/disk) help make them:

   ```powershell
   # bootable 1.44 MB floppy from the two MS-DOS 3.30 distribution disks
   python tools\disk\mk_dos_floppy.py DOS.IMG DISK01.IMG DISK02.IMG
   # empty formatted 40 MB hard disk C:
   python tools\disk\mk_hdd.py HDD.IMG
   ```

   [tools/disk/EMS.SYS](tools/disk/EMS.SYS) enables the emulator's EMS in
   DOS (the floppy script adds it together with a CONFIG.SYS and
   AUTOEXEC.BAT).
4. Power the board on. After the POST screen DOS boots from floppy A:.
5. Connect a USB-UART adapter to UART4 (TX — RD4, RX — RD5, 921600 8N1):
   a terminal shows the boot log, and the
   [pcat_link.py](firmware/PC_AT.X/Tools/pcat_link.py) utility controls the
   emulator from a PC:

```powershell
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 info
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 type "dir /w\n"
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 shot screen.png
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img put /HDD.IMG mygame /
```

## Building

MPLAB X 6.20, XC32 4.21, PIC32MZ-EF DFP 1.4.168: open `firmware/PC_AT.X`,
select the `Testing` configuration, Clean and Build. The command-line build
is described in [docs/BUILD_EN.md](docs/BUILD_EN.md).

Note: at `-O3` XC32 4.21 generated broken prologues for small `IPLnAUTO`
interrupt handlers (`v0` was saved below `sp` after interrupts had been
re-enabled, so a nested interrupt corrupted it). The affected handlers use
`IPLnSOFT`. Check the handlers' disassembly if you change the compiler.

## Repository layout

```
firmware/PC_AT.X/          MPLAB X project (XC32 4.21, configuration Testing)
  Source/286/              80286 core: real and protected mode
  Source/AT/               PC/AT devices: HLE BIOS, EGA, CGA, disks, EMS, mouse,
                           Sound Blaster, OPL2, 8042/8253/8259/CMOS
  Source/PSRAM/            APS6404L driver and the PSRAM cache
  Source/fatfs/            FatFs (ChaN) and the SPI SD card driver
  Source/Graphics/, EBI/   480×320 TFT on the EBI bus
  Source/Touch/            FT6336U touch panel
  Source/HostLink.c        UART control protocol
  Tools/pcat_link.py       PC-side utility
release/                   ready-made firmware (.hex)
demos/                     our own DOS programs with Python generator sources:
  EGADEMO/                 4 EGA scenes with palette cycling
  3DTEST/                  flat-shaded 3D polyhedra
  SBTEST/                  Sound Blaster test; an OPL2 model in Python
  SNDTEST/                 test signals for debugging the sound output
tools/disk/                mk_dos_floppy.py — bootable or empty floppy; mk_hdd.py —
                           empty hard disk; EMS.SYS and its generator
tools/bench/               core speed benchmark and protected-mode test in the MPLAB simulator
docs/                      documentation and screenshots
docs/video/                video of the board and its poster frame
docs/schematic/            board schematic: micro80.pdf and the sheets as PNG
```

## Project history

The board first ran a replica of the Soviet hobbyist computer
**Micro-80** (Radio magazine, 1983): an emulator of the KR580VM80A CPU (an
Intel 8080 clone) with its Monitor, BASIC and CP/M 2.2. No PC was planned
at the time. Then an IBM PC/XT (8088) emulator was built on the same board
and the same code base, and this PC/AT with an 80286 grew out of it.

That explains a few things that would otherwise look odd:

- **The built-in keyboard is a Micro-80 keyboard**, not a PC one. It was
  made for the first version: an 8×7 matrix with keys labelled as on the
  Micro-80 — СС and УС in place of Shift and Ctrl, a РУС key, but no Alt,
  Esc, Backspace or F1–F12. For the PC the missing keys are typed with
  РУС ([USAGE_EN.md](docs/USAGE_EN.md#built-in-micro-80-keyboard)), and a
  full keyboard can be connected over PS/2.
- **The overall firmware layout** comes from the 8080 emulator: one main
  loop without an OS that in turn runs a block of CPU instructions,
  services the devices and draws the guest machine's video memory on the
  TFT. The files `Board.c`, `KeyBoard.c`, `Sound.c`, `Timer_Tact_286.c`
  and the folders `EBI`, `Graphics`, `PSRAM`, `Touch` come from that base
  (hence the name `Timer_Tact_*` — CPU clock "tacts").
- **The hardware** was not designed for a PC: a 480×320 screen (so EGA
  640×350 is scaled down), a single external SPI PSRAM instead of parallel
  memory, and sound as PWM on a single pin.

What this means for the code is described in
[docs/ARCHITECTURE_EN.md](docs/ARCHITECTURE_EN.md#where-this-design-comes-from).

## Project status

Version 0.04. The emulator runs the programs listed above reliably, but it
is not a complete model of the IBM PC/AT. There is no VGA, no coprocessor,
no serial or parallel ports for external devices (COM1 is taken by the
mouse), no Sound Blaster Pro/16 and no OPL3. Details are in
[docs/COMPATIBILITY_EN.md](docs/COMPATIBILITY_EN.md).

## Authors

The project's author is [SGGura](https://github.com/SGGura): the board, the original Micro-80
and PC/XT emulator firmware, the task setting and debugging on the
hardware.

Most of the PC/AT emulator (Sound Blaster and OPL2, the mouse, EMS and XMS,
control over the UART, fixes to the 80286 core and the EGA), the test
programs in `demos/`, the utilities in `tools/` and the documentation in
three languages were written together with the AI model
**[Claude Opus 5.5](https://www.anthropic.com/claude)** (`claude-opus-5-5`,
Anthropic) in Claude Code. Commits made with it carry the
`Co-Authored-By: Claude Opus 5.5` line, which is why GitHub shows
"SGGura and claude" as their authors. Every change was checked on the board.

## License

The project's code is licensed under the terms in [LICENSE](LICENSE).
Third-party components (FatFs, the Microchip linker script) are under their own
licenses, see [THIRD_PARTY_EN.md](THIRD_PARTY_EN.md).

MS-DOS, Windows, Prince of Persia, Norton SI, Volkov Commander and the
other programs in the screenshots belong to their owners. They are not part
of this repository; the screenshots are shown only to demonstrate the
emulator at work.
