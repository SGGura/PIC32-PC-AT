#ifndef EMS_H
#define EMS_H

/*
 * LIM EMS 4.0 expanded memory for the emulated PC.
 *
 * Page frame: 64 KB at D000:0000, four 16 KB physical pages.
 * Logical pages live in the APS6404L PSRAM above 1 MB and are shown in
 * the frame through the PSRAM cache (see APS6404L_Frame*).
 *
 * INT 67h is handled in C (HLE). DOS sees the driver through the tiny
 * device driver EMS.SYS (device "EMMXXXX0", built by
 * _build_msdos20/mk_ems_sys.py): it points INT 67h at the F000:0167
 * stub and turns EMS on with the private call AX=FFA5h. Holding Shift
 * while DOS boots skips it, and EMS stays off.
 */

#define EMS_FRAME_SEG    0xD000u
#define EMS_FRAME_BASE   0xD0000u
#define EMS_FRAME_SIZE   0x10000u
#define EMS_ENABLE_AX    0xFFA5u		/* EMS.SYS: turn EMS on */

void EMS_Reset(void);		/* cold / warm boot: off, nothing allocated */
void EMS_Int67(void);		/* INT 67h dispatcher (HLE) */

#endif
