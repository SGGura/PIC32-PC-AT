#include <string.h>
#include <stdio.h>
#include "ega.h"
#include "cga.h"
#include "pc_at.h"
#include "EBI/EBI.h"
#include "KD035HVFBA062.h"
#include "PSRAM/aps6404l.h"
#include "mouse.h"

#include "font_cp437_8x14.inc"
#include "font_cp437_8x8.inc"

/* =====================================================================
 * State
 * =================================================================== */

/* 256 KB of video memory: 4 planes x 64 KB. The lower 32 KB of each plane
 * (everything a 640x350 screen shows) is internal SRAM; the upper 32 KB
 * (8000h..FFFFh: Windows' SaveScreenBitmap, second 640x350 page) lives in
 * PSRAM behind the PSRAM cache (APS6404L_EgaRead8/Write8). Without PSRAM
 * the card is 128 KB and the upper half wraps onto the lower one. */
static uint8_t vram[4][EGA_PLANE_SIZE];
static uint8_t hi_ok;			/* upper halves present (PSRAM works) */

static inline uint8_t pl_rd(int p, uint16_t off)
{
	if (off < EGA_PLANE_SIZE)
		return vram[p][off];
	if (!hi_ok)
		return vram[p][off & (EGA_PLANE_SIZE - 1)];
	return APS6404L_EgaRead8((uint32_t)p * EGA_PLANE_SIZE + (off - EGA_PLANE_SIZE));
}

static inline void pl_wr(int p, uint16_t off, uint8_t v)
{
	if (off < EGA_PLANE_SIZE)
		vram[p][off] = v;
	else if (!hi_ok)
		vram[p][off & (EGA_PLANE_SIZE - 1)] = v;
	else
		APS6404L_EgaWrite8((uint32_t)p * EGA_PLANE_SIZE + (off - EGA_PLANE_SIZE), v);
}

typedef struct
{
	uint8_t seq_index;
	uint8_t seq[5];			/* 2 = Map Mask, 4 = Memory Mode */
	uint8_t gc_index;
	uint8_t gc[9];			/* 0 S/R, 1 En S/R, 2 Cmp, 3 Rot/Func, 4 RdMap,
							 * 5 Mode, 6 Misc, 7 Don't care, 8 Bit Mask */
	uint8_t atc_index;
	uint8_t atc_flip;		/* 0 = next 3C0 write is the index */
	uint8_t atc[0x14];		/* 0..F palette, 10 mode, 11 overscan,
							 * 12 plane enable, 13 hpan */
	uint8_t crtc[0x19];
	uint8_t misc;
	uint8_t latch[4];

	uint8_t active;			/* planar graphics mode is displayed */
	uint8_t mode;			/* BIOS mode number */
	uint16_t width;			/* pixels */
	uint16_t height;		/* scan lines */
	uint8_t char_h;			/* 8 or 14 */
	uint8_t lines350;		/* 1 = 6-bit (350-line) palette decoding */
	uint16_t page_size;

	/* text-mode character generator in plane 2 */
	uint8_t text_font_user;
	uint8_t text_font_h;
} EgaState;

static EgaState ega;

/* ---- renderer state ---- */
#define DIRTY_BLK_SHIFT  6		/* 64-byte blocks */
/* the whole 64 KB of a plane: writes to off-screen memory (Windows keeps
 * saved menus and the pointer background there) must not mark visible lines */
#define DIRTY_BLKS       (EGA_MEM_SIZE >> DIRTY_BLK_SHIFT)	/* 1024 */
static uint8_t dirty_new[DIRTY_BLKS / 8];
static uint8_t dirty_cur[DIRTY_BLKS / 8];
static uint8_t full_pending;
static uint8_t full_cur;
static uint16_t out_y;			/* next TFT line to consider */
static uint16_t out_h;			/* TFT lines used by the mode */
static uint16_t out_y0;			/* first TFT line */
static uint16_t pal565[16];
static uint16_t blend565[256];	/* [a<<4|b] = average of two colors */
static uint32_t expand_tab[256];/* byte -> 8 nibbles (bit7 = pixel 0) */

/* =====================================================================
 * Helpers
 * =================================================================== */

static inline void put_px(uint16_t c)
{
	*TFT_Data = (uint8_t)(c >> 8);
	*TFT_Data = (uint8_t)c;
}

static void tft_fill(int y0, int y1, uint16_t c)
{
	uint32_t n;
	if (y1 < y0)
		return;
	SetFrame(0, (unsigned short)y0, 479, (unsigned short)y1);
	Write_Command(WRITE_MEMORY_START);
	for (n = (uint32_t)(y1 - y0 + 1) * 480u; n; n--)
		put_px(c);
}

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
	return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

/* EGA palette register value -> RGB565 */
static uint16_t ega_color(uint8_t v, int lines350)
{
	static const uint8_t lv[4] = { 0, 85, 170, 255 };
	uint8_t r, g, b;
	if (lines350)
	{
		/* 6-bit rgbRGB: primary = 2/3, secondary = 1/3 */
		r = lv[(((v >> 2) & 1) << 1) | ((v >> 5) & 1)];
		g = lv[(((v >> 1) & 1) << 1) | ((v >> 4) & 1)];
		b = lv[(((v >> 0) & 1) << 1) | ((v >> 3) & 1)];
	}
	else
	{
		/* 200-line (CGA-compatible) monitor: bit4 = intensity */
		int i = (v >> 4) & 1;
		r = (uint8_t)(((v >> 2) & 1) * 170 + i * 85);
		g = (uint8_t)(((v >> 1) & 1) * 170 + i * 85);
		b = (uint8_t)(((v >> 0) & 1) * 170 + i * 85);
		if ((v & 0x17) == 0x06)
			g = 85;	/* brown */
	}
	return rgb565(r, g, b);
}

