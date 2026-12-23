#include <string.h>
#include <stdio.h>
#include <xc.h>
#include "Board.h"
#include "mouse.h"
#include "pc_at.h"
#include "cga.h"
#include "ega.h"
#include "286/i286.h"
#include "Touch/TouchScreen.h"

#define CP0_HZ          (GetSystemClock() / 2u)
#define TAP_MAX_MS      450u	/* touch shorter than this, not moved: click */
#define HOLD_MS         400u	/* touch still for this long: button held */
#define CLICK_MS        60u		/* how long a tap keeps the button down */
#define MOVE_SLOP_PX    6		/* finger jitter that is not a movement */

/* ---------------------------------------------------------------------
 * Guest-visible mouse state (Microsoft Mouse driver model)
 * Coordinates are "virtual screen" pixels: 640 wide, 200 or 350 high.
 * ------------------------------------------------------------------- */
typedef struct
{
	int16_t x, y;
	int16_t minx, maxx, miny, maxy;
	int8_t  show;				/* cursor visible when >= 0 */
	uint8_t buttons;			/* bit0 left, bit1 right */
	uint16_t press_cnt[2], rel_cnt[2];
	int16_t press_x[2], press_y[2], rel_x[2], rel_y[2];
	int16_t mick_x, mick_y;		/* motion since last fn 0Bh */
	int32_t mfrac_x, mfrac_y;	/* mickey remainders, x8 (ratio is per 8 px) */
	int32_t frac_x, frac_y;		/* sub-pixel remainders, x256 */
	uint16_t ratio_x, ratio_y;	/* mickeys per 8 pixels */
	uint16_t scr_mask, cur_mask;/* text cursor AND / XOR masks */
	uint16_t sens_x, sens_y, sens_dbl;
	uint16_t page;

	uint16_t ev_mask;			/* fn 0Ch: call mask */
	uint16_t ev_seg, ev_off;	/* fn 0Ch: handler */
	uint8_t  ev_pending;		/* conditions since the last call */
	uint8_t  in_handler;

	uint8_t  drawn;				/* text cursor currently in VRAM */
	uint16_t drawn_idx;
	uint16_t saved_word, drawn_word;

	/* graphics pointer (fn 09h): 16x16 AND/XOR masks, hot spot */
	uint16_t g_scr[16], g_cur[16];
	int16_t  hot_x, hot_y;
	/* fn 10h: pointer hidden while inside this rectangle */
	uint8_t  cond_on;
	int16_t  cond_x0, cond_y0, cond_x1, cond_y1;
	uint16_t dbl_speed;			/* fn 13h, mickeys/s */
	uint8_t  disabled;			/* fn 1Fh */
} MouseState;

static MouseState m;
static uint8_t mode_pen;		/* 0 touchpad, 1 pen */

/* standard arrow of the Microsoft driver */
static const uint16_t arrow_scr[16] =
{
	0x3FFF, 0x1FFF, 0x0FFF, 0x07FF, 0x03FF, 0x01FF, 0x00FF, 0x007F,
	0x003F, 0x001F, 0x01FF, 0x10FF, 0x30FF, 0xF87F, 0xF87F, 0xFC3F
};
static const uint16_t arrow_cur[16] =
{
	0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00,
	0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000
};
static int16_t g_drawn_y = -1;	/* first scan line of the pointer on screen */
static int16_t g_drawn_x;
static int16_t g_drawn_px;	/* left pixel of the pointer drawn */

/* =====================================================================
 * COM1: 8250 UART at 3F8h..3FFh, IRQ4, with a Microsoft serial mouse
 * (2 buttons, 1200 baud 7N1). Any driver that talks to the port works:
 * MOUSE.COM / CTMOUSE (DOS) and the Windows mouse driver.
 * ------------------------------------------------------------------- */
#define COM1_BASE        0x3F8u
#define SER_QLEN         48u

typedef struct
{
	uint8_t rbr;		/* received byte on offer */
	uint8_t dr;			/* LSR.DR: rbr holds an unread byte */
	uint8_t ier, lcr, mcr, scr, dll, dlm;
	uint8_t thre_int;	/* THR-empty interrupt pending */
	uint8_t irq_line;	/* current level of the IRQ4 output */
} Uart8250;

static Uart8250 u;
static uint8_t ser_q[SER_QLEN];
static uint8_t ser_r, ser_w;
static int32_t ser_dx, ser_dy;		/* motion not yet sent, mouse counts */
static uint8_t ser_btn, ser_btn_sent;
static uint32_t ser_next;			/* CP0 time when the next byte may arrive */

/* Stall watchdog: the UART raises IRQ4 only on the rising edge of its
 * interrupt line. If that one request is lost, the byte is never read,
 * the line never falls and rises again, and the mouse stops for good while
 * the rest of the guest runs. After SER_STALL_MS with an unread byte the
 * state goes to the UART log (first SER_STALL_LOGS times) and IRQ4 is
 * requested again. */
