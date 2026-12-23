English · [Русская версия](INTERNALS.md) · [Українська](INTERNALS_UK.md)

# PC AT emulator on PIC32MZ — implementation notes

> This is the developer's working log: why the subsystems are built the way
> they are and which bugs have already been found. It was written as the work
> went along, so in places it mentions files that are not in the repository:
> the image preparation scripts `_build_msdos20\*.py`, archives in `Old/`,
> disk images. Source paths are relative to `firmware/PC_AT.X/`. User
> instructions are in the other files in `docs/`.


IBM PC/AT emulator on the PIC32MZ2048EFH100. MPLAB X project `PC_AT.X`, compiler
XC32 v4.21, configuration `Testing`. Emulated: the 80286, part of the AT devices,
EGA/CGA, keyboard, mouse, EMS/XMS and disk images on SD. This is a specialised
implementation, not a complete hardware model of the IBM PC/AT.

This document collects decisions and subtleties that are not obvious from the
code: why things are done this way and which pitfalls have already been hit.

---

## 1. Hardware

| Unit | Connection |
|---|---|
| CPU | PIC32MZ2048EFH100, 512 KB SRAM, 2 MB Flash |
| Display | KD035HVFBA062, 480×320, via EBI (CS0) |
| PSRAM | APS6404L 8 MB, SPI4, CS = RA4 |
| SD card | SPI1, card-detect on RD9 (via Timer8 ISR) |
| Keyboard | PS/2, INT2 interrupt |
| Touchscreen | FT6336U, I2C2, INT1 interrupt (RPE8) |
| Log | UART (`printf` → `_mon_putc`) |

---

## 2. Memory

### 2.1 Guest memory map

| Addresses | Where it is stored |
|---|---|
| 00000–3FFFF (256 KB) | internal SRAM (IVT, BDA, DOS, most programs) |
| 40000–9FFFF (384 KB) | PSRAM through the cache |
| A0000–AFFFF | EGA access window; 32 KB of each plane is in SRAM, another 32 KB each in PSRAM |
| B8000–BBFFF (16 KB) | CGA video memory, internal SRAM |
| 100000–4FFFFF | XMS: 4 MB in PSRAM if initialisation succeeds |
| 500000–7FFFFF | EMS pages in PSRAM; EMS window is D0000–DFFFF |
| F0000–FFFFF | "soft" ROM BIOS (stubs, fonts, reset vector) |

Settings: `AT_INTERNAL_RAM` / `AT_TOTAL_RAM` in `Source/AT/pc_at.h`.

### 2.2 Fast path

`rd8/wr8/rd16/wr16` in `Source/286/i286.c`. An address below 256 KB is handled
with a single comparison and a direct array access. Everything else (PSRAM, EGA,
CGA, ROM) goes to `read8_slow/write8_slow` (`noinline`, so as not to bloat the
hot loop).

### 2.3 PSRAM cache

`Source/PSRAM/aps6404l.c`:
- 256 lines × 256 bytes (64 KB), a "page → line" table covering 640 KB;
- CLOCK replacement;
- 32-byte dirty blocks: on eviction only the modified ones are written;
- SPI4 in ENHBUF mode, streaming reads/writes in 12-byte bursts —
  so as not to violate tCEM (the maximum CS-low time of the APS6404L).

A functional PSRAM test runs at startup. If it fails, the emulator works with
only the 256 KB of internal memory.

### 2.4 SRAM budget

The saved build in `dist/Testing/production/memoryfile.xml` uses
502 079 bytes of the 524 288-byte data region; 22 209 bytes are free. This is
a snapshot of a specific artefact, not an automatic report on the current sources.
By purpose, memory is distributed roughly as follows:

| What | Size |
|---|---|
| Guest conventional RAM in SRAM | 256 KB |
| Lower halves of the EGA planes | 128 KB |
| PSRAM cache | 64 KB |
| CGA, stack (16 KB), heap (4 KB), tables | the rest |

New large static buffers noticeably reduce the SRAM headroom; rely on a fresh
map/memoryfile after the build.

---

## 3. 80286 processor (`Source/286/i286.c` + `i286_pm.c`)

- Interpreter, always at full speed (no throttling to 6/8/12 MHz).
- Hot path as in the XT, plus:
  - `g_addr_mask` instead of an A20 branch on every `rd8`/`wr8`;
  - `cpu_set_seg_real` / `set_seg` inline in real mode (DOS);
  - far CALL/JMP/RET/IRET without calling PM code while `MSW.PE=0`;
  - main loop slice of 512 instructions (`Run_286(512)`).
- 286 behaviour:
  - `PUSH SP` pushes the **old** SP (not SP-2);
  - in real mode FLAGS bits 12..15 are always 0;
  - `PUSHF` — `FLAGS_NORM_RM` / `_PM`;
  - after `MOV SS`/`POP SS` the next instruction executes without interrupts
    (`int_shadow`);
  - `IN AX,imm8`/`OUT imm8,AX` (E5/E7) — 16-bit access to two ports;
  - unknown opcodes are skipped; the first occurrences are printed to the UART.
- The `at_attention` flag: set on events that can unblock an interrupt
  (STI, POPF, IRET, writes to PIC/PPI ports, timer tick). `AT_Tick()` is called
  only when the flag is raised — this is the main speed gain.

---

## 4. BIOS — high-level emulation (HLE)

`Source/AT/bios_hle.c`. There is no real ROM BIOS.

- Interrupt vectors point to stubs at `F000:0100+N` (each interrupt has its
  own). In real mode, jumps to these addresses are intercepted by the 286 core
  and handled in C.
- Separate stubs are needed because DOS 3.x chain-calls the old handlers via
  `PUSHF; CALL FAR` — a shared bare `IRET` broke INT 13h.
- Handler result:
  - `HLE_IRET` — normal return; CF/ZF are copied into the flags saved on the
    stack (otherwise a `JC` after INT 13h sees the flags from before the call);
  - `HLE_RETRY` — repeat the instruction (INT 16h waits for a key without
    hanging the host);
  - `HLE_JUMP` — jump (warm reboot).
- Real code in the "ROM":
  - `F000:0210` — tail of INT 08h: `INT 1Ch`, EOI, `IRET`;
  - `F000:0220…0240` — call of the mouse event handler (see section 8).
- Floppy parameter table — `F000:01E0`, reset vector `FFFF:0000` →
  `JMP F000:0200` (INT 19h), model byte `FFFF:000E = FC` (PC/AT).
  With model byte FC, MS-DOS takes the date/time from the RTC at boot (INT 1Ah AH=02h/04h).
- BDA: equipment word `0201h` (COM1 present, 1–2 floppy drives, video),
  COM1 = `3F8h`, keyboard buffer `0040:001E` (head/tail at `0080/0082`).
- POST: memory test with on-screen output; halts on error.
- Ctrl+Alt+Del — warm reboot without the memory test.

### Implemented functions

| INT | What |
|---|---|
| 08h | timer tick (see section 5) |
| 09h | keyboard → BDA buffer |
| 10h | CGA and EGA: modes, cursor, scrolling, characters, palette, fonts (AH=11h), AH=12h, AH=13h |
| 12h | memory size |
| 13h | floppies and HDD (images on SD) |
| 14h | COM1 status |
| 15h | AT: 87h (block move), 88h (4 MB XMS), C0h (configuration, model FC), 24h (A20), 86h (wait — returns immediately), 4Fh/90h/91h; anything else → CF=1, AH=86h |
| 16h | keyboard |
| 19h | boot |
| 1Ah | time |
| 33h | mouse driver |

---

## 5. Timer and interrupts

- The 8253 (PIT) runs in **real time**: the counters are derived from CP0 and
  the 32-bit Timer2:3, not from the number of executed instructions. So time,
  music and delays are correct at any interpreter speed.
- The Timer2:3 ISR counts "IRQ0s due". If the guest falls behind by more than
  `PIT_CATCHUP_MAX` ticks, the excess is dropped (no interrupt avalanche).
- 8259 (PIC): IRR/ISR/IMR, OCW3 (reading IRR/ISR), priorities IRQ0 > IRQ1 >
  … > IRQ7. Used: IRQ0 (timer), IRQ1 (keyboard), IRQ4 (COM1),
  IRQ7 (Sound Blaster, section 5.2).
- Port 61h: bits 0–1 — speaker (section 5.1), bit 7 — keyboard scan code
  acknowledge.

### 5.1 PC speaker (`Source/Sound.c`, pin RD12)