static void palette_update(void)
{
	int i, j;
	for (i = 0; i < 16; i++)
		pal565[i] = ega_color(ega.atc[i & 0x0F], ega.lines350);
	for (i = 0; i < 16; i++)
		for (j = 0; j < 16; j++)
			blend565[(i << 4) | j] = (uint16_t)(((pal565[i] & 0xF7DEu) >> 1) +
				((pal565[j] & 0xF7DEu) >> 1));
	full_pending = 1;
	CGA_Invalidate();	/* text mode uses this palette too */
}

static inline void mark_dirty(uint32_t off)
{
	uint32_t b = (off & (EGA_MEM_SIZE - 1)) >> DIRTY_BLK_SHIFT;
	uint8_t m = (uint8_t)(1u << (b & 7));
	dirty_new[b >> 3] |= m;
	dirty_cur[b >> 3] |= m;
}

static uint16_t start_addr(void)
{
	return (uint16_t)(((uint16_t)ega.crtc[0x0C] << 8) | ega.crtc[0x0D]);
}

static uint16_t bytes_per_line(void)
{
	uint16_t bpl = (uint16_t)(ega.crtc[0x13] * 2u);
	if (bpl == 0)
		bpl = (uint16_t)(ega.width / 8u);
	return bpl;
}

/* =====================================================================
 * CPU memory window A0000..AFFFF
 * =================================================================== */

static inline uint8_t alu(uint8_t d, uint8_t latch)
{
	switch ((ega.gc[3] >> 3) & 3)
	{
		case 1: return (uint8_t)(d & latch);
		case 2: return (uint8_t)(d | latch);
		case 3: return (uint8_t)(d ^ latch);
		default: return d;
	}
}

/* GC Misc bits 2-3: 00 = A0000 128K, 01 = A0000 64K, 10 = B0000, 11 = B8000.
 * In text modes the BIOS selects B8000, so A0000 is not decoded at all;
 * font loaders switch it to A0000 temporarily to reach plane 2. */
static void font_glyph_check(uint8_t ch);

static inline int window_a0000(void)
{
	return (ega.gc[6] & 0x0C) < 0x08;
}

uint8_t EGA_MemRead(uint32_t off)
{
	if (!window_a0000())
		return 0xFF;
	off &= EGA_MEM_SIZE - 1;
	if (off < EGA_PLANE_SIZE)
	{
		ega.latch[0] = vram[0][off];
		ega.latch[1] = vram[1][off];
		ega.latch[2] = vram[2][off];
		ega.latch[3] = vram[3][off];
	}
	else
	{
		ega.latch[0] = pl_rd(0, (uint16_t)off);
		ega.latch[1] = pl_rd(1, (uint16_t)off);
		ega.latch[2] = pl_rd(2, (uint16_t)off);
		ega.latch[3] = pl_rd(3, (uint16_t)off);
	}
	if (ega.gc[5] & 0x08)
	{
		/* read mode 1: color compare -> 1 where pixel == Color Compare
		 * (only planes enabled in Color Don't Care take part) */
		uint8_t res = 0xFF;
		int p;
		for (p = 0; p < 4; p++)
		{
			if (ega.gc[7] & (1u << p))
				res &= (ega.gc[2] & (1u << p)) ? ega.latch[p] : (uint8_t)~ega.latch[p];
		}
		return res;
	}
	return ega.latch[ega.gc[4] & 3];
}

void EGA_MemWrite(uint32_t off, uint8_t v)
{
	uint8_t mask = (uint8_t)(ega.seq[2] & 0x0F);
	uint8_t bm = ega.gc[8];
	int p;

	if (!window_a0000())
		return;
	off &= EGA_MEM_SIZE - 1;
	switch (ega.gc[5] & 3)
	{
		case 0:
		{
			uint8_t rot = (uint8_t)(ega.gc[3] & 7);
			if (rot)
				v = (uint8_t)((v >> rot) | (v << (8 - rot)));
			for (p = 0; p < 4; p++)
			{
				uint8_t d;
				if (!(mask & (1u << p)))
					continue;
				if (ega.gc[1] & (1u << p))
					d = (ega.gc[0] & (1u << p)) ? 0xFF : 0x00;
				else
					d = v;
				d = alu(d, ega.latch[p]);
				pl_wr(p, (uint16_t)off, (uint8_t)((d & bm) | (ega.latch[p] & (uint8_t)~bm)));
			}
			break;
		}
		case 1:
			/* latch copy (block moves) */
			for (p = 0; p < 4; p++)
				if (mask & (1u << p))
					pl_wr(p, (uint16_t)off, ega.latch[p]);
			break;
		default: /* 2 (3 is not an EGA mode — treat like 2) */
			for (p = 0; p < 4; p++)
			{
				uint8_t d;
				if (!(mask & (1u << p)))
					continue;
				d = (v & (1u << p)) ? 0xFF : 0x00;
				d = alu(d, ega.latch[p]);
				pl_wr(p, (uint16_t)off, (uint8_t)((d & bm) | (ega.latch[p] & (uint8_t)~bm)));
			}
			break;
	}
	if (ega.active)
		mark_dirty(off);
	else if ((mask & 0x04) && off < 256u * 32u)
		font_glyph_check((uint8_t)(off >> 5));	/* glyph written in text mode */
}

