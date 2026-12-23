#include <string.h>
#include <stdio.h>
#include <xc.h>
#include "bios_hle.h"
#include "pc_at.h"
#include "cga.h"
#include "ega.h"
#include "mouse.h"
#include "disk_at.h"
#include "ems.h"
#include "286/i286.h"
#include "286/i286_pm.h"
#include "Sound.h"
#include "PSRAM/aps6404l.h"
#include "Board.h"

#define AH() ((uint8_t)(cpu286->ax >> 8))
#define AL() ((uint8_t)(cpu286->ax))
#define BH() ((uint8_t)(cpu286->bx >> 8))
#define BL() ((uint8_t)(cpu286->bx))
#define CH() ((uint8_t)(cpu286->cx >> 8))
#define CL() ((uint8_t)(cpu286->cx))
#define DH() ((uint8_t)(cpu286->dx >> 8))
#define DL() ((uint8_t)(cpu286->dx))

#define SET_AH(v) (cpu286->ax = (cpu286->ax & 0x00FFu) | ((uint16_t)(uint8_t)(v) << 8))
#define SET_AL(v) (cpu286->ax = (cpu286->ax & 0xFF00u) | (uint8_t)(v))
#define SET_AX(v) (cpu286->ax = (uint16_t)(v))

static uint8_t disk_last_status;
static uint8_t bda_keep_screen;		/* AT_BiosInitBDA: do not clear the text */

static void bda_w8(uint16_t off, uint8_t v)
{
	if (cpu286->mem_size > (uint32_t)(0x400 + off))
		cpu286->memory[0x400 + off] = v;
}

static uint8_t bda_r8(uint16_t off)
{
	if (cpu286->mem_size > (uint32_t)(0x400 + off))
		return cpu286->memory[0x400 + off];
	return 0;
}

static void bda_w16(uint16_t off, uint16_t v)
{
	bda_w8(off, (uint8_t)v);
	bda_w8(off + 1, (uint8_t)(v >> 8));
}

static uint16_t bda_r16(uint16_t off)
{
	return (uint16_t)bda_r8(off) | ((uint16_t)bda_r8(off + 1) << 8);
}

/* =====================================================================
 * Keyboard BIOS: INT 9 (scan code -> BDA buffer) and INT 16h
 * BDA: 17h shift flags, 18h key-down flags, 19h Alt+keypad accumulator,
 *      1Ah head, 1Ch tail, 1Eh..3Dh buffer, 71h Ctrl+Break flag,
 *      80h/82h buffer start/end (AT extension, honoured if set).
 * =================================================================== */

#define KF_RSHIFT  0x01
#define KF_LSHIFT  0x02
#define KF_CTRL    0x04
#define KF_ALT     0x08
#define KF_SCROLL  0x10
#define KF_NUM     0x20
#define KF_CAPS    0x40
#define KF_INS     0x80

/* XT HLE action requested by a BIOS service (see AT_BiosHLEAction) */
static uint8_t hle_action;

static uint8_t kbd_e0;		/* previous code was E0 */
static uint8_t kbd_break;	/* Ctrl+Break pending -> INT 1Bh */

/* scan 00..39h: unshifted and shifted ASCII (0 = none / special) */
static const char kb_norm[0x3A] =
{
	0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 8, 9,
	'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 13, 0, 'a', 's',
	'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\', 'z', 'x', 'c', 'v',
	'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' '
};
static const char kb_shift[0x3A] =
{
	0, 27, '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', 8, 0,
	'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', 13, 0, 'A', 'S',
	'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~', 0, '|', 'Z', 'X', 'C', 'V',
	'B', 'N', 'M', '<', '>', '?', 0, '*', 0, ' '
};
/* keypad 47h..53h with NumLock: digits */
static const char kb_pad[13] =
{
	'7', '8', '9', '-', '4', '5', '6', '+', '1', '2', '3', '0', '.'
};

static uint16_t kbuf_start(void)
{
	uint16_t s = bda_r16(0x80);
	return s ? s : 0x1E;
}

static uint16_t kbuf_end(void)
{
	uint16_t e = bda_r16(0x82);
	return e ? e : 0x3E;
}

static int kbuf_put(uint8_t ascii, uint8_t scan)
{
	uint16_t tail = bda_r16(0x1C);
	uint16_t next = (uint16_t)(tail + 2u);
	if (next >= kbuf_end())
		next = kbuf_start();
	if (next == bda_r16(0x1A))
		return 0;	/* buffer full (real BIOS beeps) */
	bda_w16(tail, (uint16_t)(((uint16_t)scan << 8) | ascii));
	bda_w16(0x1C, next);
	return 1;
}

static int kbuf_empty(void)
{
	return bda_r16(0x1A) == bda_r16(0x1C);
}

static uint16_t kbuf_peek(void)
{
	return bda_r16(bda_r16(0x1A));
}

static uint16_t kbuf_get(void)
{
	uint16_t head = bda_r16(0x1A);
	uint16_t w = bda_r16(head);
	head = (uint16_t)(head + 2u);
	if (head >= kbuf_end())
		head = kbuf_start();
	bda_w16(0x1A, head);
	return w;
}

/* Compatibility for host code that wants to inject a ready key */
void AT_KbdPut(uint8_t ascii, uint8_t scan)
{
	(void)kbuf_put(ascii, scan);
}

int AT_KbdHasKey(void)
{
	return !kbuf_empty();
}

int AT_KbdBreakPending(void)
{
	return kbd_break;
}

int AT_KbdTakeBreak(void)
{
	if (!kbd_break)
		return 0;
	kbd_break = 0;
	return 1;
}

/* One scan code from port 60h -> shift state / BDA buffer (IBM XT BIOS) */
static void kbd_process(uint8_t code)
{
	uint8_t f = bda_r8(0x17);
	uint8_t f2 = bda_r8(0x18);
	uint8_t sc = (uint8_t)(code & 0x7F);
	int up = (code & 0x80) != 0;
	int ext = kbd_e0;
	int shift, caps_num;
	uint8_t ascii = 0, scan = sc;

	kbd_e0 = 0;
	if (code == 0xE0)
	{
		kbd_e0 = 1;
		return;
	}

	/* ---- modifiers and locks ---- */
	switch (sc)
	{
		case 0x2A:	/* Left Shift (E0 2A = fake shift of grey keys) */
		case 0x36:	/* Right Shift */
			if (ext)
				return;
			if (up)
				f &= (uint8_t)~(sc == 0x2A ? KF_LSHIFT : KF_RSHIFT);
			else
				f |= (sc == 0x2A ? KF_LSHIFT : KF_RSHIFT);
			bda_w8(0x17, f);
			return;
		case 0x1D:	/* Ctrl */
			if (up) f &= (uint8_t)~KF_CTRL; else f |= KF_CTRL;
			bda_w8(0x17, f);
			return;
		case 0x38:	/* Alt: releasing it emits an Alt+keypad code */
			if (up)
			{
				f &= (uint8_t)~KF_ALT;
				if (bda_r8(0x19))
				{
					(void)kbuf_put(bda_r8(0x19), 0);
					bda_w8(0x19, 0);
				}
			}
			else
				f |= KF_ALT;
			bda_w8(0x17, f);
			return;
		case 0x3A:	/* Caps Lock */
		case 0x45:	/* Num Lock */
		{
			uint8_t bit = (sc == 0x3A) ? KF_CAPS : KF_NUM;
			if (up)
				f2 &= (uint8_t)~bit;
			else if (!(f2 & bit))
			{
				f2 |= bit;
				f ^= bit;
			}
			bda_w8(0x17, f);
			bda_w8(0x18, f2);
			return;
		}
		case 0x46:	/* Scroll Lock; Ctrl+Scroll (or E0 46) = Break */
			if (up)
			{
				f2 &= (uint8_t)~KF_SCROLL;
				bda_w8(0x18, f2);
				return;
			}
			if ((f & KF_CTRL) || ext)
			{
				bda_w16(0x1A, kbuf_start());	/* flush */
				bda_w16(0x1C, kbuf_start());
				bda_w8(0x71, 0x80);
				(void)kbuf_put(0, 0);
				kbd_break = 1;
				AT_ATTENTION();
				return;
			}
			if (!(f2 & KF_SCROLL))
			{
				f2 |= KF_SCROLL;
				f ^= KF_SCROLL;
			}
			bda_w8(0x17, f);
			bda_w8(0x18, f2);
			return;
		default:
			break;
	}
	if (up)
	{
		if (sc == 0x52)
			bda_w8(0x18, (uint8_t)(f2 & ~KF_INS));
		return;
	}

	shift = (f & (KF_LSHIFT | KF_RSHIFT)) != 0;

	/* ---- Ctrl+Alt+Del ---- */
	if ((f & (KF_CTRL | KF_ALT)) == (KF_CTRL | KF_ALT) && sc == 0x53)
	{
		hle_action = 2;		/* CS:IP replaced: do not IRET */
		AT_WarmBoot();
		return;
	}

	/* ---- keypad 47h..53h ---- */
	if (sc >= 0x47 && sc <= 0x53 && sc != 0x4A && sc != 0x4E)
	{
		caps_num = ((f & KF_NUM) != 0) ^ shift;
		if (!ext && (f & KF_ALT))
		{
			/* Alt + keypad digits: decimal character code */
			char d = kb_pad[sc - 0x47];
			if (d >= '0' && d <= '9')
				bda_w8(0x19, (uint8_t)(bda_r8(0x19) * 10u + (uint8_t)(d - '0')));
			return;
		}
		if (!ext && caps_num && !(f & KF_CTRL))
			ascii = (uint8_t)kb_pad[sc - 0x47];
		else if (f & KF_CTRL)
		{
			switch (sc)
			{
				case 0x4B: scan = 0x73; break;
				case 0x4D: scan = 0x74; break;
				case 0x4F: scan = 0x75; break;
				case 0x51: scan = 0x76; break;
				case 0x47: scan = 0x77; break;
				case 0x49: scan = 0x84; break;
				default: return;
			}
		}
		else if (sc == 0x4C)
			return;		/* keypad 5 without NumLock */
		if (sc == 0x52 && !ascii)
		{
			if (f2 & KF_INS)
				return;	/* typematic repeat of Ins does not toggle */
			bda_w8(0x18, (uint8_t)(f2 | KF_INS));
			bda_w8(0x17, (uint8_t)(f ^ KF_INS));
		}
		(void)kbuf_put(ascii, scan);
		return;
	}

	/* ---- function keys ---- */
	if ((sc >= 0x3B && sc <= 0x44) || sc == 0x57 || sc == 0x58)
	{
		int n = (sc >= 0x57) ? 10 + (sc - 0x57) : sc - 0x3B;	/* 0..11 */
		if (n < 10)
		{
			if (f & KF_ALT)        scan = (uint8_t)(0x68 + n);
			else if (f & KF_CTRL)  scan = (uint8_t)(0x5E + n);
			else if (shift)        scan = (uint8_t)(0x54 + n);
			else                   scan = (uint8_t)(0x3B + n);
		}
		else
		{
			n -= 10;
			if (f & KF_ALT)        scan = (uint8_t)(0x8B + n);
			else if (f & KF_CTRL)  scan = (uint8_t)(0x89 + n);
			else if (shift)        scan = (uint8_t)(0x87 + n);
			else                   scan = (uint8_t)(0x85 + n);
		}
		(void)kbuf_put(0, scan);
		return;
	}

	/* ---- grey keypad keys behind E0 ---- */
	if (ext)
	{
		if (sc == 0x1C) { (void)kbuf_put((f & KF_CTRL) ? 10 : 13, 0x1C); return; }
		if (sc == 0x35) { (void)kbuf_put('/', 0x35); return; }
		return;		/* PrtSc, Win, Menu ... */
	}

	/* ---- main block ---- */
	if (sc == 0x56)		/* 102nd key */
	{
		(void)kbuf_put(shift ? '|' : '\\', sc);
		return;
	}
	if (sc == 0x4A || sc == 0x4E)	/* keypad - + */
	{
		(void)kbuf_put(sc == 0x4A ? '-' : '+', sc);
		return;
	}
	if (sc >= sizeof(kb_norm))
		return;

	if (f & KF_ALT)
	{
		if (sc >= 0x02 && sc <= 0x0D)
			scan = (uint8_t)(0x78 + (sc - 0x02));	/* Alt+1..0,-,= */
		else if (!((sc >= 0x10 && sc <= 0x19) || (sc >= 0x1E && sc <= 0x26) ||
			(sc >= 0x2C && sc <= 0x32)))
			return;
		(void)kbuf_put(0, scan);
		return;
	}
	if (f & KF_CTRL)
	{
		char c = kb_norm[sc];
		if (c >= 'a' && c <= 'z')
			ascii = (uint8_t)(c - 'a' + 1);
		else switch (sc)
		{
			case 0x01: ascii = 27; break;
			case 0x03: ascii = 0; break;	/* Ctrl+2 = NUL */
			case 0x07: ascii = 0x1E; break;	/* Ctrl+6 */
			case 0x0C: ascii = 0x1F; break;	/* Ctrl+- */
			case 0x0E: ascii = 0x7F; break;	/* Ctrl+BS */
			case 0x1A: ascii = 0x1B; break;
			case 0x1B: ascii = 0x1D; break;
			case 0x1C: ascii = 0x0A; break;	/* Ctrl+Enter */
			case 0x2B: ascii = 0x1C; break;
			case 0x39: ascii = ' '; break;
			default: return;
		}
		(void)kbuf_put(ascii, scan);
		return;
	}

	ascii = (uint8_t)(shift ? kb_shift[sc] : kb_norm[sc]);
	if ((f & KF_CAPS) && ((ascii >= 'a' && ascii <= 'z') || (ascii >= 'A' && ascii <= 'Z')))
		ascii ^= 0x20;	/* Caps Lock inverts letters only */
	if (ascii == 0 && sc != 0x0F)
		return;			/* modifiers / unused codes */
	(void)kbuf_put(ascii, scan);	/* Shift+Tab: ascii 0, scan 0Fh */
}