As on the XT: sound = (timer channel 2 output AND port 61h bit 0) AND bit 1.
- Channel 2 in mode 2/3 with bits 0 and 1 set — square wave: Timer4
  (IPL5) toggles RD12 at twice the tone frequency
  `1193182 / reload`. Prescaler 1:64, 1:256 for low tones.
- `reload < 80` (above ~15 kHz) — silence: programs use such a "tone" to
  switch the sound off.
- Bit 1 = 0 — silence. Gate (bit 0) off or channel 2 in another mode —
  RD12 follows bit 1. This is how programs that toggle bit 1 themselves
  (effects, "digital" sound) play. Their pitch depends on the emulation speed,
  which is higher than on the XT — the sound will be higher and shorter.
- Updated on writes to port 61h, to the control word and to the channel 2 counter.
- BEL (07h) in INT 10h output — a non-blocking 896 Hz beep, 0.2 s, as in
  the IBM BIOS; its end is tracked by `Speaker_Poll` in the main loop.
- After a successful memory test (POST) — the same short beep, as when a real
  PC is switched on.

### 5.2 Sound Blaster 2.0 (`Source/AT/sblaster.c`, 22.12.2026)

SB 2.0: digital sound (DSP 2.01, 8-bit mono) and the OPL2 FM synthesiser (AdLib,
section 5.3). Settings as on a factory card: `SET BLASTER=A220 I7 D1 T3`
(line in `AUTOEXEC.BAT` on drive C:).

- **DSP**, ports 226h (reset → AAh), 22Ah (read), 22Ch (command/data,
  always "ready"), 22Eh (data available; reading it = IRQ acknowledge).
  Commands: 10 (direct DAC), 14 (single-cycle DMA), 1C/90 (auto-init DMA),
  91, 48 (block size), 40 (time constant: rate = 10⁶/(256−tc)),
  80 (silence), D0/D4 (pause/continue), D1/D3 (speaker on/off), D8, DA,
  E0, E1 (version 2.01), E2 (DMA check), E4/E8, F2 (IRQ), F8, 20, 24.
- **8237 DMA** (ports 00–0Fh, pages 81–87h): all 4 channels of the 8-bit
  controller — address, count, mode (increment/decrement, auto-initialisation),
  masks, flip-flop, TC status. Sound takes channel 1 from guest memory
  (`cpu_read8`, including PSRAM).
- **IRQ 7**: end of block → `AT_RaiseIRQ(7)`; `AT_Tick` delivers IRQ5/IRQ7
  the same way as IRQ4.
- **Output**: the same pin RD12 as the speaker, but as PWM: OC8 from Timer6
  (period 256 PBCLK3 cycles ≈ 490 kHz, duty = sample), PPS
  `RPD12R = 12`. The output rate is fixed at 22050 Hz: Timer9 (without an
  interrupt) triggers PIC32 DMA channel 0, which moves a byte from
  `dmabuf[64]` (uncached memory, `coherent`) to `OC8RS`. The DMA interrupt
  (IPL4) arrives when half of the buffer has been played, and `mix_block` mixes
  the next 32 samples: digital sound from a 256-byte ring (SB rate converted to
  22050 Hz with a 16.16 phase accumulator and linear interpolation, section 12h) + FM (section 5.3). Previously there
  was an interrupt per sample — 0.90 % of the CPU; now 0.36 %.
  After each `Run_286` the main loop tops up the ring from the guest DMA
  (`SB_Pump`) — **interrupts never read guest memory**.
  After 0.5 s of silence the PWM is switched off and RD12 belongs to the PC
  speaker again. The speaker needs a low-pass (RC) filter — the 490 kHz carrier
  itself is inaudible.
- `CFGCON.OCACLK = 1` (OC7–9 from Timer6/7) is written only after unlocking
  SYSKEY — without it the write is silently ignored. Verified on the board: with
  OCACLK, OC8 uses timer 6 when OCTSEL = 0, timer 7 when OCTSEL = 1.
- Latency ≈ 256 samples (12–23 ms); the end-of-block IRQ arrives that much
  earlier, and programs do not notice.
- Verified: `C:\SBTEST.COM` (reset, version, IRQ via F2, 12 notes via DMA;
  source `Soft/DEMO/SBTEST/sbtest.py`), Prince of Persia 1.3 (SETUP →
  Sound Blaster, 220h), Windows 3.1 (`SNDBLST2.DRV`, SB 1.5): startup/exit
  sounds, 22 kHz, auto-init. At Windows startup ≈ 14 ms of ring underruns
  (SD reads stall the main loop); in Prince and on Windows exit — zero.
- Windows: `SYSTEM\SNDBLST2.DRV` unpacked from `SNDBLST2.DR_`
  (`Soft/win3.1/WIN31`), in `SYSTEM.INI`: `[drivers] Wave=sndblst2.drv`,
  `[sndblst.drv] port=220 int=7`. Works in standard mode
  (VSBD.386 is not needed).
- UART: `say SB` — DSP state, rate, IRQ, bytes, ring underruns
  (only during playback), RD12 level, DMA1 registers, FM line
  (section 5.3); if the output is off — PWM self-test (25 % duty should
  read as ≈ 25 %).

### 5.3 OPL2 / AdLib FM synthesiser (`Source/AT/opl2.c`, 22.12.2026)

A simplified YM3812: 9 two-operator channels, FM and additive mode,
feedback, 4 waveforms, ADSR with KSR/KSL, tremolo/vibrato, rhythm mode
(BD, SD, TOM, TC, HH with noise as in the chip). Ports 388h/389h and
228h/229h (index, data; read — status). Timers 1/2 (regs 02–04)
and the status flags are computed from CP0 — programs use them to detect an AdLib.
The status is ORed with 06h (OPL2, not OPL3).

- **Rollback**: `#define SB_FM 0` in `sblaster.h` — all FM is disabled, `opl2.c`
  compiles to nothing. Copies of the files and firmware before FM:
  `Old/before_fm_20261222`, archive `Old/PC_AT_v0.04_20261222_sb_before_fm.zip`.
  For FM the stack minimum was reduced 16384 → 15872 (actual stack 16184 bytes).
- **As in the chip**: log-sin and exp tables from the YM3812 ROM, operator output
  = exp(logsin(phase) + attenuation) — two table lookups, no multiplications.
  **Cheaper than the chip**: 11025 Hz instead of 49716 Hz (linear interpolation
  to 22050 Hz at the output); envelopes and LFO step once every 16 samples
  (1.45 ms); vibrato shifts the phase once per step; silent channels and operators
  are not computed (attenuation ≥ 416 = output 0).
- **Where it is computed**: the Timer5 interrupt (IPL1; the flag is raised by
  the mixer, the timer itself is off) in blocks of 64 samples into the ring
  `fmq[128]` (11.6 ms). It is below all other interrupts; register writes from
  the main loop disable it for the duration of `OPL_Write`. Mixing: sum of
  channels >> 6 (channel ±64, Prince is clipped on 0.9–1.3 % of samples).
- **Sleep**: all operators off — synthesis stops; "hanging" notes that for 2 s
  produce nothing on the 8-bit output, with no register writes —
  synthesis sleeps until the next write (Prince leaves 3–4 operators on
  after exiting to DOS).
- **Cost** (measured on the board): 9 channels on the test bench (`SB FMT`) —
  2.7 % of the CPU, silence — 0.07 %; inside the emulation it is more expensive
  (the cache is occupied by the emulator): Prince intro, 6–9 channels — 2.1–4.4 %,
  3.7 % on average. Emulation speed during the intro: 1.54 M instr./s with FM vs
  1.61 M with `SB_FM 0` (−4.5 %, only while music is playing).
  Optimisation path: envelope step 8 → 16 and blocks 32 → 64 (−21 %),
  branch-free sine (−6 %), skipping empty blocks (silence 818 →
  126 µs per 2048 samples), output via DMA (mixer 0.90 → 0.36 %).
- **PC model**: `Soft/DEMO/SBTEST/opl2_model.py` — the same integer
  arithmetic; `SB FMT` on the board and the model give the same checksum
  (bit-exact). `fmcap.py` captures a log of register writes
  (`SB LOG 1` … `SB LOG 0`), `fmrender.py` turns it into a WAV:
  `prince_intro_fm.wav` — the Prince intro as the board plays it.
  The log is written to the top 64 KB of PSRAM (the last EMS pages — for
  debugging only): printing to the UART directly on each write slowed down the
  music IRQ0 handler, and Prince crashed (IRQ0 re-entry).
- Verified: Prince of Persia 1.3 — intro and in-game music via FM
  (18 operators, no underruns), effects via DMA at the same time;
  Windows 3.1 digital sound (TADA at startup) and SBTEST work through the new
  output; Prince after exiting to DOS — synthesis and PWM are switched off.
