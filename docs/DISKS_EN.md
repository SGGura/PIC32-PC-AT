English · [Русская версия](DISKS.md) · [Українська](DISKS_UK.md)

# SD card and disk images

All disks of the emulated PC are image files on the SD card: floppy A: is
the file `DOS.IMG`, hard disk C: is the file `HDD.IMG`, and so on. The
emulator reads and writes them sector by sector, just as a real controller
reads a floppy or a hard disk.

The repository contains no images: MS-DOS, Windows and the programs are
copyrighted. You need your own copies. This document describes, step by
step:

- what the SD card must be like;
- which images are needed and what they are called;
- three ways to make a bootable MS-DOS floppy;
- how to make hard disks C: and D:;
- how to move files into and out of the images;
- how to install Windows 3.1, Prince of Persia and other programs;
- what to do if DOS does not boot.

Contents:

1. [SD card](#sd-card)
2. [Required images](#required-images)
3. [Boot floppy A:](#boot-floppy-a)
4. [CONFIG.SYS and AUTOEXEC.BAT](#configsys-and-autoexecbat)
5. [Hard disks C: and D:](#hard-disks-c-and-d)
6. [Floppy B:](#floppy-b)
7. [Transferring files](#transferring-files)
8. [Installing programs](#installing-programs)
9. [If DOS does not boot](#if-dos-does-not-boot)
10. [Backups](#backups)

---

## SD card

| Requirement | Explanation |
|---|---|
| Type | microSD or microSDHC, any speed class. The emulator talks to the card over SPI, so the card speed hardly matters |
| File system | **FAT32** or FAT16. exFAT is not supported: SDXC cards (64 GB and larger) must be reformatted to FAT32 (for example with the `guiformat` utility or `mkfs.vfat` on Linux) |
| Cluster size | any; 32 KB is recommended (the FAT32 default) — images are then less fragmented |
| File names | long names on the card are allowed, but the images must be named exactly as in the table below; letter case does not matter |
| Where the images are | in the card root or in the `PCXT\` directory |

**Fragmentation.** For each image the emulator builds a table of its
fragments on the card (FatFs fast seek) and finds any sector without
reading the FAT. The table holds 15 fragments. If an image is split into
more pieces, it still works, but slower, and the UART log shows a line like
`image in N fragments, no fast seek`. To get an image stored in one piece:

- copy the images to a freshly formatted card, the large ones first;
- do not keep many small files on the card that are later deleted;
- if the card is already "cluttered", copy everything from it to the PC,
  format it and write everything back.

**Read-only.** If the image file on the card has the "read-only"
attribute, the disk in the emulator is read-only (DOS reports
`Write protect error` on an attempt to write). This is a convenient way to
protect the boot floppy from accidental damage.

**Removing the card.** The card can be removed while running: the emulator
closes the images and from then on answers DOS with a "drive not ready"
error. After inserting the card, restart the board (reset button or the
`REBOOT` command over UART).

---

## Required images

| Drive | File name (searched in order) | Required | What it is |
|---|---|---|---|
| A: | `DOS.IMG`, `FLOPPY.IMG` | **yes** — the PC boots only from A: | 360 KB, 720 KB, 1.2 MB or 1.44 MB floppy |
| B: | `B.IMG`, `VC.IMG` | no | floppy |
| C: | `HDD.IMG`, `HD.IMG` | no | hard disk: master boot record (MBR) + FAT16 partition up to 32 MB |
| D: | `HDD2.IMG`, `D.IMG` | no; only if C: is present | hard disk, like C: |

A name is searched first in the card root, then in `PCXT\`. The images
found are shown on the POST screen — in the configuration table (file name
and geometry) and in the bottom line:

![POST](img/01_post.png)

In this screenshot: A: — `DOS.IMG` (1.44 MB), B: — `B.IMG` (1.44 MB),
C: — `HDD.IMG` (41 MB, geometry 820/6/17), D: — `HDD2.IMG` (32 MB,
65/16/63).

### Geometry

DOS accesses disks through the BIOS by cylinders, heads and sectors (CHS),
so the emulator needs to know the geometry of each image.

**Floppy.** The geometry is taken from the boot sector (BPB fields: sectors
per track and number of sides). If there is no boot sector (blank image),
it is taken from the file size:

| File size | Floppy type | Cylinders / sides / sectors |
|---|---|---|
| 368 640 | 360 KB, 5.25" DD | 40 / 2 / 9 |
| 737 280 | 720 KB, 3.5" DD | 80 / 2 / 9 |
| 1 228 800 | 1.2 MB, 5.25" HD | 80 / 2 / 15 |
| 1 474 560 | 1.44 MB, 3.5" HD | 80 / 2 / 18 |

**Hard disk.**

- An image of 80 000 to 90 000 sectors (40–46 MB) gets the geometry
  **820/6/17** — like a standard 40 MB AT disk. This is the C: image that
  [mk_hdd.py](../tools/disk/mk_hdd.py) makes by default.
- Any other size gets **16 heads × 63 sectors**, with as many cylinders as
  fit (no more than 1024).

**MS-DOS 3.30 limitation.** DOS 3.30 sees a partition only if its type is
`04` (FAT16 up to 32 MB) and the last sector of the partition is not beyond
sector 65 535. So on a disk used with DOS 3.30 the usable capacity is
32 MB, even if the image itself is larger.

---

## Boot floppy A:

This is the only mandatory image. The PC boots only from A:, and the hard
disks are attached after DOS has loaded.

Tested with **MS-DOS 3.30**. Other versions (MS-DOS 4–6, PC DOS, DR-DOS,
FreeDOS) should work but have not been tested on the board. MS-DOS 3.30 is a
good choice for this emulator: it is small (more than 570 KB of
conventional memory free), fits entirely on one 1.44 MB floppy and works
with Windows 3.1.

What must be on the floppy:

| File | Purpose |
|---|---|
| `IO.SYS`, `MSDOS.SYS` | DOS kernel (on PC DOS — `IBMBIO.COM`, `IBMDOS.COM`). **They must be the first two files in the root**, and `IO.SYS` must start at the first cluster: the DOS 3.x boot sector looks for them exactly there |
| `COMMAND.COM` | command interpreter |
| `CONFIG.SYS`, `AUTOEXEC.BAT` | configuration (see [below](#configsys-and-autoexecbat)) |
| [EMS.SYS](../tools/disk/EMS.SYS) | the emulator's EMS driver, 190 bytes; without it the 3 MB of EMS are not available |
| DOS utilities | `FORMAT`, `SYS`, `XCOPY`, `EDLIN` and others — optional |

Simply copying files to a blank floppy **does not** make it bootable:
`IO.SYS` and `MSDOS.SYS` end up in the wrong places, and booting gives
`Non-System disk or disk error`. You need one of the methods below.

### Method 1. From the distribution floppies with mk_dos_floppy.py (recommended)

Usually you have images of the MS-DOS 3.30 distribution — two 360 KB
floppies (`DISK01.IMG`, `DISK02.IMG`) or 720 KB ones. The first of them is
bootable. [tools/disk/mk_dos_floppy.py](../tools/disk/mk_dos_floppy.py)
builds from them a single 1.44 MB floppy with all the DOS files:

```powershell
python tools\disk\mk_dos_floppy.py DOS.IMG DISK01.IMG DISK02.IMG --himem C:\HIMEM.SYS
```

What the script does:

1. Reads the files from the root of each source image. If a file with the
   same name has already been taken from a previous image, the later one is
   skipped.
2. Takes the boot sector from the **first** image and rewrites the disk
   parameters (BPB) in it for the new size.
3. Writes `IO.SYS`, `MSDOS.SYS` first, then the volume label, then
   `COMMAND.COM` and the remaining files. Each file is stored contiguously.
4. Adds `EMS.SYS` (from its own directory) and creates `CONFIG.SYS` and
   `AUTOEXEC.BAT`.

Script output (abridged):

```
reading DISK01.IMG
reading DISK02.IMG
writing DOS.IMG (1440 KB):
  IO.SYS         22357 bytes
  MSDOS.SYS      30128 bytes
  COMMAND.COM    25276 bytes
  ...
  EMS.SYS          190 bytes
  CONFIG.SYS        59 bytes
  AUTOEXEC.BAT      97 bytes
54 files, 751616 bytes free
```

The resulting `CONFIG.SYS`:

```
FILES=20
BUFFERS=15
DEVICE=C:\HIMEM.SYS
DEVICE=EMS.SYS
```

and `AUTOEXEC.BAT`:

```
@ECHO OFF
PROMPT $P$G
PATH A:\;C:\
SET COMSPEC=A:\COMMAND.COM
SET BLASTER=A220 I7 D1 T3
```

Script options:

| Option | What it does |
|---|---|
| `--size 360/720/1200/1440` | size of the new floppy, 1440 KB by default |
| `--label NAME` | volume label (up to 11 characters), `MSDOS` by default |
| `--add FILE` | add a file to the root; may be repeated. Replaces a file with the same name, including the generated `CONFIG.SYS` and `AUTOEXEC.BAT` |
| `--himem PATH` | add the line `DEVICE=PATH` to `CONFIG.SYS` (for example `C:\HIMEM.SYS` or `C:\WINDOWS\HIMEM.SYS`). The script does not copy the `HIMEM.SYS` file itself; it must be at that path |
| `--shell COMMAND` | last line of `AUTOEXEC.BAT`, for example `C:` or `B:\VC` |
| `--no-ems` | do not add `EMS.SYS` |
| `--no-config` | do not create `CONFIG.SYS` and `AUTOEXEC.BAT` (the ones from the source floppies are kept) |
| `--empty` | blank formatted floppy without DOS; no source images needed (see [Floppy B:](#floppy-b)) |

A source can also be a **directory** of files, for example your own
utilities. The boot sector is still taken from the first image:

```powershell
python tools\disk\mk_dos_floppy.py DOS.IMG DISK01.IMG DISK02.IMG C:\dos_extra --add my\AUTOEXEC.BAT
```

The script has been tested on the board: a floppy built from two 360 KB
MS-DOS 3.30 floppies boots to the `C:\>` prompt 7 seconds after reset.

### Method 2. Image of a ready-made boot floppy

If you have a real DOS boot floppy or an image of one:

1. Make an image: on Windows — WinImage, ImDisk or any floppy imaging
   program; on Linux — `dd if=/dev/fd0 of=DOS.IMG bs=512`.
   An image of any standard size from the table above will do, but 1.44 MB
   is more convenient: more space.
2. Add `EMS.SYS` to it and edit `CONFIG.SYS` /
   `AUTOEXEC.BAT` — with any image tool (WinImage,
   `mtools`, `pyfatfs`) or on the board with the command
   `pcat_link.py img put` (see [Transferring files](#transferring-files)).
   Adding files to a ready-made boot floppy is fine: the system files are
   already in place, and copying new files does not move them.

You can also do this: run a 360 KB boot floppy image through
`mk_dos_floppy.py` — you get a 1.44 MB floppy with the same contents and
free space:

```powershell
python tools\disk\mk_dos_floppy.py DOS.IMG boot360.img
```

### Method 3. In a PC emulator on a computer

If you only have DOS installation floppies and the script does not suit you
for some reason (for example, a different DOS version with a different boot
scheme), make the floppy the way it was done on a real PC — with
`FORMAT /S` in any PC emulator on a computer: 86Box, PCem, QEMU, DOSBox-X.

Example for QEMU:

```powershell
qemu-img create -f raw DOS.IMG 1440K
qemu-system-i386 -m 4 -fda DISK01.IMG -fdb DOS.IMG -boot a
```

In the booted DOS:

```
A:\>FORMAT B: /S /N:18 /T:80
A:\>COPY A:*.* B:
```

- `/S` — transfer the system files, `/N:18 /T:80` — 1.44 MB format (DOS
  3.30 does not know the `/F:1440` switch, it appeared in DOS 4).
- Then change floppy A: to the second distribution floppy (in QEMU — the
  monitor, `change floppy0 DISK02.IMG`) and run `COPY A:*.* B:` again.
- `COPY` to a floppy already formatted with `/S` does not damage the
  system files.
- Add `EMS.SYS`, `CONFIG.SYS`, `AUTOEXEC.BAT`.

### Checking the floppy

1. Put `DOS.IMG` in the root of the SD card.
2. Power on the board. On the POST screen the "Diskette Drive A" line should
   show `1.44M  DOS.IMG`, and below it — `Booting from diskette A: ...`.
3. While DOS is booting, the POST table stays on the screen. When DOS
   starts the first program from `AUTOEXEC.BAT` or displays the command
   prompt, the screen is cleared. From reset to the prompt takes about
   7 seconds.
4. If something goes wrong — see [If DOS does not boot](#if-dos-does-not-boot).

Messages of drivers from `CONFIG.SYS` are not shown on screen during boot:
otherwise they would scroll the POST table. If you need to see them, run
the driver program again manually after boot, or look at what the programs
report about themselves (for example, `MEM` in DOS 5+).

---

## CONFIG.SYS and AUTOEXEC.BAT

DOS reads `CONFIG.SYS` and `AUTOEXEC.BAT` **only from the boot drive A:**.
Files with the same names on C: are not executed at boot: you can call them
from `A:\AUTOEXEC.BAT` (`CALL C:\AUTOEXEC.BAT`) or move the needed lines
to A:.

### Recommended CONFIG.SYS

```
FILES=20
BUFFERS=15
DEVICE=C:\HIMEM.SYS
DEVICE=EMS.SYS
```

| Line | Purpose |
|---|---|
| `FILES=20` | how many files can be open at the same time. The default of 8 is too few: for example, P-CAD 4.x with eight does not open project databases ("No database named …"). For Windows 3.1, 30 is better |
| `BUFFERS=15` | DOS disk buffers: speed up repeated reading of directories and the FAT. 15–30 |
| `DEVICE=C:\HIMEM.SYS` | XMS driver (from Windows 3.1 or MS-DOS 5+). Needed by Windows 3.1 in standard mode and by programs that use XMS. Without it XMS is still available through INT 15h, but Windows will not start |
| `DEVICE=EMS.SYS` | enables EMS 4.0 (3 MB, window at D000h). Needed by programs that use EMS: many games; Norton SI shows it in its report |

Also useful:

- `STACKS=9,256` — stacks for hardware interrupts; recommended by Windows 3.1.
- `DEVICE=C:\WINDOWS\EGA.SYS` — needed by Windows 3.1 so that the EGA
  screen is restored when switching to DOS programs and back.
- `SHELL=A:\COMMAND.COM A:\ /E:512 /P` — more room for environment
  variables (if DOS says `Out of environment space`).

**How EMS.SYS works.** It is not a real driver: EMS is implemented in the
emulator firmware (INT 67h), and `EMS.SYS` only registers the `EMMXXXX0`
device in DOS and enables EMS. Programs detect EMS by this device name. If
you hold **Shift** (or СС, the Micro-80 shift key, on the built-in
keyboard) while DOS boots, `EMS.SYS` does not enable EMS — useful for
programs that work worse with EMS.

### Recommended AUTOEXEC.BAT

```
@ECHO OFF
PROMPT $P$G
PATH A:\;C:\;C:\WINDOWS
SET COMSPEC=A:\COMMAND.COM
SET BLASTER=A220 I7 D1 T3
SET TEMP=C:\
C:
```

| Line | Purpose |
|---|---|
| `PROMPT $P$G` | prompt of the form `C:\DOS>` |
| `PATH` | where DOS looks for programs |
| `SET COMSPEC` | where to reload `COMMAND.COM` from when a large program has pushed it out of memory |
| `SET BLASTER` | Sound Blaster settings: port 220h, IRQ 7, DMA 1, type 3 (SB 2.0). Programs find the card by this line, see [SOUND_EN.md](SOUND_EN.md) |
| `SET TEMP` | directory for temporary files (needed by Windows) |
| last line | what to start: `C:` — switch to C: and stay in DOS; `B:\VC` — Volkov Commander from floppy B:; `C:\WIN3` — Windows right away |

The mouse needs no separate driver: an INT 33h driver is built into the
emulator BIOS. Do not run `MOUSE.COM`: it replaces the built-in driver,
and the touch screen stops working as a mouse in DOS programs.

Configuration of the board the screenshots were taken on:

`A:\CONFIG.SYS`
```
FILES=20
BUFFERS=15
DEVICE=C:\HIMEM.SYS
DEVICE=EMS.SYS
```

`A:\AUTOEXEC.BAT`
```
@ECHO OFF
PROMPT $P$G
PATH A:\;C:\
SET COMSPEC=A:\COMMAND.COM
C:
B:\VC
```

After boot Volkov Commander opens immediately: C: on the left, D: on the
right.

---

## Hard disks C: and D:

### Creating

[tools/disk/mk_hdd.py](../tools/disk/mk_hdd.py) makes a blank image that
is already partitioned and formatted: `FDISK` and `FORMAT` are not needed.

A 40 MB disk C: (32 MB of it is the DOS partition):

```powershell
python tools\disk\mk_hdd.py HDD.IMG
```

A 32 MB disk D::

```powershell
python tools\disk\mk_hdd.py HDD2.IMG --chs 65/16/63 --inactive
```

| Option | What it does |
|---|---|
| `--chs C/H/S` | geometry; 820/6/17 by default (83 640 sectors, 42.8 MB) |
| `--label NAME` | volume label |
| `--inactive` | the partition is not marked active (for the second disk) |

What is inside the image:

| Where | What |
|---|---|
| sector 0 | MBR with the partition table: one partition of type `04` |
| from sector 17 (C:) or 63 (D:) | FAT16 partition: boot sector with OEM name `IBM  3.3`, two FATs, a root directory of 512 entries, data in 2 KB clusters |

The OEM name `IBM  3.3` matters: MS-DOS 3.30 trusts the disk parameters
(BPB) only if it recognises the system that formatted the disk.

The layout of both images matches byte for byte the images the emulator was
tested with (only the volume label differs).

### Your own image

The emulator BIOS cannot format and verify tracks (INT 13h functions 04h
and 05h), so `FORMAT` does not work on the board. A disk can be partitioned
and formatted with the usual DOS tools (`FDISK`, `FORMAT C:`) only in a PC
emulator on a computer (86Box, PCem, QEMU), and the finished image then
moved to the card. Keep in mind:

- the geometry in the emulator on the computer must match the one this
  firmware will choose (see [Geometry](#geometry)): for example,
  83 640 sectors — 820/6/17;
- the partition must be no larger than 32 MB if the board will run
  MS-DOS 3.30.

The easiest way is to take an image from `mk_hdd.py` and only copy files
onto it.

### Booting from the hard disk

Not supported: the emulator always boots from A:. Even if you do
`FORMAT C: /S`, booting goes from the floppy.

---

## Floppy B:

An optional second floppy drive. On the board the screenshots were taken
on, B: holds Volkov Commander. It is convenient to keep on B: programs that
must work with any set of hard disks.

`FORMAT B:` does not work on the board: the emulator BIOS cannot format
tracks, and DOS answers `Invalid media or Track 0 bad - disk unusable`.
A blank formatted floppy is made by `mk_dos_floppy.py`:

```powershell
python tools\disk\mk_dos_floppy.py B.IMG --empty --label DATA
python tools\disk\mk_dos_floppy.py B.IMG --empty --add VC.COM --add VC.INI
```

Tested on the board: `DIR B:`, copying to B: and `CHKDSK B:` work; a blank
floppy has 1 457 664 bytes.

---

## Transferring files

### Method 1. Over UART without removing the card (recommended)

The [pcat_link.py](../firmware/PC_AT.X/Tools/pcat_link.py) utility puts
files directly into an image on the card. Only the needed sectors go over
UART; the image is not copied as a whole. The `pyfatfs` module is required:

```powershell
pip install pyfatfs
```

Examples (replace `COM5` with your port):

```powershell
# what is in the root of C:
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img ls /HDD.IMG

# copy a game directory into the root of C: (including subdirectories)
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img put /HDD.IMG C:\dos\games\PRINCE /

# copy one file into C:\UTILS
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img put /HDD.IMG NC.EXE /UTILS/

# fetch a file from floppy A:
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img get /DOS.IMG /CONFIG.SYS

# fetch a directory from D:
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img get /HDD2.IMG /PROJECTS projects_backup

# start the PC with the updated disks
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 run
```

- While the card is being accessed, emulation is paused. After a write it
  stays paused, and `run` restarts the PC (with POST), because the disk
  contents have changed "behind DOS's back".
- Names are written in DOS 8.3 format in capital letters. A long name that
  does not fit into 8.3 causes an error — rename the file.
- If the file already exists, it is replaced.
- Changes that DOS still holds in a write-back cache (for example,
  `SMARTDRV`) have not reached the image. Before copying, exit programs to
  DOS and wait a couple of seconds.
- From Git Bash, before commands with paths like `/HDD.IMG`, run
  `export MSYS_NO_PATHCONV=1`, otherwise bash converts them to Windows
  paths.
- Speed is about 70–80 KB/s. A 1 MB game is copied in about 15 s.

More details — in [HOSTLINK_EN.md](HOSTLINK_EN.md).

### Method 2. The whole image over UART

```powershell
# download the image from the card
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 get /HDD.IMG HDD.IMG

# write the modified image back: only changed 4 KB blocks are transferred
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 sync HDD.IMG /HDD.IMG
```

A 40 MB image downloads in about 9 minutes; `sync` after small changes
takes seconds.

### Method 3. Card in a computer

Power off the board (or pause emulation with the `stop` command), remove
the card and work with the images on the computer:

| Tool | How |
|---|---|
| WinImage (Windows) | opens floppy and hard disk images, copy with the mouse |
| OSFMount (Windows) | mounts an image as a Windows drive; the partition is chosen when mounting |
| 7-Zip | read-only: open the `.IMG` as an archive |
| mtools | `mcopy -i HDD.IMG@@8704 file ::/` — write to C:; partition offset 8704 = 17 × 512. For D: — `@@32256` (63 × 512); floppies need no offset |
| Linux | `sudo mount -o loop,offset=8704 HDD.IMG /mnt` |
| Python | the `pyfatfs` module |

After editing an image on the computer, check that it has not become
fragmented (see [SD card](#sd-card)): it is better to write it to the card
anew than to modify it in place.

### Method 4. With DOS on the board

Between images — with ordinary DOS commands: `COPY`, `XCOPY`, Volkov
Commander. For example, unpack an archive that is on B: into a directory on
C:.

---

## Installing programs

### General procedure

1. Copy the distribution or a ready program directory to C: or D:
   (`pcat_link.py img put`).
2. Boot DOS, go to the directory, run `INSTALL` or `SETUP` if there is
   one.
3. When selecting hardware, choose:

| What the program asks | What to choose |
|---|---|
| Video | **EGA** (or CGA). VGA, MCGA, Hercules, Tandy are not supported |
| Sound | **Sound Blaster**, port 220h, IRQ 7, DMA 1; music — **AdLib** (or Sound Blaster) |
| Mouse | Microsoft Mouse, the driver is already loaded (INT 33h); for programs with their own driver — Microsoft Serial Mouse on COM1 |
| Coprocessor | none |
| Memory | XMS and EMS are available (with HIMEM.SYS and EMS.SYS) |

### Windows 3.1

The procedure below has been tested on the board from start to finish: a
clean disk C:, floppy A: from `mk_dos_floppy.py`, the Windows 3.1
distribution (English version, 7 floppies). The whole installation takes
about 20 minutes, of which 4 minutes is copying the distribution to the
card and about 12 is `SETUP` itself.

**What you need beforehand**

- A hard disk C: of 20 MB or more ([creating](#creating)): Windows
  takes about 8 MB, and the distribution another 9 MB during installation.
- A boot floppy A: with `HIMEM.SYS` in `CONFIG.SYS`. The easiest way is to
  build the floppy with it right away:

  ```powershell
  python demos\SBTEST\szdd.py C:\distr\win31\HIMEM.SY_ HIMEM.SYS
  python tools\disk\mk_dos_floppy.py DOS.IMG DISK01.IMG DISK02.IMG --himem C:\HIMEM.SYS --shell C:
  ```

  Then put `HIMEM.SYS` in the root of C: (step 1). The `FILES=20` and
  `BUFFERS=15` lines written by the script are enough for Windows; `SETUP`
  suggests `FILES=30`, but this does not affect operation.

**1. Distribution on disk C:**

Copy the contents of all installation floppies into one directory on C:,
for example `C:\WIN31SET` (about 9 MB, 470 files), and `HIMEM.SYS` into the
root:

```powershell
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img put /HDD.IMG C:\distr\win31 /WIN31SET
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 img put /HDD.IMG HIMEM.SYS /
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 run
```

Copying over UART takes about 4 minutes. After `run` the PC reboots.

**2. Running SETUP**

```
C:\>CD \WIN31SET
C:\WIN31SET>SETUP
```

Screens of the text-mode part, in order:

| Screen | What to press |
|---|---|
| Welcome to Setup | Enter |
| Express Setup / Custom Setup | **C** (Custom) |
| Directory `C:\WINDOWS` | Enter |
| Hardware list | see below |

`SETUP` detects the hardware by itself as follows:

| Item | What SETUP detected | What is needed |
|---|---|---|
| Computer | MS-DOS System | keep |
| Display | EGA | keep |
| Mouse | Microsoft, or IBM PS/2 | keep: this driver finds the emulator's mouse on COM1 |
| Keyboard | PC/XT - Type keyboard (84 keys) | **change** to Enhanced 101 or 102 key US and Non US keyboards |
| Keyboard Layout | US | keep |
| Network | No Network Installed | keep |

To change the keyboard: select the Keyboard line with the up arrow, press
Enter, choose "Enhanced 101 or 102 key…" in the list with the arrows, press
Enter. The cursor returns to "No Changes" — press Enter.

Next `SETUP` copies some of the files (a minute and a half) and starts
Windows for the graphical part.

**3. Graphical part**

| Window | What to do |
|---|---|
| Name | enter a name, Enter; to the question about verifying the name — Enter (Continue) |
| Three check boxes "Set Up Only Windows Components…", "Set Up Printers", "Set Up Applications…" | clear all three (Alt+W, Alt+P, Alt+A), Enter |
| Copying files | wait about 8 minutes |
| Modify CONFIG.SYS and AUTOEXEC.BAT | Enter (make all modifications) |
| Message about the created files | Enter |
| Exit Windows Setup | **Reboot** |

![Copying files](img/42_win31_setup_copy.png) ![End of installation](img/44_win31_setup_done.png)

`SETUP` writes `CONFIG.SYS` and `AUTOEXEC.BAT` to disk C:, but DOS
boots from A: and reads only the files on A:. So these files have no
effect. Here is what would be useful in them:

```
FILES=30
BUFFERS=30
DEVICE=C:\WINDOWS\HIMEM.SYS
STACKS=9,256
DEVICE=C:\WINDOWS\EGA.SYS
```

`EGA.SYS` is only needed for running DOS programs from Windows; SMARTDRV
from `AUTOEXEC.BAT` is not needed on the board (the PSRAM cache works
without it).

The Reboot button restarts the PC (in firmware before 22.12.2026 it left a
black screen — in that case Ctrl+Alt+Del or СС+УС+РУС helps, i.e. the
Micro-80 shift, control and Russian/Latin keys).

**4. Starting Windows**

Windows runs in 286 **standard mode**: `WIN /S`. The `C:\WINDOWS`
directory is not in the floppy's `PATH`, so it is convenient to make
`C:\WIN3.BAT`:

```
@ECHO OFF
C:
CD \WINDOWS
WIN.COM /S %1 %2 %3
CD \
```

It can be created right on the board:

```
C:\>COPY CON C:\WIN3.BAT
@ECHO OFF
C:
CD \WINDOWS
WIN.COM /S %1 %2 %3
CD \
^Z
```

(`^Z` — F6 and Enter). From then on Windows is started with the `WIN3`
command. It takes about 16 seconds to reach Program Manager with the TADA
sound.

**5. Sound** — Control Panel → Drivers → Add, step by step in
[SOUND_EN.md](SOUND_EN.md#windows-31-step-by-step).

**6.** The `C:\WIN31SET` directory can be deleted after installation, but
it will be needed if you install drivers later (Windows asks for the path
to the distribution).

**What it looks like in operation**

- Mouse: both the PS/2 mouse and the touch screen. Windows draws the cursor
  itself; the emulator's cursor is hidden meanwhile.
- Speed: Windows is noticeably slower than DOS programs — almost all of its
  code is in PSRAM, and emulation runs 2–4 times slower (see
  [COMPATIBILITY_EN.md](COMPATIBILITY_EN.md)).
- **Exit** — File → Exit Windows (or Alt+F4 in Program Manager), Enter.
  After exit the DOS mouse cursor comes back.
- After a driver is installed through Control Panel, Windows leaves
  `C:\WINDOWS\SYSTEM` as the current directory; next time type `WIN3`, not
  `WIN`.

### Prince of Persia 1.3

1. Copy the game directory to C:, for example to `C:\PRINCE`.
2. Run `SETUP` in the game directory:
   - video — **EGA** (CGA also works);
   - sound and music — **Sound Blaster**, port 220h.
3. Start `PRINCE.EXE`.

Version 1.4 requires VGA and does not start in the emulator ("Graphics mode
not available").

Controls: arrows — run, jump, crouch; Shift — pick up the sword or a
bottle, hang on to a ledge, step carefully; Ctrl+A — restart the level;
Ctrl+Q — exit to DOS. On the built-in keyboard Shift is СС and Ctrl is УС
(the Micro-80 control key).

### Volkov Commander, Norton Commander

They work with the mouse without additional drivers. Volkov Commander 4.05
is convenient to keep on floppy B: and start from `AUTOEXEC.BAT` (`B:\VC`):
then it starts with any set of hard disks.

### Programs that check for a coprocessor

There is no 8087/80287 coprocessor. Programs with software emulation
(P-CAD 4.x, many programs written in Microsoft C and Turbo Pascal) work,
but floating-point calculations are slow. Programs that strictly require a
coprocessor will not start.

---

## If DOS does not boot

| What is on the screen | Cause | What to do |
|---|---|---|
| `No boot disk image on the SD card` | there is no `DOS.IMG` or `FLOPPY.IMG` on the card | check the file name and that it is in the root or in `PCXT\`; look at the bottom line of POST — which images were found |
| No images at all in the bottom line of POST | the card could not be read | the card must be FAT32/FAT16, not exFAT; check the UART log (`SD mount` / FatFs errors) |
| `Non-System disk or disk error` | the system files are not in their places, or the floppy is not bootable | rebuild the floppy with `mk_dos_floppy.py` or `FORMAT /S` |
| `Disk boot failure` | the boot sector was read, but `IO.SYS` did not load | the image is damaged or truncated; check the file size (it must be exactly one of the sizes in the table) |
| `Bad or missing Command Interpreter` | `COMMAND.COM` is missing or its version does not match `IO.SYS` | copy `COMMAND.COM` from the same DOS version |
| Windows says there is no XMS or HIMEM.SYS | `HIMEM.SYS` did not load: wrong path in `CONFIG.SYS`. The DOS message `Bad or missing …` is not visible during boot — the POST table is on the screen at that time | fix the path or put the file there |
| The POST table stays for more than 20 seconds | DOS is waiting for an answer to a question that is not visible (for example, `Abort, Retry, Fail?` on a disk error) | press a key — the screen clears and the question becomes visible; check the UART log: disk errors and DOS critical errors (INT 24h) are written there |
| No drive C: after boot | `HDD.IMG` not found, the partition is larger than 32 MB or of the wrong type | check the POST table ("Hard Disk 0 (C:)"); make the image with `mk_hdd.py` |
| `Write protect error` | the image file has the "read-only" attribute | clear the attribute on the PC |
| EMS does not work | no `DEVICE=EMS.SYS`, or Shift was held during boot | check `CONFIG.SYS` |

The UART log (921600 8N1) during boot shows: which images were opened and
with which geometry, `Boot -> 0000:7C00` (boot sector read), read and write
errors with sector numbers.

How much conventional memory is left for programs: with the floppy from
the example above (MS-DOS 3.30, `HIMEM.SYS`, `EMS.SYS`, `FILES=20`,
`BUFFERS=15`) `CHKDSK` shows 597 392 bytes free out of 655 360.

---

## Backups

The images on the card are the only copy of your disks. Before
experimenting:

```powershell
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 get /HDD.IMG backup\HDD_2026-12-22.IMG
```

or copy the files from the card to the computer. Especially before
installing programs that write to boot sectors and partition tables
(`FDISK`, `FORMAT`, `SYS`, boot managers, disk "repair" tools).