/* INT 9: IRQ1 handler of the BIOS */
static void int09(void)
{
	uint8_t code = AT_In8(0x60);
	/* acknowledge like the IBM BIOS: pulse PPI port B bit 7 */
	AT_Out8(0x61, (uint8_t)(at.ppi_b | 0x80));
	AT_Out8(0x61, (uint8_t)(at.ppi_b & 0x7F));
	kbd_process(code);
	at.pic_isr &= (uint8_t)~0x02;	/* EOI */
	AT_ATTENTION();
}

uint8_t AT_BiosHLEAction(void)
{
	uint8_t a = hle_action;
	hle_action = 0;
	return a;
}

void AT_BiosInstallIVT(void)
{
	int i;
	for (i = 0; i < 256; i++)
	{
		/* Unique stub IP per vector — see BIOS_STUB_IP / CALL FAR HLE */
		cpu_write16((uint32_t)i * 4u, BIOS_STUB_IP(i));
		cpu_write16((uint32_t)i * 4u + 2u, 0xF000);
	}
	/* INT1E → diskette parameter table in soft ROM */
	cpu_write16(0x1Eu * 4u, BIOS_DPT_IP);
	cpu_write16(0x1Eu * 4u + 2u, 0xF000);
	/* INT1F → 8x8 chars 128..255, INT43 → 8x8 graphics font (EGA ROM) */
	cpu_write16(0x1Fu * 4u, EGA_FONT8HI_SEG_OFF);
	cpu_write16(0x1Fu * 4u + 2u, 0xF000);
	cpu_write16(0x43u * 4u, EGA_FONT8_SEG_OFF);
	cpu_write16(0x43u * 4u + 2u, 0xF000);
}

void AT_BiosInitBDA(void)
{
	uint16_t kb;

	memset(&cpu286->memory[0x400], 0, 0x100);
	/* equipment: video bits 4-5 = 00 (EGA with its own BIOS);
	 * floppy count set in INT19 after mounts */
	bda_w16(0x10, 0x0201);	/* + bits 9-11: one serial port (COM1) */
	bda_w16(0x00, 0x03F8);	/* COM1 base address */
	kb = (uint16_t)(cpu286->mem_size / 1024u);
	if (kb > 640)
		kb = 640;
	bda_w16(0x13, kb);
	bda_w8(0x49, 3);		/* video mode */
	bda_w16(0x4A, 80);		/* columns */
	bda_w16(0x4E, 0);		/* page offset */
	bda_w16(0x50, 0);		/* cursor pos page 0 */
	bda_w8(0x60, 0x07);		/* cursor end */
	bda_w8(0x61, 0x06);		/* cursor start */
	bda_w8(0x62, 0);		/* active page */
	bda_w16(0x63, 0x03D4);	/* CRTC port */
	bda_w8(0x84, 24);		/* rows-1 */
	bda_w8(0x85, 14);		/* EGA: character height */
	bda_w8(0x87, 0x20);		/* EGA info: 128 KB, EGA is the active display */
	bda_w8(0x88, 0x09);		/* EGA switches: enhanced color display */
	bda_w16(0x1A, 0x001E);	/* kbd buffer head */
	bda_w16(0x1C, 0x001E);	/* kbd buffer tail */
	bda_w16(0x80, 0x001E);	/* kbd buffer start (AT field) */
	bda_w16(0x82, 0x003E);	/* kbd buffer end */
	disk_last_status = 0;
	CGA_SetMode((uint8_t)(VMODE_80x25_COLOR | (bda_keep_screen ? 0x80 : 0)));
}

bool AT_BiosIsHLEVector(int int_num)
{
	uint16_t seg = cpu_read16((uint32_t)int_num * 4u + 2u);
	return seg >= 0xF000;
}

/* ---- POST memory test (mandatory, IBM-like "xxx KB OK") ---- */

#define POST_SKIP_LO   0x0600u	/* keep IVT + BDA */
#define POST_CHUNK     256u
#define POST_STEP_KB   16u

/* Boot imitation speed: every POST and diskette-boot pause is scaled by
 * BOOT_PACE_PCT (100 = original pacing; 42 makes the whole boot to VC half as long, 12 s -> 6 s). */
#ifndef BOOT_PACE_PCT
#define BOOT_PACE_PCT  42u
#endif
static void post_delay_ms(unsigned ms);
static void post_pace_ms(unsigned ms)
{
	post_delay_ms(ms * BOOT_PACE_PCT / 100u);
}

static void post_delay_ms(unsigned ms)
{
	unsigned long ticks = (unsigned long)ms * (GetSystemClock() / 2u / 1000u);
	unsigned long t0 = _CP0_GET_COUNT();
	while ((_CP0_GET_COUNT() - t0) < ticks);
}

/* ---- POST screen: 80x25 text, CP437 box drawing ------------------------
 *  0..6  header: "PC AT" block logo + title (blue, double frame)
 *  8..11 memory test, extended (XMS), expanded (EMS), video
 * 13..20 System Configuration table
 * 21/22  hint + boot source, 24 status bar (images on the SD card)
 */

#include "Versions.h"		/* Ver_SW: defined there, used only here */
static void cursor_set(int page, int row, int col);

#define POST_ROW_MEM   8
/* Keep the POST screen while DOS boots from the (paced) diskette: MS-DOS
 * sets text mode 3 again when its console driver starts, which would blank
 * the table for the whole slow load. The first set-mode to the text mode
 * already on screen after POST is ignored; the flag is cleared then, on any
 * other mode set and when the paced diskette boot ends. */
static uint8_t post_keep;
uint8_t at_post_boot;
static uint16_t fdd_boot_left;		/* paced diskette sectors left (int13) */
/* INT 16h "key available?" polls with an empty buffer and no disk access in
 * between: DOS 3.30 at its prompt polls AH=01 and calls AH=00 only after a
 * key arrived, so a boot that ends at the bare DOS prompt (no program in
 * AUTOEXEC) would keep the POST screen until a key press. */
static uint16_t post_idle_polls;
#define POST_IDLE_POLLS 500u
/* the last line DOS printed while its output was dropped (the prompt),
 * shown again when the boot ends at the idle prompt */