/* Font ROM visible to the guest in segment F000 */
int EGA_RomRead(uint32_t addr, uint8_t *v)
{
	uint32_t a;
	a = addr - (0xF0000u + EGA_FONT14_SEG_OFF);
	if (a < 256u * 14u)
	{
		*v = font_cp437_8x14[a / 14u][a % 14u];
		return 1;
	}
	a = addr - (0xF0000u + EGA_FONT8_SEG_OFF);
	if (a < 256u * 8u)
	{
		*v = font_cp437_8x8[a >> 3][a & 7];
		return 1;
	}
	/* IBM PC compatibility: CGA graphics font (chars 0..127) at F000:FA6E */
	a = addr - 0xFFA6Eu;
	if (a < 128u * 8u)
	{
		*v = font_cp437_8x8[a >> 3][a & 7];
		return 1;
	}
	return 0;
}

/* =====================================================================
 * I/O ports
 * =================================================================== */

void EGA_CrtcWrite(uint8_t index, uint8_t v)
{
	if (index >= sizeof(ega.crtc))
		return;
	if (ega.crtc[index] != v &&
		(index == 0x0C || index == 0x0D || index == 0x13))
		full_pending = 1;	/* start address / line pitch changed */
	ega.crtc[index] = v;
}

void EGA_StatusRead(void)
{
	ega.atc_flip = 0;	/* reading Input Status 1 resets the ATC flip-flop */
}

int EGA_PortOut(uint16_t port, uint8_t v)
{
	switch (port)
	{
		case 0x3C0:
		case 0x3C1:	/* EGA ignores A0 for the ATC: OUT DX,AX to 3C0 sends
					 * index (AL) to 3C0 and data (AH) to 3C1 */
			if (!ega.atc_flip)
				ega.atc_index = v;	/* bit5 = palette address source */
			else
			{
				uint8_t i = (uint8_t)(ega.atc_index & 0x1F);
				if (i < sizeof(ega.atc))
				{
					ega.atc[i] = v;
					if (i < 0x10 || i == 0x12)
						palette_update();
				}
			}
			ega.atc_flip ^= 1;
			return 1;
		case 0x3C2:
			ega.misc = v;
			return 1;
		case 0x3C4:
			ega.seq_index = v;
			return 1;
		case 0x3C5:
			if (ega.seq_index < sizeof(ega.seq))
				ega.seq[ega.seq_index] = v;
			return 1;
		case 0x3CE:
			ega.gc_index = v;
			return 1;
		case 0x3CF:
			if (ega.gc_index < sizeof(ega.gc))
				ega.gc[ega.gc_index] = v;
			return 1;
		case 0x3CA: case 0x3CC:	/* feature / graphics position latches */
			return 1;
		default:
			return 0;
	}
}

int EGA_PortIn(uint16_t port, uint8_t *v)
{
	/* EGA registers are write-only; return the shadow (as VGA does)
	 * so read-modify-write code at least gets sane values. */
	switch (port)
	{
		case 0x3C0: *v = ega.atc_index; return 1;
		case 0x3C2: *v = 0x10; return 1;	/* Input Status 0: switch sense */
		case 0x3C4: *v = ega.seq_index; return 1;
		case 0x3C5: *v = ega.seq_index < sizeof(ega.seq) ? ega.seq[ega.seq_index] : 0xFF; return 1;
		case 0x3CE: *v = ega.gc_index; return 1;
		case 0x3CF: *v = ega.gc_index < sizeof(ega.gc) ? ega.gc[ega.gc_index] : 0xFF; return 1;
		default: return 0;
	}
}

/* =====================================================================
 * Renderer: planar -> 480x320 TFT, one line per call, dirty lines only
 * =================================================================== */

int EGA_IsActive(void)
{
	return ega.active;
}

static int line_is_dirty(uint16_t addr, uint16_t bpl)
{
	uint32_t b0 = (uint32_t)addr >> DIRTY_BLK_SHIFT;
	uint32_t b1 = ((uint32_t)addr + bpl - 1u) >> DIRTY_BLK_SHIFT;
	uint32_t b;
	for (b = b0; b <= b1; b++)
	{
		uint32_t bb = b & (DIRTY_BLKS - 1);
		if (dirty_cur[bb >> 3] & (1u << (bb & 7)))
			return 1;
	}
	return 0;
}

/* Mouse pointer moves: only the bytes under the old and new pointer are
 * redrawn (a full line is 27 us on the TFT bus, the pointer is 3 bytes).
 * Rectangles in guest lines / bytes; collected like dirty_new, used for
 * one pass like dirty_cur. More than PTR_RECTS at once: whole lines. */
#define PTR_RECTS 4
typedef struct { int16_t y0, y1; uint8_t b0, b1; } PtrRect;
static PtrRect pr_new[PTR_RECTS], pr_cur[PTR_RECTS];
static uint8_t pr_new_n, pr_cur_n;

