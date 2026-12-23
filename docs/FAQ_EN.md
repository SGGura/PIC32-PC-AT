English · [Русская версия](FAQ.md) · [Українська](FAQ_UK.md)

# Questions and troubleshooting

## General questions

**What do I need to run the emulator?**
The board from [HARDWARE_EN.md](HARDWARE_EN.md), the firmware
[release/PC_AT_v0.04.hex](../release/PC_AT_v0.04.hex), and a FAT32 SD card with
an MS-DOS boot floppy image `DOS.IMG` ([DISKS_EN.md](DISKS_EN.md)). Everything
else is optional.

**Why is the built-in keyboard from the Micro-80 and not from a PC?**
The board and firmware started as an emulator of the Soviet computer
Micro-80 (8080, a hobby computer from Radio magazine, 1983); the PC came later
on the same base. The keyboard is left over from the first version. PC keys that
it does not have are typed via the РУС key (the Russian/Latin switch key)
([USAGE_EN.md](USAGE_EN.md#built-in-micro-80-keyboard)); it is more convenient to
connect a PS/2 keyboard. More details in
[README](../README.md#project-history).

**Where do I get MS-DOS and programs?**
They are not in the repository: they are protected by copyright. You need your
own copies: an MS-DOS 3.30 distribution (from which `mk_dos_floppy.py` builds
the boot floppy), and programs on your own disks or images.

**How fast is it?**
Roughly like a 16 MHz AT 286 in DOS programs; Windows 3.1 is noticeably
slower, but works. Figures: [COMPATIBILITY_EN.md](COMPATIBILITY_EN.md#speed).

**Will my game run?**
If it has an EGA or CGA mode and a 286 without a coprocessor is enough for it,
most likely yes. VGA and 386 programs will not run. How to check:
[COMPATIBILITY_EN.md](COMPATIBILITY_EN.md#how-to-test-your-own-program).

**Can I do without a keyboard?**
Yes: all input can be sent from a computer over the UART (`pcat_link.py type`, `key`),
and the touchscreen replaces the mouse.

**Can I change files on the disks without removing the card?**
Yes: `pcat_link.py img put` puts files directly inside an image on the card
([HOSTLINK_EN.md](HOSTLINK_EN.md#files-inside-disk-images)).

**Why boot only from A:?**
It is simpler and more reliable: the boot floppy is small and easy to rebuild
and verify. Hard disks are attached after DOS has booted.

**Why is there no VGA?**
It has not been done. About 18 KB of the microcontroller's RAM is left free, while
mode 13h needs 64 KB of video memory that programs access
very often; placing it in PSRAM would slow down both the display output and the programs. Many
games of the early 1990s support EGA.

## At power-on

| Symptom | Cause | What to do |
|---|---|---|
| Screen is dark, no UART log | firmware not programmed or no clock | reflash, check the 40 MHz oscillator |
| Screen is dark, log is present | the display did not initialize | the log shows on which `Init TFT` line it stopped; check the EBI connection and the RA7 reset |
| The log stops at `Init I2C touch` | possibly no touch panel (a build without one has not been tested) | connect the panel or look at the initialization in `Source/Touch/` |
| `PSRAM` with an error, XMS and EMS `None` | PSRAM failed the test | check soldering and power; lower the SPI frequency in `aps6404l.c` |
| `FAIL …` lines after `286 self-test...` | a bug in the interpreter, usually after editing the core or changing the compiler | build with XC32 4.21 and the original settings |
| No images in the bottom line of POST | the card was not read | FAT32/FAT16, not exFAT; check the card detect contact (RD9) |
| `No boot disk image on the SD card` | no `DOS.IMG` | [DISKS_EN.md](DISKS_EN.md#boot-floppy-a) |
| The POST table stays on screen longer than 20 s | DOS is waiting for an answer to a question that is not visible | press a key, look at the log |
| `Non-System disk or disk error` | the floppy is not bootable | rebuild it with `mk_dos_floppy.py` |

## During operation

| Symptom | Cause | What to do |
|---|---|---|
| PS/2 keyboard does not work | not detected, or a mouse is connected | log: `PS/2: keyboard` or `PS/2: mouse`; reconnect the plug |
| Mouse does not work in a DOS program | the program does not see the INT 33h driver, or a third-party `MOUSE.COM` is loaded | remove `MOUSE.COM` from `AUTOEXEC.BAT` |
| Mouse does not move in Windows | the wrong driver was selected during setup | Windows Setup → Mouse: "Microsoft, or IBM PS/2" |
| The finger-driven cursor "jumps" | "pen" mode | Ctrl+Alt+M switches to "touchpad" mode |
| Two cursors | the program draws its own cursor, and the INT 33h cursor is not hidden | tell the developer which program it is |
| No sound | [SOUND_EN.md](SOUND_EN.md#if-there-is-no-sound) | |
| `Write protect error` | the image file has the "read-only" attribute | clear the attribute on the PC |
| A program reports no EMS | no `DEVICE=EMS.SYS`, or Shift was pressed during boot | [DISKS_EN.md](DISKS_EN.md#configsys-and-autoexecbat) |
| A program reports no XMS | `HIMEM.SYS` is not loaded | the path in `CONFIG.SYS` |
| `FORMAT` reports `Track 0 bad` | the emulator BIOS does not format floppies | for blank images use `mk_dos_floppy.py --empty`, `mk_hdd.py` |
| The board does not respond to anything | it has hung | reset button or reflash; send the developer the end of the UART log |
| Windows opens windows very slowly | Windows code is in PSRAM | this is expected; `SMARTDRV` and overclocking help |

## Connection to the computer

[HOSTLINK_EN.md](HOSTLINK_EN.md#errors-and-what-to-do-about-them).

## How to report a bug

Attach:

1. The firmware version (`pcat_link.py info` or the POST screen).
2. The UART log from power-on to the error.
3. A screenshot: `pcat_link.py shot err.png`.
4. The speed at the moment of the problem: `pcat_link.py say PERF`.
5. The program and its version, how it was started, what was selected in its settings.