static char post_last_line[80];
static uint8_t post_last_len;
static uint8_t  fdd_boot_armed;		/* set by POST: pace the next boot only */
/* pacing, so the screen can be read: memory count per 16 KB step, each
 * further line, each table row, and the final pause before booting */
#define POST_MS_STEP   60u
#define POST_MS_LINE   300u
#define POST_MS_ROW    150u
#define POST_MS_FINAL  2500u
#define POST_COL_VAL   23

static void post_fill(int row, int col, int n, uint8_t ch, uint8_t attr)
{
	char b[81];
	if (n <= 0)
		return;
	if (n > 80)
		n = 80;
	memset(b, (char)ch, (size_t)n);
	b[n] = 0;
	AT_CGA_PutString(row, col, b, attr);
}

/* frame: single (0) or double (1) lines */
static void post_box(int r0, int c0, int r1, int c1, uint8_t attr, int dbl)
{
	uint8_t h = dbl ? 0xCD : 0xC4, v = dbl ? 0xBA : 0xB3;
	char c[2] = { 0, 0 };
	int r;
	c[0] = (char)(dbl ? 0xC9 : 0xDA); AT_CGA_PutString(r0, c0, c, attr);
	c[0] = (char)(dbl ? 0xBB : 0xBF); AT_CGA_PutString(r0, c1, c, attr);
	c[0] = (char)(dbl ? 0xC8 : 0xC0); AT_CGA_PutString(r1, c0, c, attr);
	c[0] = (char)(dbl ? 0xBC : 0xD9); AT_CGA_PutString(r1, c1, c, attr);
	post_fill(r0, c0 + 1, c1 - c0 - 1, h, attr);
	post_fill(r1, c0 + 1, c1 - c0 - 1, h, attr);
	c[0] = (char)v;
	for (r = r0 + 1; r < r1; r++)
	{
		AT_CGA_PutString(r, c0, c, attr);
		AT_CGA_PutString(r, c1, c, attr);
	}
}

/* header (logo + title) and the first label; values come later */
static void post_screen_start(void)
{
	/* "PC AT" in block characters: DB full, DF upper half, DC lower half */
	static const char *const logo[3] =
	{
		"\xDB\xDF\xDF\xDB \xDB\xDF\xDF\xDF   \xDB\xDF\xDF\xDB \xDF\xDF\xDB\xDF\xDF",
		"\xDB\xDC\xDC\xDB \xDB      \xDB\xDC\xDC\xDB   \xDB  ",
		"\xDB    \xDB\xDC\xDC\xDC   \xDB  \xDB   \xDB  "
	};
	char line[48];
	int r;

	CGA_SetMode(VMODE_80x25_COLOR);
	for (r = 0; r <= 6; r++)
		post_fill(r, 0, 80, ' ', 0x1F);
	post_box(0, 0, 6, 79, 0x1B, 1);
	for (r = 0; r < 3; r++)
		AT_CGA_PutString(2 + r, 4, logo[r], 0x1E);
	AT_CGA_PutString(1, 33, "PC/AT-32 Emulator BIOS", 0x1F);
	sprintf(line, "Version %s   HLE ROM, Soft BIOS", Ver_SW);
	AT_CGA_PutString(2, 33, line, 0x17);
	sprintf(line, "PIC32MZ2048EFH  %u MHz  %s", (unsigned)(GetSystemClock() / 1000000ul),
		APS6404L_Ok() ? "+ 8 MB PSRAM" : "(no PSRAM)");
	AT_CGA_PutString(3, 33, line, 0x17);
	AT_CGA_PutString(4, 33, "CPU: 80286, real + protected mode", 0x17);

	AT_CGA_PutString(POST_ROW_MEM, 2, "Memory Test        :", 0x07);
}

static void post_show_kb(uint16_t kb, int ok)
{
	char line[24];

	if (ok)
		sprintf(line, "%4uK", (unsigned)kb);
	else
		sprintf(line, "MEMORY ERROR");
	AT_CGA_PutString(POST_ROW_MEM, POST_COL_VAL, line, ok ? 0x0F : 0x4F);
	CGA_RefreshFrame();
}

/* size / geometry text of one image */
static void post_disk_text(uint8_t drv, char *out)
{
	uint32_t s = AT_DiskSectors(drv);
	if (!AT_DiskIsOpen(drv))
	{
		strcpy(out, "None");
		return;
	}
	if (AT_DiskIsHDD(drv))
	{
		uint16_t c, h, n;
		AT_DiskGeom(drv, &c, &h, &n);
		sprintf(out, "%luM  %u/%u/%u", (unsigned long)((s + 1024u) / 2048u),
			(unsigned)c, (unsigned)h, (unsigned)n);
		return;
	}
	if (s >= 2880u)
		strcpy(out, "1.44M");
	else if (s >= 2400u)
		strcpy(out, "1.2M");
	else if (s >= 1440u)
		strcpy(out, "720K");
	else
		sprintf(out, "%luK", (unsigned long)(s / 2u));
	strcat(out, "  ");
	strcat(out, AT_DiskName(drv));
}

/* one "label : value" line below the memory test, then a pause */
static void post_line(int row, const char *label, const char *value, uint8_t attr)
{
	char l[24];
	sprintf(l, "%-19s:", label);
	AT_CGA_PutString(row, 2, l, 0x07);
	AT_CGA_PutString(row, POST_COL_VAL, value, attr);
	CGA_RefreshFrame();
	post_pace_ms(POST_MS_LINE);
}

/* everything after the memory test */
static void post_screen_finish(uint16_t kb)
{
	static const char *const key[5] =
		{ "Diskette Drive A", "Diskette Drive B", "Hard Disk 0  (C:)",
		  "Hard Disk 1  (D:)", "Base Memory" };
	static const char *const key2[5] =
		{ "Display Type", "Serial Port", "Keyboard", "Pointing", "Sound" };
	static const char *const val2[5] =
		{ "EGA / CGA", "3F8h  Mouse", "PS/2 + Micro-80", "Touch panel", "PC Speaker" };
	static const uint8_t drv[4] = { 0, 1, AT_DISK_HDD, AT_DISK_HDD2 };
	int psram = cpu286->use_psram && APS6404L_Ok();
	char line[48];
	int i;

	AT_DiskOpenImages();	/* idempotent; INT 19h reuses the open images */
	AT_CGA_PutString(POST_ROW_MEM, POST_COL_VAL + 5, " OK", 0x0F);
	CGA_RefreshFrame();
	post_pace_ms(POST_MS_LINE);
	if (psram)
		sprintf(line, "%luK  XMS (INT 15h, HIMEM)",
			(unsigned long)(APS6404L_XMS_BYTES / 1024u));
	post_line(9, "Extended Memory", psram ? line : "None", psram ? 0x0F : 0x0C);
	if (psram)
		sprintf(line, "%luK PSRAM  (LIM EMS 4.0)",
			(unsigned long)((PSRAM_CHIP_BYTES - (APS6404L_XMS_BASE + APS6404L_XMS_BYTES)) / 1024u));
	post_line(10, "Expanded Memory", psram ? line : "None", psram ? 0x0F : 0x0C);
	sprintf(line, "EGA %uK, Enhanced Color", (unsigned)EGA_MemKB());
	post_line(11, "Video Adapter", line, 0x0F);

	post_box(13, 2, 20, 77, 0x03, 0);
	AT_CGA_PutString(13, 30, " System Configuration ", 0x0B);
	for (i = 0; i < 5; i++)
	{
		sprintf(line, "%-18s:", key[i]);
		AT_CGA_PutString(14 + i, 4, line, 0x07);
		if (i < 4)
			post_disk_text(drv[i], line);
		else
			sprintf(line, "%uK", (unsigned)kb);
		AT_CGA_PutString(14 + i, 24, line, 0x0E);
		sprintf(line, "%-13s:", key2[i]);
		AT_CGA_PutString(14 + i, 43, line, 0x07);
		AT_CGA_PutString(14 + i, 58, val2[i], 0x0E);
		CGA_RefreshFrame();
		post_pace_ms(POST_MS_ROW);
	}

	AT_CGA_PutString(21, 2, "CC+UC+RUS or Ctrl+Alt+Del: restart", 0x08);
	if (AT_DiskIsOpen(0))
		AT_CGA_PutString(22, 2, "Booting from diskette A: ...", 0x07);
	else if (AT_DiskIsOpen(AT_DISK_HDD))
		AT_CGA_PutString(22, 2, "Booting from hard disk C: ...", 0x07);
	else
		AT_CGA_PutString(22, 2, "No boot disk image on the SD card", 0x0C);

	/* status bar: images found on the SD card */
	post_fill(24, 0, 80, ' ', 0x70);
	strcpy(line, "SD:");
	for (i = 0; i < 4; i++)
		if (AT_DiskIsOpen(drv[i]) && strlen(line) + strlen(AT_DiskName(drv[i])) + 2 < sizeof(line))
		{
			strcat(line, " ");
			strcat(line, AT_DiskName(drv[i]));
		}
	AT_CGA_PutString(24, 1, line, 0x70);
	CGA_RefreshFrame();
}

static int post_fill_chunk(uint32_t addr, uint8_t *buf, uint32_t len, uint8_t pat_base)
{
	uint32_t i;
	for (i = 0; i < len; i++)
		buf[i] = (uint8_t)(pat_base ^ (uint8_t)((addr + i) & 0xFFu));
	return 0;
}

static int post_write_chunk(uint32_t addr, const uint8_t *buf, uint32_t len)
{
	while (len)
	{
		uint32_t n = len;
		if (addr < cpu286->mem_internal)
		{
			if (addr + n > cpu286->mem_internal)
				n = cpu286->mem_internal - addr;
			memcpy(&cpu286->memory[addr], buf, n);
		}
		else if (cpu286->use_psram && addr < cpu286->mem_size)
		{
			if (addr + n > cpu286->mem_size)
				n = cpu286->mem_size - addr;
			APS6404L_Write(addr, buf, n);
		}
		else
		{
			uint32_t i;
			for (i = 0; i < n; i++)
				cpu_write8(addr + i, buf[i]);
		}
		addr += n;
		buf += n;
		len -= n;
	}
	return 0;
}