- Not done: MIDI in Windows (`MSADLIB.DRV` is in `Soft/win3.1/WIN31`,
  not installed), CSM mode, exact 49716 Hz rate.

---

## 6. Main loop (`Source/PC_AT.c`)

```
loop:
  block of 512 286 instructions (`Run_286`; `AT_Tick` when `at_attention`)
  if it is time: one screen line          (~16000 lines/s by CP0)
  every 2 ms: keyboard, mouse (touch), SD servicing
```

- CGA: 250 lines → about 64 frames/s; EGA: 320 lines → about 50 frames/s
  (before 22.12.2026 it was actually ~14 and ~11: one line was drawn per pass
  of the loop, and a pass takes ~0.3 ms; now all lines that are due are drawn,
  up to 16 at a time).
  Unchanged lines are skipped.
- If rendering falls far behind, the catch-up lines are skipped rather than
  drawn in a burst.

---

## 7. Video

### 7.1 CGA (`Source/AT/cga.c`)

- Text 80×25 / 40×25, graphics 320×200×4 and 640×200×2.
- Text: only changed lines are redrawn (`CGA_Invalidate`).
- The 8×8 character is stretched into a 10-line cell; for box-drawing characters
  (frames) the vertical lines are extended into the added lines — otherwise the
  frames are broken.
- 640 horizontal pixels → 480 on the TFT: every 4 pixels are reduced to 3 with
  averaging (otherwise thin lines disappear).
- CGA colours are output through the EGA palette.
- CRTC registers: port 3D4h is readable; via 3D5h the cursor registers and
  the other stored values can be read. **Needed for CGA detection**:
  Prince of Persia writes 55h to R15 and reads it back.

### 7.2 EGA (`Source/AT/ega.c`)

- 128 KB: 4 planes of 32 KB in internal SRAM. Latches, write mode 0/1/2,
  read mode 0/1, map mask, bit mask, set/reset, rotate/ALU.
- Modes 0Dh (320×200), 0Eh (640×200), 10h (640×350).
- Output 640 → 480 with 4→3 averaging; only changed blocks are
  redrawn.
- Fonts 8×14 (from EGA.CPI) and 8×8 are in "ROM" at `F000:C000/D000`, and
  `F000:FA6E` is the standard address of the 8×8 font for INT 1Fh/43h.
- **Text mode font in plane 2.** As in the EGA BIOS, setting a text mode
  (and INT 10h AX=1101h/1102h) loads the 8×14 ROM font into plane 2
  (32 bytes per character). On screen a character is taken from plane 2
  only if its glyph differs from the ROM; the rest are drawn with the built-in
  8×8. A full font via AX=1100h (256 characters starting at 0) — all from plane 2.
  Previously plane 2 was empty, and any write to it enabled the plane 2 font
  for all characters: Norton SysInfo 6/8 (its own frames and buttons
  via ports 3C4h/3CEh) displayed windows without a single letter.
- Port 3C1h is an alias of 3C0h (attribute controller). Without it yellow
  was displayed as white.
- EGA ports are write-only; reads return shadow values
  (as on VGA), so that "read-modify-write" code works.
- **INT 10h AH=12h BL=10h reports 256 KB (BL=3)**, although there is 128 KB of
  memory, and offsets above 32 KB wrap around to the start of the plane. Prince
  of Persia refuses EGA without 256 KB, but actually draws only in the first 32 KB.
  Windows 2.x works with this answer. BDA `0040:0087` still
  says "128 KB".

### 7.3 What is missing

- VGA/MCGA (mode 13h, 256-colour DAC) — not supported. "VGA only" programs
  (e.g. Prince of Persia 1.4) print "Graphics mode not
  available".
- Hercules, Tandy — not supported.
- SB Pro/16, OPL3 — not supported; there is SB 2.0 with OPL2 (sections 5.2, 5.3).

---

## 8. Keyboard and mouse

### 8.1 Keyboard (`Source/KeyBoard.c`, `Source/AT/pc_at.c`)

- PS/2 set 2 → translation to XT set 1 → port 60h + IRQ1 → HLE INT 9
  → BDA buffer.
- Scan code queue: the next code is delivered only after the guest has read
  the previous one (port 60h) and handled IRQ1 — as with a
  real controller.
- Ctrl+Break → INT 1Bh; Ctrl+Alt+Del → warm reboot.
- Host hotkey **Ctrl+Alt+M** — mouse mode "touchpad/pen"
  (intercepted before the guest, works in Windows too).

### 8.1.1 Built-in Micro-80 keyboard (`Source/KeyBoard.c`)

Works simultaneously with PS/2: both send XT scan codes into the same queue.

- 8×7 matrix: columns RF0–RF5, RF8, RF12 (open-drain outputs,
  0 = selected), rows RG0, RG1, RG6–RG9, RG12 (inputs with pull-ups,
  0 = pressed). Keys РУС/УС/СС (the Micro-80 Rus/Lat, control and shift keys) —
  RG13/RG14/RG15, LEDs УС/СС/РУС — RB2/RB3/RB4 (0 = lit).
- TFT reset is on **RA7**. Previously the code mistakenly had it on RG6 (a matrix
  row), so that row could not be read.
- Scanning — one column per `Work_Kbd` call (every 2 ms), without
  delays; a full pass takes 16 ms, a key is accepted after two
  identical passes. The load is a few register accesses.
- Layout — as labelled on the Micro-80 keys (positions taken from the Micro-80
  emulator). A character with СС follows the Micro-80
  rule (1→!, 2→", 7→', :→*, ;→+, ,→<, -→=, .→>, /→?, @→`, [→{, \→|, ]→}, ^→~).
  If the PC needs a different Shift state for such a character, the emulator
  itself presses/releases Shift around the key.
- СС = Shift, УС = Ctrl, ВК (the Micro-80 carriage return key) = Enter,
  CLR = Tab, ↖ = Home. РУС is the PC key layer:
  РУС+1…9,0 = F1…F10, РУС+CLR = Esc, РУС+↖ = End,
  РУС+↑/↓ = PgUp/PgDn, РУС+← = Backspace, РУС+→ = Del,
  РУС+space = Ins, РУС+УС = Alt.
- PC control keys on the built-in keyboard:

  | PC key | How to press |
  |---|---|
  | Shift | СС |
  | Ctrl | УС |
  | Alt | РУС + УС (hold РУС, press УС; after that РУС can be released) |
  | Enter | ВК |
  | Tab | CLR |
  | Esc | РУС + CLR |
  | Backspace | РУС + ← |
  | Del | РУС + → |
  | Ins | РУС + space |
  | Home | ↖ |
  | End | РУС + ↖ |
  | PgUp | РУС + ↑ |
  | PgDn | РУС + ↓ |
  | F1 … F9 | РУС + 1 … 9 |
  | F10 | РУС + 0 |
  | Ctrl + letter | УС + letter |
  | Alt + letter | РУС + УС, release РУС, letter |
  | Ctrl+Alt+Del | only from the PS/2 keyboard |
  | Mouse mode (Ctrl+Alt+M) | only from the PS/2 keyboard |

- The УС and СС LEDs are lit while Ctrl/Shift is held on either
  keyboard; РУС — while РУС is held.
- There is no ЗБ (backspace) key on the board — Backspace is РУС+←.
- Not verified on the board: the order of ":" and ";"
  in column 1 is taken from the KOI-7 encoding; АР2 is not scanned in the matrix
  (in the Micro-80 emulator it existed only on PS/2).

### 8.2 Mouse (`Source/AT/mouse.c`)

The touchscreen is turned into a mouse, available in two ways at the same time:

1. **INT 33h** (built-in driver, like MOUSE.COM): position, buttons,
   text cursor, event handlers (AX=0Ch).
2. **Microsoft Serial Mouse on COM1** (3F8h, IRQ4): 8250 UART emulation,
   `M` reply to a reset via DTR/RTS, 3-byte packets, 1200 baud pacing.
   For Windows and programs with their own mouse driver.

Gestures:
- touch < 0.45 s without movement — left click;
- hold in place for 0.4 s — left button pressed (dragging);
- two fingers — right button;
- "touchpad" — the cursor moves relatively; "pen" — the cursor is under the finger.

Subtleties:
- The mouse event handler is called through real code in ROM
  (`F000:0220`); the markers `0229/022F` are the places where HLE fills in the
  registers and learns about the return. The handler address is stored at `F000:0240`.
- At boot, DOS points the "unused" vectors, including INT 33h, at
  its own `IRET`. So the emulator takes INT 33h back while the vector
  points to that `IRET` (`keep_int33_vector`). Without this, Volkov
  Commander did not see the mouse.
- The INT 33h stub in ROM (`rom[0x33]`) is `NOP` (90h), not `IRET`:
  programs such as VC and Norton consider a vector pointing to `IRET` to mean
  "no mouse driver". This byte is never executed — the address is
  intercepted by HLE.
- **The "mickey" counters (INT 33h AX=0Bh, handler SI/DI)** are computed from the
  raw finger/mouse movement, before the cursor is clamped to 0–639 × 0–349,
  as in a real driver. P-CAD (IMCROSFT.DRV) reads only AX=03h
  (buttons) and AX=0Bh and draws its own cursor; previously the mickeys were
  taken from the difference of already clamped coordinates, and the P-CAD cursor
  hit an invisible edge where the hidden emulator cursor had reached 639/349.
- **Reading the FT6336U touch panel** (Touch/TouchScreen.c): the INT1 interrupt
  only sets a flag, the I2C read happens in the main loop (Touch_Service), and while
  a finger is on the screen — every 10 ms regardless of interrupts. The panel gives
  only ~10–15 INT edges per second, and the old timeout "no data for 50 ms =
  released" broke a single movement into a series of touches (jerks, cursor
  stalling, false clicks). Release is determined from the panel report (0 points
  or a "lift" event); the timeout is kept as a fallback, 150 ms.
