English · [Русская версия](ARCHITECTURE.md) · [Українська](ARCHITECTURE_UK.md)

# How the emulator works

An overview for those who want to understand the code or extend it. A
detailed log of decisions and bugs found is in [INTERNALS_EN.md](INTERNALS_EN.md).

## Overall structure

```
             ┌──────────────── PIC32MZ2048EFH100, 252 MHz ────────────────┐
             │                                                            │
  SD card ───┤ FatFs ─► disk images ─► INT 13h ───┐                        │
             │                                    │                        │
  PS/2 ──────┤ keyboard / mouse ─► 8042, COM1 ────┤                        │
  Micro-80 ──┤ matrix ──────────────► 8042 ───────┤   ┌──────────────┐     │
  touch ─────┤ FT6336U ─► INT 33h, COM1 ──────────┼──►│ interpreter  │     │
  UART ──────┤ HostLink ─► keys, mouse, files ────┤   │    80286     │     │
             │                                    │   └──────┬───────┘     │
             │  BIOS (HLE in C) ◄─────────────────┘          │ memory      │
             │                                               ▼             │
             │   MCU RAM 512 KB: 0–256 KB PC, EGA, cache ◄─► PSRAM 8 MB    │
             │                                               │             │
             │   EGA / CGA ─► line-by-line output ────────────┼──► TFT 480×320
             │   PC Speaker, Sound Blaster, OPL2 ─► PWM ──────┴──► RD12    │
             └────────────────────────────────────────────────────────────┘
```

## Main loop

`Source/PC_AT.c`. There are no interrupts "per 286 instruction" — everything
is done in a single loop:

1. Execute a block of 512 286 instructions (`Run_286`).
2. If during the block an event occurred that may unblock an interrupt
   (STI, a write to the interrupt controller ports, a timer tick), service
   the AT devices (`AT_Tick`): raise IRQs, reset the CPU, etc. Without
   events this step is skipped — this is the main speed gain.
3. Draw on the TFT the screen lines that are due (up to 16 per pass) —
   this gives ~16,000 lines per second regardless of load.
4. Every 2 ms: poll the keyboards, touch panel, mouse, SD card,
   HostLink.
5. Top up the Sound Blaster buffer with data from PC memory (guest DMA).

Microcontroller interrupts (PIT timer, UART receive, PS/2, sound) only
keep time and put data into queues; they do not access PC memory.

## CPU

`Source/286/i286.c` is an interpreter in C, `i286_pm.c` is protected mode.

- Instructions are decoded by a `switch` on the first byte; frequent forms
  (register–register) have fast paths without function calls.
- ALU flags are computed without branches, in a single expression.
- **Memory access:** an address below 256 KB is one comparison and an
  access to an array in MCU RAM. Everything else goes through the slow
  path: PSRAM (with a 32-entry TLB of 256-byte pages on top of the cache),
  EGA/CGA video memory, ROM.
- **Instruction fetch:** up to 16 bytes at CS:IP are taken via a single
  pointer, without per-byte address checks.
