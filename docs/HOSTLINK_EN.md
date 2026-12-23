English · [Русская версия](HOSTLINK.md) · [Українська](HOSTLINK_UK.md)

# UART control and the pcat_link.py utility

The board's UART4 (921600 8N1) carries the firmware log and the emulator
control channel. From a computer you can:

- pause, resume and restart emulation;
- type text and press keys, move the mouse and click;
- read the text screen and capture any screen to PNG;
- work with files on the SD card and inside disk images without removing the card;
- write scripts: "reboot, wait for the prompt, start a
  program, take a screenshot".

Contents:

1. [Connection](#connection)
2. [Installing the utility](#installing-the-utility)
3. [Status and control](#status-and-control)
4. [Keyboard](#keyboard)
5. [Screen](#screen)
6. [Mouse](#mouse)
7. [Files on the SD card](#files-on-the-sd-card)
8. [Files inside disk images](#files-inside-disk-images)
9. [Scripts](#scripts)
10. [Text commands in a terminal](#text-commands-in-a-terminal)
11. [Errors and what to do about them](#errors-and-what-to-do-about-them)
12. [Protocol](#protocol)

---

## Connection

| Board | USB-UART adapter (3.3 V) |
|---|---|
| RD4 (U4TX) | RX |
| RD5 (U4RX) | TX |
| GND | GND |

- 921600 baud, 8 bits, no parity, 1 stop bit, no flow
  control.
- Port name: on Windows — Device Manager → "Ports (COM & LPT)"
  (`COM5` in the examples below — replace it with yours), on Linux — `/dev/ttyUSB0`
  or `/dev/ttyACM0`, on macOS — `/dev/cu.usbserial-…`.
- The port can be opened by only one program. If a terminal has it open,
  `pcat_link.py` will not connect — close the terminal or run the utility
  with `-v` to see the log in it instead.

## Installing the utility

[firmware/PC_AT.X/Tools/pcat_link.py](../firmware/PC_AT.X/Tools/pcat_link.py)
— a single file, Python 3.8 or newer.

| System | What to install |
|---|---|
| Windows | nothing: the COM port is opened via `kernel32` |
| Linux, macOS | `pip install pyserial` |
| For the `img` commands (files inside images) | `pip install pyfatfs` |

Screenshots are saved as PNG without third-party modules.

Common options:

| Option | What |
|---|---|
| `-p COM5` | port. Can be set once with the `PCAT_PORT` environment variable |
| `-b 921600` | baud rate, no need to change it |
| `-v` | print the board log (it comes over the same line) to stderr |

```powershell
$env:PCAT_PORT = "COM5"
python firmware\PC_AT.X\Tools\pcat_link.py info
```

From here on, the examples write `pcat` instead of `python firmware\PC_AT.X\Tools\pcat_link.py -p COM5`
for brevity.

---

## Status and control

```
pcat info                 firmware version, whether emulation is running, whether an SD card is present
pcat stop                 pause emulation (the picture freezes)
pcat run                  resume
pcat reset                PC cold start with POST
pcat warm                 Ctrl+Alt+Del
pcat reboot               microcontroller reset
pcat say STATUS           any firmware text command, the reply is printed
pcat say PERF             emulation speed over the last second
```

`info` reply:

```
proto         1
running       True
sd            True
disks_closed  False
rx_lost       0
max_data      4096
version       PC_AT 0.04
```

| Field | Meaning |
|---|---|
| `running` | emulation is running (`False` — paused by the `stop` command or by card access) |
| `sd` | the card is inserted and mounted |
| `disks_closed` | images are closed (after card access, until `run`) |
| `rx_lost` | how many UART bytes were lost (should be 0) |
| `max_data` | largest data block in a frame |

`PERF` reply in Prince of Persia:

```
guest 1609216 instr/s (3143 slices), CPU: emulation 94%, screen 5%, devices 0%, other 0%
```

1.6 million 286 instructions per second; 94 % of the microcontroller time is
instruction interpretation, 5 % is screen output. More on speed — in
[COMPATIBILITY_EN.md](COMPATIBILITY_EN.md#speed).

`stop` and `run` are handy to "freeze" a game or examine the screen:
the PC state (memory, registers, devices) is preserved.

---

## Keyboard

```
pcat type "dir c:\ /w\n"          type text
pcat key F10 ENTER                press keys one after another
pcat key CTRL+C ALT+X CTRL+ALT+DEL
pcat wait "bytes free" --timeout 30
```

**`type`** types text in the US layout, ASCII characters only. Special
sequences:

| In the string | Key |
|---|---|
| `\n` | Enter |
| `\t` | Tab |
| `\e` | Esc |
| `\b` | Backspace |

In PowerShell put the string in double quotes and write the DOS backslash
once: `"cd \windows\n"`. In bash — use single quotes.

**`key`** presses keys by name:

| Group | Names |
|---|---|
| Control | `ENTER ESC BS TAB SPACE` |
| Function | `F1` … `F12` |
| Cursor | `UP DOWN LEFT RIGHT HOME END PGUP PGDN INS DEL` |
| Modifiers | `CTRL ALT SHIFT` |
| Letters and digits | `A` … `Z`, `0` … `9` |
| Combinations | joined with `+`: `CTRL+C`, `ALT+F`, `SHIFT+TAB`, `CTRL+ALT+DEL` |

How keys are delivered: the utility converts them into XT scan codes and sends them to the
board. There they are put into a 512-byte queue and fed to the emulated
keyboard one at a time every 8 ms — about 60 keys per second. If the BIOS
buffer is full (the program is not reading the keyboard right now), feeding
is suspended, but for no more than 2 s.

**`wait`** waits until the text appears anywhere on the text screen and
exits with code 0. On timeout (30 s by default) — code 1. In
graphics modes there is no text on the screen, and `wait` will only reach the
timeout.

---

## Screen

```
pcat screen               text screen
pcat screen --attr        the same with colours
pcat shot screen.png      screenshot to PNG
```

**`screen`** prints the text screen (modes 0–3) and a status line:

```
C:\>ver

MS-DOS Version 3.30

C:\>
[mode 3, 80x25, cursor 4,4]
```

With `--attr`, each line is followed by a line of character colours — one
hex digit per character (0 — black, 7 — grey, F — white,
the full list is the EGA palette). Colour 7 at the end of a line is not printed.

**`shot`** works in any mode:

| Mode | Result |
|---|---|
| text 80×25 | 640×350, characters in the firmware's EGA 8×14 font, cursor as an underline |
| text 40×25 | 640×350, characters doubled in width |
| EGA 320×200, 640×200, 640×350 | at the mode's resolution, 16 colours with the current palette; the video page currently displayed is read |
| CGA 320×200×4, 640×200×2 | at the mode's resolution |

The screenshot shows video memory, not the TFT, so it has the full
resolution of the mode without scaling down to 480 pixels. The INT 33h mouse cursor is drawn
on the TFT only and does not appear in the screenshot; the Windows cursor does (Windows
draws it in video memory). A text screenshot takes 0.3 s; for EGA
640×350, 112 KB of video memory is transferred — a couple of seconds.

If a program has turned blinking off (INT 10h AX=1003h, as Norton
Utilities 6 and many shells do), the top bit of the attribute means a
bright background. The firmware reports this in bit 7 of the mode byte of
the SCREEN reply, and `shot` draws the background the same way as the
board's screen.

All screenshots in the documentation were taken with this command
([SCREENSHOTS_EN.md](SCREENSHOTS_EN.md)).

---

## Mouse

```
pcat mouse 40 -20         move the cursor
pcat mouse 0 0 L          press and hold the left button
pcat mouse 30 0 L         move with the left button held (drag)
pcat mouse 0 0            release the buttons
pcat click                left click
pcat click R              right click
pcat click --count 2      double click
pcat say MOUSE            mouse driver and COM1 state
```

- The offset is in PS/2 mouse counts, `+x` — right, `+y` — down. Motion takes
  the same path as from a real PS/2 mouse: into INT 33h (with acceleration) and into
  COM1.
- After `mouse` the buttons stay in the given state: `L`, `R`, `LR` or
  nothing (released).

`say MOUSE` reply:

```
MOUSE x=320 y=100 buttons=0 show=0 text-pointer
COM1 q=0/0 dx=0 dy=0 ... ier=00 mcr=00 ...
```

`x`, `y` — INT 33h cursor position, `show=0` — the cursor is shown; the second
line is the state of the emulated COM1 (Windows enables its interrupts,
`ier=01`, `mcr=0B`).

---

## Files on the SD card

Emulation is paused automatically while the card is being accessed. After a read it
resumes; after a write it stays paused: `pcat run`
restarts the PC if an image opened by the emulator was changed.

```
pcat ls /                         list files
pcat ls /PCXT
pcat get /HDD.IMG                 download the whole file (to the current directory)
pcat get /HDD.IMG backup.img      download under a different name
pcat put file.zip /SOFT/          write a file into a directory
pcat put DOS.IMG /DOS.IMG         replace a file
pcat sync HDD.IMG /HDD.IMG        transfer only the changed 4 KB blocks
pcat rm /x.txt                    delete
pcat mkdir /DIR                   create a directory
```

`ls` example:

```
System Volume Information    <DIR>
DOS.IMG                           1474560
HDD.IMG                          42823680
HDD2.IMG                         33546240
B.IMG                             1474560
```

**Part of a file** — the `--offset` and `--length` options. Numbers are decimal,
`0x…`, with the suffixes `K`, `M` or `s` (512-byte sector):

```
pcat get /HDD.IMG mbr.bin --offset 0 --length 512        master boot record
pcat get /HDD.IMG --offset 17s --length 1s --hex         C: boot sector in hex
pcat put mbr.bin /HDD.IMG --offset 0                     overwrite in place, leave the rest untouched
```

**`sync`** first asks the board to compute CRC32 checksums of all
4 KB blocks of the file on the card, compares them with the local file and
transfers only the blocks that differ. After the transfer it compares the checksums again.
Handy when an image is edited on the computer and then put back on the card.

**Speed.** Read about 80 KB/s, write about 70 KB/s: 4 KB blocks, each
acknowledged. A 1.44 MB floppy downloads in 18 s, a 40 MB image in
about 9 minutes.

---

## Files inside disk images

FAT12, FAT16 and FAT32. Only the needed sectors are read from the card, the image
is not copied as a whole. Requires `pip install pyfatfs`.

```
pcat img ls  /HDD.IMG                          root of C:
pcat img ls  /HDD.IMG /DOS                     directory C:\DOS
pcat img get /HDD.IMG /DOS/COMMAND.COM         a file
pcat img get /HDD.IMG /UTILS utils_copy        a whole directory
pcat img put /HDD.IMG prog.exe /UTILS/         a file into a directory
pcat img put /HDD.IMG C:\work\MYPROG /         a whole directory (becomes C:\MYPROG)
pcat img ls  /DOS.IMG                          floppy A:
pcat img ls  /HDD.IMG / --part 2               second partition
```

- Paths inside the image are written with `/`.
- For a hard disk the first FAT partition is used (`--part N` — another one), for a
  floppy — the whole image.
- Names are written in DOS 8.3 format, in upper case; an existing
  file is replaced. A name that does not fit 8.3 is an error.
- Changes are accumulated in the computer's memory and written to the card in one batch at the
  end. If an error occurs midway, nothing is written to the card.
- After writing — `pcat run`: the PC restarts and sees the new files.

In Git Bash, bash turns paths like `/HDD.IMG` into Windows paths
(`C:/Program Files/Git/HDD.IMG`), and the board replies `INVALID_DRIVE`.
Run `export MSYS_NO_PATHCONV=1` before the commands. In PowerShell and cmd
this is not needed.

---

## Scripts

Commands return code 0 on success, so they are easy to chain into
scripts. A PowerShell example: reboot the PC, wait for Volkov
Commander, exit to DOS, start Norton SI and save a screenshot:

```powershell
$env:PCAT_PORT = "COM5"
$pcat = "firmware\PC_AT.X\Tools\pcat_link.py"
python $pcat reset
python $pcat wait "1Help" --timeout 60
python $pcat key F10 ENTER
python $pcat wait "C:\>" --timeout 10
python $pcat type "cd \nortonsi\nsi\n"
Start-Sleep 15
python $pcat shot si.png
```

Example: put a new version of your program on C: and run it:

```powershell
python $pcat img put /HDD.IMG build\MYPROG.EXE /
python $pcat run
python $pcat wait "1Help" --timeout 60
python $pcat key F10 ENTER
python $pcat type "c:\myprog\n"
```

To wait "until the program has drawn its picture" in graphics modes,
use a pause (`Start-Sleep`); `wait` only sees text.

---

## Text commands in a terminal

In any terminal at 921600 baud you can type a command and press Enter
(`pcat say COMMAND` does the same):

| Command | What it does |
|---|---|
| `HELP` | list of commands |
| `STATUS` | emulator and SD card state, lost UART bytes |
| `STOP`, `RUN` | pause and resume emulation |
| `RESET` | PC cold start with POST |
| `WARM` | Ctrl+Alt+Del |
| `REBOOT` | microcontroller reset |
| `PERF` | speed over the last second: instructions/s, share of time spent on emulation, screen and devices, PSRAM cache performance |
| `DIR [path]` | list of files on the card (only while emulation is paused) |
| `TYPE text` | type text on the PC keyboard |
| `KEY ENTER F10 …` | press keys |
| `SCREEN` | PC text screen |
| `MOUSE` | mouse state (without arguments); `MOUSE dx dy [buttons]` — movement |
| `SB` | Sound Blaster and FM state ([SOUND_EN.md](SOUND_EN.md#testing)) |
| `SB FMT` | self-test and speed measurement of FM synthesis |
| `SB CAP n` / `SB CAP` | count jumps between neighbouring output samples larger than `n` and show the first 8 (where, from which level to which) / only show; also output DMA interrupts by flag, ignored repeats and the largest interrupt latency |
| `SB LOG 1` / `SB LOG 0` | enable / disable logging of OPL2 register writes |

---

## Errors and what to do about them

| Message | Cause | What to do |
|---|---|---|
| `cannot open COM5 (busy or missing)` | the port is in use by another program or the number is wrong | close the terminal; check the number in Device Manager |
| `no reply (timeout)` | no link: TX and RX swapped, wrong baud rate, board hung | a terminal should show the log when the board is reset; reset the board |
| `bad CRC in reply` (repeating) | noise on the line | shorter wire, common GND |
| `no such file: /…` | the file is not on the card | check the name: `pcat ls /` |
| `FatFs INVALID_DRIVE` | path mangled by Git Bash | `export MSYS_NO_PATHCONV=1` |
| `no SD card` | the card is not inserted or not mounted | insert the card, `pcat reboot` |
| `no PSRAM: SD access unavailable` | PSRAM failed the test — there are no buffers for card access | see [HARDWARE_EN.md](HARDWARE_EN.md#psram) |
| `keyboard queue full` | the key queue on the board is full and the program is not reading the keyboard | wait and retry; type in parts |
| `FatFs DENIED (or card full)` | no space on the card or the file is read-only | free up space, clear the attribute |
| `no FAT partition in the image` (`img`) | the image has no FAT partition or the partition is of the wrong type | check `--part`; an image from `mk_hdd.py` works |
| name error from `pyfatfs` (`img put`) | the name does not fit DOS 8.3 | rename the file |
| `wait` times out although the text is visible | the screen is in a graphics mode (no text buffer) or the text differs in letter case | `pcat screen` shows what the utility sees |

---

## Protocol

For those who want to write their own control program.

Binary frames with CRC32, request — response, no pipelining:

```
request   AA 55 cmd seq len16 payload crc32
response  AA 56 cmd seq status len16 payload crc32
```

- `seq` — frame number (0–255), the response repeats it.
- `len16` — data length, low byte first, no more than `max_data`
  (4096).
- CRC32 (as in zlib) is computed from `cmd` to the end of the data.
- Log lines the board prints between frames are skipped by the
  utility: a frame is located by the `AA 56` signature.
- On a CRC error or timeout the frame is retried. If a frame is cut off
  midway, the board resets reception after 500 ms.

| Code | Command | Code | Command |
|---|---|---|---|
| 01 | INFO | 0B | GFXINFO — mode, size, start address, palette |
| 02 | STOP | 0C | GFXREAD — bytes of a video memory plane |
| 03 | RUN | 10 | LIST — directory listing on the card |
| 04 | RESET | 11 | STAT — file size and attributes |
| 05 | WARM | 12 | READ — read a chunk of a file |
| 06 | REBOOT | 13 | WRITE — write a chunk of a file |
| 08 | KEYS — XT scan codes, up to 64 per frame | 14 | CRC — CRC32 of file blocks |
| 09 | SCREEN — text screen | 15 | CLOSE — close a file |
| 0A | MOUSE — dx, dy, buttons | 16 | DELETE |
| | | 17 | MKDIR |

Statuses: 00 — success, 01 — CRC error, 02 — unknown command,
03 — invalid arguments, 04 — emulation is running (STOP first),
05 — no SD card, 06 — no PSRAM, 07 — keyboard queue full,
20h + code — FatFs error (`FRESULT` codes from `ff.h`).

The card can only be accessed while emulation is paused. For that time
the PSRAM cache (64 KB) is flushed to the chip and handed over to the protocol
buffers, while the PC state is preserved. That is why card access over UART is impossible
without working PSRAM.

The exact data formats of each command are in `Source/HostLink.h`, the board-side
implementation is `Source/HostLink.c`, the computer side is `pcat_link.py`.