- MOUSE stall is not logged if IRQ4 is masked in the 8259 (for example, Windows
  exited and left the UART configured).

### 8.3 PS/2 mouse and Windows 3 (22.12.2026)

- **A single PS/2 port** (`Source/KeyBoard.c`, ported from PC_XT): either a
  keyboard or a mouse can be connected to it; the type is detected automatically
  (Identify F2 1.5 s after startup, hot plug via AA / AA 00). Mouse: F6 (reset
  to defaults: 100 reports/s, 4 counts/mm), then F4 (with retry). Log:
  `PS/2: mouse (ID 00)` or `PS/2: keyboard`.
- Mouse packet is 3 bytes, synchronised by bit 3 of the first byte; a gap > 20 ms
  inside a packet — start over (a lost byte does not shift all subsequent packets).
  Overflow (a sharp jerk) — maximum movement ±255 in the same direction,
  instead of discarding the packet.
- Movement goes to `Mouse_ExtMotion`: to COM1 (serial mouse) —
  raw counts, the program's driver (Windows) applies its own speed curve;
  the INT 33h cursor — with sensitivity (fn 1Ah, 50 = 1:1) and a
  curve: below the threshold 1:1, above the threshold 1.5×, above two thresholds 2×;
  threshold — fn 13h / 16 (default 4 counts per report). Mickeys (fn 0Bh) are raw.
- **Windows 3.1** (`mouse.drv` = Microsoft/IBM PS/2) works with the
  serial mouse on COM1. Verified on the board: movement 1:1 to the
  counts (plus Windows' own acceleration, adjustable in Control
  Panel), click (File menu), double click (open a group), the game
  Solitaire, exiting Windows.
- Bytes are sent to COM1 every 2 ms (not 8.3 ms as at 1200 baud):
  drivers read on IRQ4 and do not measure the line speed; ~160 packets/s
  vs 40 — PS/2 mouse reports (100/s) do not merge into large jumps,
  and latency is lower.
- **Fixed mouse freeze in Windows for up to 21 s**: the time of the next byte
  was compared with the CP0 counter, which wraps every ~43 s; after the mouse
  had been idle for 21–43 s, byte output stopped. Now a "stale"
  time is reset. Pending movement is limited to ±1024 (it does not arrive
  later as one big jump).
- **One cursor on screen**: the INT 33h cursor is not drawn when the mouse is
  owned by another driver — the CPU is in protected mode (Windows), or the COM1
  mouse is enabled (RTS) and receives by interrupt (IER + OUT2). On exit Windows
  leaves DTR/RTS set but disables the interrupt — the DOS cursor comes back.
  The touchscreen follows the same rules (touch → INT 33h directly and COM1).
- **INT 33h graphics cursor** (EGA and CGA): drawn on top of the picture when
  output to the TFT, not written to video memory (the program cannot
  corrupt it, no need to save the background). Standard arrow; fn 09h —
  custom shape and hot spot.
- New INT 33h functions: 09h, 10h (hide in a region until fn 01h), 13h, 1Ch,
  1Fh/20h (disable/enable driver), 26h, 2Ah.
- RAM: heap reduced 4096 → 2048 (malloc is not used: FatFs with
  `FF_USE_LFN 1` keeps its buffer static), otherwise there was not enough room
  for the stack.

---

## 9. Disks (`Source/AT/disk_xt.c`, `fatfs/`)

