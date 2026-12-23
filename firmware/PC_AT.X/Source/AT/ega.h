#ifndef EGA_H
#define EGA_H

/*
 * IBM EGA (128 KB) emulation.
 *
 *  - Video memory: 4 bit planes x 32 KB, CPU window A000:0000..AFFF.
 *  - Sequencer / Graphics Controller / Attribute Controller / CRTC.
 *  - Latches, write modes 0/1/2, read modes 0/1 (Set/Reset, rotate,
 *    logical op, Bit Mask, Color Compare / Don't Care, Map Mask).
 *  - Graphics modes 0Dh (320x200), 0Eh (640x200), 10h (640x350), 16 colors.
 *  - Text modes 0..3 and CGA graphics 4..6 stay on the CGA path (cga.c);
 *    plane 2 still works as the text character generator (fonts loaded by
 *    INT 10h AH=11h or written directly by Cyrillic drivers).
 */

#include <stdint.h>

#define EGA_PLANE_SIZE   0x8000u		/* lower half of a plane, internal SRAM */
#define EGA_MEM_SIZE     0x10000u		/* 64 KB per plane = 256 KB card (upper
										 * half in PSRAM, see ega.c) */
#define EGA_WINDOW_BASE  0xA0000u
#define EGA_WINDOW_SIZE  0x10000u

/* ROM font tables visible to the guest (F000 segment) */
#define EGA_FONT14_SEG_OFF  0xC000u		/* F000:C000  8x14, 256 chars */
#define EGA_FONT8_SEG_OFF   0xD000u		/* F000:D000  8x8,  256 chars */
#define EGA_FONT8HI_SEG_OFF 0xD400u		/* F000:D400  8x8 chars 128..255 (INT 1Fh) */

void     EGA_Init(void);
int      EGA_SelfTest(void);

/* CPU bus */
uint8_t  EGA_MemRead(uint32_t off);			/* off = addr - A0000h */
void     EGA_MemWrite(uint32_t off, uint8_t v);
int      EGA_RomRead(uint32_t addr, uint8_t *v);	/* font ROM in F000 */

/* I/O: return 1 when the port belongs to the EGA */
int      EGA_PortIn(uint16_t port, uint8_t *v);
int      EGA_PortOut(uint16_t port, uint8_t v);
void     EGA_CrtcWrite(uint8_t index, uint8_t v);	/* 3D4/3D5 shared with CGA */
void     EGA_StatusRead(void);					/* 3DA read: ATC flip-flop reset */

/* Display */
int      EGA_IsActive(void);	/* EGA planar graphics mode on screen */
void     EGA_RenderNext(void);
void     EGA_MarkRows(int y0, int y1);		/* redraw these scan lines */
void     EGA_MarkPtr(int y0, int y1, int x0, int x1);	/* redraw this area */
int      EGA_ShotInfo(uint16_t *w, uint16_t *h, uint16_t *start, uint16_t *bpl,
	const uint16_t **pal);					/* 0: not in a planar mode */
uint8_t  EGA_PlaneByte(int plane, uint16_t off);	/* one TFT line per call, dirty lines only */

/* Text-mode character generator (plane 2). Returns 0 = use built-in 8x8. */
int      EGA_TextGlyph(uint8_t ch, int line, uint8_t *bits);

/* BIOS (INT 10h) helpers */
int      EGA_SetMode(uint8_t mode);		/* 1 if mode is 0Dh/0Eh/10h; bit7 = no clear */
void     EGA_Leave(void);				/* back to CGA path (text/CGA modes) */
uint8_t  EGA_Mode(void);
int      EGA_Cols(void);
int      EGA_Rows(void);
int      EGA_CharHeight(void);
void     EGA_PutPixel(int page, int x, int y, uint8_t color);
uint8_t  EGA_GetPixel(int page, int x, int y);
void     EGA_DrawChar(int page, int col, int row, uint8_t ch, uint8_t attr);
void     EGA_Scroll(int up, int lines, int r0, int c0, int r1, int c1, uint8_t fill);
void     EGA_SetPalette(uint8_t index, uint8_t value);	/* 0..15, 0x11 = overscan */
uint8_t  EGA_GetPalette(uint8_t index);
void     EGA_SetBlink(int on);
/* INT 10h AH=11h: user font lives in plane 2 (32 bytes per char) */
void     EGA_TextFontWrite(uint8_t ch, int line, uint8_t bits);
/* plane-2 glyphs of this height are in use; all = 1: a whole font was
 * loaded, show every glyph from plane 2 */
void     EGA_TextFontUser(int height, int all);
void     EGA_TextFontBuiltin(void);		/* ROM font into plane 2, built-in 8x8 on screen */
void     EGA_SetStart(uint16_t addr);	/* CRTC start (page select) */
/* 16 RGB565 colors of the attribute palette for text modes (CGA path) */
const uint16_t *EGA_TextPalette565(void);
uint16_t EGA_PageSize(void);
uint8_t *EGA_Plane0(void);	/* CGA/text memory B8000 lives here (16 KB) */
int      EGA_MemKB(void);	/* 256 (upper plane halves in PSRAM) or 128 */

#endif
