#ifndef CGA_H
#define CGA_H

#include <stdint.h>

/* BIOS video modes we support */
#define VMODE_40x25_BW     0
#define VMODE_40x25_COLOR  1
#define VMODE_80x25_BW     2
#define VMODE_80x25_COLOR  3
#define VMODE_320x200_4    4
#define VMODE_320x200_4G   5
#define VMODE_640x200_2    6

void CGA_SetMode(uint8_t mode);
void CGA_SelectDisplay(uint8_t mode);
void CGA_SetBlink(int on);	/* 0: attr bit7 = bright background */
int CGA_GetBlink(void);		/* 0: attribute bit 7 = bright background */
void CGA_Invalidate(void);	/* text: redraw all rows (palette/font/TFT changed) */
uint8_t CGA_GetMode(void);
int CGA_IsGraphics(void);
int CGA_Cols(void);
int CGA_Rows(void);

/* Render one TFT scanline (0..249 text area). */
void CGA_Render_Scanline(int scanline_y, const uint8_t *cga_mem, int cursor_pos, int cursor_en);
/* Full text/graphics frame (for POST before main loop). */
void CGA_RefreshFrame(void);
void CGA_ShotPalette(const uint16_t **pal4, uint16_t *fg);	/* HostLink screenshot */

#endif