- Images on SD (root or `PCXT\`):
  - A: `DOS.IMG` (or `FLOPPY.IMG`);
  - B: `B.IMG` (or `VC.IMG`);
  - C: `HDD.IMG` (or `HD.IMG`).
- The SD card is mounted right at startup. Removing the card closes the images
  (mount generation, `mount_gen`); re-inserting requires a board
  reboot.
- SD operations only from the main loop, never from interrupts.
- Writes to an image are flushed to the card via `AT_DiskFlush`.

### 9.1 Drive A: — MS-DOS 3.30, 1.44 MB

Built with `python _build_msdos20\merge_dos_a144.py` from the images in
`DOS 3.30\`:
- IO.SYS and MSDOS.SYS must be the first two root directory entries, otherwise
  "Non-System disk";
- the volume label comes after them;
- `CONFIG.SYS`, `AUTOEXEC.BAT`, `EGATEST.BAS` are added.

`CONFIG.SYS`:
```
FILES=20
BUFFERS=15
```
**FILES=20 is required for P-CAD**: with the default value (8), opening
the schematic database ends with DOS error 4 "too many open files", and
P-CAD prints "No database named …".

`AUTOEXEC.BAT` switches to B: and starts Volkov Commander.

### 9.2 Drive C: — ~40 MB, FAT16 ≤ 32 MB

Built with `python _build_msdos20\mk_hdd40.py`. DOS 3.30 limitations:
- partition type `04` (FAT16 < 32 MB), last sector ≤ 65535;
- OEM name `IBM  3.3`, otherwise DOS does not trust the BPB and the disk is not visible.

CHS geometry 820/6/17 (83640 sectors).

---

## 10. Programs on C: and their quirks

| Directory | What | Notes |
|---|---|---|
| `C:\PCAD` | P-CAD 4.x | see below |
| `C:\LEMMINGS` | Lemmings | CGA only |
| `C:\PRINCE` | Prince of Persia 1.3 | CGA and EGA |
| `C:\WIN203` | Windows 2.03 | mouse — cursor movement problem not solved |

### P-CAD 4.x

- Drivers are listed in `C:\PCADDRV.SYS` (P-CAD reads it from the root of the
  current drive): IBM PC, EGA, Microsoft mouse (our INT 33h).
- Opening a project: `PCCAPS <file.SCH> -r` / `PCCARDS <file.PCB> -r`
  (`-r` — no menu). Batch files in `C:\PCAD`:
  `PCTEST.BAT`, `HOLDER.BAT`, `AGAT.BAT`, `DELTA.BAT`.
- Each project directory has its own `PCCAPS.CFG`/`PCCARDS.CFG`
  (`V012 <database> None None <directory> . . 0 0 1 0 1 70 57 57 100 100 1 1 1`).
- New projects are added with `python _build_msdos20\pcad_add_project.py`.
- `FILES=20` is required (section 9.1).
- There is no maths coprocessor; P-CAD uses the software 8087 emulation
  from the MS C library (INT 34h–3Dh) — it works, but slowly.

### Lemmings

The set contains only the CGA and Tandy versions (`vgalemmi.exe` is missing).
The original `LEMMINGS.BAT` called `autodet`, which detects EGA and
launches the missing EGA version, so `LEMMINGS.BAT` was replaced with a
direct launch of `LEMCGA.COM`. Installation: `_build_msdos20\hdd_lemmings.py`.

### Prince of Persia

- 1.3 (`C:\PRINCE`): the adapter is taken from the first word of `CONFIG.DAT`
  (0 auto, 1 CGA, 2 Hercules, 3 Tandy, 4 EGA, 5 VGA, FFFE — not selected);
  change it with `SETUP`. Sound: Sound Blaster, 220h (section 5.2; music via
  FM, section 5.3). EGA works thanks to the "256 KB" answer (section 7.2),
  CGA — thanks to CRTC reads (section 7.1). Installation:
  `_build_msdos20\hdd_prince13.py`.
- 1.4 works **only with VGA** — it does not run in the emulator, removed.
- The game has manual-based copy protection (choosing the potion on level 2).

### Leisure Suit Larry (removed)

Sierra v3.0 loader + Copy-Lock (`CPC.COM`): the `AGI` interpreter is
encrypted, and the key is read from a non-standard track of the original floppy.
Ordinary `.img` files do not store that track — the game will not run in any
emulator with such images.

---

## 11. Diagnostics

UART log at startup:
- initialisation of the subsystems ("Init … OK"), SD mount;
- PSRAM check result and memory size;
- 286 CPU and EGA self-tests;
- POST, disk images found, "Boot -> 0000:7C00";
- a warning if the stack is nearly full;
- errors: disk read, INT 24h (DOS critical error), unknown
  opcodes and interrupts, `General Exception`.

Detailed INT 13h/INT 21h tracing is controlled by the `AT_TRACE` macro in
`Source/AT/pc_at.h` (off by default).

For one-off debugging of file accesses you can temporarily add INT 21h tracing
to the BIOS HLE that prints the result after the return (this is how the
FILES=8 problem in P-CAD was found), and then remove it.

---

## 12. Useful techniques for analysing programs

- Many EXEs are packed with EXEPACK (`CS:IP` beyond the end of the image, no
  relocations) — unpack before disassembling:
  `python _build_msdos20\unexepack.py PROG.EXE prog.bin`, then the
  capstone disassembler in 16-bit mode.
- Typical video adapter checks in games: INT 10h AX=1A00h (VGA),
  AH=12h BL=10h (EGA and memory size), reading/writing the CRTC cursor register
  via 3x4h/3x5h (CGA/MDA), a video memory write test.
- If a program "does not see" a database or a file, check the DOS error code
  (2 — file not found, 4 — no handles, 5 — access denied, 8 — memory).

---

## 12a. AT devices (`Source/AT/pc_at.c`)

- **8042** (60h/64h): commands 20h/60h, AAh, ABh, ADh/AEh, C0h, D0h/D1h
  (A20 via the output port), DDh/DFh, **FEh — RESET pulse**.
- **Port 92h**: bit 1 — A20, bit 0 — fast reset.
- **CPU reset** is deferred to `AT_Tick` (not in the middle of an `OUT`). If
  05h/0Ah is written to CMOS 0Fh, the 286 "returns from PM": CPU in real mode,
  memory and devices are preserved, jump to the address from `0040:0067`
  (for 05h — also an EOI). Code 09h returns from `INT 15h AH=87h`: Windows 3.1
  puts a `SS:SP` stack into `0040:0067`, which the BIOS unwinds as
  `POP ES`, `POP DS`, `POPA`, `IRET`. Otherwise — a warm reboot.
- **CMOS/RTC MC146818** (70h/71h): the time comes from the BDA tick counter
  (`0040:006C`), INT 1Ah AH=02h returns the same; fixed date —
  18.03.2026 (`pc_at.c`). Register A always has UIP=0 (otherwise programs waiting
  for the clock update to finish hung — the port read as FFh). Floppy drive
  type 44h (2× 1.44 MB), equipment 41h, base/ext memory as in
  INT 12h/15h AH=88h, checksum 2Eh/2Fh.
- **Second 8259** (A0h/A1h) — a stub: writes are accepted, there are no IRQ8–15.
- **XMS 1–5 MB** (PSRAM 100000h–4FFFFFh, the same address): the shared 64 KB
  PSRAM cache (`aps6404l.c`) — XMS keys via a 2048-slot hash (pages
  512 KB apart evict each other), core access goes through the PSRAM TLB.
  INT 15h AH=87h copies through the same cache (`cpu_block_copy`), without direct
  SPI — the data is always consistent.

### Protected mode for Windows 3.0/3.1 (standard mode)

- **Instruction restart after a fault**: at the start of each instruction IP and
  SP are saved; #GP/#NP/#SS/#TS (and, in PM, #DE, BOUND) restore them, discard
  the rest of the instruction (`longjmp` into `Run_286`) and call the handler. Far
  CALL/JMP/RET/IRET and interrupt entry restore CS/SS/CPL on error.
  This is how Windows loads discarded code segments (#NP handler + CALL retry).
- **Error codes**: segment selector (`pm_err`), for the IDT — `vector*8+2(+EXT)`.
- **Privilege change**: the new ring's stack (from the TSS) is checked with the new
  CPL already in effect; RET/IRET to an outer ring (CPL = RPL of the new CS,
  DS/ES cleared). Previously both paths raised #GP.
- **Hardware IRQs** in PM — `GenHwInterrupt286`: without a gate DPL check.
  Ctrl+Break (INT 1Bh) and the INT 33h mouse handler call wait for the return to real mode.
- **LAR/LSL/VERR/VERW** also work with P=0 descriptors.
- **#DF**: a fault on entry to a handler; a fault during #DF — **shutdown → CPU reset**
  (`AT_Shutdown`, then according to CMOS 0Fh, as with 8042 FEh).
- Interception of the BIOS HLE stubs (`CS>=F000`) — only in real mode.
- Cost of the restart support (saving IP/SP on every instruction), measured in the
  simulator: SRAM mix — 1 645 987 → 1 665 993 ticks, i.e. about 1.2 % more
  time; resulting speed about 1.66 M instructions/s, in PSRAM — 0.97 M/s.
- The test bench `bench/run_pmtest.ps1` runs in the MPLAB Simulator checks of #NP
  with MOV/CALL restart, error codes, LAR on P=0, XMS 2 MB, RETF to ring 3,
  IRQ in ring 3, INT from ring 3 with a stack from the TSS. According to the last
  recorded result, all 10 checks pass.
- Missing: segment limit checks (#GP/#SS by offset) and checks for writes to
  read-only segments; the second 8259 (IRQ8–15) is a stub.

### AT SRAM budget (after the changes)

- `FF_MAX_SS = 512` (was 2048): the buffer of each open image (`FIL`)
  and the FatFs window are now 512 B each — saving ~7.5 KB. SD always has 512 B/sector.
- There is no separate XMS cache (XMS lives in the shared PSRAM cache; XMS hash 4 KB).
  Stack 16 KB (measured peak ~1.7 KB), heap 4 KB.
- For exact memory figures see `memoryfile.xml` and the table above; the values
  refer to the last saved artefact and may change after a build.
- ⚠ The MPLAB Makefile has no `.d` dependencies for some files (`disk_at`,
  `bios_hle`, `ems`, `mouse`, `pc_at`): after editing headers
  (`ffconf.h`, `pc_at.h`…) do a **Clean and Build**.

## 12b. 286 core performance

### Optimisations (2026-11-21)

| What | Before | After |
|---|---|---|
| Main loop | `Emulate_286()` from another file for every instruction: saving and restoring 10 registers | `Run_286(512)` in `i286.c`, decoder built into the loop, prologue once per 512 instructions |
| Prefixes | a chain of comparisons before every instruction | ordinary `case`s of the main `switch`, a single jump table |
| SF/ZF/PF flags | 3 branches + parity fold | `szp_tab[256]`, a single load |
| `reg16_ptr` | 8-way `switch` | array index (`_Static_assert` on the field order) |
| `REP MOVS/STOS` | byte by byte via `rd8/wr8` | `memmove/memset` if the block is entirely in MCU RAM or CGA, DF=0, no wrap across 64 KB; for a "forward" overlap — the old loop |
| Memory 256–640 KB (PSRAM) | 6 range checks before the cache, a word = 2 slow reads | `g_conv_end` check first, `APS6404L_Read16/Write16` — a single cache line lookup |

### Measurement (MPLAB simulator, `bench/run_bench.ps1`)

The same x86 code on both cores, MCU RAM; CP0 ticks (SYSCLK/2), lower is faster:

| Test | XT (8088) | AT before | AT after |
|---|---|---|---|
| mix, 22001 instructions (`MOV` with memory, `ADD`, `PUSH/POP`, `INC`, `AND imm`, `CMP`, `Jcc`, `SHL`, `LOOP`) | 2 240 417 | 2 169 424 | 1 645 982 |
| PIC32 clocks per instruction | 204 | 197 | 150 |
| M instructions/s at 252 MHz | 1.24 | 1.28 | 1.68 |
| `REP MOVSW` 4 KB | 58 027 | 65 558 | 16 149 |

- After the optimisations the AT is **1.36 times** faster than the XT on the instruction mix and **3.6 times** faster on `REP MOVSW`. The AX checksum is identical — the cores compute the same results.
- The simulator does not model I-cache misses (16 KB) or flash wait states; on the board the absolute numbers will be lower. These measurements compare only the listed core scenarios; they do not confirm the speed of the whole system or behaviour on the board.

### Measurement with PSRAM (256–640 KB)

The PSRAM cache is the real `aps6404l.c` of each project; the chip is replaced by the model `bench/psram_sim.c`, and the SPI time (21 MHz, 12 B bursts) is computed by formula and added. The cache is empty before each test. CP0 ticks, "CPU + SPI = total":

| Test | XT | AT before TLB | AT with TLB | AT faster than XT |
|---|---|---|---|---|
| mix, everything in SRAM | 2 240 225 | 1 645 982 | 1 645 987 | ×1.36 |
| `REP MOVSW` 4 KB, SRAM | 58 023 | 16 149 | 16 161 | ×3.59 |
| mix, code+data+stack in PSRAM | 4 847 091 + 71 328 (0.56 M instructions/s) | 3 200 824 + 71 328 (0.85) | 2 755 154 + 71 328 (**0.98**) | ×1.74 |
| `REP MOVSW` 4 KB in PSRAM (33 line fills) | 461 212 + 588 456 | 226 777 + 588 456 | 74 778 + 588 456 | ×1.58 |
| `REP MOVSW` 48 KB in PSRAM, 96 KB > cache (384 fills, 16 KB of writes) | 5 591 022 + 7 921 152 | 2 727 852 + 7 921 152 | 956 525 + 7 921 152 | ×1.52 |

The results of the copies in PSRAM are compared byte by byte against the chip model after a cache flush (`bench_ok3/ok4`) — correct on both cores.

- **PSRAM TLB** (`i286.c`): 32 entries "256 B page → pointer to an `aps6404l.c` cache line + dirty block mask". A hit is a single comparison, without calling `APS6404L_Read8/Write8`. On eviction/flush of a line the PSRAM cache calls `APS6404L_EvictHook()`, which clears the TLB.
- **`REP MOVS/STOS` in PSRAM** (`rep_chunks`): `memmove/memset` in chunks within a 256 B line on each side; if loading the source evicted the destination line, the chunk is repeated. A "forward" overlap and a word crossing a line boundary take the element-by-element path.
- A program in PSRAM is still 1.7 times slower than in SRAM: every code byte goes through a call to `read8_slow`.
- For copies, the time is now almost entirely the SPI bus (90 % on the AT): only the bus can speed things up further (longer bursts, higher SCK, QPI).

### PSRAM SPI clock (`aps6404l.c`)

SCK = PBCLK2 (126 MHz) / (2·(BRG+1)): BRG 0 = 63 MHz, 1 = 31.5, 2 = 21 (what it always was).
At startup the highest clock at which the test passes is chosen
(2 KB of pseudo-random data and its inverse, 3 times, from an odd address —
bursts cross 256 B / 1 KB boundaries; the area is the top of EMS, empty at startup).
If it fails, the next step down is tried. The choice is printed to the UART:
`PSRAM SPI 63 MHz, burst 32 B`.

| SCK | data burst | 256 B line fill (estimate) | 32 B write |
|---|---|---|---|
| 21 MHz | 12 B | ~140 µs | ~17 µs |
| 31.5 MHz | 20 B | ~82 µs | ~9 µs |
| 63 MHz | 32 B | ~38–60 µs (limited by how fast the CPU feeds bytes) | ~5 µs |

- The burst length is chosen so that CE# stays low < tCEM (8 µs); interrupts
  are disabled for the duration of one burst — an ISR will not stretch CE#.
- 63 MHz is above the rated PIC32MZ SPI limit (50 MHz): if the board shows
  failures when warm, build with `-DPSRAM_SPI_BRG_MIN=1` (31.5 MHz, within
  spec) or `=2` (the former 21 MHz).
- The numbers in the table are calculated; not measured on the board (the
  simulator does not model SPI).

## 12c. Control and SD card access over UART (`Source/HostLink.c`)

UART4 (921600 8N1, the same line as the log). After power-on the emulation runs.
Reception — a 1 KB ring in `UART.c` (the head is written only by the ISR, the tail
only by the main loop; overflows are counted in `UART_RxLost()`).

Text commands (terminal, Enter): `HELP`, `STATUS`, `STOP`, `RUN`,
`RESET` (cold PC start with POST), `WARM` (Ctrl+Alt+Del), `REBOOT`
(MCU reset), `DIR [path]` (only while paused), `TYPE text`,
`KEY ENTER F10 CTRL+C ALT+X CTRL+ALT+DEL UP ...`, `SCREEN`.

Files — binary frames with CRC32, PC program
`PC_AT.X/Tools/pcat_link.py` (on Windows it works without pyserial — it has its own
COM port access via kernel32; on other OSes `pip install pyserial`):

    python pcat_link.py -p COM5 info
    python pcat_link.py -p COM5 ls /
    python pcat_link.py -p COM5 get /HDD.IMG
    python pcat_link.py -p COM5 sync HDD.IMG /HDD.IMG   # only changed 4 KB blocks
    python pcat_link.py -p COM5 put file.zip /SOFT/
    python pcat_link.py -p COM5 rm /x.txt | mkdir /DIR | run | stop | reset

Part of a file, without reading/writing the whole file (`--offset`, `--length`; numbers:
decimal, `0x..`, suffixes `K`, `M`, `s` = 512-byte sector):

    python pcat_link.py -p COM5 get /HDD.IMG mbr.bin --offset 0 --length 512
    python pcat_link.py -p COM5 get /HDD.IMG --offset 17s --length 1s --hex
    python pcat_link.py -p COM5 put mbr.bin /HDD.IMG --offset 0

`put --offset` writes the file over the given location of an existing file
(the rest is untouched; past the end the file is extended), then verifies the
written region by CRC. `--length` for `put` is how many bytes of the local
file to take.

Files inside a disk image on the card, without copying the whole image
(FAT12/16/32, requires `pip install pyfatfs`):

    python pcat_link.py -p COM5 img ls  /HDD.IMG /DOS
    python pcat_link.py -p COM5 img get /HDD.IMG /DOS/COMMAND.COM
    python pcat_link.py -p COM5 img get /HDD.IMG /UTILS utils_copy      # whole directory
    python pcat_link.py -p COM5 img put /HDD.IMG prog.exe /UTILS/
    python pcat_link.py -p COM5 img put /HDD.IMG C:\work\MYPROG /      # whole directory

- pyfatfs works with the image as with a file; 4 KB blocks are read from the card
  on demand; modified blocks (data, directories, both FAT copies)
  are written back at the end in one batch. On an error midway nothing is
  written to the card.
- Hard disk — the first FAT partition from the partition table (`--part N` —
  another one); floppy — no table, from offset zero. Names are written as DOS 8.3
  in upper case (no long names); an existing file is replaced.
- After `img put` the emulation stays paused; `run` restarts the PC
  with the updated image. DOS changes not yet written by the time of STOP
  (write-back cache) will not get into the image.

- **SD card — only while the emulation is paused.** MCU RAM is fully used, so
  `STOP` writes the PSRAM cache back to the chip, clears it and hands its
  64 KB over to the HostLink work area (FIL, DIR, 4.4 KB frame buffer) —
  `APS6404L_Borrow/Return`. The guest state remains in PSRAM; on `RUN` the
  cache is refilled. While paused the picture is frozen (render is not
  called) and the speaker is off. Without PSRAM, SD access is unavailable (status 6).
- While running, only short frames are accepted (≤64 bytes: INFO/STOP/RUN/...);
  a long frame is answered with status 4 "STOP first".
- Writing/deleting an image file that is open in the emulator closes the image
  (`AT_DiskCloseFile`); `RUN` then does a cold PC restart (POST will
  reopen the images). The program issues STOP itself; after a read it
  issues RUN again, after a write it leaves the emulation paused.
- Protocol: request `AA 55 cmd seq len16 payload crc32`, response
  `AA 56 cmd seq status len16 payload crc32` (zlib CRC from cmd to the end of
  the data). Commands and statuses — `HostLink.h`. The program skips log lines
  between frames; on a CRC error/timeout it retries (DELETE/MKDIR are
  retry-safe). An incomplete frame on the board is reset after 500 ms.
- Speed: ~70 KB/s (stop-and-wait, 4 KB at a time), a whole 32 MB image —
  ~8 min; `sync` compares block CRCs on the board and sends only the difference.
- Verified on the board (22.12.2026): ls, get (84 KB/s, the copy
  matched byte for byte), put (68 KB/s), sync (3 blocks out of 360), reading and
  writing part of a file, mkdir/rm, img ls/get/put, PC restart after
  writing to an image (the new file is visible in DOS), STOP/RUN without loss of
  state, WARM, RESET, REBOOT.
- In Git Bash, bash converts paths like `/` and `0:/` into Windows paths —
  there you need `export MSYS_NO_PATHCONV=1`. PowerShell and cmd do not do this.

**PC keyboard and screen** (controlling DOS/programs from the computer):

    python pcat_link.py -p COM5 type "dir c: /w\n"     # \n Enter, \t Tab, \e Esc, \b BS
    python pcat_link.py -p COM5 key F10 ENTER CTRL+C ALT+X CTRL+ALT+DEL UP
    python pcat_link.py -p COM5 screen [--attr]
    python pcat_link.py -p COM5 mouse 40 -20 [L|R|LR]   (movement as from a PS/2 mouse)
    python pcat_link.py -p COM5 click [L|R] [--count 2]
    python pcat_link.py -p COM5 shot screen.png          (EGA/CGA graphics screen to PNG)
    python pcat_link.py -p COM5 say "MOUSE"              (position, mouse owner, COM1 state)
    python pcat_link.py -p COM5 say "SB"                 (Sound Blaster: DSP, DMA, IRQ, PWM on RD12, FM)
    python pcat_link.py -p COM5 say "SB FMT"             (FM synthesis self-test and speed measurement)
    python pcat_link.py -p COM5 say "SB LOG 1"           (FM register log in PSRAM; "SB LOG 0" — dump it)
    python pcat_link.py -p COM5 say PERF                 (speed over the last second)

`PERF`: 286 instructions per second, share of MCU time spent on emulation / screen /
devices, screen lines per second, PSRAM cache line fills and write-backs per second.
Measured on the board 22.12.2026: VC (DOS, text) — 1.76 M instructions/s; Windows 3.1
(protected mode, code in PSRAM) — 0.69 M instructions/s idle, 0.40 M while
loading (1500 PSRAM cache fills/s).

Protocol commands: 0A MOUSE, 0B GFXINFO, 0C GFXREAD (see HostLink.h). The `shot`
snapshot reads video memory; the mouse cursor (an overlay) does not appear in it.
    python pcat_link.py -p COM5 wait "bytes free" --timeout 30   # exit code 1 on timeout

- XT scan codes (set 1, US layout) go into a 512-byte queue on the board and
  are fed to the emulated keyboard one at a time every 8 ms (~60 keys/s),
  only while the emulation is running. Command KEYS (08h), the response is the
  free space; when the queue is full — status 7, the program waits and retries.
- Feeding is held back while the BIOS buffer (0040:001A) contains 8 or more
  keys: a program that is not reading the keyboard at the moment (DOS is booting,
  VC is exiting) would otherwise lose everything after the 15th. No longer than 2 s —
  for programs that never read the BIOS buffer at all. Programs with their own INT 9
  do not fill the buffer — there is no delay for them.
- SCREEN (09h) returns the mode, size, cursor and characters (with `--attr` —
  character/attribute pairs) directly from B8000 and the BIOS data area — both in
  MCU RAM, so it works while paused too. In graphics modes there is no text.
- The SCREEN response is sent directly from video memory, the CRC is computed on
  the fly — no RAM buffer is needed.

Boot pacing: all POST pauses (memory count, lines, configuration
table) and the "slow floppy" pauses on first boot are multiplied by
`BOOT_PACE_PCT` in `AT/bios_hle.c` (100 — the original pace). Currently 42:
from RESET to the VC panels takes 6.0 s instead of 12.1 s (measured via SCREEN on the board).

Volkov Commander: AUTOEXEC.BAT on DOS.IMG does `C:` and starts `B:\VC`
(VC opens the active left panel on the current drive); the right panel D:\
is saved in B:\VC.INI (Shift+F9). C:\ on the left, D:\ on the right. Copies before
the change: `Old/DOS.IMG.before_vc_panels_20261222.bak`.

Flashing the firmware from the command line via PICkit 5:

    "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\mplab_ipe\ipecmd.exe" -P32MZ2048EFH100 -TPPK5 -F"PC_AT.X\dist\Testing\production\PC_AT.X.production.hex" -M -OL

## 12d. Speed-ups based on measurements on the board (22.12.2026)

Measured with the `PERF` command (UART). Tests on drive C: `BENCHL.COM` — the instruction
mix from `bench/` with code in MCU memory, `BENCHH.COM` — the same loop with code and data
in PSRAM (6000:0000); both run until a key is pressed. `GTEST.COM` — EGA 10h
+ mouse cursor, `CTEST.COM` — CGA 320×200 + mouse cursor.

| What | Before | After |
|---|---|---|
| Screen, lines/s (frames/s in text mode) | 3 440 (~14) | 16 000 (64) |
| BENCHL (code in MCU), instructions/s | 1.77 M | 1.78 M |
| BENCHH (code in PSRAM), instructions/s | 1.06 M | 1.24 M (+17 %) |
| Windows 3.1 idle, instructions/s | 0.69 M | ~0.75 M |
| CGA graphics: screen share / guest | 59 % / 0.45 M | 3 % / 1.09 M |
| Reading a 1.5 MB file (`copy … nul`) | ~3.5 s | ~1.5 s |

- **Rendering** (`PC_AT.c`): each pass of the main loop draws all lines that are
  due (up to 16), not just one — a pass takes 0.3–0.75 ms.
- **Code fetch** (`i286.c`, `code_window`): at the start of an instruction up to 16 bytes
  at CS:IP — a single pointer (MCU memory) or a copy from a PSRAM cache line; the
  instruction bytes are read without address checks or calls to `read8_slow`.
- **PSRAM cache**: before choosing a victim, the lines in the core TLB are marked as
  used (previously hot pages read through the TLB were evicted
  first); on eviction only that line's TLB entry is cleared, not
  all 32.
- `i286.c` without loop unrolling (`#pragma GCC optimize ("no-unroll-loops")`):
  the 25 KB core is larger than the 16 KB instruction cache; a variant calling the
  fetch as a function (24 KB core) turned out slower — the inline one was kept.
- **CGA graphics**: unchanged lines are skipped by a checksum of the
  80 bytes of the line (together with the mode, palette and mouse cursor); the sums
  are kept in the text-mode shadow buffer (not needed in graphics); once a second —
  a full redraw.
- **INT 13h**: if the buffer is in MCU memory — all sectors in a single call directly
  into / out of it (multi-block read/write on the card), without byte-by-byte
  copying. FatFs `FF_USE_FASTSEEK 1`: each image has a cluster table
  (32 entries), seeking within the image does not walk the chain from the start; if
  the image is fragmented into more than 15 pieces — a log message and normal mode.
  Verified: a 1.5 MB copy compared with `fc /b` — no differences.
- **Fixes**: BIOS HLE stubs are intercepted only when CS = F000 (it was
  CS ≥ F000 — with `DOS=HIGH`, DOS code at FFFF:xxxx at offsets 0108–0167 and
  0229/022F was mistaken for a BIOS call); `c->cycles` is no longer written on
  every instruction (it was never read); a mouse handler with segment 0 is now
  called.

### Second round (22.12.2026)

| What | Before | After |
|---|---|---|
| BENCHL (code in MCU), instructions/s | 1.78 M | 1.89 M (+6 %) |
| BENCHH (code in PSRAM), instructions/s | 1.24 M | 1.29 M (+4 %) |
| INT 33h cursor moving in EGA: screen share | 32 full lines per step | ~1 % |
| Reading a 1.5 MB file | 1.50 s (SPI 63 MHz) | 1.78 s (SPI 31 MHz, within the standard) |

- **286 decoder**: the flags of ADD/ADC/SUB/SBB/logic ops are computed by a single
  branch-free expression and written with a single store; the register form of ModRM
  (`mod = 3`) — without function calls (memory — the old functions); Jcc — a table
  bit indexed by CF/ZF/SF/OF/PF instead of a 16-way `switch`. Check:
  `FLAGT.COM` on C: iterates over 65536 operand pairs for ADD/SUB/ADC/SBB/
  AND/OR/XOR/CMP/INC/DEC/NEG (8 and 16 bit) and all 16 Jcc, and prints a
  checksum — identical on the old and new core, `0992561A`.
  A variant without forced inlining of the ALU was slower and was not taken.
- **EGA**: the changed-block map covers the whole 64 KB of a plane (previously 32 KB:
  a write to the invisible half marked visible lines); the mouse cursor
  marks only its own 16×16 pixels (`EGA_MarkPtr`, up to 4 rectangles per
  pass), and the line is redrawn only in those bytes.
- **Line output to the TFT via DMA — tested and reverted.** When dragging a
  window in Windows, the screen takes 20–40 % of the MCU. With DMA (channel 7, buffer
  in the text-mode shadow memory) the cost per line did not change (~25–27 µs:
  the time goes into computing pixels, writes to the EBI bus are buffered), and
  waiting for the transfer to finish halved the number of lines per second. The code was removed.
- **SD card**: after initialisation, CMD6 switches an SDv2 card to High Speed;
  SPI 31.5 MHz (standard allows up to 50), without High Speed — 21 MHz (up to 25). Log:
  `SD: High Speed, SPI 31 MHz`. The former 63 MHz — build with
  `-DSD_SPI_OVERCLOCK`. The cost is file reads about 20 % slower.

### What else could be sped up (not done)

- Computing the pixels of an EGA line (that, not the TFT bus, costs ~25 µs per
  line when redrawing in Windows).
- Core: move rare instructions out of the loop (16 KB instruction cache, core ~35 KB),
  remove `&cy` and the global `seg_override/rep_mode` from every instruction.

## 12e. XC32 bug in IPLnAUTO interrupt handlers (22.12.2026)

Symptom: during the Prince of Persia intro (FM music), a screenshot over the
UART (`shot`) "hung" the board in about two cases out of three — the main loop
stopped responding for tens of seconds, the log was silent, the sound kept playing.

Cause: XC32 4.21 with `-O3`, in short handlers with `IPLnAUTO`
(`PitCh0Handler`, `Interrup_RX_USART_4`, the touch panel `ExtInt2`,
`SpeakerHandler`), saves `v0` at `-4(sp)` — outside its own
frame, and only after the `mtc0 status` that enables nested interrupts.
A nested interrupt with a higher priority (sound DMA IPL4, PS/2 IPL4,
speaker IPL5, touch IPL6) puts its EPC exactly into that word, and the interrupted code
gets an address from flash in `v0`. At that moment the main loop was in the unrolled
`line_is_dirty` loop (EGA), whose exit condition is exact equality `v0 == ra`:
with a corrupted `v0` the loop went around the entire 32-bit range.

How it was found: the DMA interrupt (689 times/s) temporarily checked the main loop
pass counter and, if it had been stuck for 3 s, printed the EPC → `xc32-addr2line`
pointed to `line_is_dirty`; disassembling the handlers showed `sw v0,-4(sp)`.
Before the Sound Blaster, nesting above the PIT happened less often and the bug was hidden.

Fix: these four handlers are declared `IPLnSOFT` (shadow register sets
are not used in the project, so the same registers are saved, and
`v0` is not touched). Check: 4 runs of 13 screenshots each during the intro —
not a single hang (before the fix 2 runs out of 3 hung). To check a
build: `xc32-objdump -d` must not show `sw ...,-N(sp)` in any function.

## 12f. Booting to a bare DOS prompt (22.12.2026)

While DOS is booting, the POST screen is kept and BIOS text output is discarded
(`at_post_boot`). The screen was cleared only when DOS started a program
(`AT_BiosOnExec`) or called INT 16h AH=00h. But MS-DOS 3.30 at the
prompt polls the keyboard via AH=01h and calls AH=00h only after a key
is pressed — so an `AUTOEXEC.BAT` without a program at the end (`C:`) left the
POST table on screen until the first key press, and the `C:\>` prompt was lost.
Found while checking `tools/disk/mk_dos_floppy.py` for publication.

Fix (`bios_hle.c`): 500 consecutive INT 16h AH=01h/11h polls with
an empty buffer and no INT 13h calls in between mean DOS is sitting at the
prompt: `post_boot_end()` and replay of the last discarded line
(`post_last_line`, the prompt line itself). Verified on the board: a floppy
with an `AUTOEXEC.BAT` ending in `C:` — `C:\>` on a clean screen 7 s
after reset; a floppy with `B:\VC` — Volkov Commander, as before (6 s).

## 12g. Jump to FFFF:0000 — full reset, as in the IBM BIOS (22.12.2026)

The **Reboot** button at the end of Windows 3.1 setup left a black screen:
the log showed only `Boot -> 0000:7C00`, without the EMS line — DOS hung at the
very start of booting. The program reboots the PC by jumping to the reset
vector `FFFF:0000`. In the emulator that location held `JMP F000:0200`, i.e. a bare
INT 19h: the vectors hooked by HIMEM, EMS.SYS and DOS stayed
as they were, and the new DOS hung on them. In the IBM BIOS, `FFFF:0000` starts
the POST, which reinitialises everything.

Fix: the reset vector leads to `F000:0205` (`BIOS_RESETVEC_IP`,
`AT/pc_at.h`); fetching an instruction from there in `i286.c` calls
`AT_Shutdown()` — the same path as the 8042 reset pulse (FEh): first
CMOS 0Fh (05h/09h/0Ah — return from protected mode), otherwise
`AT_WarmBoot()`. The log line is now
`CPU reset (8042 FEh, port 92h, FFFF:0000 or triple fault): reboot`.
Verified on the board: Reboot in Windows 3.1 SETUP — `C:\>` after a few
seconds; `G=FFFF:0` in DEBUG; Windows `/S` starts and exits as before.
Found while checking the Windows installation instructions for publication.

## 12h. Sound Blaster rate conversion with linear interpolation (23.12.2026)

The oscilloscope trace of the 1 kHz sine from `SNDTEST` (22,222 Hz, TC 211)
showed kinks. The buffer in guest memory was correct byte for byte (dumped
to a file and compared with the computed one), and a debug counter of jumps
at the mixer output (`SB CAP 30`) found about 94 jumps per second at
intervals that were multiples of ~128.5 samples. The cause was the rate
conversion: `mix_block` took the nearest input sample, so at 22,222 → 22,050
Hz every ~128th sample was dropped (172 times a second), and at 11,111 Hz
samples were repeated unevenly.

Now each output sample is a linear interpolation between the last two input
samples by the fractional part of the phase accumulator (`lvl_prev`, `lvl`).
After the change `SB CAP 22` on the same sine gives 0 jumps in 10 s and 0
late DMA interrupts. SBTEST (11,111 Hz), FM and the PC speaker work as
before. The cost is one multiplication per sample.

The kinks on the oscilloscope did not go away after this — they came from
another bug, section 12i. The jump counter sits before the `dmabuf` buffer
and could not see it.

The jump counter is kept: `SB CAP n` shows what was found and starts
counting jumps larger than `n`; `SB CAP` only shows. Almost no free RAM is
left: a 4 KB sample capture buffer no longer fits next to the stack.

## 12i. The DMA "half buffer" flag comes twice — blocks were overwritten (23.12.2026)

After section 12h the 1 kHz sine on pin RD12 (through an RC of 1 kΩ / 10 nF)
still "reversed its phase" from time to time. The digital stream up to
`dmabuf` was clean (0 jumps in 10 s) and the DMA interrupt was never late.
The clue was the count: the mixer produced ~33,000 samples/s instead of
22,050, and the Sound Blaster used up bytes just as fast. Counting the
flags of PIC32 DMA channel 0 separately gave 9324 `CHSHIF` ("source passed
half") for 4662 `CHSDIF` ("source done"): the half flag comes twice per
pass of the 64-byte buffer. On every extra flag `SbDmaHandler` filled the
first half again, and a block that had not been played yet was overwritten
by the next one — a jump of 32 samples, which for 1 kHz at 22,050 Hz is
almost exactly half a period.

Fix: the half to fill is chosen by where the DMA is (`DCH0SPTR`): the half
the DMA is not reading now is filled, and only if it has not been filled
yet (`mixed_half`); a repeated interrupt for the same half is ignored
(`dup_n`). After the change the board gives 22,057 samples/s, 0 jumps,
interrupt latency 0–1 sample, and the sine on the oscilloscope is clean.
SBTEST, FM and the PC speaker work. `SB CAP` now also shows these counters:
interrupts by flag, ignored repeats and the largest latency.

The double flag was not constant: in one measurement on the same firmware
the mixer gave a normal ~22,200 samples/s, and a minute later 33,000. While
it was doubled, a third of the blocks of any digital sound was lost; this
may also explain part of the earlier TADA dropouts and clicks in games —
not verified.

## 13. Open issues

- Windows 2.03: the mouse cursor is visible but does not move.
- PS/2 mouse live (moving it by hand, the touchscreen after the changes) — to be
  checked by the user; everything has been verified via the UART MOUSE command.
- The 8087 coprocessor is not emulated.
- No VGA (mode 13h); possible with the frame buffer in EGA memory.
- Mouse speed in P-CAD.