void EGA_MarkPtr(int y0, int y1, int x0, int x1)
{
	int bytes;
	if (!ega.active)
		return;
	if (pr_new_n >= PTR_RECTS)
	{
		EGA_MarkRows(y0, y1);
		return;
	}
	bytes = ega.width / 8;
	if (x0 < 0)
		x0 = 0;
	if (x1 >= (int)ega.width)
		x1 = (int)ega.width - 1;
	if (x1 < x0 || y1 < 0 || y0 >= (int)ega.height)
		return;
	pr_new[pr_new_n].y0 = (int16_t)y0;
	pr_new[pr_new_n].y1 = (int16_t)y1;
	pr_new[pr_new_n].b0 = (uint8_t)(x0 >> 3);
	pr_new[pr_new_n].b1 = (uint8_t)((x1 >> 3) < bytes ? (x1 >> 3) : bytes - 1);
	pr_new_n++;
}

static void render_line(int oy)
{
	uint16_t bpl = bytes_per_line();
	uint32_t sy = (uint32_t)oy * ega.height / out_h;
	uint16_t addr = (uint16_t)((start_addr() + sy * bpl) & (EGA_MEM_SIZE - 1));
	uint8_t pen = (uint8_t)(ega.atc[0x12] & 0x0F);
	int bytes = ega.width / 8;
	int low = (uint32_t)addr + (uint32_t)bytes <= EGA_PLANE_SIZE;	/* SRAM only */
	int bx, bx0 = 0, bx1 = bytes - 1;
	int16_t mx0 = 0;
	uint16_t msm = 0, mcm = 0;
	int mov;

	if (!full_cur && !line_is_dirty(addr, bpl))
	{
		/* only the pointer moved over this line: just those bytes */
		int k, hit = 0;
		for (k = 0; k < pr_cur_n; k++)
			if ((int)sy >= pr_cur[k].y0 && (int)sy <= pr_cur[k].y1)
			{
				if (!hit || pr_cur[k].b0 < bx0) bx0 = pr_cur[k].b0;
				if (!hit || pr_cur[k].b1 > bx1) bx1 = pr_cur[k].b1;
				if (!hit) { bx0 = pr_cur[k].b0; bx1 = pr_cur[k].b1; }
				hit = 1;
			}
		if (!hit)
			return;
	}
	/* mouse pointer of the INT 33h driver: drawn over the picture here,
	 * never into video memory (the program's drawing cannot damage it) */
	mov = Mouse_GfxRow((int)sy, &mx0, &msm, &mcm);

	{
		int px = (ega.width == 640) ? 6 : 12;	/* TFT pixels per byte */
		SetFrame((unsigned short)(bx0 * px), (unsigned short)(out_y0 + oy),
			(unsigned short)(bx1 * px + px - 1), (unsigned short)(out_y0 + oy));
	}
	Write_Command(WRITE_MEMORY_START);
	for (bx = bx0; bx <= bx1; bx++)
	{
		uint16_t a = (uint16_t)(addr + bx);
		uint32_t n;
		if (low)
			n = expand_tab[vram[0][a]] |
				(expand_tab[vram[1][a]] << 1) |
				(expand_tab[vram[2][a]] << 2) |
				(expand_tab[vram[3][a]] << 3);
		else
			n = expand_tab[pl_rd(0, a)] |
				(expand_tab[pl_rd(1, a)] << 1) |
				(expand_tab[pl_rd(2, a)] << 2) |
				(expand_tab[pl_rd(3, a)] << 3);
		uint8_t px[8];
		int i;
		for (i = 0; i < 8; i++)
			px[i] = (uint8_t)((n >> (i * 4)) & pen);
		if (mov && bx * 8 + 8 > mx0 && bx * 8 < mx0 + 16)
			for (i = 0; i < 8; i++)
			{
				int k = bx * 8 + i - mx0;
				if (k >= 0 && k < 16)
				{
					uint16_t mb = (uint16_t)(0x8000u >> k);
					uint8_t v = (msm & mb) ? px[i] : 0u;
					if (mcm & mb)
						v ^= 0x0Fu;
					px[i] = v;
				}
			}
		if (ega.width == 640)
		{
			/* 4 source pixels -> 3: keep the edges, average the middle */
			put_px(pal565[px[0]]);
			put_px(blend565[(px[1] << 4) | px[2]]);
			put_px(pal565[px[3]]);
			put_px(pal565[px[4]]);
			put_px(blend565[(px[5] << 4) | px[6]]);
			put_px(pal565[px[7]]);
		}
		else
		{
			/* 320 -> 480: 2 source pixels -> 3 */
			for (i = 0; i < 8; i += 2)
			{
				put_px(pal565[px[i]]);
				put_px(blend565[(px[i] << 4) | px[i + 1]]);
				put_px(pal565[px[i + 1]]);
			}
		}
	}
}

/* redraw guest scan lines y0..y1 on the next pass (mouse pointer moved) */
void EGA_MarkRows(int y0, int y1)
{
	uint16_t bpl, st;
	int y;
	if (!ega.active)
		return;
	if (y0 < 0)
		y0 = 0;
	if (y1 >= (int)ega.height)
		y1 = (int)ega.height - 1;
	bpl = bytes_per_line();
	st = start_addr();
	for (y = y0; y <= y1; y++)
	{
		uint32_t a = ((uint32_t)st + (uint32_t)y * bpl) & (EGA_MEM_SIZE - 1);
		uint32_t b = (a & (EGA_MEM_SIZE - 1)) >> DIRTY_BLK_SHIFT;
		dirty_new[b >> 3] |= (uint8_t)(1u << (b & 7));
	}
}