#define SER_STALL_MS    500u
#define SER_STALL_LOGS  32u
static uint32_t ser_dr_t;			/* CP0 time the waiting byte arrived */
static uint32_t ser_rx_n, ser_rd_n;	/* bytes offered / read by the guest */
static uint32_t touch_n;			/* touch samples seen (pressed) */
static uint16_t ser_stall_n;

static void uart_irq_update(void)
{
	/* OUT2 gates the UART interrupt onto the bus on a PC */
	int line = (u.mcr & 0x08) &&
		(((u.ier & 0x01) && u.dr) || ((u.ier & 0x02) && u.thre_int));
	if (line && !u.irq_line)
		AT_RaiseIRQ(4);
	u.irq_line = (uint8_t)line;
}

static void ser_queue(uint8_t b)
{
	uint8_t n = (uint8_t)((ser_w + 1u) % SER_QLEN);
	if (n != ser_r)
	{
		ser_q[ser_w] = b;
		ser_w = n;
	}
}

/* RTS raised: the mouse powers up and identifies itself with 'M' */
static void ser_mouse_reset(void)
{
	ser_r = ser_w = 0;
	ser_dx = ser_dy = 0;
	ser_btn_sent = ser_btn;
	ser_queue('M');
	ser_next = _CP0_GET_COUNT() + CP0_HZ / 100u;	/* ~10 ms power-up */
}

static int ser_powered(void)
{
	return (u.mcr & 0x02) && !(u.mcr & 0x10);	/* RTS on, not loopback */
}

/*
 * Another mouse driver owns the mouse: Windows 3.x (protected mode, its
 * MOUSE.DRV reads the serial mouse on COM1) or a DOS driver such as
 * MOUSE.COM/CTMOUSE that powered the COM1 mouse (RTS) and takes its bytes
 * on IRQ4 (IER receive interrupt + OUT2). Then the pointer of this INT 33h
 * driver is not drawn: only one pointer on the screen. Windows leaves
 * DTR/RTS on when it exits, but turns the interrupt off: the mouse is
 * ours again then.
 */
static int other_driver(void)
{
	return (ser_powered() && (u.ier & 0x01) && (u.mcr & 0x08)) ||
		(PC && cpu_in_pm(PC));
}

static int8_t clamp8(int32_t v)
{
	if (v > 127) return 127;
	if (v < -128) return -128;
	return (int8_t)v;
}

/* host side: build packets, hand bytes to the UART faster than 1200 baud, see below */
static void ser_pump(uint32_t now)
{
	if (!ser_powered())
		return;
	/* CP0 wraps every ~43 s: a ser_next left from long ago would look like
	 * up to 21 s in the future and the mouse would stand still that long.
	 * It is never more than ~10 ms ahead: anything else is stale. */
	if ((int32_t)(ser_next - now) > (int32_t)(CP0_HZ / 50u))
		ser_next = now;
	/* a real mouse buffers nothing: motion the driver did not take while
	 * the guest was busy must not come later as one long jump */
	if (ser_dx > 1024) ser_dx = 1024;
	if (ser_dx < -1024) ser_dx = -1024;
	if (ser_dy > 1024) ser_dy = 1024;
	if (ser_dy < -1024) ser_dy = -1024;
	if (ser_r == ser_w && (ser_dx || ser_dy || ser_btn != ser_btn_sent))
	{
		int8_t dx = clamp8(ser_dx), dy = clamp8(ser_dy);
		uint8_t b0 = (uint8_t)(0x40 |
			((ser_btn & 1) ? 0x20 : 0) | ((ser_btn & 2) ? 0x10 : 0) |
			(((uint8_t)dy >> 4) & 0x0C) | (((uint8_t)dx >> 6) & 0x03));
		ser_queue(b0);
		ser_queue((uint8_t)(dx & 0x3F));
		ser_queue((uint8_t)(dy & 0x3F));
		ser_dx -= dx;
		ser_dy -= dy;
		ser_btn_sent = ser_btn;
	}
	if (!u.dr && ser_r != ser_w && (int32_t)(now - ser_next) >= 0)
	{
		u.rbr = ser_q[ser_r];
		ser_r = (uint8_t)((ser_r + 1u) % SER_QLEN);
		u.dr = 1;
		ser_dr_t = now;
		ser_rx_n++;
		ser_next = now + CP0_HZ / 500u;	/* 2 ms a byte (1200 baud would be
			 * 8.3 ms): drivers read each byte on IRQ4 and do not time the
			 * line; ~160 packets/s instead of 40 keep the 100/s reports of
			 * the PS/2 mouse apart (no merged jumps), less lag in Windows */
		uart_irq_update();
	}
	else if (u.dr && (now - ser_dr_t) > (CP0_HZ / 1000u) * SER_STALL_MS)
	{
		/* only when the interrupt path is on: with IER.RDA or OUT2 off, or
		 * IRQ4 masked in the 8259, the driver polls or is gone (e.g. Windows
		 * exited and left the UART set up) and nobody waits for IRQ4 */
		int on = (u.mcr & 0x08) && (u.ier & 0x01) && !(at.pic_imr & 0x10);
		if (on && ser_stall_n < SER_STALL_LOGS)
		{
			ser_stall_n++;
			printf("MOUSE stall #%u: byte %02X unread %ums ier=%02X mcr=%02X"
				" irr=%02X isr=%02X imr=%02X IF=%u vec0C=%04X:%04X at %04X:%04X"
				" rx=%lu rd=%lu touch=%lu -> %s\r\n",
				(unsigned)ser_stall_n, (unsigned)u.rbr,
				(unsigned)((now - ser_dr_t) / (CP0_HZ / 1000u)),
				(unsigned)u.ier, (unsigned)u.mcr,
				(unsigned)at.pic_irr, (unsigned)at.pic_isr, (unsigned)at.pic_imr,
				(unsigned)((PC->flags & F_IF) ? 1 : 0),
				(unsigned)cpu_read16(0x0Cu * 4u + 2u), (unsigned)cpu_read16(0x0Cu * 4u),
				(unsigned)PC->cs, (unsigned)PC->ip,
				(unsigned long)ser_rx_n, (unsigned long)ser_rd_n,
				(unsigned long)touch_n,
				"IRQ4 again");
		}
		ser_dr_t = now;
		if (on)
			AT_RaiseIRQ(4);
	}
}

