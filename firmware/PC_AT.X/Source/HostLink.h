#ifndef HOSTLINK_H
#define HOSTLINK_H

#include <stdint.h>

/*
 * HostLink: control of the emulator and SD card access over UART4
 * (921600 8N1, the same line as the log).
 *
 * Text commands (type in a terminal, Enter): HELP, STATUS, STOP, RUN,
 * RESET (PC cold start with POST), WARM (Ctrl+Alt+Del), REBOOT (MCU reset).
 *
 * Binary frames (PC tool Tools/pcat_link.py) for files on the SD card:
 *   request  AA 55 cmd seq len16 payload crc32
 *   response AA 56 cmd seq status len16 payload crc32
 * len16 little endian; crc32 (zlib) over cmd..payload.
 *
 * Text: DIR [path] lists the SD card. TYPE text, KEY ENTER F1 CTRL+C ...
 * (keyboard), SCREEN (text screen of the PC).
 *
 * The emulation runs after power-on. All SD card access (LIST..MKDIR, DIR)
 * needs STOP: while stopped the PSRAM cache (64 KB) is written back and
 * lent to HostLink as its work area, the picture is frozen. A disk image
 * written or deleted is closed, and RUN then restarts the PC (cold).
 *
 * Commands: 01 INFO 02 STOP 03 RUN 04 RESET 05 WARM 06 REBOOT
 *           08 KEYS (scan codes, set 1, <=64 per frame; reply u16 queue free)
 *           09 SCREEN (flags; reply mode cols rows cx cy + chars [/attr])
 *           0A MOUSE (int16 dx, int16 dy, u8 buttons: as from the PS/2 mouse)
 *           0B GFXINFO 0C GFXREAD (graphics screenshot, see HostLink.c)
 *           10 LIST 11 STAT 12 READ 13 WRITE 14 CRC 15 CLOSE 16 DELETE 17 MKDIR
 * Status:   00 ok, 01 bad CRC, 02 unknown cmd, 03 bad args, 04 running (STOP
 *           first), 05 no SD card, 06 no PSRAM, 07 keyboard queue full,
 *           20h+FRESULT FatFs error.
 */

/* main loop: 1 = run guest code, 0 = stopped by STOP */
extern volatile uint8_t hostlink_run;

/* main loop, every 2 ms: commands from the UART RX ring */
void HostLink_Service(void);

#endif
