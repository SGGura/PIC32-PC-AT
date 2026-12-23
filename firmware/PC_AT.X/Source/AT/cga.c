#include <string.h>
#include "cga.h"
#include "ega.h"
#include "pc_at.h"
#include "mouse.h"
#include "EBI/EBI.h"
#include "KD035HVFBA062.h"

static uint8_t g_vmode = VMODE_80x25_COLOR;
static uint8_t cga_blink = 1;

/* text-mode dirty rows */
static uint8_t row_shadow[CGA_ROWS][CGA_COLS * 2] __attribute__((aligned(4)));
/* graphics modes: per TFT line a checksum of its source row (the text
 * shadow above is unused then, so it holds them) */
#define GFX_SUM ((uint32_t *)row_shadow)
static uint8_t gfx_frame, gfx_force;
static uint8_t row_force[CGA_ROWS];
static uint8_t row_skip[CGA_ROWS];
static uint8_t force_all = 1;
static uint8_t frame_force;
static uint8_t refresh_count;
static int last_cursor = -1;

/* Something besides VRAM changed (mode, palette, font, blink, TFT cleared):
 * redraw every text row on the next pass. */
void CGA_Invalidate(void)
{
	force_all = 1;
}

void CGA_SetBlink(int on)
{
	cga_blink = on ? 1 : 0;
	force_all = 1;
}

int CGA_GetBlink(void)
{
	return cga_blink;
}

#include "font_cp437_8x8.inc"

static const uint16_t pal4_0[4] =
{
	BLACK, BRIGHTCYAN, BRIGHTMAGENTA, WHITE
};
static const uint16_t pal4_1[4] =
{
	BLACK, BRIGHTGREEN, BRIGHTRED, BRIGHTYELLOW
};

static uint8_t glyph_line(uint8_t ch, int line)
{
	return font_cp437_8x8[ch][line & 7];
}

static void put_px(uint16_t c)
{
	*TFT_Data = (uint8_t)(c >> 8);
	*TFT_Data = (uint8_t)c;
}

/* Port 3D8h path: change how VRAM is displayed, never touch VRAM/BDA. */
void CGA_SelectDisplay(uint8_t mode)
{
	g_vmode = mode & 0x7F;
	at.video_mode = g_vmode;
	force_all = 1;
}

/* INT 10h AH=00 path: AL bit7=1 keeps video memory (no clear). */
void CGA_SetMode(uint8_t mode)
{
	int clear = (mode & 0x80) == 0;
	g_vmode = mode & 0x7F;
	at.video_mode = g_vmode;
	force_all = 1;
	if (clear && PC && PC->cga)
	{
		uint16_t i;
		/* Space + normal attr — empty screen, not NUL→glyph junk */
		for (i = 0; i < CGA_MEM_SIZE; i += 2)
		{
			PC->cga[i] = ' ';
			PC->cga[i + 1] = 0x07;
		}
	}

	/* Mode control port mirror */
	if (g_vmode <= 3)
		at.cga_mode = (g_vmode >= 2) ? 0x29 : 0x28;
	else if (g_vmode == 6)
		at.cga_mode = 0x1E;
	else
		at.cga_mode = 0x2A;

	/* BDA */
	if (PC && PC->memory && PC->mem_size > 0x450)
	{
		PC->memory[0x449] = g_vmode;
		PC->memory[0x44A] = (uint8_t)CGA_Cols();
		PC->memory[0x44B] = 0;
		PC->memory[0x484] = (uint8_t)(CGA_Rows() - 1);
	}
}

uint8_t CGA_GetMode(void)
{
	return g_vmode;
}

int CGA_IsGraphics(void)
{
	return g_vmode >= 4;
}

int CGA_Cols(void)
{
	if (g_vmode <= 1)
		return 40;
	if (g_vmode <= 3)
		return 80;
	if (g_vmode == 6)
		return 80;
	return 40;
}

int CGA_Rows(void)
{
	return 25;
}