int Mouse_SerialIn(uint16_t port, uint8_t *v)
{
	if (port < COM1_BASE || port > COM1_BASE + 7u)
		return 0;
	switch (port - COM1_BASE)
	{
		case 0:
			if (u.lcr & 0x80)
				*v = u.dll;
			else
			{
				*v = u.rbr;
				if (u.dr)
					ser_rd_n++;
				u.dr = 0;
				uart_irq_update();
			}
			break;
		case 1:
			*v = (u.lcr & 0x80) ? u.dlm : u.ier;
			break;
		case 2:		/* IIR: highest pending source, reading clears THRE */
			if ((u.ier & 0x01) && u.dr)
				*v = 0x04;
			else if ((u.ier & 0x02) && u.thre_int)
			{
				*v = 0x02;
				u.thre_int = 0;
				uart_irq_update();
			}
			else
				*v = 0x01;
			break;
		case 3: *v = u.lcr; break;
		case 4: *v = u.mcr; break;
		case 5: *v = (uint8_t)(0x60 | u.dr); break;	/* THRE+TEMT, DR */
		case 6:
			if (u.mcr & 0x10)	/* loopback: DTR->DSR, RTS->CTS, OUT1->RI, OUT2->DCD */
				*v = (uint8_t)(((u.mcr & 0x01) ? 0x20 : 0) | ((u.mcr & 0x02) ? 0x10 : 0) |
					((u.mcr & 0x04) ? 0x40 : 0) | ((u.mcr & 0x08) ? 0x80 : 0));
			else
				*v = 0x30;		/* CTS + DSR: mouse attached */
			break;
		default: *v = u.scr; break;
	}
	return 1;
}

int Mouse_SerialOut(uint16_t port, uint8_t v)
{
	if (port < COM1_BASE || port > COM1_BASE + 7u)
		return 0;
	switch (port - COM1_BASE)
	{
		case 0:
			if (u.lcr & 0x80)
				u.dll = v;
			else
			{
				if (u.mcr & 0x10)
				{
					u.rbr = v;	/* loopback: what is sent comes back */
					u.dr = 1;
				}
				u.thre_int = 1;	/* transmitter empty again at once */
				uart_irq_update();
			}
			break;
		case 1:
			if (u.lcr & 0x80)
				u.dlm = v;
			else
			{
				u.ier = (uint8_t)(v & 0x0F);
				if (u.ier & 0x02)
					u.thre_int = 1;
				uart_irq_update();
			}
			break;
		case 3: u.lcr = v; break;
		case 4:
		{
			uint8_t old = u.mcr;
			u.mcr = (uint8_t)(v & 0x1F);
			if (ser_powered() && !((old & 0x02) && !(old & 0x10)))
				ser_mouse_reset();
			uart_irq_update();
			break;
		}
		case 7: u.scr = v; break;
		default: break;
	}
	return 1;
}

/* ---------------------------------------------------------------------
 * Display geometry: where the guest picture is on the 480x320 TFT
 * ------------------------------------------------------------------- */
static void picture_geom(int *y0, int *h_tft, int *h_guest)
{
	if (EGA_IsActive())
	{
		int ch = EGA_CharHeight();
		*h_guest = EGA_Rows() * ch;			/* 200 or 350 */
		if (*h_guest >= 350) { *y0 = 0;  *h_tft = 320; }
		else                 { *y0 = 10; *h_tft = 300; }
	}
	else
	{
		*y0 = 35;
		*h_tft = 250;
		*h_guest = 200;
	}
}

static int text_mode(void)
{
	return !EGA_IsActive() && !CGA_IsGraphics();
}

static int16_t clamp16(int v, int lo, int hi)
{
	if (v < lo) return (int16_t)lo;
	if (v > hi) return (int16_t)hi;
	return (int16_t)v;
}