static int post_read_chunk(uint32_t addr, uint8_t *buf, uint32_t len)
{
	while (len)
	{
		uint32_t n = len;
		if (addr < cpu286->mem_internal)
		{
			if (addr + n > cpu286->mem_internal)
				n = cpu286->mem_internal - addr;
			memcpy(buf, &cpu286->memory[addr], n);
		}
		else if (cpu286->use_psram && addr < cpu286->mem_size)
		{
			if (addr + n > cpu286->mem_size)
				n = cpu286->mem_size - addr;
			APS6404L_Read(addr, buf, n);
		}
		else
		{
			uint32_t i;
			for (i = 0; i < n; i++)
				buf[i] = cpu_read8(addr + i);
		}
		addr += n;
		buf += n;
		len -= n;
	}
	return 0;
}

static int post_test_range(uint32_t start, uint32_t end, uint32_t *err_addr)
{
	static uint8_t wbuf[POST_CHUNK];
	static uint8_t rbuf[POST_CHUNK];
	uint32_t addr;
	uint32_t len;
	uint32_t i;
	const uint8_t pats[2] = { 0xAAu, 0x55u };
	int p;

	for (p = 0; p < 2; p++)
	{
		for (addr = start; addr < end; addr += POST_CHUNK)
		{
			len = POST_CHUNK;
			if (addr + len > end)
				len = end - addr;
			post_fill_chunk(addr, wbuf, len, pats[p]);
			post_write_chunk(addr, wbuf, len);
			post_read_chunk(addr, rbuf, len);
			for (i = 0; i < len; i++)
			{
				if (rbuf[i] != wbuf[i])
				{
					*err_addr = addr + i;
					return 0;
				}
			}
		}
	}
	return 1;
}

void AT_BiosPostMemTest(void)
{
	uint32_t total;
	uint32_t tested;
	uint32_t blk_end;
	uint32_t err = 0;
	uint16_t kb;
	uint16_t show_kb;

	if (!cpu286 || !PC)
		return;

	total = cpu286->mem_size;
	if (total < POST_SKIP_LO + POST_CHUNK)
		total = POST_SKIP_LO + POST_CHUNK;
	if (total > 640u * 1024u)
		total = 640u * 1024u;

	post_screen_start();
	post_show_kb(0, 1);

	tested = POST_SKIP_LO;
	while (tested < total)
	{
		blk_end = tested + (POST_STEP_KB * 1024u);
		if (blk_end > total)
			blk_end = total;

		if (!post_test_range(tested, blk_end, &err))
		{
			char e[40];
			post_show_kb(0, 0);
			sprintf(e, " at %05lX", (unsigned long)err);
			AT_CGA_PutString(POST_ROW_MEM, POST_COL_VAL + 12, e, 0x4F);
			CGA_RefreshFrame();
			printf("POST MEMORY ERROR at %05lX\r\n", (unsigned long)err);
			cpu286->hlt = 1;
			for (;;)
				CGA_RefreshFrame();
		}

		tested = blk_end;
		show_kb = (uint16_t)(tested / 1024u);
		post_show_kb(show_kb, 1);
		post_pace_ms(POST_MS_STEP);
	}

	kb = (uint16_t)(total / 1024u);
	bda_w16(0x13, kb);
	post_show_kb(kb, 1);
	post_screen_finish(kb);

	/* POST OK: one short beep, as on a real PC (tone from Timer4 runs
	 * during the delay, Speaker_Poll then switches it off) */
	Speaker_Beep();
	post_delay_ms(200);
	Speaker_Poll();
	printf("POST OK — %u KB\r\n", (unsigned)kb);

	/* Restore IVT/BDA after RAM patterns in tested area; low was skipped. */
	AT_BiosInstallIVT();
	bda_keep_screen = 1;
	AT_BiosInitBDA();
	bda_keep_screen = 0;
	/* boot messages go below the table and scroll it up, as on a real PC */
	cursor_set(0, 23, 0);
	CGA_RefreshFrame();
	post_keep = 1;
	at_post_boot = 1;
	post_idle_polls = 0;
	post_last_len = 0;
	fdd_boot_armed = 1;	/* power-on / reset: slow diskette boot (int19) */
	post_pace_ms(POST_MS_FINAL);	/* time to read the configuration table */
}

/* =====================================================================
 * INT 10h — video BIOS (CGA text/graphics path + EGA planar modes)
 * =================================================================== */

static int text_mode_now(void)
{
	return !EGA_IsActive() && !CGA_IsGraphics();
}

static int vid_cols(void)
{
	return EGA_IsActive() ? EGA_Cols() : CGA_Cols();
}

static int vid_rows(void)
{
	return EGA_IsActive() ? EGA_Rows() : CGA_Rows();
}

static void cursor_set(int page, int row, int col)
{
	bda_w16((uint16_t)(0x50 + (page & 7) * 2), (uint16_t)((row << 8) | col));
	if (!EGA_IsActive() && page == bda_r8(0x62))
	{
		int pos = row * CGA_Cols() + col;
		at.cga_cursor_hi = (uint8_t)(pos >> 8);
		at.cga_cursor_lo = (uint8_t)pos;
	}
}

/* ---- text mode (B8000, page 0 displayed) ---- */

static uint8_t *text_cell(int row, int col)
{
	int idx = (row * CGA_Cols() + col) * 2;
	if (idx < 0 || idx + 1 >= (int)CGA_MEM_SIZE)
		return 0;
	return &cpu286->cga[idx];
}

static void text_scroll(int up, int n, int r0, int c0, int r1, int c1, uint8_t attr)
{
	int rows = CGA_Rows(), cols = CGA_Cols();
	int r, c, h;
	if (r1 >= rows) r1 = rows - 1;
	if (c1 >= cols) c1 = cols - 1;
	if (r0 > r1 || c0 > c1)
		return;
	h = r1 - r0 + 1;
	if (n <= 0 || n > h)
		n = h;	/* 0 = clear window */
	for (r = 0; r < h - n; r++)
	{
		int dr = up ? r0 + r : r1 - r;
		int sr = up ? dr + n : dr - n;
		memmove(text_cell(dr, c0), text_cell(sr, c0), (size_t)(c1 - c0 + 1) * 2u);
	}
	for (r = 0; r < n; r++)
	{
		int dr = up ? r1 - r : r0 + r;
		for (c = c0; c <= c1; c++)
		{
			uint8_t *p = text_cell(dr, c);
			p[0] = ' ';
			p[1] = attr;
		}
	}
}

/* ---- CGA graphics modes 4/5 (320x200x4) and 6 (640x200x2) ----
 * Interleaved B8000: even lines at +0, odd lines at +2000h, 80 bytes/line.
 * A character cell is 8x8 pixels = 2 bytes (2 bpp) or 1 byte (1 bpp). */

static int cga_gfx_bpc(void)	/* bytes per character column */
{
	return (CGA_GetMode() == VMODE_640x200_2) ? 1 : 2;
}

static uint32_t cga_gfx_off(int y, int byte_x)
{
	return (uint32_t)((y & 1) * 0x2000 + (y >> 1) * 80 + byte_x);
}

static uint8_t cga_gfx_fill(uint8_t color)
{
	return (cga_gfx_bpc() == 1) ? ((color & 1) ? 0xFF : 0x00)
		: (uint8_t)((color & 3) * 0x55);
}

/* color bit7 = XOR, like the IBM BIOS */
static void cga_gfx_char(int col, int row, uint8_t ch, uint8_t color)
{
	int bpc = cga_gfx_bpc();
	int l;
	if (col < 0 || row < 0 || row >= 25 || col >= 80 / bpc)
		return;
	for (l = 0; l < 8; l++)
	{
		uint8_t g = cpu_read8(0xF0000u + EGA_FONT8_SEG_OFF + (uint32_t)ch * 8u + (uint32_t)l);
		uint32_t off = cga_gfx_off(row * 8 + l, col * bpc);
		if (bpc == 1)
		{
			uint8_t d = (color & 1) ? g : 0;
			if (color & 0x80)
				cpu286->cga[off] ^= d;
			else
				cpu286->cga[off] = d;
		}
		else
		{
			/* each font bit -> 2-bit pixel of color c */
			uint16_t w = 0;
			uint8_t c = (uint8_t)(color & 3);
			int b;
			for (b = 0; b < 8; b++)
				if (g & (0x80u >> b))
					w |= (uint16_t)c << (14 - 2 * b);
			if (color & 0x80)
			{
				cpu286->cga[off] ^= (uint8_t)(w >> 8);
				cpu286->cga[off + 1] ^= (uint8_t)w;
			}
			else
			{
				cpu286->cga[off] = (uint8_t)(w >> 8);
				cpu286->cga[off + 1] = (uint8_t)w;
			}
		}
	}
}

static void cga_gfx_scroll(int up, int n, int r0, int c0, int r1, int c1, uint8_t color)
{
	int bpc = cga_gfx_bpc();
	int cols = 80 / bpc;
	int h, y, w;
	uint8_t fill = cga_gfx_fill(color);
	if (r1 > 24) r1 = 24;
	if (c1 >= cols) c1 = cols - 1;
	if (r0 > r1 || c0 > c1)
		return;
	h = r1 - r0 + 1;
	if (n <= 0 || n > h)
		n = h;
	w = (c1 - c0 + 1) * bpc;
	for (y = 0; y < (h - n) * 8; y++)
	{
		int dy = up ? r0 * 8 + y : r1 * 8 + 7 - y;
		int sy = up ? dy + n * 8 : dy - n * 8;
		memmove(&cpu286->cga[cga_gfx_off(dy, c0 * bpc)],
			&cpu286->cga[cga_gfx_off(sy, c0 * bpc)], (size_t)w);
	}
	for (y = 0; y < n * 8; y++)
	{
		int dy = up ? (r1 - n + 1) * 8 + y : r0 * 8 + y;
		memset(&cpu286->cga[cga_gfx_off(dy, c0 * bpc)], fill, (size_t)w);
	}
}