/* screenshot over UART (HostLink): mode geometry and colours */
int EGA_ShotInfo(uint16_t *w, uint16_t *h, uint16_t *start, uint16_t *bpl,
	const uint16_t **pal)
{
	if (!ega.active)
		return 0;
	*w = ega.width;
	*h = ega.height;
	*start = start_addr();
	*bpl = bytes_per_line();
	*pal = pal565;
	return 1;
}

uint8_t EGA_PlaneByte(int plane, uint16_t off)
{
	return pl_rd(plane & 3, off);
}

void EGA_RenderNext(void)
{
	if (!ega.active)
		return;
	if (out_y == 0)
	{
		/* new pass: snapshot what changed since the previous one */
		memcpy(dirty_cur, dirty_new, sizeof(dirty_cur));
		memset(dirty_new, 0, sizeof(dirty_new));
		memcpy(pr_cur, pr_new, sizeof(pr_cur));
		pr_cur_n = pr_new_n;
		pr_new_n = 0;
		full_cur = full_pending;
		full_pending = 0;
	}
	render_line(out_y);
	if (++out_y >= out_h)
		out_y = 0;
}

/* =====================================================================
 * Text-mode character generator (plane 2, 32 bytes per char)
 *
 * As the EGA BIOS does, a text mode set loads the ROM 8x14 font into
 * plane 2, so programs that read the font (to change a few glyphs and put
 * it back) see the real one. The screen keeps using the built-in 8x8 font
 * (it fits the 10-line TFT cell better) for every glyph that still equals
 * the ROM one; only glyphs a program changed come from plane 2 (Norton
 * Utilities 6/8 redraw frames, buttons and the mouse pointer this way).
 * A whole font loaded through INT 10h AH=11h (Cyrillic drivers) is shown
 * entirely from plane 2, so all letters keep one style.
 * =================================================================== */

static uint8_t font_changed[256 / 8];	/* bit set: glyph differs from ROM */
static uint16_t font_nchanged;
static uint8_t font_all;				/* every glyph from plane 2 */

static void font_mark(uint8_t ch, int changed)
{
	uint8_t bit = (uint8_t)(1u << (ch & 7));
	uint8_t *b = &font_changed[ch >> 3];
	if (changed && !(*b & bit))
	{
		*b |= bit;
		font_nchanged++;
	}
	else if (!changed && (*b & bit))
	{
		*b &= (uint8_t)~bit;
		font_nchanged--;
	}
	ega.text_font_user = (uint8_t)(font_all || font_nchanged);
}

/* compare the plane-2 glyph of ch with the ROM 8x14 one */
static void font_glyph_check(uint8_t ch)
{
	const uint8_t *g = &vram[2][(uint32_t)ch << 5];
	int changed = memcmp(g, font_cp437_8x14[ch], 14) != 0;
	int l;
	for (l = 14; l < 32 && !changed; l++)
		if (g[l])
			changed = 1;
	font_mark(ch, changed);
	CGA_Invalidate();
}

static void font_load_rom(void)
{
	int ch;
	for (ch = 0; ch < 256; ch++)
	{
		uint8_t *g = &vram[2][(uint32_t)ch << 5];
		memcpy(g, font_cp437_8x14[ch], 14);
		memset(g + 14, 0, 32 - 14);
	}
	memset(font_changed, 0, sizeof(font_changed));
	font_nchanged = 0;
	font_all = 0;
	ega.text_font_user = 0;
}

int EGA_TextGlyph(uint8_t ch, int line, uint8_t *bits)
{
	int src;
	if (!ega.text_font_user)
		return 0;
	if (!font_all && !(font_changed[ch >> 3] & (1u << (ch & 7))))
		return 0;	/* unchanged ROM glyph: built-in font */
	/* TFT text cell is 10 lines: an 8x14 EGA font keeps its glyph body
	 * in rows 2..11, so skip the 2 empty top rows instead of scaling. */
	if (ega.text_font_h >= 14)
		src = line + 2;
	else
		src = line;
	if (src >= ega.text_font_h)
		*bits = 0;
	else
		*bits = vram[2][((uint32_t)ch << 5) + (uint32_t)src];
	return 1;
}

void EGA_TextFontUser(int height, int all)
{
	if (height > 0 && height <= 32)
		ega.text_font_h = (uint8_t)height;
	if (all)
		font_all = 1;
	ega.text_font_user = (uint8_t)(font_all || font_nchanged);
	CGA_Invalidate();
}

void EGA_TextFontBuiltin(void)
{
	font_load_rom();
	ega.text_font_h = 14;
	CGA_Invalidate();
}

void EGA_TextFontWrite(uint8_t ch, int line, uint8_t bits)
{
	if (line >= 0 && line < 32)
		vram[2][((uint32_t)ch << 5) + (uint32_t)line] = bits;
	font_glyph_check(ch);
}

/* =====================================================================
 * BIOS helpers
 * =================================================================== */

static const uint8_t pal_200[16] =
{
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
	0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17
};
static const uint8_t pal_350[16] =
{
	0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07,
	0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F
};