/* ---------------------------------------------------------------------
 * Text-mode software cursor (AND screen mask, XOR cursor mask)
 * ------------------------------------------------------------------- */
static void cursor_hide(void)
{
	uint8_t *p;
	if (!m.drawn || !PC || !PC->cga)
		return;
	p = &PC->cga[(uint32_t)m.drawn_idx * 2u];
	/* restore only if the program did not overwrite the cell meanwhile */
	if ((uint16_t)(p[0] | (p[1] << 8)) == m.drawn_word)
	{
		p[0] = (uint8_t)m.saved_word;
		p[1] = (uint8_t)(m.saved_word >> 8);
	}
	m.drawn = 0;
}

static void cursor_show(void)
{
	int cols, col, row;
	uint8_t *p;
	uint16_t w;
	if (m.drawn || m.show < 0 || m.disabled || !text_mode() || !PC || !PC->cga ||
		other_driver())
		return;
	cols = CGA_Cols();
	col = m.x / (640 / cols);
	row = m.y / 8;
	if (col >= cols || row >= 25)
		return;
	if (m.cond_on && m.x >= m.cond_x0 && m.x <= m.cond_x1 &&
		m.y >= m.cond_y0 && m.y <= m.cond_y1)
		return;		/* fn 10h: the program draws there */
	m.drawn_idx = (uint16_t)(row * cols + col);
	p = &PC->cga[(uint32_t)m.drawn_idx * 2u];
	m.saved_word = (uint16_t)(p[0] | (p[1] << 8));
	w = (uint16_t)((m.saved_word & m.scr_mask) ^ m.cur_mask);
	p[0] = (uint8_t)w;
	p[1] = (uint8_t)(w >> 8);
	m.drawn_word = w;
	m.drawn = 1;
}

/* graphics pointer: pixel coordinates of the current mode */
static int gfx_mode(int *shift)
{
	if (EGA_IsActive())
	{
		*shift = (EGA_Cols() * 8 <= 320) ? 1 : 0;	/* 0Dh: virtual 640 -> 320 */
		return 1;
	}
	if (CGA_IsGraphics())
	{
		*shift = (CGA_GetMode() == VMODE_640x200_2) ? 0 : 1;
		return 1;
	}
	return 0;
}

static int gfx_visible(void)
{
	int sh;
	if (m.show < 0 || m.disabled || other_driver() || !gfx_mode(&sh))
		return 0;
	if (m.cond_on && m.x >= m.cond_x0 && m.x <= m.cond_x1 &&
		m.y >= m.cond_y0 && m.y <= m.cond_y1)
		return 0;
	return 1;
}

int Mouse_GfxRow(int y, int16_t *x0, uint16_t *scr, uint16_t *cur)
{
	int sh, top, r;
	if (!gfx_visible() || !gfx_mode(&sh))
		return 0;
	top = m.y - m.hot_y;
	r = y - top;
	if (r < 0 || r > 15)
		return 0;
	*x0 = (int16_t)((m.x >> sh) - m.hot_x);
	*scr = m.g_scr[r];
	*cur = m.g_cur[r];
	return 1;
}

/* the EGA renderer redraws only changed lines: old and new pointer rows */
static void gfx_update(void)
{
	int ny = gfx_visible() ? m.y - m.hot_y : -1;
	if (!EGA_IsActive())
	{
		g_drawn_y = (int16_t)ny;
		return;
	}
	if (ny == g_drawn_y && (ny < 0 || m.x == g_drawn_x))
		return;
	g_drawn_x = m.x;
	/* only the 16x16 area of the old and the new pointer is redrawn */
	if (g_drawn_y >= 0)
		EGA_MarkPtr(g_drawn_y, g_drawn_y + 15, g_drawn_px, g_drawn_px + 15);
	if (ny >= 0)
	{
		int sh = 0;
		(void)gfx_mode(&sh);
		g_drawn_px = (int16_t)((m.x >> sh) - m.hot_x);
		EGA_MarkPtr(ny, ny + 15, g_drawn_px, g_drawn_px + 15);
	}
	g_drawn_y = (int16_t)ny;
}

static void cursor_update(void)
{
	cursor_hide();
	cursor_show();
	gfx_update();
}

/* ---------------------------------------------------------------------
 * State changes
 * ------------------------------------------------------------------- */
static void set_ranges_for_mode(void)
{
	int y0, ht, hg;
	picture_geom(&y0, &ht, &hg);
	m.minx = 0;
	m.maxx = 639;
	m.miny = 0;
	m.maxy = (int16_t)(hg - 1);
}

static void mouse_reset(void)
{
	cursor_hide();
	memset(&m, 0, sizeof(m));
	set_ranges_for_mode();
	m.x = (int16_t)((m.maxx + 1) / 2);
	m.y = (int16_t)((m.maxy + 1) / 2);
	m.show = -1;
	m.ratio_x = 8;
	m.ratio_y = 16;
	m.scr_mask = 0x77FF;
	m.cur_mask = 0x7700;
	m.sens_x = m.sens_y = 50;
	m.sens_dbl = 50;
	m.dbl_speed = 64;
	memcpy(m.g_scr, arrow_scr, sizeof(m.g_scr));
	memcpy(m.g_cur, arrow_cur, sizeof(m.g_cur));
	gfx_update();	/* old pointer off the screen */
}