/* Teletype: CR/LF/BS/BEL handled, scrolls page 0. In text mode the cell
 * keeps its attribute (attr < 0) like the IBM BIOS; graphics uses color. */
static void tty_out(uint8_t ch, int attr, int page)
{
	int cols = vid_cols(), rows = vid_rows();
	uint16_t cur = bda_r16((uint16_t)(0x50 + (page & 7) * 2));
	int row = cur >> 8;
	int col = cur & 0xFF;

	switch (ch)
	{
		case 0x07:			/* BEL */
			Speaker_Beep();
			return;
		case 0x08:
			if (col > 0)
				col--;
			break;
		case 0x0A:
			row++;
			break;
		case 0x0D:
			col = 0;
			break;
		default:
			if (EGA_IsActive())
				EGA_DrawChar(page, col, row, ch, (uint8_t)(attr < 0 ? 0x0F : attr));
			else if (CGA_IsGraphics())
				cga_gfx_char(col, row, ch, (uint8_t)(attr < 0 ? 0x03 : attr));
			else
			{
				uint8_t *p = text_cell(row, col);
				if (p)
				{
					p[0] = ch;
					if (attr >= 0)
						p[1] = (uint8_t)attr;
				}
			}
			if (++col >= cols)
			{
				col = 0;
				row++;
			}
			break;
	}
	if (row >= rows)
	{
		if (EGA_IsActive())
			EGA_Scroll(1, 1, 0, 0, rows - 1, cols - 1, 0);
		else if (CGA_IsGraphics())
			cga_gfx_scroll(1, 1, 0, 0, rows - 1, cols - 1, 0);
		else
		{
			uint8_t *p = text_cell(rows - 1, col < cols ? col : 0);
			text_scroll(1, 1, 0, 0, rows - 1, cols - 1, p ? p[1] : 0x07);
		}
		row = rows - 1;
	}
	cursor_set(page, row, col);
}

/* ---- CGA graphics pixels (modes 4..6, interleaved B8000) ---- */

static void cga_pixel(int x, int y, uint8_t color, int write, uint8_t *out)
{
	uint32_t off;
	int mode = CGA_GetMode();
	if (x < 0 || y < 0 || y >= 200)
		return;
	if (mode == VMODE_640x200_2)
	{
		uint8_t bit;
		if (x >= 640) return;
		off = (uint32_t)((y & 1) * 0x2000 + (y >> 1) * 80 + (x >> 3));
		bit = (uint8_t)(0x80u >> (x & 7));
		if (!write)
		{
			*out = (cpu286->cga[off] & bit) ? 1 : 0;
			return;
		}
		if (color & 0x80)
			cpu286->cga[off] ^= (color & 1) ? bit : 0;
		else if (color & 1)
			cpu286->cga[off] |= bit;
		else
			cpu286->cga[off] &= (uint8_t)~bit;
	}
	else
	{
		int sh;
		if (x >= 320) return;
		off = (uint32_t)((y & 1) * 0x2000 + (y >> 1) * 80 + (x >> 2));
		sh = 6 - ((x & 3) << 1);
		if (!write)
		{
			*out = (uint8_t)((cpu286->cga[off] >> sh) & 3);
			return;
		}
		if (color & 0x80)
			cpu286->cga[off] ^= (uint8_t)((color & 3) << sh);
		else
			cpu286->cga[off] = (uint8_t)((cpu286->cga[off] & ~(3u << sh)) |
				((color & 3u) << sh));
	}
}

static void set_vector(uint8_t n, uint16_t seg, uint16_t off)
{
	cpu_write16((uint32_t)n * 4u, off);
	cpu_write16((uint32_t)n * 4u + 2u, seg);
}

static void ega_bda_mode(uint8_t mode)
{
	int i;
	bda_w8(0x49, (uint8_t)(mode & 0x7F));
	bda_w16(0x4A, (uint16_t)EGA_Cols());
	bda_w16(0x4C, EGA_PageSize());
	bda_w16(0x4E, 0);
	for (i = 0; i < 8; i++)
		bda_w16((uint16_t)(0x50 + i * 2), 0);
	bda_w8(0x62, 0);
	bda_w8(0x84, (uint8_t)(EGA_Rows() - 1));
	bda_w8(0x85, (uint8_t)EGA_CharHeight());
	bda_w8(0x87, (uint8_t)(0x20 | (mode & 0x80)));	/* 128 KB, EGA active */
	/* graphics font for INT 10h text output in this mode */
	if (EGA_CharHeight() == 14)
		set_vector(0x43, 0xF000, EGA_FONT14_SEG_OFF);
	else
		set_vector(0x43, 0xF000, EGA_FONT8_SEG_OFF);
}

static void int10_set_mode(uint8_t al)
{
	if (EGA_SetMode(al))
	{
		ega_bda_mode(al);
		Mouse_VideoModeChanged();	/* ranges of the NEW mode */
		return;
	}
	EGA_Leave();
	EGA_TextFontBuiltin();		/* mode set reloads the ROM font */
	CGA_SetBlink(1);
	CGA_SetMode(al);
	bda_w16(0x4E, 0);
	bda_w8(0x62, 0);
	bda_w8(0x85, 14);
	bda_w8(0x87, (uint8_t)(0x20 | (al & 0x80)));
	set_vector(0x43, 0xF000, EGA_FONT8_SEG_OFF);
	cursor_set(0, 0, 0);
	Mouse_VideoModeChanged();
}

/* AH=11h — character generator */
static void int10_font(uint8_t al)
{
	switch (al)
	{
		case 0x00: case 0x10:	/* user font from ES:BP into plane 2 */
		{
			uint16_t n = cpu286->cx;
			uint16_t first = cpu286->dx;
			uint8_t h = BH();
			uint32_t src = seg_phys(cpu286->es, cpu286->bp);
			uint16_t i;
			int l;
			if (h == 0 || h > 32)
				break;
			for (i = 0; i < n && (uint32_t)first + i < 256u; i++)
				for (l = 0; l < h; l++)
					EGA_TextFontWrite((uint8_t)(first + i), l,
						cpu_read8(src + (uint32_t)i * h + (uint32_t)l));
			EGA_TextFontUser(h, first == 0 && n >= 256u);
			break;
		}
		case 0x01: case 0x11:	/* ROM 8x14 */
		case 0x02: case 0x12:	/* ROM 8x8 */
		case 0x04: case 0x14:	/* ROM 8x16 (VGA) */
			EGA_TextFontBuiltin();
			break;
		case 0x20:
			set_vector(0x1F, cpu286->es, cpu286->bp);
			break;
		case 0x21:
			set_vector(0x43, cpu286->es, cpu286->bp);
			break;
		case 0x22: case 0x24:
			set_vector(0x43, 0xF000, EGA_FONT14_SEG_OFF);
			break;
		case 0x23:
			set_vector(0x43, 0xF000, EGA_FONT8_SEG_OFF);
			break;
		case 0x30:			/* font information */
		{
			uint16_t seg = 0xF000, off = EGA_FONT14_SEG_OFF;
			switch (BH())
			{
				case 0: off = cpu_read16(0x1Fu * 4u); seg = cpu_read16(0x1Fu * 4u + 2u); break;
				case 1: off = cpu_read16(0x43u * 4u); seg = cpu_read16(0x43u * 4u + 2u); break;
				case 3: off = EGA_FONT8_SEG_OFF; break;
				case 4: off = EGA_FONT8HI_SEG_OFF; break;
				default: break;	/* 2, 5, 6 -> 8x14 */
			}
			cpu_set_seg_real(cpu286, 0, seg);
			cpu286->bp = off;
			cpu286->cx = bda_r8(0x85);
			cpu286->dx = (uint16_t)((cpu286->dx & 0xFF00u) | bda_r8(0x84));
			break;
		}
		default:
			break;
	}
}

/* AH=10h — palette */
static void int10_palette(uint8_t al)
{
	switch (al)
	{
		case 0x00: EGA_SetPalette(BL(), BH()); break;
		case 0x01: EGA_SetPalette(0x11, BH()); break;
		case 0x02:
		{
			uint32_t src = seg_phys(cpu286->es, cpu286->dx);
			uint8_t i;
			for (i = 0; i < 16; i++)
				EGA_SetPalette(i, cpu_read8(src + i));
			EGA_SetPalette(0x11, cpu_read8(src + 16));
			break;
		}
		case 0x03:
			EGA_SetBlink(BL() & 1);
			CGA_SetBlink(BL() & 1);
			break;
		case 0x07: cpu286->bx = (uint16_t)((cpu286->bx & 0x00FF) | ((uint16_t)EGA_GetPalette(BL() & 0x0F) << 8)); break;
		case 0x08: cpu286->bx = (uint16_t)((cpu286->bx & 0x00FF) | ((uint16_t)EGA_GetPalette(0x11) << 8)); break;
		default: break;
	}
}

/* AH=13h — write string */
static void int10_string(uint8_t al)
{
	int page = BH();
	uint16_t n = cpu286->cx;
	uint32_t src = seg_phys(cpu286->es, cpu286->bp);
	uint16_t save = bda_r16((uint16_t)(0x50 + (page & 7) * 2));
	int attr = BL();
	cursor_set(page, DH(), DL());
	while (n--)
	{
		uint8_t ch = cpu_read8(src++);
		if (al & 2)
			attr = cpu_read8(src++);
		tty_out(ch, attr, page);
	}
	if (!(al & 1))
		bda_w16((uint16_t)(0x50 + (page & 7) * 2), save);
}

/* End of the boot shown on the POST screen: clean text screen at once,
 * diskettes back to full speed, DOS output visible again. */
static void post_boot_end(void)
{
	at_post_boot = 0;
	post_idle_polls = 0;
	post_keep = 0;
	fdd_boot_left = 0;
	int10_set_mode(3);	/* clear screen, cursor home */
	CGA_RefreshFrame();
}

/* INT 21h AX=4B00 (EXEC) while the POST screen is kept: the first program
 * DOS starts other than COMMAND.COM (e.g. Volkov Commander from AUTOEXEC)
 * gets a clean text screen, as after a normal boot. */
