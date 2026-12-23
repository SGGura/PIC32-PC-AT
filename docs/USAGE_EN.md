English · [Русская версия](USAGE.md) · [Українська](USAGE_UK.md)

# Using the emulator

How to use the board once the firmware is flashed and the disk images are on
the SD card: what happens at power-up, how to restart the PC, which
keyboards and mice work and how, and what the display and the UART log show.

Contents:

1. [Power-up](#power-up)
2. [POST screen](#post-screen)
3. [Restarting](#restarting)
4. [Overclocking to 300 MHz](#overclocking-to-300-mhz)
5. [Keyboards](#keyboards)
6. [Mouse and touch screen](#mouse-and-touch-screen)
7. [Display](#display)
8. [Memory](#memory)
9. [SD card during operation](#sd-card-during-operation)
10. [UART log](#uart-log)
11. [Example session](#example-session)

---

## Power-up

After power is applied (or after a reset), in order:

| Step | What happens | Where to see it |
|---|---|---|
| 1 | initialisation of the microcontroller, display, keyboard, timers, touch panel | UART log |
| 2 | PSRAM check: ID read, write/read test, SPI clock | UART log |
| 3 | SD card mount, 286 CPU and EGA self-tests, disk images opened | UART log |
| 4 | POST screen: memory test, XMS, EMS, video, configuration table | TFT |
| 5 | after ~4 s — `Booting from diskette A: ...`, boot sector read | TFT, UART log (`Boot -> 0000:7C00`) |
| 6 | DOS loads, `CONFIG.SYS`, `AUTOEXEC.BAT`; the POST table stays on screen | TFT |
| 7 | after ~6–7 s — DOS starts the first program or shows the prompt, the screen is cleared | TFT |

With the configuration from [DISKS_EN.md](DISKS_EN.md), it takes about 6 seconds
from reset to the Volkov Commander panels and about 7 to the `C:\>` prompt.

POST and floppy timing is controlled by `BOOT_PACE_PCT` in
`Source/AT/bios_hle.c` (currently 42 %, i.e. 2.4 times faster than a
real AT): this way you have time to read the POST table, but booting does
not drag on.

**Why the POST table stays on screen during boot.** On a
real PC, messages from DOS and drivers scroll the screen and the
configuration table disappears within a fraction of a second. Here, text output
from DOS during boot is not shown, and the screen is cleared when:

- DOS starts the first program (other than `COMMAND.COM`) — for example,
  `B:\VC` from `AUTOEXEC.BAT`;
- or a program waits for a key press (the `Abort, Retry, Fail?` question,
  `Strike a key when ready`);
- or DOS has reached the command prompt. The last line
  DOS printed (the `C:\>` prompt itself) is printed again on the
  cleared screen.

If boot "hangs" on the POST table for more than 20 seconds, DOS has most likely
asked a question — press any key.

---

## POST screen

![POST](img/01_post.png)

| Line | Meaning |
|---|---|
| `Version 0.04 HLE ROM, Soft BIOS` | firmware version. The BIOS is emulated in C, there is no real ROM |
| `PIC32MZ2048EFH 252 MHz + 8 MB PSRAM` | core clock (300 MHz when overclocked) and the PSRAM detected |
| `CPU: 80286, real + protected mode` | emulated CPU |
| `Memory Test : 640K OK` | conventional memory; counted in 16 KB blocks, like on a real AT |
| `Extended Memory : 4096K XMS (INT 15h, HIMEM)` | extended memory in PSRAM. `None` — PSRAM failed the test |
| `Expanded Memory : 3072K PSRAM (LIM EMS 4.0)` | EMS memory, enabled by the `EMS.SYS` driver |
| `Video Adapter : EGA 256K, Enhanced Color` | video adapter; programs are told it has 256 KB |
| `Diskette Drive A/B` | floppy type and image file name, `None` — no image |
| `Hard Disk 0 (C:)`, `Hard Disk 1 (D:)` | hard disk size and geometry |
| `Display Type`, `Serial Port`, … | fixed: EGA/CGA, mouse on COM1 (3F8h), PS/2 and Micro-80 keyboards, touch panel |
| `Sound : PC Speaker` | this line is out of date: Sound Blaster and OPL2 are present, see [SOUND_EN.md](SOUND_EN.md) |
| `CC+UC+RUS or Ctrl+Alt+Del: restart` | hint: restart from the built-in or the PS/2 keyboard |
| bottom line `SD: …` | image files found on the card |

If the PSRAM did not respond, the XMS and EMS lines are red (`None`), and
conventional memory is 256 KB.

---

## Restarting

| What | How | What is preserved |
|---|---|---|
| PC warm reboot | Ctrl+Alt+Del on the PS/2 keyboard; СС+УС+РУС on the built-in one; `pcat_link.py warm` or `WARM` over UART | no memory test, boots from A: straight away |
| PC cold start | `pcat_link.py reset` or `RESET` over UART | POST again with memory test; PC memory contents are erased |
| Microcontroller reset | the board's reset button, `pcat_link.py reboot` or `REBOOT` over UART, re-flashing | everything from scratch, including the PSRAM and SD checks |
| Software reset from DOS | a program writes FEh to port 64h (8042 controller) or bit 0 of port 92h | as on a real AT; this is how Windows and many utilities reboot the PC |
| 286 exit from protected mode | CPU reset with a code in CMOS 0Fh | memory is preserved, the BIOS passes control back to the program — this is how Windows 3.x works in standard mode |

If the board has stopped responding, including over UART — reset it with the button or
re-flash it with the same file (the programmer resets the microcontroller).

---

## Overclocking to 300 MHz

If you hold the **СС** (shift) key on the built-in keyboard while powering on the board,
the core starts at 300 MHz instead of 252. This is above the rated clock of the
PIC32MZ (252 MHz), so:

- whether it works depends on the individual chip and the temperature;
- emulation gets up to 19 % faster (that is how much the core clock went up; no separate
  speed measurements at 300 MHz were made for this version);
- the UART log and the POST screen show 300 MHz.

The multiplier is set by `TURBO_MULT` in `Source/Board.c`.

---

## Keyboards

Input can come from three sources at the same time. All of them go into one
queue of XT scan codes (set 1), and from there on it works as on a real AT: port 60h,
interrupt IRQ 1, the INT 09h handler, the 16-key BIOS buffer.

### PS/2 keyboard

- An ordinary AT/PS/2 keyboard (scan code set 2; the emulator translates it to
  set 1).
- It can be hot-plugged. 1.5 s after power-up the
  emulator queries the device (Identify command) and writes
  `PS/2: keyboard` or `PS/2: mouse` to the log.
- There is only one PS/2 port: a mouse can be connected instead of the keyboard (see below).
- Key repeat (typematic) is done by the keyboard itself.

Special combinations:

| Combination | What it does |
|---|---|
| Ctrl+Alt+Del | PC warm reboot |
| Ctrl+Break | program break (INT 1Bh), as on a PC |
| Ctrl+C | program break in DOS |
| **Ctrl+Alt+M** | toggle the touch screen mode "touchpad" / "pen". Intercepted by the emulator, not passed to the program; works in Windows too |

### Built-in Micro-80 keyboard

An 8×7 key matrix keyboard plus separate РУС, УС and СС keys.
It was made for the first firmware of this board — an emulator of the
Micro-80 computer, so its legends and key set come from the Micro-80, not from
the PC ([project history](../README.md#project-history)).
Letters, digits and symbols are typed as labelled on the keys. PC keys
that it lacks are reached via РУС (Rus/Lat):

| PC key | How to press |
|---|---|
| Shift | СС (shift) |
| Ctrl | УС (control) |
| Alt | РУС + УС (hold РУС, press УС; after that РУС can be released) |
| Enter | ВК (carriage return) |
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
| Reboot (Ctrl+Alt+Del) | СС + УС + РУС |
| Touch screen mode (Ctrl+Alt+M) | from the PS/2 keyboard only |

- **Shifted characters (with СС)** follow the Micro-80 rule: 1→!, 2→", 7→', :→*, ;→+, ,→<,
  -→=, .→>, /→?, @→\`, [→{, \→|, ]→}, ^→~. If on a PC that character
  is typed with a different Shift state, the emulator itself presses or releases
  Shift around the key — the program receives exactly the character on the label.
- **LEDs:** УС and СС are lit while Ctrl or Shift is held on any of the
  keyboards; РУС — while РУС is held.
- There is no "ЗБ" (backspace) key on this keyboard: Backspace is РУС+←.
- The АР2 key is not scanned.
- Matrix scanning — one column every 2 ms, a full pass takes 16 ms, a key
  is registered after two identical passes (debouncing).

Examples:

| What you need | What to press |
|---|---|
| exit a program with F10 | РУС + 0 |
| Alt+X (exits many programs) | hold РУС, press УС, release РУС, press X |
| `DIR *.*` | D I R space СС+: . СС+: (the asterisk is СС+:) |
| Ctrl+C | УС + C |

### Keyboard from a computer over UART

```powershell
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 type "dir c:\ /w\n"
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 key F10 ENTER
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 key ALT+F CTRL+ALT+DEL
```

This is enough to use the emulator with no keyboard at all.
Details — [HOSTLINK_EN.md](HOSTLINK_EN.md#keyboard).

---

## Mouse and touch screen

### How programs see the mouse

The emulator provides the mouse in two ways at once:

1. **INT 33h** — the mouse driver is built into the emulator's BIOS and is compatible with
   Microsoft `MOUSE.COM`. There is no need to load a separate driver in DOS (and you
   shouldn't: it would replace the built-in one, and the touch screen would stop working in
   DOS programs). Functions: 00h–0Ch (reset, show/hide cursor,
   position, buttons, range, graphics and text cursor shape,
   mickeys, event handler), 0Fh, 10h, 13h, 14h, 15h, 1Ah–1Fh, 20h, 21h,
   24h, 26h, 2Ah.
2. **Microsoft Serial Mouse on COM1** (port 3F8h, IRQ 4) — for Windows and
   programs with their own driver. Both the 8250 chip and the mouse itself are emulated:
   `M` reply on reset, three-byte packets.

There is always one cursor on screen: the INT 33h cursor is hidden while the mouse is owned by
another driver — Windows in protected mode or a program that has enabled
COM1 interrupts. In graphics modes the INT 33h cursor is drawn over the
picture on the TFT only and does not go into video memory, so programs cannot
corrupt it.

### Motion sources

**PS/2 mouse** — into the same connector as the keyboard (there is one port).

- Detected automatically, the log shows `PS/2: mouse (ID 00)`.
- 100 reports per second.
- The INT 33h cursor has acceleration like the Microsoft driver: below the threshold
  motion is 1:1, above the threshold — 1.5 times faster, above two thresholds —
  2 times. The threshold is set by the program (function 13h), sensitivity by
  function 1Ah (50 = 1:1).
- On COM1 (Windows) motion is sent without acceleration: Windows applies its own,
  its speed is set in Control Panel → Mouse.

**Touch screen** (FT6336U):

| Gesture | Result |
|---|---|
| Short tap without movement (under 0.45 s) | left click |
| Finger held still for 0.4 s, then moved | left button held — dragging, selection |
| Two-finger tap | right button |
| Finger movement | cursor movement |

Two modes (toggled with Ctrl+Alt+M on the PS/2 keyboard):

- **"touchpad"** — the cursor moves relatively, as on a laptop touchpad:
  you can point precisely at a small element;
- **"pen"** — the cursor jumps to the finger: fast, but precision is limited by
  finger size and the 640→480 screen scaling.

**UART:**

```powershell
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 mouse 100 -50
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 click
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 click --count 2
```

### Mouse in programs

| Program | How it works |
|---|---|
| Volkov Commander, Norton Commander, DOS editors | INT 33h, text cursor |
| P-CAD 4.x | INT 33h (IMCROSFT driver), P-CAD draws the cursor itself |
| Windows 3.0/3.1 | "Microsoft, or IBM PS/2" driver via COM1; PS/2 mouse and touch screen |
| Games with mouse support | INT 33h |

---

## Display

TFT, 480×320 pixels. PC modes are scaled onto it:

| PC mode | Resolution | How it is shown on the TFT |
|---|---|---|
| Text 80×25 | 640×200 | 480×250: width 640→480 with averaging, 8×8 character in a 10-line cell; vertical box-drawing lines are extended over the added lines so frames are not broken. Fonts loaded by a program are taken from EGA plane 2 |
| Text 40×25 | 320×200 | width 320→480 |
| CGA 320×200, 4 colours | 320×200 | 480×300 |
| CGA 640×200, 2 colours | 640×200 | 480×300, 4→3 averaging |
| EGA 0Dh: 320×200, 16 colours | 320×200 | 480×300 |
| EGA 0Eh: 640×200, 16 colours | 640×200 | 480×300, 4→3 averaging |
| EGA 10h: 640×350, 16 colours | 640×350 | 480×320, full screen |

- **4→3 averaging.** Every 4 horizontal pixels are merged into 3. Thin
  one-pixel vertical lines do not disappear, but become paler.
- **Frame rate.** Only changed lines are redrawn, on
  average about 50 frames per second in EGA and 64 in CGA and text. If a
  program draws faster, intermediate frames are skipped.
- **Colours** — 16 EGA colours out of 64 possible, the palette changes as on a
  real EGA (palette cycling works, see EGADEMO).
- **Fonts.** 8×8 and 8×14 fonts are built in (code page 437).
  Programs can load their own fonts in EGA text mode (functions
  INT 10h AX=11xxh and writes to plane 2) — this is how Norton
  SysInfo and other utilities draw their windows.

A screenshot at the mode's full resolution (rather than scaled down to 480×320) is taken with
`pcat_link.py shot`, see [HOSTLINK_EN.md](HOSTLINK_EN.md#screen).

---

## Memory

| Memory | Size | Physical location | Used for |
|---|---|---|---|
| Conventional | 640 KB | 256 KB in the MCU internal RAM, 384 KB in PSRAM | DOS and programs |
| EGA video memory | 128 KB (programs are told 256 KB) | half in MCU RAM, half in PSRAM | 4 planes of 32 KB |
| CGA video memory | 16 KB | MCU RAM | text modes and CGA |
| Extended (XMS) | 4 MB, addresses 1–5 MB | PSRAM | Windows 3.1, `HIMEM.SYS`, RAM disks |
| Expanded (EMS 4.0) | 3 MB, window D000h–DFFFh (64 KB) | PSRAM | programs with EMS support; requires `EMS.SYS` |

Speed depends on where the code is located: the first 256 KB are the fastest.
More — [COMPATIBILITY_EN.md](COMPATIBILITY_EN.md#speed).

---

## SD card during operation

- While emulation is running, only DOS works with the card, through the disk images.
  The firmware keeps no write cache of its own: what DOS has written goes to the
  image file (DOS itself may cache, e.g. `SMARTDRV`).
- The card can be removed: the emulator closes the images, and DOS gets a
  "drive not ready" error. After inserting the card, restart the board with the reset button
  or the `REBOOT` command.
- To work with the files on the card from a computer without removing it, see
  [HOSTLINK_EN.md](HOSTLINK_EN.md#files-on-the-sd-card). Emulation is paused
  for that time.

---

## UART log

UART4: 921600 baud, 8 bits, no parity, 1 stop bit. Connect any
terminal (PuTTY, Tera Term, `screen`, `minicom`) or run
`pcat_link.py -v`.

Startup log from a working board (22.12.2026):

```
 Init UART 921600b/s ........OK

=== PC AT (80286) emulator ===
SYSCLK 252 MHz
Init EBI ........OK
Init TFT KD035HVFBA062 (480x320) ........OK
Init keyboard & PS/2 ........OK
Init timer ........OK
Init I2C touch .. ........OK
Touch .. ........OK
APS6404L ID 0D 5D 52 F9 id=OK rw=OK -> 640K window
PSRAM SPI 63.0 MHz, burst 32 B
PSRAM OK - conventional RAM = 640 KB
PC AT RAM:640 KB total (256 KB MCU + 384 KB PSRAM), CGA internal

Mount SD
286 self-test...
286 self-test: PASS
EGA self-test: PASS
SD: default speed, SPI 21 MHz
SD: High Speed, SPI 31 MHz
Disk0 0:/DOS.IMG: 2880 sectors CHS=80/2/18
Disk1 0:/B.IMG: 2880 sectors CHS=80/2/18
HDD0 0:/HDD.IMG: 83640 sectors CHS=820/6/17
HDD1 0:/HDD2.IMG: 65520 sectors CHS=65/16/63
POST OK - 640 KB
Boot -> 0000:7C00 (floppies=2 HDD=2)
EMS 4.0: 3072 KB in PSRAM, page frame D000
PS/2: Identify (ACK 1), reply: FA 00
PS/2: mouse (ID 00)
```

What the lines mean:

| Line | Meaning |
|---|---|
| `APS6404L ID 0D 5D …` | PSRAM ID read; `rw=OK` — the write/read test passed |
| `PSRAM SPI 63.0 MHz` | SPI clock at which the PSRAM runs |
| `286 self-test: PASS`, `EGA self-test: PASS` | built-in self-tests of the interpreter and the video adapter |
| `SD: High Speed, SPI 31 MHz` | the card has switched to high-speed mode |
| `Disk0 0:/DOS.IMG: 2880 sectors CHS=80/2/18` | image opened, its size and geometry |
| `Boot -> 0000:7C00` | the floppy boot sector has been read and started |
| `EMS 4.0: 3072 KB …` | `EMS.SYS` has enabled EMS |
| `PS/2: mouse (ID 00)` | a mouse is connected to the PS/2 port |

What else may appear:

| Message | Meaning |
|---|---|
| `image in N fragments, no fast seek` | the image is heavily fragmented on the card and works slower (see [DISKS_EN.md](DISKS_EN.md#sd-card)) |
| disk read or write errors with a sector number | card failure or access beyond the end of the image |
| `INT 24h` | DOS critical error (drive not ready, write protection) |
| unknown opcode or interrupt | the program executed an instruction the 286 does not have (e.g. 386 instructions) or called a BIOS function that is not emulated. The first occurrences are logged |
| `General Exception` | microcontroller exception — a firmware bug; send the line with the address to the developer |
| stack warning | the firmware stack is almost full |

Text commands can be typed into the same UART (`HELP`, `STATUS`, `PERF`
and others), see [HOSTLINK_EN.md](HOSTLINK_EN.md#text-commands-in-a-terminal).

---

## Example session

The board is powered on with the configuration from [DISKS_EN.md](DISKS_EN.md), a PS/2 keyboard
is connected:

1. After 6 seconds — Volkov Commander, C: on the left, D: on the right.

   ![Volkov Commander](img/02_vc.png)

2. Using the arrows or a tap, select the `NORTONSI` directory, Enter, then
   `SI.EXE` — the Norton SI report:

   ![Norton SI](img/21_si45.png)

3. Esc — back to Volkov Commander. F10 (on the built-in keyboard — РУС+0) — exit to
   DOS.
4. `C:\WIN3` — Windows 3.1. Menus and games with the mouse or a finger.
5. Exit Windows — File → Exit Windows, back to DOS.
6. Ctrl+Alt+Del — warm reboot.