/* Mickey counters (fn 0Bh, SI/DI of the event handler) follow the raw
 * motion, as with a real mouse driver - not the cursor, which stops at the
 * range edges. Programs that keep their own cursor and only read fn 0Bh
 * (P-CAD) otherwise see the motion stop wherever our hidden cursor hit
 * 639 / 349, out of step with theirs. px/py in guest pixels. */
static void add_mickeys(int px, int py)
{
	int32_t qx, qy;
	m.mfrac_x += (int32_t)px * (int32_t)m.ratio_x;
	m.mfrac_y += (int32_t)py * (int32_t)m.ratio_y;
	qx = m.mfrac_x / 8;
	qy = m.mfrac_y / 8;
	m.mfrac_x -= qx * 8;
	m.mfrac_y -= qy * 8;
	if (qx || qy)
	{
		m.mick_x = (int16_t)(m.mick_x + qx);
		m.mick_y = (int16_t)(m.mick_y + qy);
		m.ev_pending |= 0x01;	/* "moved", even when the cursor is at an edge */
	}
}

static void move_to(int nx, int ny)
{
	int16_t ox = m.x, oy = m.y;
	m.x = clamp16(nx, m.minx, m.maxx);
	m.y = clamp16(ny, m.miny, m.maxy);
	if (m.x != ox || m.y != oy)
	{
		m.ev_pending |= 0x01;
		cursor_update();
	}
}

/* touchpad: finger moved by (dx,dy) TFT pixels */
static void move_rel(int dx, int dy)
{
	int y0, ht, hg, px, py;
	picture_geom(&y0, &ht, &hg);
	(void)y0;
	/* 1:1 with the picture on the panel: 480 TFT px = 640 guest px */
	m.frac_x += (int32_t)dx * 256 * 640 / 480;
	m.frac_y += (int32_t)dy * 256 * hg / ht;
	px = (int)(m.frac_x / 256);
	py = (int)(m.frac_y / 256);
	m.frac_x -= (int32_t)px * 256;
	m.frac_y -= (int32_t)py * 256;
	ser_dx += px;		/* serial mouse: 1 count per guest pixel */
	ser_dy += py;
	if (px || py)
	{
		add_mickeys(px, py);
		move_to(m.x + px, m.y + py);
	}
}

/* pen: put the cursor under the finger */
static void move_abs(int tx, int ty)
{
	int y0, ht, hg;
	int nx, ny;
	picture_geom(&y0, &ht, &hg);
	nx = tx * 640 / 480;
	ny = (ty - y0) * hg / ht;
	ser_dx += nx - m.x;	/* serial mouse is relative: send the jump */
	ser_dy += ny - m.y;
	add_mickeys(nx - m.x, ny - m.y);
	move_to(nx, ny);
}

static void set_buttons(uint8_t nb)
{
	ser_btn = nb;
	int b;
	for (b = 0; b < 2; b++)
	{
		uint8_t bit = (uint8_t)(1u << b);
		if ((nb & bit) && !(m.buttons & bit))
		{
			m.press_cnt[b]++;
			m.press_x[b] = m.x;
			m.press_y[b] = m.y;
			m.ev_pending |= (uint8_t)(b ? 0x08 : 0x02);
		}
		else if (!(nb & bit) && (m.buttons & bit))
		{
			m.rel_cnt[b]++;
			m.rel_x[b] = m.x;
			m.rel_y[b] = m.y;
			m.ev_pending |= (uint8_t)(b ? 0x10 : 0x04);
		}
	}
	m.buttons = nb;
}

/* physical PS/2 mouse (KeyBoard.c): counts with +x right, +y down; one count
 * moves the cursor one guest pixel, like the touchpad. Goes to INT 33h and to
 * the serial mouse on COM1 (Windows) together with the touch panel. */
/*
 * The serial mouse on COM1 (Windows, own drivers) gets the raw counts:
 * those drivers apply their own speed curve, as with a real mouse.
 * The INT 33h pointer follows the counts scaled by the sensitivity (fn 1Ah,
 * 50 = 1:1) and a speed curve: slow motion 1:1 for exact pointing, faster
 * 1.5x, fast 2x. The step is the double-speed threshold (fn 13h, default
 * 64 mickeys/s) / 16 = 4 counts per report (the PS/2 mouse reports 100/s).
 * Mickeys (fn 0Bh, handler SI/DI) stay raw, as with the real driver.
 */
static int32_t ext_fx, ext_fy;	/* scaled remainders, x50 */

static int ext_scale(int d, uint16_t sens, int dbl, int32_t *frac)
{
	int32_t v, q;
	int ad = d < 0 ? -d : d;
	if (sens > 100u)
		sens = 100u;
	v = (int32_t)d * (sens ? sens : 1u);
	if (dbl && ad >= 2 * dbl)
		v *= 2;
	else if (dbl && ad >= dbl)
		v = v * 3 / 2;
	*frac += v;
	q = *frac / 50;
	*frac -= q * 50;
	return (int)q;
}

