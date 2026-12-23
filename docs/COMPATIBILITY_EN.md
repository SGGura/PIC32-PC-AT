English · [Русская версия](COMPATIBILITY.md) · [Українська](COMPATIBILITY_UK.md)

# Compatibility and speed

What runs, how fast, which PC devices are emulated and what is
missing.

Contents:

1. [What has been run](#what-has-been-run)
2. [Speed](#speed)
3. [Emulated devices](#emulated-devices)
4. [What is missing](#what-is-missing)
5. [Known issues](#known-issues)
6. [How to test your own program](#how-to-test-your-own-program)
7. [Fixed compiler bug](#fixed-compiler-bug)

---

## What has been run

"Screenshots" — operation confirmed by screenshots from the board in this
documentation (December 2026). "Log" — according to the development notes
in [INTERNALS_EN.md](INTERNALS_EN.md), not re-checked separately with the
latest firmware version.

| Program | Mode | Result | Source |
|---|---|---|---|
| MS-DOS 3.30 | text | boots from A:, hard disks C: and D:; 597 392 bytes of free conventional memory with HIMEM.SYS and EMS.SYS | screenshots |
| Volkov Commander 4.05 | text, mouse | works, mouse via INT 33h | screenshots |
| Norton SI 4.5 | text | 80286, EGA 256 KB, 4 MB XMS, 3 MB EMS; performance index 14.7 relative to the IBM XT | screenshots |
| Windows 3.1 | EGA 640×350, 286 standard mode | Program Manager, Minesweeper; mouse, Sound Blaster sound | screenshots |
| Prince of Persia 1.3 | EGA | intro and gameplay; Sound Blaster / OPL2 sound and music | screenshots |
| EGADEMO, 3DTEST, SBTEST | EGA, Sound Blaster | our own tests, [demos/](../demos) | screenshots |
| HIMEM.SYS (Windows 3.1) | — | 4 MB XMS | screenshots (Norton SI) |
| Norton SysInfo 6 and 8 | text with a custom EGA font | work | log |
| Windows 3.1: Solitaire, exit to DOS, PS/2 mouse | — | work | log |
| Installing Windows 3.1 from scratch | SETUP, Custom | onto a clean C: following [DISKS_EN.md](DISKS_EN.md#windows-31), about 12 minutes; Sound Blaster driver via Control Panel; Reboot at the end of SETUP (with the fix of 22.12.2026) | tested on the board 22.12.2026 |
| Prince of Persia 1.3 | CGA | works | log |
| Lemmings | CGA | works (the set has no EGA version) | log |
| P-CAD 4.x | EGA 640×350, mouse | schematics and PCBs; software 8087 emulation (slow) | log |

---

## Speed

The emulator does not throttle its speed to match a real AT: 286
instructions are executed as fast as the interpreter allows. All timers
(8253, clock, sound, mouse) run in real time, so music, delays and time in
programs are correct at any emulation speed.

### Measurements on the board

With the `PERF` command (see [HOSTLINK_EN.md](HOSTLINK_EN.md#status-and-control)):

| Where | 286 instructions per second |
|---|---|
| Loop of test instructions, code in the first 256 KB | 1.89 million |
| The same loop, code and data in PSRAM | 1.29 million |
| DOS, Volkov Commander | 1.76 million |
| Prince of Persia | 1.61 million (1.54 million while FM music plays) |
| Windows 3.1 idle | about 0.75 million |
| Windows 3.1 while loading | about 0.40 million |

Norton SI performance index is 14.7 (IBM XT = 1): roughly like a 16 MHz
AT 286.

| Other | Value |
|---|---|
| Boot from reset to the DOS prompt | ~7 s |
| Reading a 1.5 MB file from an image on the SD card | 1.8 s (~0.85 MB/s) |
| Screen | up to 16 000 lines per second: ~64 frames/s in text and CGA, ~50 in EGA 640×350 |
| Share of MCU time spent on screen output | 1–5 % in normal work, 20–40 % while dragging windows in Windows |

### What speed depends on

- **Where the code is.** The first 256 KB of conventional memory are in the
  microcontroller's internal RAM; accessing them is one comparison and an
  array read. The rest of memory (256–640 KB, XMS, EMS) is in PSRAM, behind
  a 64 KB cache. A program running from PSRAM is 1.5 times slower. Windows
  runs almost entirely from PSRAM, so it is 2–4 times slower than DOS
  programs.
- **Protected mode.** Every segment register load in protected mode means a
  descriptor read and privilege checks.
- **Screen redraw.** While only a few lines on the screen change, output
  costs almost nothing. A full EGA redraw takes about 8 ms (≈25 µs per
  line).
- **Sound.** Sound Blaster takes 0.36 % of the time, FM synthesis about 4 %
  while music plays.
- **Overclocking to 300 MHz** (СС, the Micro-80 shift key, held at power-on)
  — up to +19 %.

---

## Emulated devices

| Device | Ports | Capabilities |
|---|---|---|
| 80286 processor | — | all 8086/80186/80286 instructions, real and protected mode (descriptors, gates, rings, TSS, instruction restart after faults), LOADALL, A20 line |
| 8259 interrupt controller | 20h–21h | IRQ 0–7, priorities, masks, IRR/ISR read |
| Second 8259 | A0h–A1h | stub: writes are accepted, no IRQ 8–15 |
| 8253 timer | 40h–43h | 3 channels, counting in real time from the microcontroller timer |
| 8237 DMA controller | 00h–0Fh, 81h–87h | 4 8-bit channels (used by the Sound Blaster) |
| 8042 keyboard controller | 60h, 64h | scan codes, controller commands, A20, processor reset (FEh) |
| Port B | 61h | speaker, keyboard acknowledge |
| "Fast" A20 port | 92h | A20 and fast reset |
| MC146818 CMOS and clock | 70h–71h | configuration (drives, memory), time since power-on, fixed date |
| EGA | 3C0h–3CFh, 3D4h–3DAh | all EGA modes, latches, write modes 0–2, read modes 0–1, palette, fonts |
| CGA | 3D0h–3DFh | CGA text and graphics |
| COM1 (8250) | 3F8h–3FFh, IRQ 4 | Microsoft Serial Mouse only |
| Sound Blaster 2.0 | 220h–22Fh, IRQ 7, DMA 1 | DSP 2.01 |
| OPL2 (AdLib) | 388h–389h, 228h–229h | 9 FM channels, percussion |
| Floppy and hard disks | via BIOS (INT 13h) | read, write, parameters; no formatting |
| BIOS | INT 08h–1Ah, 33h, 67h | HLE: BIOS functions are executed by the firmware, not by ROM code |

Disk controllers (765, WD1003) are not emulated: disks are accessible only
through INT 13h. Programs that access the floppy controller directly
(copiers, some copy protections) do not work.

---

## What is missing

- **VGA and MCGA** (mode 13h, 256 colours). VGA-only programs say
  "Graphics mode not available" or similar — for example, Prince of
  Persia 1.4. Many early-1990s games support EGA — choose it in the
  settings.
- **Hercules, Tandy.**
- **8087/80287 coprocessor.** Programs with software emulation (such as
  P-CAD) run slowly; programs that require a coprocessor will not
  start.
- **386 instructions** (32-bit registers, `MOVZX` etc.). Programs for the
  386 will not start; an unknown opcode is written to the UART log.
  Windows 3.1 runs only in standard mode (`WIN /S`); 386 enhanced mode is
  not available.
- **Serial and parallel ports for external devices.** COM1 emulates a
  Microsoft mouse; there is no LPT.
- **Second interrupt controller** — no IRQ 8–15.
- **Protected mode is incomplete:** there are no segment limit checks and
  no checks on writes to read-only segments. Windows 3.x in standard mode
  works, but more demanding protected-mode programs (DOS extenders, OS/2)
  may not work.
- **Sound Blaster Pro/16, OPL3, MIDI, sound recording.**
- **Formatting of floppies and disks** (INT 13h, functions 04h and 05h):
  `FORMAT` does not work. Blank images are made with scripts
  ([DISKS_EN.md](DISKS_EN.md)).
- **Booting from the hard disk** — only from floppy A:.
- **Real-time clock** — time is counted from power-on, the date is
  fixed: the board has no battery-backed clock.

---

## Known issues

- **Windows 2.03:** the mouse cursor is visible but does not move.
- **Sound at Windows startup:** short clicks while Windows reads
  files from the SD card.
- **Mouse speed in P-CAD** with the touch screen is inconvenient.
- **Driver messages during DOS boot are not visible:** while DOS is
  booting, the POST table stays on the screen (see
  [USAGE_EN.md](USAGE_EN.md#power-up)).
- **The `Sound : PC Speaker` line on the POST screen** has not been
  updated: the Sound Blaster and OPL2 are present.
- **Copy-Lock protection** (some Sierra games) requires a non-standard
  track of the original floppy. Ordinary images do not store it, so such
  games will not start in any image-based emulator.

---

## How to test your own program

1. Put the program on C: (`pcat_link.py img put`, see
   [DISKS_EN.md](DISKS_EN.md#transferring-files)).
2. If it has a `SETUP` or `INSTALL` — choose EGA, Sound Blaster
   220h/IRQ 7/DMA 1, AdLib, Microsoft mouse.
3. Run it and watch the UART log (`pcat_link.py -v info` or any
   terminal at 921600):
   - unknown opcode — the program requires a 386 or a coprocessor;
   - unknown interrupt function — the program calls a BIOS function
     that does not exist; send the line from the log to the developer;
   - `General Exception` — a firmware bug.
4. If the program says it did not find a video adapter — is there an EGA
   option in its settings? If it is VGA only, it will not run.
5. If the program hangs — `pcat_link.py screen` (what is on the screen),
   `pcat_link.py say PERF` (whether the processor is running: when stuck in
   a loop, the speed stays high).

---

## Fixed compiler bug

In XC32 4.21 with `-O3`, short interrupt handlers with the `IPLnAUTO`
attribute saved register `v0` at `-4(sp)`, i.e. outside their own stack
frame, and did so after nested interrupts had already been enabled. A
higher-priority interrupt overwrote this word, and the interrupted code got
a corrupted `v0`. On the board this showed up as the EGA rendering freezing
for tens of seconds while Sound Blaster sound was playing (frequent DMA
interrupt). The handlers for the PIT timer, UART receive, touch panel and
speaker are declared as `IPLnSOFT`: with that the compiler generates
correct code. Details are in the comments to these handlers and in
[INTERNALS_EN.md](INTERNALS_EN.md) (section 12e).