void AT_BiosOnExec(uint32_t name_addr)
{
	char nm[80];
	unsigned i, n;
	if (!at_post_boot)
		return;
	for (n = 0; n < sizeof(nm) - 1u; n++)
	{
		char ch = (char)cpu_read8((name_addr + n) & 0xFFFFFu);
		if (!ch)
			break;
		nm[n] = (ch >= 'a' && ch <= 'z') ? (char)(ch - 32) : ch;
	}
	nm[n] = 0;
	i = (n >= 11u) ? n - 11u : 0u;
	if (strcmp(nm + i, "COMMAND.COM") == 0)
		return;		/* the shell itself (SYSINIT) */
	post_boot_end();
}

static void int10(void)
{
	uint8_t ah = AH();
	uint8_t al = AL();

	/* DOS boot messages (EMS driver, blank lines of AUTOEXEC) would scroll
	 * the POST table away: text output is dropped until the boot ends
	 * (first program started, or DOS waits for a key - see post_boot_end) */
	if (at_post_boot && (ah == 0x09 || ah == 0x0A || ah == 0x0E || ah == 0x13))
	{
		if (ah == 0x0E)
		{
			uint8_t ch = AL();
			if (ch == '\r' || ch == '\n')
				post_last_len = 0;
			else if (ch >= ' ' && post_last_len < sizeof(post_last_line))
				post_last_line[post_last_len++] = (char)ch;
		}
		return;
	}

	switch (ah)
	{
		case 0x00: /* set mode */
			if (post_keep && (al & 0x7F) == bda_r8(0x49) &&
				((al & 0x7F) == 2 || (al & 0x7F) == 3))
			{
				post_keep = 0;	/* once: the DOS console init (see post_keep) */
				break;
			}
			post_keep = 0;
			int10_set_mode(al);
			break;
		case 0x01: /* set cursor shape */
			bda_w8(0x60, CL());
			bda_w8(0x61, CH());
			break;
		case 0x02: /* set cursor pos */
			cursor_set(BH(), DH(), DL());
			break;
		case 0x03: /* get cursor */
			cpu286->dx = bda_r16((uint16_t)(0x50 + (BH() & 7) * 2));
			cpu286->cx = (uint16_t)(bda_r8(0x61) << 8) | bda_r8(0x60);
			break;
		case 0x05: /* set active page */
			bda_w8(0x62, al);
			if (EGA_IsActive())
			{
				uint16_t start = (uint16_t)(al * EGA_PageSize());
				EGA_SetStart(start);
				bda_w16(0x4E, start);
			}
			break;
		case 0x06: /* scroll up */
		case 0x07: /* scroll down */
			if (EGA_IsActive())
				EGA_Scroll(ah == 0x06, al, CH(), CL(), DH(), DL(), BH());
			else if (text_mode_now())
				text_scroll(ah == 0x06, al, CH(), CL(), DH(), DL(), BH());
			else
				cga_gfx_scroll(ah == 0x06, al, CH(), CL(), DH(), DL(), BH());
			break;
		case 0x08: /* read char/attr at cursor */
			if (text_mode_now())
			{
				uint16_t cur = bda_r16((uint16_t)(0x50 + (BH() & 7) * 2));
				uint8_t *p = text_cell(cur >> 8, cur & 0xFF);
				SET_AX(p ? ((uint16_t)p[1] << 8) | p[0] : 0);
			}
			else
				SET_AX(0);
			break;
		case 0x09: /* write char+attr, cursor does not move */
		case 0x0A: /* write char only */
		{
			uint16_t n = cpu286->cx;
			uint16_t cur = bda_r16((uint16_t)(0x50 + (BH() & 7) * 2));
			int row = cur >> 8, col = cur & 0xFF;
			int cols = vid_cols();
			while (n-- && row < vid_rows())
			{
				if (EGA_IsActive())
					EGA_DrawChar(BH(), col, row, al, BL());
				else if (CGA_IsGraphics())
					cga_gfx_char(col, row, al, BL());
				else
				{
					uint8_t *p = text_cell(row, col);
					if (p)
					{
						p[0] = al;
						if (ah == 0x09)
							p[1] = BL();
					}
				}
				if (++col >= cols)
				{
					col = 0;
					row++;
				}
			}
			break;
		}
		case 0x0B: /* CGA palette / background */
			if (BH() == 0)
			{
				uint8_t c = (uint8_t)(BL() & 0x0F);
				/* IRGB -> palette value: 200-line uses bit4 as intensity,
				 * 350-line uses the secondary rgb bits */
				uint8_t v = (EGA_IsActive() && EGA_CharHeight() == 14)
					? (uint8_t)((c & 7) | ((c & 8) ? 0x38 : 0))
					: (uint8_t)((c & 7) | ((c & 8) << 1));
				at.cga_color = (uint8_t)((at.cga_color & 0xE0) | (BL() & 0x1F));
				EGA_SetPalette(0x11, v);
				if (EGA_IsActive())
					EGA_SetPalette(0, v);
			}
			else
				at.cga_color = (uint8_t)((at.cga_color & ~0x20) | ((BL() & 1) << 5));
			break;
		case 0x0C: /* write pixel */
			if (EGA_IsActive())
				EGA_PutPixel(BH(), cpu286->cx, cpu286->dx, al);
			else if (CGA_IsGraphics())
				cga_pixel(cpu286->cx, cpu286->dx, al, 1, 0);
			break;
		case 0x0D: /* read pixel */
			if (EGA_IsActive())
				SET_AL(EGA_GetPixel(BH(), cpu286->cx, cpu286->dx));
			else if (CGA_IsGraphics())
			{
				uint8_t v = 0;
				cga_pixel(cpu286->cx, cpu286->dx, 0, 0, &v);
				SET_AL(v);
			}
			break;
		case 0x0E: /* teletype */
			/* graphics modes take the color from BL; text keeps the cell attr */
			tty_out(al, (EGA_IsActive() || CGA_IsGraphics()) ? BL() : -1, BH());
			break;
		case 0x0F: /* get mode */
			if (EGA_IsActive())
			{
				SET_AH((uint8_t)EGA_Cols());
				SET_AL(EGA_Mode());
			}
			else
			{
				SET_AH((uint8_t)CGA_Cols());
				SET_AL(CGA_GetMode());
			}
			cpu286->bx = (cpu286->bx & 0x00FF) | ((uint16_t)bda_r8(0x62) << 8);
			break;
		case 0x10: int10_palette(al); break;
		case 0x11: int10_font(al); break;
		case 0x12: /* alternate select */
			if (BL() == 0x10)
			{
				/* EGA info: 256 KB (BL=3) when upper plane halves are in
				 * PSRAM — Windows 3.0 EGA.DRV needs this for SaveScreenBitmap. */
				cpu286->bx = (EGA_MemKB() >= 256) ? 0x0003 : 0x0001;
				cpu286->cx = 0x0009;
			}
			break;
		case 0x13: int10_string(al); break;
		default:	/* incl. 1Ah: not a VGA -> AL unchanged */
			break;
	}
}

/* Diskette boot at the speed of a real drive, so the POST screen stays
 * readable: only the first FDD_BOOT_SECTORS sectors read from A: or B:
 * after INT 19h are paced; then diskettes and hard disks run at full speed. */
#define FDD_MS_SECTOR     8u
#define FDD_MS_TRACK      3u
#define FDD_MS_SETTLE     17u
#define FDD_BOOT_SECTORS  700u
static uint16_t fdd_cyl[2];
static uint8_t  fdd_last = 0xFF;		/* drive of the previous paced read */

static void fdd_boot_pace(uint8_t drv, uint16_t cyl, uint8_t n)
{
	unsigned ms;
	if (!fdd_boot_left || drv > 1)
		return;
	ms = (unsigned)n * FDD_MS_SECTOR;
	if (drv != fdd_last)
		ms += 100u;			/* other drive: motor spin-up / head load */
	fdd_last = drv;
	if (cyl != fdd_cyl[drv])
	{
		ms += FDD_MS_SETTLE + FDD_MS_TRACK *
			(unsigned)(cyl > fdd_cyl[drv] ? cyl - fdd_cyl[drv] : fdd_cyl[drv] - cyl);
		fdd_cyl[drv] = cyl;
	}
	fdd_boot_left = (uint16_t)(fdd_boot_left > n ? fdd_boot_left - n : 0);
	if (!fdd_boot_left)
		post_keep = 0;
	/* the main loop stands still during the wait: show what changed first */
	if (!EGA_IsActive())
		CGA_RefreshFrame();
	post_pace_ms(ms);
}