void Mouse_ExtMotion(int dx, int dy, uint8_t buttons)
{
	ser_dx += dx;
	ser_dy += dy;
	if (dx || dy)
	{
		int dbl = (int)(m.dbl_speed / 16u);
		int px, py;
		if (dbl < 2)
			dbl = 2;
		if (m.dbl_speed >= 0x7FFFu)
			dbl = 0;		/* "never double" */
		add_mickeys(dx, dy);
		px = ext_scale(dx, m.sens_x, dbl, &ext_fx);
		py = ext_scale(dy, m.sens_y, dbl, &ext_fy);
		if (px || py)
			move_to(m.x + px, m.y + py);
	}
	if ((uint8_t)(buttons & 3u) != m.buttons)
		set_buttons((uint8_t)(buttons & 3u));
}

/* ---------------------------------------------------------------------
 * Host: touch panel -> mouse
 * ------------------------------------------------------------------- */
void Mouse_Init(void)
{
	mode_pen = 0;
	mouse_reset();
}

void Mouse_ToggleMode(void)
{
	mode_pen ^= 1;
	printf("Mouse: %s mode\r\n", mode_pen ? "pen (cursor under the finger)"
		: "touchpad (drag to move, tap = click)");
}

/* MS-DOS points "unused" vectors, INT 33h included, at its own IRET while
 * it boots. A real MOUSE.COM, loaded after DOS, takes INT 33h back; our
 * driver lives in the BIOS, so do the same whenever the vector points at an
 * IRET. A real mouse driver loaded by the user is not an IRET: kept. */
static void keep_int33_vector(void)
{
	uint16_t off = cpu_read16(0x33u * 4u);
	uint16_t seg = cpu_read16(0x33u * 4u + 2u);
	if (seg >= 0xF000u)
		return;
	if (cpu_read8(seg_phys(seg, off)) == 0xCF)
	{
		cpu_write16(0x33u * 4u, BIOS_STUB_IP(0x33));
		cpu_write16(0x33u * 4u + 2u, 0xF000);
	}
}

void Mouse_Poll(void)
{
	static uint8_t was, moved, maxpts, drag, click_up;
	static int lx, ly, sx, sy;
	static uint32_t t0, t_click;
	uint32_t now = _CP0_GET_COUNT();
	const uint32_t ms = CP0_HZ / 1000u;

	keep_int33_vector();
	ser_pump(now);
	if (m.drawn && other_driver())
		cursor_hide();		/* Windows / a COM1 mouse driver took over */
	gfx_update();

	if (click_up && (int32_t)(now - t_click) >= 0)
	{
		click_up = 0;
		set_buttons(0);
	}

	if (MSG_Touch.Stat == TOUCH_PRESSED)
	{
		int x = MSG_Touch.X[0];
		touch_n++;
		int y = MSG_Touch.Y[0];
		int pts = Touch_Reg_Struct.points & 0x0F;
		if (!was)
		{
			was = 1;
			lx = sx = x;
			ly = sy = y;
			t0 = now;
			moved = 0;
			drag = 0;
			maxpts = (uint8_t)pts;
			if (mode_pen)
				move_abs(x, y);
		}
		else
		{
			if (pts > maxpts)
				maxpts = (uint8_t)pts;
			if (pts <= 1)
			{
				int dx = x - lx, dy = y - ly;
				lx = x;
				ly = y;
				if (x - sx > MOVE_SLOP_PX || sx - x > MOVE_SLOP_PX ||
					y - sy > MOVE_SLOP_PX || sy - y > MOVE_SLOP_PX)
					moved = 1;
				if (moved || drag)
				{
					if (mode_pen)
						move_abs(x, y);
					else if (dx || dy)
						move_rel(dx, dy);
				}
			}
			else
			{
				lx = x;		/* second finger: primary point may jump */
				ly = y;
			}
			if (!moved && !drag && maxpts < 2 && now - t0 > HOLD_MS * ms)
			{
				drag = 1;	/* press and hold: left button down */
				set_buttons((uint8_t)(m.buttons | 1));
			}
		}
	}
	else if (was)
	{
		was = 0;
		if (drag)
			set_buttons((uint8_t)(m.buttons & ~1));
		else if ((!moved || maxpts >= 2) && now - t0 < (TAP_MAX_MS + 60u) * ms)
		{
			/* tap: one finger = left click, two fingers = right click */
			set_buttons(maxpts >= 2 ? 0x02 : 0x01);
			click_up = 1;
			t_click = now + CLICK_MS * ms;
		}
	}

	if ((m.ev_pending & m.ev_mask) && (m.ev_seg || m.ev_off))
		AT_ATTENTION();		/* let XT_Tick call the program's handler */
}

/* ---------------------------------------------------------------------
 * Event handler (INT 33h fn 0Ch / 14h) delivery
 * ------------------------------------------------------------------- */