static void regs_default(void)
{
	memset(ega.gc, 0, sizeof(ega.gc));
	ega.seq[0] = 0x03;
	ega.seq[1] = 0x01;
	ega.seq[2] = 0x0F;
	ega.seq[3] = 0x00;
	ega.seq[4] = 0x06;
	ega.gc[5] = 0x00;
	ega.gc[6] = 0x05;		/* graphics, A0000 64 KB */
	ega.gc[7] = 0x0F;
	ega.gc[8] = 0xFF;
	ega.atc[0x10] = 0x01;
	ega.atc[0x11] = 0x00;
	ega.atc[0x12] = 0x0F;
	ega.atc[0x13] = 0x00;
	ega.atc_flip = 0;
}

int EGA_SetMode(uint8_t mode)
{
	uint8_t m = (uint8_t)(mode & 0x7F);
	int p;

	switch (m)
	{
		case 0x0D: ega.width = 320; ega.height = 200; ega.char_h = 8;  ega.lines350 = 0; ega.page_size = 0x2000; break;
		case 0x0E: ega.width = 640; ega.height = 200; ega.char_h = 8;  ega.lines350 = 0; ega.page_size = 0x4000; break;
		case 0x10: ega.width = 640; ega.height = 350; ega.char_h = 14; ega.lines350 = 1; ega.page_size = 0x8000; break;
		default:
			return 0;
	}
	ega.mode = m;
	regs_default();
	memcpy(ega.atc, ega.lines350 ? pal_350 : pal_200, 16);
	memset(ega.crtc, 0, sizeof(ega.crtc));
	ega.crtc[0x13] = (uint8_t)(ega.width / 16u);	/* offset in words */
	ega.crtc[0x0A] = 0x20;							/* cursor off */
	if (!(mode & 0x80))
		for (p = 0; p < 4; p++)
			memset(vram[p], 0, EGA_PLANE_SIZE);

	if (ega.height == 350)
	{
		out_h = 320;
		out_y0 = 0;
	}
	else
	{
		out_h = 300;
		out_y0 = 10;
	}
	palette_update();
	tft_fill(0, 319, 0);
	out_y = 0;
	full_pending = 1;
	ega.active = 1;
	return 1;
}

void EGA_Leave(void)
{
	if (!ega.active)
		return;
	ega.active = 0;
	ega.mode = 0;
	regs_default();
	ega.gc[6] = 0x0E;	/* text: B8000 32 KB, odd/even */
	/* text modes run as 350-line with the standard EGA palette */
	ega.lines350 = 1;
	memcpy(ega.atc, pal_350, 16);
	palette_update();
	tft_fill(0, 319, 0);	/* CGA path redraws its 250 lines */
	CGA_Invalidate();
}

const uint16_t *EGA_TextPalette565(void)
{
	return pal565;
}

void EGA_SetStart(uint16_t addr)
{
	EGA_CrtcWrite(0x0C, (uint8_t)(addr >> 8));
	EGA_CrtcWrite(0x0D, (uint8_t)addr);
}

uint16_t EGA_PageSize(void) { return ega.page_size; }
/* CGA memory B8000 (16 KB) = start of plane 0, as on a real EGA */
uint8_t *EGA_Plane0(void) { return vram[0]; }
int EGA_MemKB(void) { return hi_ok ? 256 : 128; }
uint8_t EGA_Mode(void) { return ega.mode; }
int EGA_Cols(void) { return ega.width / 8; }
int EGA_Rows(void) { return ega.height / ega.char_h; }
int EGA_CharHeight(void) { return ega.char_h; }

static uint32_t pix_addr(int page, int x, int y)
{
	return ((uint32_t)page * ega.page_size + (uint32_t)y * bytes_per_line() +
		(uint32_t)(x >> 3)) & (EGA_MEM_SIZE - 1);
}

void EGA_PutPixel(int page, int x, int y, uint8_t color)
{
	uint32_t a;
	uint8_t bit;
	int p;
	if (x < 0 || y < 0 || x >= ega.width || y >= ega.height)
		return;
	a = pix_addr(page, x, y);
	bit = (uint8_t)(0x80u >> (x & 7));
	for (p = 0; p < 4; p++)
	{
		int on = (color >> p) & 1;
		uint8_t b = pl_rd(p, (uint16_t)a);
		if (color & 0x80)
		{
			if (on)
				b ^= bit;
		}
		else if (on)
			b |= bit;
		else
			b &= (uint8_t)~bit;
		pl_wr(p, (uint16_t)a, b);
	}
	mark_dirty(a);
}

uint8_t EGA_GetPixel(int page, int x, int y)
{
	uint32_t a;
	uint8_t bit, c = 0;
	int p;
	if (x < 0 || y < 0 || x >= ega.width || y >= ega.height)
		return 0;
	a = pix_addr(page, x, y);
	bit = (uint8_t)(0x80u >> (x & 7));
	for (p = 0; p < 4; p++)
		if (pl_rd(p, (uint16_t)a) & bit)
			c |= (uint8_t)(1u << p);
	return c;
}