static void render_text_line(int scanline_y, const uint8_t *cga_mem, int cursor_pos, int cursor_en)
{
	int row_h = 10;
	int font_line = scanline_y % row_h;
	int text_row = scanline_y / row_h;
	int cols = CGA_Cols();
	int y = scanline_y + 35;
	int col;
	int px_w = (cols >= 80) ? 6 : 12; /* 80*6=480, 40*12=480 */
	const uint8_t *cell;
	const uint16_t *text_pal = EGA_TextPalette565();
	/* attr bit7: blink (no blinking drawn) or, with blink off, bright bg */
	uint8_t bg_mask = cga_blink ? 0x07 : 0x0F;

	if (text_row < 0 || text_row >= CGA_ROWS)
		return;

	/* Redraw a text row only when its characters/attributes, the cursor
	 * on it, the palette, blink or font changed (checked at its 1st line) */
	if (font_line == 0)
	{
		const uint8_t *src = &cga_mem[text_row * cols * 2];
		size_t n = (size_t)cols * 2u;
		if (text_row == 0)
		{
			frame_force = force_all;
			force_all = 0;
			if (++refresh_count == 0)
				frame_force = 1;	/* full refresh every 256 frames (~4 s) */
			if (cursor_pos != last_cursor)
			{
				if (last_cursor >= 0 && last_cursor / cols < CGA_ROWS)
					row_force[last_cursor / cols] = 1;
				if (cursor_pos >= 0 && cursor_pos / cols < CGA_ROWS)
					row_force[cursor_pos / cols] = 1;
				last_cursor = cursor_pos;
			}
		}
		if (frame_force || row_force[text_row] || memcmp(row_shadow[text_row], src, n))
		{
			memcpy(row_shadow[text_row], src, n);
			row_force[text_row] = 0;
			row_skip[text_row] = 0;
		}
		else
			row_skip[text_row] = 1;
	}
	if (row_skip[text_row])
		return;

	SetFrame(0, y, 479, y);
	Write_Command(WRITE_MEMORY_START);

	cell = &cga_mem[text_row * cols * 2];
	for (col = 0; col < cols; col++)
	{
		uint8_t ch = cell[0];
		uint8_t attr = cell[1];
		uint8_t pixels;
		/* font loaded into EGA plane 2 (INT 10h AH=11h / Cyrillic drivers)
		 * takes precedence over the built-in 8x8 */
		if (!EGA_TextGlyph(ch, font_line, &pixels))
		{
			if (font_line < 8)
				pixels = glyph_line(ch, font_line);
			else if (ch >= 0xB0 && ch <= 0xDF)
			{
				/* TFT cell is 10 lines, the font 8: box-drawing chars must
				 * reach the cell edge or frames get gaps between rows.
				 * Shades repeat their pattern, lines repeat the last row. */
				pixels = glyph_line(ch, (ch <= 0xB2) ? font_line - 8 : 7);
			}
			else
				pixels = 0;
		}
		/* text colors go through the EGA attribute palette (AH=10h) */
		uint16_t fg = text_pal[attr & 0x0F];
		uint16_t bg = text_pal[(attr >> 4) & bg_mask];
		int bit;
		int p;

		cell += 2;
		if (cursor_en && cursor_pos == text_row * cols + col && font_line >= 6)
			pixels = 0xFF;

		/* TFT 480px = 80*6: sample font bits 6..1 so CP437 double
		 * verticals (0xBA etc.) keep both strokes instead of looking
		 * like broken pipes. */
		for (p = 0; p < px_w; p++)
		{
			if (px_w >= 8)
				bit = 7 - p;
			else if (px_w == 6)
				bit = 6 - p;
			else
				bit = 7 - (p * 8 / px_w);
			put_px((pixels & (1u << bit)) ? fg : bg);
		}
	}
}

static uint8_t gfx_pixel4(const uint8_t *cga_mem, int x, int y)
{
	/* Even/odd banks at +0 / +0x2000, 80 bytes/line, 2 bpp */
	uint32_t off = (uint32_t)((y & 1) ? 0x2000 : 0) + (uint32_t)(y >> 1) * 80u + (uint32_t)(x >> 2);
	uint8_t b = cga_mem[off & (CGA_MEM_SIZE - 1)];
	int shift = 6 - ((x & 3) << 1);
	return (b >> shift) & 3;
}

static uint8_t gfx_pixel2(const uint8_t *cga_mem, int x, int y)
{
	uint32_t off = (uint32_t)((y & 1) ? 0x2000 : 0) + (uint32_t)(y >> 1) * 80u + (uint32_t)(x >> 3);
	uint8_t b = cga_mem[off & (CGA_MEM_SIZE - 1)];
	return (b >> (7 - (x & 7))) & 1;
}