static void int13(void)
{
	uint8_t ah = AH();
	uint8_t dl = DL();
	uint16_t es = cpu286->es;
	uint16_t bx = cpu286->bx;
	uint8_t count = AL();
	uint16_t cyl = CH();
	uint8_t sect = CL() & 0x3F;
	uint8_t head = DH();
	uint32_t lba;
	uint16_t i;
	uint8_t buf[512];
	uint8_t nfl = AT_FloppyCount();
	uint8_t nhd = AT_HdCount();
	int drv = AT_DiskFromBiosDl(dl);
	int is_hd = (dl >= 0x80);

	post_idle_polls = 0;		/* DOS still loading: see POST_IDLE_POLLS */

	/*
	 * HDD only when HDD.IMG mounted. If absent, fail DL>=0x80 so
	 * Durlej/stock IO.SYS do not invent a broken fixed disk.
	 */
	if (drv < 0 || !AT_DiskIsOpen((uint8_t)drv))
	{
		disk_last_status = 0x01;
		SET_AH(0x01);
		cpu286->flags |= F_CF;
		return;
	}

	switch (ah)
	{
		case 0x00: /* reset */
			disk_last_status = 0;
			SET_AH(0);
			cpu286->flags &= ~F_CF;
			break;
		case 0x01: /* status */
			SET_AH(disk_last_status);
			if (disk_last_status)
				cpu286->flags |= F_CF;
			else
				cpu286->flags &= ~F_CF;
			break;
		case 0x02: /* read */
			if (count == 0 || sect == 0)
			{
				disk_last_status = 0x04;
				SET_AH(0x04);
				cpu286->flags |= F_CF;
				break;
			}
			cyl |= (uint16_t)((CL() & 0xC0) << 2);
			lba = AT_DiskCHSToLBA((uint8_t)drv, cyl, head, sect);
#if AT_TRACE
			printf("INT13 read C/H/S=%u/%u/%u n=%u LBA=%lu ES:BX=%04X:%04X DL=%02X\r\n",
				(unsigned)cyl, (unsigned)head, (unsigned)sect,
				(unsigned)count, (unsigned long)lba,
				(unsigned)es, (unsigned)bx, (unsigned)dl);
#endif
			/* buffer in MCU RAM: all sectors at once, straight into it
			 * (multi-block read on the card); else / on error: one by one */
			{
				uint8_t *hp = cpu_host_block(seg_phys(es, bx), (uint32_t)count * 512u);
				if (hp && AT_DiskReadLBA((uint8_t)drv, lba, hp, count))
					i = count;
				else
					i = 0;
			}
			for (; i < count; i++)
			{
				if (!AT_DiskReadLBA((uint8_t)drv, lba + i, buf, 1))
				{
					printf("INT13 read fail DL=%u LBA=%lu\r\n",
						(unsigned)dl, (unsigned long)(lba + i));
					disk_last_status = 0x04;
					SET_AH(0x04);
					SET_AL((uint8_t)i);
					cpu286->flags |= F_CF;
					return;
				}
				{
					uint16_t o;
					uint32_t base = seg_phys(es, bx) + (uint32_t)i * 512u;
					for (o = 0; o < 512; o++)
						cpu_write8(base + o, buf[o]);
				}
			}
			if (drv <= 1)
				fdd_boot_pace((uint8_t)drv, cyl, count);
			disk_last_status = 0;
			SET_AH(0);
			SET_AL(count);
			cpu286->flags &= ~F_CF;
			break;
		case 0x03: /* write */
			if (count == 0)
			{
				disk_last_status = 0x04;
				SET_AH(0x04);
				cpu286->flags |= F_CF;
				break;
			}
			cyl |= (uint16_t)((CL() & 0xC0) << 2);
			lba = AT_DiskCHSToLBA((uint8_t)drv, cyl, head, sect);
			{
				const uint8_t *hp = cpu_host_block(seg_phys(es, bx), (uint32_t)count * 512u);
				if (hp && AT_DiskWriteLBA((uint8_t)drv, lba, hp, count))
					i = count;
				else
					i = 0;
			}
			for (; i < count; i++)
			{
				uint16_t o;
				uint32_t base = seg_phys(es, bx) + (uint32_t)i * 512u;
				for (o = 0; o < 512; o++)
					buf[o] = cpu_read8(base + o);
				if (!AT_DiskWriteLBA((uint8_t)drv, lba + i, buf, 1))
				{
					AT_DiskFlush((uint8_t)drv);
					disk_last_status = 0x04;
					SET_AH(0x04);
					SET_AL((uint8_t)i);
					cpu286->flags |= F_CF;
					return;
				}
			}
			/* Push FatFs sector buffer + dir entry to the card now:
			 * power loss must not leave the image half-written. */
			if (!AT_DiskFlush((uint8_t)drv))
			{
				disk_last_status = 0x04;
				SET_AH(0x04);
				SET_AL(0);
				cpu286->flags |= F_CF;
				break;
			}
			if (drv <= 1)
				fdd_boot_pace((uint8_t)drv, cyl, count);
			disk_last_status = 0;
			SET_AH(0);
			SET_AL(count);
			cpu286->flags &= ~F_CF;
			break;
		case 0x08: /* get drive params */
		{
			uint16_t c, h, s;
			AT_DiskGeom((uint8_t)drv, &c, &h, &s);
			if (c)
				c--;
			SET_AH(0);
			SET_AL(0);
			cpu286->cx = (uint16_t)(((c & 0xFF) << 8) | (s & 0x3F) |
				((c >> 2) & 0xC0));
			if (is_hd)
			{
				/* DH=max head, DL=number of hard disks */
				if (nhd == 0)
					nhd = 1;
				cpu286->dx = (uint16_t)(((h ? (h - 1) : 0) << 8) | nhd);
			}
			else
			{
				/* DH=max head, DL=number of floppy drives */
				if (nfl == 0)
					nfl = 1;
				cpu286->dx = (uint16_t)(((h ? (h - 1) : 0) << 8) | nfl);
			}
			cpu286->flags &= ~F_CF;
			break;
		}
		case 0x15: /* drive type */
			if (is_hd)
			{
				uint32_t secs = AT_DiskSectors((uint8_t)drv);
				SET_AH(0x03); /* fixed disk */
				cpu286->cx = (uint16_t)(secs >> 16);
				cpu286->dx = (uint16_t)secs;
			}
			else
				/* 01 = diskette, NO change-line: otherwise DOS 3.30 calls
				 * AH=16h (not implemented here) before every access. */
				SET_AH(0x01);
			cpu286->flags &= ~F_CF;
			break;
		default:
			SET_AH(0x01);
			cpu286->flags |= F_CF;
			break;
	}
}

static void int16(void)
{
	uint8_t ah = AH();

	switch (ah)
	{
		case 0x00: /* wait for key */
		case 0x10: /* enhanced keyboard: same codes here */
			if (at_post_boot)
				post_boot_end();	/* DOS prompt or a question: show the screen */
			if (kbuf_empty())
			{
				/* Keep the caller's frame and re-enter this BIOS stub on the
				 * next instruction with interrupts on, so IRQ1/INT 9 can fill
				 * the buffer. Works for INT 16h and for PUSHF/CALL FAR chains. */
				hle_action = 1;
				break;
			}
			SET_AX(kbuf_get());
			break;
		case 0x01: /* key available? ZF=1: none */
		case 0x11:
			if (kbuf_empty())
			{
				cpu286->flags |= F_ZF;
				if (at_post_boot && ++post_idle_polls >= POST_IDLE_POLLS)
				{
					uint8_t i;
					post_boot_end();	/* DOS idles at its prompt */
					for (i = 0; i < post_last_len; i++)
						tty_out((uint8_t)post_last_line[i], 0x07, 0);
					CGA_RefreshFrame();
				}
			}
			else
			{
				cpu286->flags &= ~F_ZF;
				SET_AX(kbuf_peek());
			}
			break;
		case 0x02: /* shift status */
			SET_AL(bda_r8(0x17));
			break;
		case 0x12: /* extended shift status */
			SET_AL(bda_r8(0x17));
			SET_AH(bda_r8(0x18));
			break;
		case 0x05: /* store key CH:CL in buffer, AL=1 if full */
			SET_AL(kbuf_put(CL(), CH()) ? 0 : 1);
			break;
		default:
			break;
	}
}

static void int1a(void)
{
	uint8_t ah = AH();
	if (ah == 0x00)
	{
		cpu286->dx = bda_r16(0x6C);
		cpu286->cx = bda_r16(0x6E);
		SET_AL(bda_r8(0x70));
		bda_w8(0x70, 0);	/* midnight flag is reset by the read (DOS date++) */
		cpu286->flags &= ~F_CF;
	}
	else if (ah == 0x01)
	{
		bda_w16(0x6C, cpu286->dx);
		bda_w16(0x6E, cpu286->cx);
		bda_w8(0x70, 0);
		cpu286->flags &= ~F_CF;
	}
	else if (ah == 0x02) /* get RTC time — BCD, from the tick count (= CMOS) */
	{
		uint8_t h, m, s;
		AT_RtcTime(&h, &m, &s);
		cpu286->cx = (uint16_t)((h << 8) | m);	/* CH=hour CL=min */
		cpu286->dx = (uint16_t)(s << 8);		/* DH=sec DL=0 (no DST) */
		cpu286->flags &= ~F_CF;
	}
	else if (ah == 0x03) /* set RTC time */
		cpu286->flags &= ~F_CF;
	else if (ah == 0x04) /* get RTC date — fixed BCD */
	{
		cpu286->cx = 0x2026; /* century/year */
		cpu286->dx = 0x0318; /* DH=month DL=day */
		cpu286->flags &= ~F_CF;
	}
	else if (ah == 0x05) /* set RTC date */
		cpu286->flags &= ~F_CF;
	else
		cpu286->flags |= F_CF;
}

static void int19(void)
{
	/* paced diskette boot only after POST (power-on, reset button); a warm
	 * boot (Ctrl+Alt+Del, CC+UC+RUS) loads at full speed */
	fdd_boot_left = fdd_boot_armed ? FDD_BOOT_SECTORS : 0;
	fdd_boot_armed = 0;
	fdd_cyl[0] = fdd_cyl[1] = 0;
	fdd_last = 0xFF;
	/* Stacked return (who issued INT19 / landed on soft-ROM) */
	if (!AT_BootFloppy())
	{
		uint16_t kb = bda_r16(0x13);
		char line[48];
		uint8_t id[4];
		printf("No boot disk — soft banner\r\n");
		at_post_boot = 0;
		post_keep = 0;
		fdd_boot_left = 0;
		post_screen_start();
		post_show_kb(kb, 1);
		AT_CGA_PutString(POST_ROW_MEM, POST_COL_VAL + 5, " OK", 0x0F);
		post_box(10, 2, 14, 77, 0x4F, 1);
		post_fill(11, 3, 74, ' ', 0x4F);
		post_fill(12, 3, 74, ' ', 0x4F);
		post_fill(13, 3, 74, ' ', 0x4F);
		AT_CGA_PutString(11, 5, "No boot disk", 0x4E);
		AT_CGA_PutString(12, 5, "Copy DOS.IMG (or FLOPPY.IMG) to the SD card root or PCXT\\", 0x4F);
		AT_CGA_PutString(13, 5, "and restart: CC+UC+RUS or Ctrl+Alt+Del", 0x4F);
		if (!APS6404L_Ok())
		{
			APS6404L_GetLastId(id);
			sprintf(line, "PSRAM fail ID %02X %02X %02X %02X",
				id[0], id[1], id[2], id[3]);
			AT_CGA_PutString(16, 2, line, 0x4F);
		}
		CGA_RefreshFrame();
		cpu286->hlt = 1;
	}
}

