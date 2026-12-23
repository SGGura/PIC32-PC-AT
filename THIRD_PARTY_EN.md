English · [Русская версия](THIRD_PARTY.md) · [Українська](THIRD_PARTY_UK.md)

# Third-party components

| Component | Files | Author | License |
|---|---|---|---|
| FatFs R0.13c | `firmware/PC_AT.X/Source/fatfs/ff.c`, `ff.h`, `ffconf.h`, `ffsystem.c`, `ffunicode.c`, `diskio.h` | ChaN | FatFs license (BSD-style, 1 clause): the copyright notice must be retained when redistributing the sources |
| MMC/SD driver over SPI | `firmware/PC_AT.X/Source/fatfs/mmcPIC32.c` | ChaN; PIC32 port by A. Morrison, R. Leonardi; modified in this project | free use, the copyright notice must be retained (text in the file) |
| Linker script | `firmware/PC_AT.X/Linker/APP_32MZ2048EFH100.ld` | Microchip Technology Inc. | Microchip BSD-like license, text at the beginning of the file |
| CP437 8×14 font | `firmware/PC_AT.X/Source/AT/font_cp437_8x14.inc` | extracted from MS-DOS 3.30 `EGA.CPI` | IBM PC bitmap font; see the note below |
| CP437 8×8 font | `firmware/PC_AT.X/Source/AT/font_cp437_8x8.inc` | IBM PC bitmap font | see the note below |

## Algorithms used as a reference

- **OPL2:** the YM3812 ROM log-sin and exp tables and the order of the envelope
  calculations are taken from the [Nuked-OPL3](https://github.com/nukeykt/Nuked-OPL3) emulator
  (Alexey Khokholov, LGPL-2.1). The synthesizer code (`Source/AT/opl2.c`,
  `opl2_tab.h`) was written from scratch for this project and simplified. The tables are
  ROM data of the Yamaha chip, obtained by researchers from its die.

## Note on fonts

IBM PC bitmap fonts (CP437) are widely distributed together with
emulators, but formally their legal status depends on the jurisdiction. If
this matters for your use, replace both `.inc` files with freely licensed
fonts in the same format: 256 characters × 14 (or 8) bytes.

## What the repository does not contain

MS-DOS, Windows, Windows drivers, Volkov Commander, Norton SI, Prince of
Persia and other programs seen in the screenshots are not included in the
repository. They belong to their respective copyright holders.