static void render_gfx_line(int scanline_y, const uint8_t *cga_mem)
{
	int y = scanline_y + 35;
	int cy = scanline_y * 200 / 250;
	int tx;
	const uint16_t *pal = (at.cga_color & 0x20) ? pal4_1 : pal4_0;
	uint16_t fg = (at.cga_color & 0x10) ? WHITE : LIGHTGRAY;
	int16_t mx0 = 0;
	uint16_t msm = 0, mcm = 0;
	int mov;

	if (cy < 0)
		cy = 0;
	if (cy > 199)
		cy = 199;
	/* INT 33h mouse pointer, drawn over the picture (not into B8000) */
	mov = Mouse_GfxRow(cy, &mx0, &msm, &mcm);

	/* Unchanged lines are skipped: a full redraw of every line took ~60 %
	 * of the MCU (27 us a line on the TFT bus, 16000 lines/s). The row is
	 * checksummed (80 bytes, ~60 cycles) with mode, palette and pointer;
	 * once a second (64 frames) everything is redrawn anyway. */
	if (scanline_y == 0)
	{
		gfx_frame++;
		gfx_force = force_all;
		force_all = 0;
	}
	{
		const uint32_t *w = (const uint32_t *)&cga_mem[((cy & 1) ? 0x2000 : 0) + (cy >> 1) * 80];
		uint32_t h = 0x811C9DC5u ^ (uint32_t)g_vmode ^ ((uint32_t)at.cga_color << 8);
		int i;
		if (mov)
			h ^= ((uint32_t)(uint16_t)mx0 << 16) ^ ((uint32_t)msm * 0x9E3779B1u) ^
				((uint32_t)mcm << 5) ^ 0x5A000000u;
		for (i = 0; i < 20; i++)
			h = (h ^ w[i]) * 0x01000193u;
		if (!gfx_force && (gfx_frame & 63u) && GFX_SUM[scanline_y] == h)
			return;
		GFX_SUM[scanline_y] = h;
	}

	SetFrame(0, y, 479, y);
	Write_Command(WRITE_MEMORY_START);

	if (g_vmode == VMODE_640x200_2)
	{
		/* 640 -> 480: every 4 source pixels become 3 — keep the outer two,
		 * mix the middle pair, so 1-pixel lines never vanish (dashed look). */
		uint16_t half = (uint16_t)((fg & 0xF7DEu) >> 1);	/* fg/2 + black/2 */
		const uint8_t *row = &cga_mem[((cy & 1) ? 0x2000 : 0) + (cy >> 1) * 80];
		int bx;
		(void)tx;
		for (bx = 0; bx < 80; bx++)
		{
			uint8_t b = row[bx];
			int i;
			if (mov && bx * 8 + 8 > mx0 && bx * 8 < mx0 + 16)
				for (i = 0; i < 8; i++)
				{
					int k = bx * 8 + i - mx0;
					if (k >= 0 && k < 16)
					{
						uint16_t mb = (uint16_t)(0x8000u >> k);
						uint8_t pb = (uint8_t)(0x80u >> i);
						if (!(msm & mb))
							b &= (uint8_t)~pb;
						if (mcm & mb)
							b ^= pb;
					}
				}
			for (i = 0; i < 8; i += 4)
			{
				uint8_t n = (uint8_t)(b >> (4 - i));	/* 4 pixels, MSB first */
				int mid = ((n >> 2) & 1) + ((n >> 1) & 1);
				put_px((n & 8) ? fg : BLACK);
				put_px(mid == 2 ? fg : (mid ? half : BLACK));
				put_px((n & 1) ? fg : BLACK);
			}
		}
	}
	else
	{
		for (tx = 0; tx < 480; tx++)
		{
			int cx = tx * 320 / 480;
			uint8_t v = gfx_pixel4(cga_mem, cx, cy);
			if (mov && cx >= mx0 && cx < mx0 + 16)
			{
				uint16_t mb = (uint16_t)(0x8000u >> (cx - mx0));
				if (!(msm & mb))
					v = 0;
				if (mcm & mb)
					v ^= 3u;
			}
			put_px(pal[v]);
		}
	}
}

/* screenshot over UART (HostLink): 4-colour palette and the 640x200 colour */
void CGA_ShotPalette(const uint16_t **pal4, uint16_t *fg)
{
	*pal4 = (at.cga_color & 0x20) ? pal4_1 : pal4_0;
	*fg = (at.cga_color & 0x10) ? WHITE : LIGHTGRAY;
}

void CGA_Render_Scanline(int scanline_y, const uint8_t *cga_mem, int cursor_pos, int cursor_en)
{
	if (scanline_y < 0 || scanline_y >= 250)
		return;
	if (CGA_IsGraphics())
		render_gfx_line(scanline_y, cga_mem);
	else
		render_text_line(scanline_y, cga_mem, cursor_pos, cursor_en);
}

void CGA_RefreshFrame(void)
{
	int y;
	const uint8_t *vram;

	if (!PC || !PC->cga)
		return;
	vram = PC->cga;
	for (y = 0; y < 250; y++)
		CGA_Render_Scanline(y, vram, -1, 0);
}