/* Character in graphics mode: attr low nibble = color, bit7 = XOR */
void EGA_DrawChar(int page, int col, int row, uint8_t ch, uint8_t attr)
{
	int cols = ega.width / 8;
	int h = ega.char_h;
	int l, p;
	if (col < 0 || row < 0 || col >= cols || row >= ega.height / h)
		return;
	for (l = 0; l < h; l++)
	{
		uint8_t g = (h == 14) ? font_cp437_8x14[ch][l] : font_cp437_8x8[ch][l];
		uint32_t a = pix_addr(page, col * 8, row * h + l);
		for (p = 0; p < 4; p++)
		{
			uint8_t d = ((attr >> p) & 1) ? g : 0;
			if (attr & 0x80)
				d ^= pl_rd(p, (uint16_t)a);
			pl_wr(p, (uint16_t)a, d);
		}
		mark_dirty(a);
	}
}

/* INT 10h AH=06/07 in graphics: rows/cols in characters, fill = color */
void EGA_Scroll(int up, int lines, int r0, int c0, int r1, int c1, uint8_t fill)
{
	int h = ega.char_h;
	int rows = ega.height / h;
	int cols = ega.width / 8;
	int win_rows, y, p;
	uint16_t bpl = bytes_per_line();
	int w;

	if (r1 >= rows) r1 = rows - 1;
	if (c1 >= cols) c1 = cols - 1;
	if (r0 > r1 || c0 > c1)
		return;
	win_rows = r1 - r0 + 1;
	if (lines <= 0 || lines > win_rows)
		lines = win_rows;	/* 0 = clear window */
	w = c1 - c0 + 1;

	for (y = 0; y < (win_rows - lines) * h; y++)
	{
		int dy = up ? (r0 * h + y) : (r1 * h + h - 1 - y);
		int sy = up ? dy + lines * h : dy - lines * h;
		uint16_t da = (uint16_t)((uint32_t)dy * bpl + (uint32_t)c0);
		uint16_t sa = (uint16_t)((uint32_t)sy * bpl + (uint32_t)c0);
		int i;
		/* rows differ, so source and destination of one row never overlap */
		for (p = 0; p < 4; p++)
			for (i = 0; i < w; i++)
				pl_wr(p, (uint16_t)(da + i), pl_rd(p, (uint16_t)(sa + i)));
		mark_dirty(da);
		mark_dirty((uint32_t)da + (uint32_t)w - 1u);
	}
	for (y = 0; y < lines * h; y++)
	{
		int dy = up ? ((r1 - lines + 1) * h + y) : (r0 * h + y);
		uint16_t da = (uint16_t)((uint32_t)dy * bpl + (uint32_t)c0);
		int i;
		for (p = 0; p < 4; p++)
		{
			uint8_t f = ((fill >> p) & 1) ? 0xFF : 0x00;
			for (i = 0; i < w; i++)
				pl_wr(p, (uint16_t)(da + i), f);
		}
		mark_dirty(da);
		mark_dirty((uint32_t)da + (uint32_t)w - 1u);
	}
}

void EGA_SetPalette(uint8_t index, uint8_t value)
{
	if (index < 0x10 || index == 0x11 || index == 0x12)
	{
		ega.atc[index] = value;
		palette_update();
	}
}

uint8_t EGA_GetPalette(uint8_t index)
{
	return index < sizeof(ega.atc) ? ega.atc[index] : 0;
}

void EGA_SetBlink(int on)
{
	if (on)
		ega.atc[0x10] |= 0x08;
	else
		ega.atc[0x10] &= (uint8_t)~0x08;
}

/* =====================================================================
 * Init + self-test
 * =================================================================== */

void EGA_Init(void)
{
	int i, b;
	for (i = 0; i < 256; i++)
	{
		uint32_t r = 0;
		for (b = 0; b < 8; b++)
			if (i & (0x80 >> b))
				r |= 1u << (b * 4);
		expand_tab[i] = r;
	}
	memset(&ega, 0, sizeof(ega));
	memset(vram, 0, sizeof(vram));
	hi_ok = APS6404L_Ok() ? 1u : 0u;
	regs_default();
	ega.gc[6] = 0x0E;
	memcpy(ega.atc, pal_350, 16);
	ega.text_font_h = 14;
	font_load_rom();		/* power-on text mode: ROM font in plane 2 */
	ega.width = 640;
	ega.height = 350;
	ega.char_h = 14;
	ega.lines350 = 1;
	ega.page_size = 0x8000;
	palette_update();
}

static void st_gc(uint8_t i, uint8_t v) { EGA_PortOut(0x3CE, i); EGA_PortOut(0x3CF, v); }
static void st_sq(uint8_t i, uint8_t v) { EGA_PortOut(0x3C4, i); EGA_PortOut(0x3C5, v); }

static int st_check(const char *name, uint32_t off, uint8_t p0, uint8_t p1, uint8_t p2, uint8_t p3)
{
	if (vram[0][off] == p0 && vram[1][off] == p1 && vram[2][off] == p2 && vram[3][off] == p3)
		return 0;
	printf("EGA FAIL %s: %02X %02X %02X %02X (want %02X %02X %02X %02X)\r\n", name,
		vram[0][off], vram[1][off], vram[2][off], vram[3][off], p0, p1, p2, p3);
	return 1;
}