void AT_BiosHLE(int int_num)
{
	switch (int_num)
	{
		case 0x00: /* CPU divide error — do not soft-reboot */
		{
			static uint16_t n0;
			if (n0 < 8u)
			{
				printf("INT0 #DE at %04X:%04X\r\n",
					(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp + 2)),
					(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp)));
				n0++;
			}
			break;
		}
		case 0x08: /* IRQ0 timer */
		{
			/* Tick count only. INT 1Ch and EOI run as real ROM code at
			 * F000:BIOS_INT08_IP right after this (see i286.c). */
			uint32_t t = (uint32_t)bda_r16(0x6C) | ((uint32_t)bda_r16(0x6E) << 16);
			t++;
			if (t >= 0x1800B0u)	/* 24h of 18.2 Hz ticks: midnight */
			{
				t = 0;
				bda_w8(0x70, 1);
			}
			bda_w16(0x6C, (uint16_t)t);
			bda_w16(0x6E, (uint16_t)(t >> 16));
			break;
		}
		case 0x10: int10(); break;
		case 0x11: SET_AX(bda_r16(0x10)); break;
		case 0x12:
			/* DOSBIOS calls INT12 just before SYSINIT (SP already STKTOP). */
			SET_AX(bda_r16(0x13));
			at.pic_imr = (uint8_t)(at.pic_imr & (uint8_t)~0x01);
			AT_ATTENTION();
			cpu286->flags |= F_IF;
#if AT_TRACE
			printf("INT12 mem=%uKB CS:IP=%04X:%04X SP=%04X\r\n",
				(unsigned)cpu286->ax,
				(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp + 2)),
				(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp)),
				(unsigned)cpu286->sp);
#endif
			/*
			 * Floppy count in BDA from mounted images. Durlej-only
			 * IO.SYS patches run only when "DOSBIOS" is present —
			 * stock MS-DOS 3.30 IO.SYS must not be poked at 0070:xxxx.
			 */
			{
				uint8_t want = AT_FloppyCount();
				if (want == 0)
					want = 1;
				if (want > 4)
					want = 4;
				uint16_t eq = bda_r16(0x10);
				uint32_t p;
				uint8_t durlej = 0;

				eq = (uint16_t)((eq & (uint16_t)~0x00C0) |
					(uint16_t)((want - 1u) << 6));
				bda_w16(0x10, eq);

				for (p = seg_phys(0x0070, 0); p < seg_phys(0x0070, 0x2000); p++)
				{
					if (cpu_read8(p) == 'D' &&
						cpu_read8(p + 1) == 'O' &&
						cpu_read8(p + 2) == 'S' &&
						cpu_read8(p + 3) == 'B' &&
						cpu_read8(p + 4) == 'I' &&
						cpu_read8(p + 5) == 'O' &&
						cpu_read8(p + 6) == 'S')
					{
						durlej = 1;
						break;
					}
				}
				if (durlej)
				{
					if (cpu_read8(seg_phys(0x0070, 0x0AC5)) != 0)
					{
						cpu_write8(seg_phys(0x0070, 0x0AC5), 0);
						printf("Patch drive -> A:\r\n");
					}
					if (cpu_read16(seg_phys(0x0070, 0x04F7)) == 0x082E &&
						cpu_read16(seg_phys(0x0070, 0x04F9)) == 0x0070)
					{
						cpu_write16(seg_phys(0x0070, 0x04F7), 0xFFFF);
						cpu_write16(seg_phys(0x0070, 0x04F9), 0xFFFF);
						printf("Unlink fxdisk HDD\r\n");
					}
					if (cpu_read8(seg_phys(0x0070, 0x0838)) == 1)
						cpu_write8(seg_phys(0x0070, 0x0838), 0);
					if (cpu_read8(seg_phys(0x0070, 0x0501)) != want)
					{
						cpu_write8(seg_phys(0x0070, 0x0501), want);
						printf("Floppy units -> %u\r\n", (unsigned)want);
					}
					for (p = seg_phys(0x0070, 0x04F7);
						p < seg_phys(0x0070, 0x082E); p++)
					{
						if (cpu_read8(p) == 0x26 &&
							cpu_read8(p + 1) == 0xC6 &&
							cpu_read8(p + 2) == 0x47 &&
							cpu_read8(p + 3) == 0x0D &&
							(cpu_read8(p + 4) == 0x01 ||
							 cpu_read8(p + 4) == 0x02))
						{
							cpu_write8(p + 4, want);
							break;
						}
					}
				}
			}
			break;
		case 0x13: int13(); break;
		case 0x14: /* COM1: the port has the serial mouse on it */
			if (DL() == 0 && (AH() == 0x00 || AH() == 0x03))
			{
				uint8_t lsr = 0, msr = 0;
				(void)Mouse_SerialIn(0x3FD, &lsr);
				(void)Mouse_SerialIn(0x3FE, &msr);
				SET_AH(lsr);
				SET_AL(msr);
				cpu286->flags &= ~F_CF;
			}
			else
			{
				SET_AH(0x80);	/* send/receive through BIOS: timeout */
				cpu286->flags |= F_CF;
			}
			break;
		case 0x15:
			if (AH() == 0x88)
			{
				/* KB of RAM above 1 MB — HIMEM / Win3 Standard */
				if (cpu286->use_psram && APS6404L_Ok())
					SET_AX(4096u);	/* 4 MB XMS (EMS sits above 5 MB) */
				else
					SET_AX(0);
				cpu286->flags &= ~F_CF;
			}
			else if (AH() == 0x87)
			{
				/* Block move via GDT at ES:SI — CX = word count */
				uint16_t words = cpu286->cx;
				uint32_t gdt = seg_lin(&cpu286->cache_es, cpu286->si);
				uint32_t src, dst;
				uint32_t i;
				uint8_t a20_was;
				uint8_t d[8];

				for (i = 0; i < 8u; i++)
					d[i] = cpu_read8(gdt + 16u + i);
				src = (uint32_t)d[2] | ((uint32_t)d[3] << 8)
					| ((uint32_t)d[4] << 16);
				for (i = 0; i < 8u; i++)
					d[i] = cpu_read8(gdt + 24u + i);
				dst = (uint32_t)d[2] | ((uint32_t)d[3] << 8)
					| ((uint32_t)d[4] << 16);
				src &= 0xFFFFFFu;
				dst &= 0xFFFFFFu;

				a20_was = cpu286->a20_enabled;
				cpu_set_a20(1);
				/* through the PSRAM cache (coherent with the CPU), line chunks */
				cpu_block_copy(dst, src, (uint32_t)words * 2u);
				cpu_set_a20(a20_was);

				SET_AH(0);
				cpu286->flags &= ~F_CF;
			}
			else if (AH() == 0xC0)
			{
				/* System configuration — stash in low RAM (ROM writes are ignored) */
				static const uint8_t cfg[10] =
				{
					0x08, 0x00,		/* length of following */
					0xFC, 0x01,		/* model FC = AT, sub-model 01 */
					0x00,			/* BIOS revision 00 (IBM AT 11/15/85) */
					0x70,			/* feature byte */
					0x00, 0x00, 0x00, 0x00
				};
				uint16_t i;
				for (i = 0; i < sizeof(cfg); i++)
					cpu_write8(0x300u + i, cfg[i]);
				cpu286->es = 0x0000;
				cpu_set_seg_real(cpu286, 0, 0x0000);
				cpu286->bx = 0x0300;
				SET_AH(0);
				cpu286->flags &= ~F_CF;
			}
			else if (AH() == 0x24)
			{
				/* A20 gate control (PS/2): AL=0 off, 1 on, 2 query, 3 support */
				if (AL() == 0)
				{
					cpu_set_a20(0);
					SET_AH(0);
					cpu286->flags &= ~F_CF;
				}
				else if (AL() == 1)
				{
					cpu_set_a20(1);
					SET_AH(0);
					cpu286->flags &= ~F_CF;
				}
				else if (AL() == 2)
				{
					SET_AH(0);
					SET_AL(cpu286->a20_enabled ? 1 : 0);
					cpu286->flags &= ~F_CF;
				}
				else if (AL() == 3)
				{
					SET_AH(0);
					cpu286->bx = 0x0003;	/* KBC + port 92h */
					cpu286->flags &= ~F_CF;
				}
				else
				{
					SET_AH(0x86);
					cpu286->flags |= F_CF;
				}
			}
			else if (AH() == 0x86)
			{
				/* Wait CX:DX us — return at once (guest runs faster than real
				 * AT anyway; PIT/IRQ0 keeps real time) */
				cpu286->flags &= ~F_CF;
			}
			else if (AH() == 0x4F || AH() == 0x90 || AH() == 0x91)
			{
				/* keyboard intercept / device busy / post: pass through,
				 * CF as AT BIOS leaves it (4Fh: CF=1 = process the key) */
				if (AH() == 0x4F)
					cpu286->flags |= F_CF;
				else
				{
					SET_AH(0);
					cpu286->flags &= ~F_CF;
				}
			}
			else
			{
				SET_AH(0x86);	/* function not supported */
				cpu286->flags |= F_CF;
			}
			break;
		case 0x09: int09(); break;
		case 0x16: int16(); break;
		case 0x33: Mouse_Int33(); break;
		case 0x67: EMS_Int67(); break;		/* LIM EMS 4.0 — Win 3.0 real mode */
		case 0x17: SET_AH(0x01); cpu286->flags |= F_CF; break;
		case 0x19: int19(); break;
		case 0x1A: int1a(); break;
		case 0x1C: break; /* user timer tick */
		case 0x1B: break; /* Ctrl+Break: DOS installs its own handler */
		case 0x05: break; /* Print Screen: no printer */
		default:
		{
			static uint16_t nunk;
			if (nunk < 16u)
			{
				printf("HLE INT%02X AH=%02X CS:IP=%04X:%04X\r\n",
					(unsigned)int_num, (unsigned)AH(),
					(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp + 2)),
					(unsigned)cpu_read16(seg_phys(cpu286->ss, cpu286->sp)));
				nunk++;
			}
			break;
		}
	}
}