- **Protected mode:** descriptors, privilege checks, call and interrupt
  gates, ring switching via the TSS. On a fault (#GP, #NP, #SS, #TS) the
  instruction is rolled back entirely (`longjmp` to its start) and the
  handler is invoked — this is how Windows loads discarded code segments.
- At startup there is a self-test (`AT/cpu_selftest.c`): a set of
  instructions with known results. In the log: `286 self-test: PASS`.

## Memory

| PC addresses | Where |
|---|---|
| 00000–3FFFF | MCU RAM (fast) |
| 40000–9FFFF | PSRAM through the cache |
| A0000–AFFFF | EGA window: 32 KB of each of the 4 planes in MCU RAM + 32 KB in PSRAM |
| B8000–BBFFF | CGA and text, MCU RAM |
| D0000–DFFFF | EMS window (4 pages of 16 KB) |
| F0000–FFFFF | "ROM": interrupt stubs, fonts, reset vector |
| 100000–4FFFFF | 4 MB XMS, PSRAM |

**PSRAM cache** (`PSRAM/aps6404l.c`): 256 lines of 256 bytes (64 KB),
CLOCK replacement, 32-byte dirty blocks — on eviction only the modified
ones are written. SPI at 63 MHz, reading a 256-byte line takes about 40 µs.

## BIOS

`AT/bios_hle.c`. There is no real BIOS code: each interrupt vector points
to its own stub in "ROM" at `F000:0100+N`. When the CPU reaches such an
address in real mode, the interpreter calls a C function that does the
BIOS work and returns to the program. Separate stubs are needed because
DOS chains to old handlers via `PUSHF; CALL FAR`.

POST is drawn into text video memory, as on a real PC. Boot means reading
sector 0 of floppy A: to `0000:7C00` and jumping to it.

## Video

- **EGA** (`AT/ega.c`): 4 planes, latches, write modes 0–2, read modes
  0–1, masks, logical operations, a palette of 16 out of 64. Programs are
  told there is 256 KB of video memory, although 128 KB is stored (32 KB
  per plane) — without this, Prince of Persia refuses to use EGA.
- **CGA** (`AT/cga.c`): CGA text and graphics.
- **Output:** line by line, only lines that changed (EGA — by a map of
  modified blocks, CGA — by a per-line checksum). 640 pixels are reduced to
  480 by averaging every four into three.

## Disks

`AT/disk_at.c`: images are opened at startup, and a fragment table is
built for each (FatFs fast seek). INT 13h reads and writes sectors directly
into PC memory when the buffer is in MCU RAM — using the card's multi-block
commands.

## Mouse and keyboard

- Keyboards (PS/2, Micro-80, UART) → XT scan code queue →
  8042 controller (port 60h, IRQ 1) → BIOS INT 09h → BIOS buffer.
- Mouse (PS/2, touch, UART) → `Mouse_ExtMotion` → INT 33h driver and
  Microsoft Serial Mouse emulation on COM1.

## Sound

- **PC Speaker** (`Sound.c`): 8253 timer channel 2 + port 61h → a hardware
  timer at the same frequency on RD12.
- **Sound Blaster** (`AT/sblaster.c`): DSP + 8237 DMA controller. The main
  loop moves audio from PC memory into a ring buffer; the OC8 PWM receives
  samples via the microcontroller's DMA 22,050 times per second; an
  interrupt every 32 samples mixes the next chunk.
- **OPL2** (`AT/opl2.c`): synthesis in the lowest-priority interrupt in
  blocks of 64 samples at 11,025 Hz; log-sin/exp tables as in the chip.

## HostLink

`HostLink.c`: receives text commands and binary frames over UART. For
card operations, emulation is stopped, the PSRAM cache is flushed and
handed over for buffers (4 KB per block). Protocol —
[HOSTLINK_EN.md](HOSTLINK_EN.md#protocol).

## Where this design comes from

The firmware grew out of an emulator of the Soviet Micro-80 computer (a
hobby computer published in Radio magazine in 1983; KR580VM80A CPU, an
Intel 8080 clone), made for this same board. At first there was no plan to
emulate a PC; later a PC/XT (8088) emulator appeared on the same base, and
the PC/AT grew out of that. Hence:

- **Main loop without an OS and without interrupts "per guest
  instruction"** — the 8080 emulator scheme: execute a batch of
  instructions, service the devices, draw the screen. For the 286 it was
  extended only with what the PC requires: an interrupt controller, a
  real-time 8253 timer, DMA.
- **The screen is drawn from guest video memory line by line**, as on the
  Micro-80: there, after each batch of instructions, one scan line was
  output from text video memory. For EGA, planes, a palette and
  640×350 → 480×320 scaling were added.
- **Micro-80 keyboard** (`KeyBoard.c`, `Matrix_*`) — the same pins
  RF0–RF5, RF8, RF12 and RG as in the first version. For the PC its codes
  are translated into XT scan codes, and missing PC keys are typed via
  РУС (the Russian/Latin layout key). PS/2 was added later, for the PC.
- **File names and layout** — `Board.c` (board initialization),
  `Timer_Tact_286.c` (from "такт", clock cycle: in the 8080 emulator it
  held the CPU cycle counting and the frame timer), `Sound.c`, the `EBI`,
  `Graphics`, `PSRAM`, `Touch` directories — are shared by all three
  emulators.
- **BIOS**, unlike the Micro-80 (which ran the real Monitor from ROM), is
  written in C at the function level: the IBM PC/AT ROM is not part of
  the project.

## Where to look when extending

| I want to | Start with |
|---|---|
| Add a BIOS function | `AT/bios_hle.c`, function `intXX` |
| Add an I/O port | `AT/pc_at.c`: `AT_In8` / `AT_Out8` |
| A new video mode | `AT/ega.c`, `AT/cga.c`, INT 10h in `bios_hle.c` |
| A different sound card | `AT/sblaster.c` — an example of a device with DMA and IRQ |
| Speed up the core | `286/i286.c`; simulator test bench — `tools/bench` ([BUILD_EN.md](BUILD_EN.md#measuring-core-speed-in-the-simulator)) |
| A new UART command | `HostLink.c` (text and binary), `Tools/pcat_link.py` |