int Mouse_EventReady(void)
{
	return (m.ev_pending & m.ev_mask) && (m.ev_seg || m.ev_off) && !m.in_handler;
}

/* CPU reached a marker in the soft-ROM call routine */
void Mouse_RomHook(uint16_t ip)
{
	State286 *c = cpu286;
	if (ip == MOUSE_ROM_FILL_IP)
	{
		/* registers as the Microsoft driver passes them */
		c->ax = (uint16_t)(m.ev_pending & m.ev_mask);
		c->bx = m.buttons;
		c->cx = (uint16_t)m.x;
		c->dx = (uint16_t)m.y;
		c->si = (uint16_t)m.mick_x;
		c->di = (uint16_t)m.mick_y;
		m.ev_pending = 0;
		m.in_handler = 1;
	}
	else if (ip == MOUSE_ROM_DONE_IP)
	{
		m.in_handler = 0;
		if (m.ev_pending & m.ev_mask)
			AT_ATTENTION();
	}
}

static void set_handler(uint16_t mask, uint16_t seg, uint16_t off)
{
	m.ev_mask = mask;
	m.ev_seg = seg;
	m.ev_off = off;
	m.ev_pending = 0;
	AT_RomSetMouseHandler(seg, off);
}

/* ---------------------------------------------------------------------
 * Guest: INT 33h
 * ------------------------------------------------------------------- */
/* HostLink: pointer position, buttons, show counter, who draws it */
void Mouse_GetState(int *x, int *y, int *buttons, int *show, int *flags)
{
	int sh;
	*x = m.x;
	*y = m.y;
	*buttons = m.buttons;
	*show = m.show;
	*flags = (other_driver() ? 1 : 0) | (gfx_visible() ? 2 : 0) |
		(m.drawn ? 4 : 0) | (ser_powered() ? 8 : 0) | (gfx_mode(&sh) ? 16 : 0);
}

void Mouse_SerDebug(void)
{
	printf("COM1 q=%u/%u dx=%ld dy=%ld dr=%u rbr=%02X ier=%02X mcr=%02X lcr=%02X"
		" irq=%u imr=%02X irr=%02X isr=%02X rx=%lu rd=%lu next=%ldms\r\n",
		(unsigned)ser_r, (unsigned)ser_w, (long)ser_dx, (long)ser_dy,
		(unsigned)u.dr, (unsigned)u.rbr, (unsigned)u.ier, (unsigned)u.mcr,
		(unsigned)u.lcr, (unsigned)u.irq_line, (unsigned)at.pic_imr,
		(unsigned)at.pic_irr, (unsigned)at.pic_isr,
		(unsigned long)ser_rx_n, (unsigned long)ser_rd_n,
		(long)((int32_t)(ser_next - _CP0_GET_COUNT()) / (int32_t)(CP0_HZ / 1000u)));
}

void Mouse_VideoModeChanged(void)
{
	m.drawn = 0;			/* VRAM was cleared: nothing to restore */
	g_drawn_y = -1;
	set_ranges_for_mode();
	m.x = clamp16(m.x, m.minx, m.maxx);
	m.y = clamp16(m.y, m.miny, m.maxy);
}