int EGA_SelfTest(void)
{
	int fail = 0;
	uint8_t v;

	regs_default();
	/* plane 0 also holds the CGA/text screen (EGA_Plane0): start from zero */
	memset(vram, 0, sizeof(vram));
	/* write mode 0, all planes, plain data */
	EGA_MemWrite(0x10, 0xA5);
	fail += st_check("wm0", 0x10, 0xA5, 0xA5, 0xA5, 0xA5);

	/* map mask: planes 1,3 only */
	st_sq(2, 0x0A);
	EGA_MemWrite(0x11, 0x3C);
	fail += st_check("mapmask", 0x11, 0x00, 0x3C, 0x00, 0x3C);
	st_sq(2, 0x0F);

	/* read mode 0 with Read Map Select */
	st_gc(4, 3);
	v = EGA_MemRead(0x11);
	if (v != 0x3C) { printf("EGA FAIL readmap %02X\r\n", v); fail++; }
	st_gc(4, 0);

	/* set/reset: enable all, color 0011 -> planes 0,1 = FF */
	st_gc(1, 0x0F); st_gc(0, 0x03);
	EGA_MemWrite(0x12, 0x00);
	fail += st_check("setreset", 0x12, 0xFF, 0xFF, 0x00, 0x00);
	st_gc(1, 0x00); st_gc(0, 0x00);

	/* write mode 2 + bit mask 0F against latches loaded from 0x10 (A5) */
	(void)EGA_MemRead(0x10);
	st_gc(5, 0x02); st_gc(8, 0x0F);
	EGA_MemWrite(0x13, 0x05);		/* color 0101 */
	fail += st_check("wm2+bitmask", 0x13, 0xAF, 0xA0, 0xAF, 0xA0);
	st_gc(8, 0xFF);

	/* write mode 1: latch copy 0x12 -> 0x14 */
	(void)EGA_MemRead(0x12);
	st_gc(5, 0x01);
	EGA_MemWrite(0x14, 0x77);
	fail += st_check("wm1 copy", 0x14, 0xFF, 0xFF, 0x00, 0x00);

	/* write mode 0 with XOR function against latches (0x10 = A5) */
	(void)EGA_MemRead(0x10);
	st_gc(5, 0x00); st_gc(3, 0x18);
	EGA_MemWrite(0x15, 0xFF);
	fail += st_check("xor", 0x15, 0x5A, 0x5A, 0x5A, 0x5A);
	st_gc(3, 0x00);

	/* rotate by 4 */
	st_gc(3, 0x04);
	EGA_MemWrite(0x16, 0x0F);
	fail += st_check("rotate", 0x16, 0xF0, 0xF0, 0xF0, 0xF0);
	st_gc(3, 0x00);

	/* read mode 1: compare 0x12 (planes 0,1 = FF) with color 3 */
	st_gc(5, 0x08); st_gc(2, 0x03); st_gc(7, 0x0F);
	v = EGA_MemRead(0x12);
	if (v != 0xFF) { printf("EGA FAIL cmp-hit %02X\r\n", v); fail++; }
	st_gc(2, 0x01);
	v = EGA_MemRead(0x12);
	if (v != 0x00) { printf("EGA FAIL cmp-miss %02X\r\n", v); fail++; }
	st_gc(7, 0x01);		/* only plane 0 compared -> match */
	v = EGA_MemRead(0x12);
	if (v != 0xFF) { printf("EGA FAIL dontcare %02X\r\n", v); fail++; }
	st_gc(5, 0x00);

	/* 256 KB: offsets 8000h+ (PSRAM) are separate from 0000h+ (SRAM).
	 * Write mode 1 copies latches from the low half into the high half
	 * (what Windows' SaveScreenBitmap does) and back. */
	hi_ok = APS6404L_Ok() ? 1u : 0u;
	if (hi_ok)
	{
		uint8_t q[4];
		int p;
		st_gc(5, 0x00); st_gc(3, 0x00); st_gc(8, 0xFF); st_sq(2, 0x0F);
		EGA_MemWrite(0x8010, 0xC3);			/* all planes C3 at 8010h */
		fail += st_check("hi-alias", 0x10, 0xA5, 0xA5, 0xA5, 0xA5);
		(void)EGA_MemRead(0x12);			/* latches FF FF 00 00 */
		st_gc(5, 0x01);
		EGA_MemWrite(0xFF00, 0x00);			/* latch copy low -> high */
		(void)EGA_MemRead(0x8010);			/* latches C3 x4 */
		EGA_MemWrite(0x17, 0x00);			/* latch copy high -> low */
		st_gc(5, 0x00);
		fail += st_check("hi-copy", 0x17, 0xC3, 0xC3, 0xC3, 0xC3);
		(void)EGA_MemRead(0xFF00);
		for (p = 0; p < 4; p++)
			q[p] = ega.latch[p];
		if (q[0] != 0xFF || q[1] != 0xFF || q[2] != 0x00 || q[3] != 0x00)
		{
			printf("EGA FAIL hi-latch: %02X %02X %02X %02X\r\n", q[0], q[1], q[2], q[3]);
			fail++;
		}
	}

	/* text-mode memory map (B8000): A0000 must not be decoded */
	st_gc(6, 0x0E);
	EGA_MemWrite(0x10, 0x00);
	fail += st_check("unmapped", 0x10, 0xA5, 0xA5, 0xA5, 0xA5);
	st_gc(6, 0x05);

	EGA_Init();
	if (fail == 0)
		printf("EGA self-test: PASS\r\n");
	else
		printf("EGA self-test: %d FAIL\r\n", fail);
	return fail;
}
