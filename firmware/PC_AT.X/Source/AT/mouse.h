#ifndef MOUSE_H
#define MOUSE_H

/*
 * Mouse for the emulated PC, driven by the FT6336U touch panel.
 *
 * Host side (Mouse_Poll, main loop):
 *   touchpad mode (default) - finger movement moves the cursor,
 *                             short tap = left click,
 *                             hold 0.4 s without moving = left button down
 *                             (drag), released with the finger,
 *                             tap with two fingers = right click;
 *   pen mode                - the cursor jumps under the finger.
 *   Ctrl+Alt+M switches the mode.
 *
 * Guest side: INT 33h (Microsoft Mouse driver API) implemented in the HLE
 * BIOS, incl. the text-mode cursor and user event handlers (fn 0Ch/14h),
 * which are called through a small routine in the soft ROM.
 */

#include <stdint.h>

/* soft-ROM routine that calls the program's event handler */
#define MOUSE_ROM_CALL_IP   0x0220u		/* entry (frame like an IRQ) */
#define MOUSE_ROM_FILL_IP   0x0229u		/* marker: load event registers */
#define MOUSE_ROM_DONE_IP   0x022Fu		/* marker: handler returned */
#define MOUSE_ROM_VEC_IP    0x0240u		/* dword: handler offset, segment */

void Mouse_Init(void);
void Mouse_Poll(void);				/* host: touch -> mouse state */
void Mouse_ToggleMode(void);		/* touchpad <-> pen */
void Mouse_ExtMotion(int dx, int dy, uint8_t buttons);	/* PS/2 mouse: counts, +y down */
/* graphics-mode pointer for the renderers: 1 if it covers scan line y of
 * the current mode; x0 = its left pixel, masks for that line (bit 15 =
 * leftmost pixel): pixel = (pixel AND screen) XOR cursor */
void Mouse_SerDebug(void);
void Mouse_GetState(int *x, int *y, int *buttons, int *show, int *flags);
int  Mouse_GfxRow(int y, int16_t *x0, uint16_t *scr, uint16_t *cur);
void Mouse_Int33(void);				/* guest INT 33h */
void Mouse_VideoModeChanged(void);	/* INT 10h AH=00 was called */

/* event handler delivery (XT_Tick / CPU fetch hook) */
int  Mouse_EventReady(void);
void Mouse_RomHook(uint16_t ip);	/* at MOUSE_ROM_FILL_IP / _DONE_IP */

/* COM1 (3F8h..3FFh) UART with the serial mouse; return 1 if handled */
int  Mouse_SerialIn(uint16_t port, uint8_t *v);
int  Mouse_SerialOut(uint16_t port, uint8_t v);

#endif