void Mouse_Int33(void)
{
	State286 *c = cpu286;
	uint16_t fn = c->ax;
	int b;

	switch (fn)
	{
		case 0x00:	/* reset + status */
		case 0x21:	/* software reset */
			mouse_reset();
			AT_RomSetMouseHandler(0, 0);
			c->ax = 0xFFFF;
			c->bx = 2;
			break;
		case 0x01:	/* show cursor (also ends a fn 10h area) */
			m.cond_on = 0;
			if (m.show < 0)
				m.show++;
			cursor_show();
			gfx_update();
			break;
		case 0x02:	/* hide cursor */
			cursor_hide();
			m.show--;
			gfx_update();
			break;
		case 0x03:	/* position and buttons */
			c->bx = m.buttons;
			c->cx = (uint16_t)m.x;
			c->dx = (uint16_t)m.y;
			break;
		case 0x04:	/* set position */
			m.x = clamp16((int16_t)c->cx, m.minx, m.maxx);
			m.y = clamp16((int16_t)c->dx, m.miny, m.maxy);
			m.frac_x = m.frac_y = 0;
			ext_fx = ext_fy = 0;
			cursor_update();
			break;
		case 0x05:	/* button press data */
			b = (c->bx == 1) ? 1 : 0;
			c->ax = m.buttons;
			c->bx = m.press_cnt[b];
			c->cx = (uint16_t)m.press_x[b];
			c->dx = (uint16_t)m.press_y[b];
			m.press_cnt[b] = 0;
			break;
		case 0x06:	/* button release data */
			b = (c->bx == 1) ? 1 : 0;
			c->ax = m.buttons;
			c->bx = m.rel_cnt[b];
			c->cx = (uint16_t)m.rel_x[b];
			c->dx = (uint16_t)m.rel_y[b];
			m.rel_cnt[b] = 0;
			break;
		case 0x07:	/* horizontal range */
		case 0x08:	/* vertical range */
		{
			int16_t lo = (int16_t)c->cx, hi = (int16_t)c->dx;
			if (lo > hi) { int16_t t = lo; lo = hi; hi = t; }
			if (fn == 0x07) { m.minx = lo; m.maxx = hi; }
			else            { m.miny = lo; m.maxy = hi; }
			move_to(m.x, m.y);	/* clamp into the new range */
			break;
		}
		case 0x09:	/* graphics cursor: BX,CX hot spot, ES:DX 16+16 words */
		{
			uint32_t a = seg_phys(c->es, c->dx);
			int i;
			for (i = 0; i < 16; i++)
			{
				m.g_scr[i] = cpu_read16(a + (uint32_t)i * 2u);
				m.g_cur[i] = cpu_read16(a + 32u + (uint32_t)i * 2u);
			}
			m.hot_x = (int16_t)c->bx;
			m.hot_y = (int16_t)c->cx;
			if (m.hot_x < -16) m.hot_x = -16;
			if (m.hot_x > 16)  m.hot_x = 16;
			if (m.hot_y < -16) m.hot_y = -16;
			if (m.hot_y > 16)  m.hot_y = 16;
			if (EGA_IsActive() && g_drawn_y >= 0)
				EGA_MarkRows(g_drawn_y, g_drawn_y + 15);
			g_drawn_x = -32768;	/* new hot spot: recompute the drawn area */
			gfx_update();
			break;
		}
		case 0x10:	/* conditional off: hide while inside CX,DX-SI,DI */
			m.cond_x0 = (int16_t)c->cx;
			m.cond_y0 = (int16_t)c->dx;
			m.cond_x1 = (int16_t)c->si;
			m.cond_y1 = (int16_t)c->di;
			m.cond_on = 1;
			cursor_hide();
			cursor_show();
			gfx_update();
			break;
		case 0x13:	/* double speed threshold, mickeys/s (0 = 64) */
			m.dbl_speed = c->dx ? c->dx : 64u;
			break;
		case 0x1F:	/* disable driver: ES:BX = old INT 33h (ours) */
			cursor_hide();
			m.disabled = 1;
			gfx_update();
			c->ax = 0x001F;
			c->es = 0xF000;
			c->bx = BIOS_STUB_IP(0x33);
			break;
		case 0x20:	/* enable driver */
			m.disabled = 0;
			cursor_show();
			gfx_update();
			c->ax = 0xFFFF;
			break;
		case 0x26:	/* maximum virtual coordinates */
			c->bx = m.disabled ? 0xFFFF : 0;
			c->cx = 639;
			c->dx = (uint16_t)m.maxy;
			if (c->dx < 199)
				c->dx = 199;
			break;
		case 0x2A:	/* pointer state: AX show counter, BX/CX hot spot, DX type */
			c->ax = (uint16_t)(int16_t)m.show;
			c->bx = (uint16_t)m.hot_x;
			c->cx = (uint16_t)m.hot_y;
			c->dx = 3;		/* PS/2 */
			break;
		case 0x0A:	/* text cursor: BX=0 software (masks CX/DX) */
			if (c->bx == 0)
			{
				cursor_hide();
				m.scr_mask = c->cx;
				m.cur_mask = c->dx;
				cursor_show();
			}
			break;
		case 0x0B:	/* motion counters (mickeys) since last call */
			c->cx = (uint16_t)m.mick_x;
			c->dx = (uint16_t)m.mick_y;
			m.mick_x = 0;
			m.mick_y = 0;
			break;
		case 0x0C:	/* set event handler: CX mask, ES:DX */
			set_handler(c->cx, c->es, c->dx);
			break;
		case 0x0F:	/* mickey/pixel ratio */
			if (c->cx) m.ratio_x = c->cx;
			if (c->dx) m.ratio_y = c->dx;
			break;
		case 0x14:	/* swap event handlers */
		{
			uint16_t om = m.ev_mask, os = m.ev_seg, oo = m.ev_off;
			set_handler(c->cx, c->es, c->dx);
			c->cx = om;
			c->es = os;
			c->dx = oo;
			break;
		}
		case 0x15:	/* save-state buffer size */
			c->bx = 64;
			break;
		case 0x1A:	/* set sensitivity (0..100, 50 = normal) */
			m.sens_x = c->bx;
			m.sens_y = c->cx;
			m.sens_dbl = c->dx;
			break;
		case 0x1C:	/* interrupt rate: PS/2 mouse reports at its own rate */
			break;
		case 0x1B:	/* get sensitivity */
			c->bx = m.sens_x;
			c->cx = m.sens_y;
			c->dx = m.sens_dbl;
			break;
		case 0x1D:	/* set display page */
			m.page = c->bx;
			break;
		case 0x1E:	/* get display page */
			c->bx = m.page;
			break;
		case 0x24:	/* driver version / type */
			c->bx = 0x0626;		/* 6.26 */
			c->cx = 0x0400;		/* PS/2 type, no IRQ */
			break;
		default:	/* 09h graphics cursor, 10h, 13h, 16h/17h ... */
			break;
	}
}
