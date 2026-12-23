/*
 * HostLink — emulator control and SD card file access over UART4.
 * Protocol and commands: see HostLink.h and EMULATOR.md (section 12c).
 *
 * Compiled as part of PC_AT.c (#include "AT/sblaster.h"
#include), like AT/cpu_selftest.c, so the
 * MPLAB makefiles need no new entry.
 *
 * RAM: the MCU SRAM is nearly full, so the SD work area (frame buffer,
 * FIL, DIR, FILINFO) lives in the PSRAM cache, which is lent out while the
 * emulation is stopped (APS6404L_Borrow). The SD card is used only then.
 */
#include <string.h>
#include <stdio.h>
#include <xc.h>
#include "HostLink.h"
#include "UART.h"
#include "Board.h"
#include "Sound.h"
#include "AT/pc_at.h"
#include "AT/ega.h"
#include "AT/disk_at.h"
#include "286/i286.h"
#include "AT/cga.h"
#include "AT/mouse.h"
#include "PSRAM/aps6404l.h"
#include "fatfs/ff.h"
#include "fatfs/fatFS_Service.h"

extern const char Ver_SW[];

volatile uint8_t hostlink_run = 1;		/* emulation runs after power-on */

/* ---------------------------------------------------------------------
 * Protocol constants
 * ------------------------------------------------------------------- */
/* main loop statistics (PC_AT.c), one second: CP0 ticks per activity */
typedef struct
{
	uint32_t run, render, poll, other;
	uint32_t slices, instr, instr_n, lines, fills, wbs;
} HlPerf;
static HlPerf perf_acc, perf_last;

#define HL_SYNC0        0xAAu
#define HL_SYNC1_REQ    0x55u
#define HL_SYNC1_RESP   0x56u
#define HL_PROTO        1u
#define HL_DATA_MAX     4096u				/* data bytes in READ/WRITE */
#define HL_REQ_MAX      (HL_DATA_MAX + 300u)	/* payload: data + path + fields */
#define HL_SMALL_MAX    64u					/* payload while running */
#define HL_TIMEOUT_MS   500u				/* gap inside a frame: drop it */
#define HL_IDLE_MS      2000u				/* close the cached file */

enum
{
	CMD_INFO = 0x01, CMD_STOP = 0x02, CMD_RUN = 0x03, CMD_RESET = 0x04,
	CMD_WARM = 0x05, CMD_REBOOT = 0x06, CMD_KEYS = 0x08, CMD_SCREEN = 0x09,
	CMD_MOUSE = 0x0A, CMD_GFXINFO = 0x0B, CMD_GFXREAD = 0x0C,
	CMD_LIST = 0x10, CMD_STAT = 0x11, CMD_READ = 0x12, CMD_WRITE = 0x13,
	CMD_CRC = 0x14, CMD_CLOSE = 0x15, CMD_DELETE = 0x16, CMD_MKDIR = 0x17
};

enum
{
	ST_OK = 0, ST_CRC = 1, ST_UNKNOWN = 2, ST_ARGS = 3, ST_RUNNING = 4,
	ST_NOSD = 5, ST_NOBUF = 6, ST_KBFULL = 7, ST_FS = 0x20		/* + FRESULT */
};

/* actions done after the reply has been sent (they take seconds) */
enum { ACT_NONE, ACT_RESET, ACT_WARM, ACT_REBOOT, ACT_RUN };

/* SD work area, in the lent PSRAM cache */
typedef struct
{
	FIL xf;						/* cached open file */
	DIR dir;
	FILINFO fno;
	char xf_path[256];
	uint8_t fbuf[4 + HL_REQ_MAX + 4];	/* cmd seq len16 payload crc32 / reply */
} HlWork;

static HlWork *work;			/* non-NULL while stopped (and PSRAM works) */
static uint8_t small_buf[4 + HL_SMALL_MAX + 4];	/* control frames while running */
static uint8_t disks_closed;	/* an image was closed for a write: restart on RUN */

/* ---------------------------------------------------------------------
 * Helpers
 * ------------------------------------------------------------------- */
/* milliseconds; CP0 wraps every ~34 s, so count the deltas (called at
 * least every few seconds from the main loop) */
static uint32_t ms_now(void)
{
	static uint32_t last_cp, frac, ms;
	uint32_t per_ms = GetSystemClock() / 2000u;
	uint32_t cp = _CP0_GET_COUNT();
	frac += cp - last_cp;
	last_cp = cp;
	ms += frac / per_ms;
	frac %= per_ms;
	return ms;
}

/* CRC-32 (zlib), 4 bits per step: 64-byte table */
static const uint32_t crc_nib[16] =
{
	0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
	0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
	0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
	0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
};

static uint32_t crc32_update(uint32_t crc, const uint8_t *p, uint32_t n)
{
	crc = ~crc;
	while (n--)
	{
		crc ^= *p++;
		crc = crc_nib[crc & 15u] ^ (crc >> 4);
		crc = crc_nib[crc & 15u] ^ (crc >> 4);
	}
	return ~crc;
}

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void tx_bytes(const uint8_t *p, uint32_t n)
{
	while (n--)
		UART_Write((char)*p++);
}

/* speaker off while stopped (a tone would keep sounding) */
static void speaker_pause(int pause)
{
	Speaker_Update(pause ? (uint8_t)(at.ppi_b & ~0x03u) : at.ppi_b,
		at.pit_mode[2], at.pit_reload[2]);
}

/* ---------------------------------------------------------------------
 * Keyboard: XT (set 1) scan codes queued here and fed to the emulated
 * keyboard one every KQ_GAP_MS while the emulation runs, so the guest
 * sees ordinary key presses (its own INT 9 or the BIOS).
 * ------------------------------------------------------------------- */
#define KQ_SIZE     512u		/* power of two */
#define KQ_GAP_MS   8u
static uint8_t kq[KQ_SIZE];
static uint16_t kq_r, kq_w;
static uint32_t kq_next;

static uint32_t kq_free(void)
{
	return (KQ_SIZE - 1u) - ((uint32_t)(kq_w - kq_r) & (KQ_SIZE - 1u));
}

static void kq_put(uint8_t c)
{
	if (kq_free())
	{
		kq[kq_w] = c;
		kq_w = (uint16_t)((kq_w + 1u) & (KQ_SIZE - 1u));
	}
}

/* keys waiting in the BIOS type-ahead buffer (0040:001A..). A program
 * that does not read the keyboard yet (DOS loading, a program exiting)
 * would make the BIOS drop keys after 15: hold new presses until it reads.
 * Programs with their own INT 9 leave the buffer empty: no hold. */
static unsigned bios_kbuf_used(void)
{
	uint16_t head = (uint16_t)(cpu_read8(0x41A) | (cpu_read8(0x41B) << 8));
	uint16_t tail = (uint16_t)(cpu_read8(0x41C) | (cpu_read8(0x41D) << 8));
	uint16_t st = (uint16_t)(cpu_read8(0x480) | (cpu_read8(0x481) << 8));
	uint16_t en = (uint16_t)(cpu_read8(0x482) | (cpu_read8(0x483) << 8));
	uint16_t size;
	if (st < 0x1Eu || en <= st || en > 0x100u)
	{
		st = 0x1E;
		en = 0x3E;
	}
	size = (uint16_t)(en - st);
	if (head < st || head >= en || tail < st || tail >= en)
		return 0;
	return (unsigned)(((tail - head + size) % size) / 2u);
}

static void kq_pump(uint32_t now)
{
	if (!hostlink_run || kq_r == kq_w || (int32_t)(now - kq_next) < 0)
		return;
	{
		static uint32_t hold_since;
		static uint8_t holding;
		uint8_t c = kq[kq_r];
		if (c != 0xE0u && !(c & 0x80u) && bios_kbuf_used() >= 8u)
		{
			if (!holding)
			{
				holding = 1;
				hold_since = now;
			}
			if (now - hold_since < 2000u)	/* a program that never reads */
			{
				kq_next = now + 10u;	/* press would be dropped: wait */
				return;
			}
		}
		holding = 0;
		kq_r = (uint16_t)((kq_r + 1u) & (KQ_SIZE - 1u));
		AT_KbdScancode(c);
		kq_next = now + (c == 0xE0u ? 0u : KQ_GAP_MS);	/* E0 + code together */
	}
}

/* US layout, ' '..'~': scan code, bit 7 = with Shift */
static const uint8_t asc_sc[95] =
{
	0x39,0x82,0xA8,0x84,0x85,0x86,0x88,0x28,0x8A,0x8B,0x89,0x8D,0x33,0x0C,0x34,0x35,
	0x0B,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0xA7,0x27,0xB3,0x0D,0xB4,0xB5,
	0x83,0x9E,0xB0,0xAE,0xA0,0x92,0xA1,0xA2,0xA3,0x97,0xA4,0xA5,0xA6,0xB2,0xB1,0x98,
	0x99,0x90,0x93,0x9F,0x94,0x96,0xAF,0x91,0xAD,0x95,0xAC,0x1A,0x2B,0x1B,0x87,0x8C,
	0x29,0x1E,0x30,0x2E,0x20,0x12,0x21,0x22,0x23,0x17,0x24,0x25,0x26,0x32,0x31,0x18,
	0x19,0x10,0x13,0x1F,0x14,0x16,0x2F,0x11,0x2D,0x15,0x2C,0x9A,0xAB,0x9B,0xA9
};

static void kq_tap(uint8_t sc, int shift)		/* sc may carry E0 in bit 8 */
{
	if (shift)
		kq_put(0x2A);
	if (sc & 0x80u)		/* here: extended key (E0 xx) */
		kq_put(0xE0);
	kq_put((uint8_t)(sc & 0x7Fu));
	if (sc & 0x80u)
		kq_put(0xE0);
	kq_put((uint8_t)(sc | 0x80u));
	if (shift)
		kq_put(0xAA);
}

static void kq_type(const char *t)
{
	for (; *t; t++)
		if (*t >= ' ' && *t <= '~')
		{
			uint8_t v = asc_sc[*t - ' '];
			kq_tap((uint8_t)(v & 0x7Fu), (v & 0x80u) != 0);
		}
}

/* key names: bit 7 of the code = extended (E0) */
static const struct { char name[6]; uint8_t sc; } key_names[] =
{
	{"ENTER",0x1C},{"ESC",0x01},{"BS",0x0E},{"TAB",0x0F},{"SPACE",0x39},
	{"F1",0x3B},{"F2",0x3C},{"F3",0x3D},{"F4",0x3E},{"F5",0x3F},{"F6",0x40},
	{"F7",0x41},{"F8",0x42},{"F9",0x43},{"F10",0x44},{"F11",0x57},{"F12",0x58},
	{"UP",0xC8},{"DOWN",0xD0},{"LEFT",0xCB},{"RIGHT",0xCD},{"HOME",0xC7},
	{"END",0xCF},{"PGUP",0xC9},{"PGDN",0xD1},{"INS",0xD2},{"DEL",0xD3},
	{"CTRL",0x1D},{"ALT",0x38},{"SHIFT",0x2A}
};

static int key_code(const char *n, uint8_t *sc)
{
	unsigned i;
	if (n[0] && !n[1])
	{
		char c = (n[0] >= 'A' && n[0] <= 'Z') ? (char)(n[0] + 32) : n[0];
		if (c >= ' ' && c <= '~')
		{
			*sc = (uint8_t)(asc_sc[c - ' '] & 0x7Fu);
			return 1;
		}
	}
	for (i = 0; i < sizeof(key_names) / sizeof(key_names[0]); i++)
		if (!strcmp(n, key_names[i].name))
		{
			*sc = key_names[i].sc;
			return 1;
		}
	return 0;
}

static void kq_make(uint8_t sc, int up)
{
	if (sc & 0x80u)
		kq_put(0xE0);
	kq_put((uint8_t)((sc & 0x7Fu) | (up ? 0x80u : 0u)));
}

/* "CTRL+ALT+DEL": modifiers down, last key tapped, modifiers up */
static int kq_combo(char *t)
{
	uint8_t sc[4];
	int n = 0, i;
	char *p = t;
	while (n < 4)
	{
		char *e = strchr(p, '+');
		if (e && e != p)	/* "+" alone or a trailing '+' is the key itself */
			*e = 0;
		else
			e = 0;
		if (!key_code(p, &sc[n]))
			return 0;
		n++;
		if (!e)
			break;
		p = e + 1;
	}
	if (kq_free() < (uint32_t)n * 4u)
		return 0;
	for (i = 0; i < n; i++)
		kq_make(sc[i], 0);
	for (i = n - 1; i >= 0; i--)
		kq_make(sc[i], 1);
	return 1;
}

/* ---------------------------------------------------------------------
 * Text screen: BIOS data area and B8000 (both in MCU RAM, never in the
 * PSRAM cache, so this also works while stopped).
 * ------------------------------------------------------------------- */
typedef struct { uint8_t mode, cols, rows, cx, cy; uint32_t base; } ScrInfo;

static int screen_info(ScrInfo *si)
{
	uint8_t page;
	uint16_t start;
	si->mode = cpu_read8(0x449);
	si->cols = cpu_read8(0x44A);
	si->rows = (uint8_t)(cpu_read8(0x484) + 1u);
	page = cpu_read8(0x462);
	start = (uint16_t)(cpu_read8(0x44E) | (cpu_read8(0x44F) << 8));
	si->cx = cpu_read8(0x450 + (page & 7u) * 2u);
	si->cy = cpu_read8(0x451 + (page & 7u) * 2u);
	if (si->rows < 25u || si->rows > 50u)
		si->rows = 25;
	if ((si->mode > 3u) || EGA_IsActive() || si->cols == 0u || si->cols > 80u ||
		(uint32_t)start + (uint32_t)si->cols * si->rows * 2u > CGA_MEM_SIZE)
	{
		si->cols = si->rows = 0;	/* graphics: no text */
		return 0;
	}
	si->base = CGA_BASE + start;
	return 1;
}

static uint8_t screen_byte(const ScrInfo *si, uint32_t i, int attr)
{
	return cpu_read8(si->base + (attr ? i : i * 2u));
}

/* ---------------------------------------------------------------------
 * Cached open file: consecutive READ/WRITE/CRC of one big image reuse it,
 * so FatFs does not walk the cluster chain from the start every time.
 * ------------------------------------------------------------------- */
static uint8_t xf_state;		/* 0 closed, 1 read, 2 read/write */
static unsigned int xf_gen;
static uint32_t xf_used;

static void xf_close(void)
{
	if (!xf_state)
		return;
	if (work && xf_gen == SD_MountGeneration())
		f_close(&work->xf);		/* f_close also syncs after writes */
	xf_state = 0;
}

static FRESULT xf_open(const char *path, int write, int create)
{
	FRESULT fr;
	if (xf_state && (strcmp(path, work->xf_path) != 0 || (write && xf_state != 2) ||
		create || xf_gen != SD_MountGeneration()))
		xf_close();
	if (!xf_state)
	{
		BYTE mode = FA_READ;
		if (write)
			mode = (BYTE)(FA_READ | FA_WRITE | (create ? FA_CREATE_ALWAYS : FA_OPEN_ALWAYS));
		fr = f_open(&work->xf, path, mode);
		if (fr != FR_OK)
			return fr;
		strcpy(work->xf_path, path);	/* path < 256 (take_path) */
		xf_state = write ? 2u : 1u;
		xf_gen = SD_MountGeneration();
	}
	xf_used = ms_now();
	return FR_OK;
}

/* ---------------------------------------------------------------------
 * Machine control
 * ------------------------------------------------------------------- */
static void hl_stop(void)
{
	uint32_t size;
	if (!hostlink_run)
		return;
	hostlink_run = 0;
	speaker_pause(1);
	work = (HlWork *)APS6404L_Borrow(&size);
	if (work && size < sizeof(HlWork))
		work = 0;
	printf("HostLink: emulation stopped%s\r\n",
		work ? "" : " (no PSRAM: SD card access unavailable)");
}

/* end of the stopped state: SD work area back to the PSRAM cache */
static void hl_release(void)
{
	xf_close();
	if (work)
	{
		work = 0;
		APS6404L_Return();
	}
}

static void hl_reset_pc(void)
{
	printf("HostLink: PC cold start\r\n");
	hl_release();
	disks_closed = 0;
	EGA_Leave();
	EGA_TextFontBuiltin();
	AT_Reset();			/* devices, CPU; keys typed before are dropped */
	AT_ColdBoot();		/* POST (reopens the disk images), then INT 19h */
	hostlink_run = 1;
}

static void hl_run(void)
{
	if (disks_closed)
	{
		printf("HostLink: disk images were changed - restarting the PC\r\n");
		hl_reset_pc();
		return;
	}
	hl_release();
	if (!hostlink_run)
	{
		hostlink_run = 1;
		speaker_pause(0);
		printf("HostLink: emulation running\r\n");
	}
}

static void hl_warm(void)
{
	hl_release();
	disks_closed = 0;
	AT_WarmBoot();		/* reopens closed images at INT 19h */
	hostlink_run = 1;
}

static void hl_reboot(void)
{
	printf("HostLink: MCU reset\r\n");
	hl_release();
	while (!U4STAbits.TRMT);
	__builtin_disable_interrupts();
	SYSKEY = 0x00000000u;
	SYSKEY = 0xAA996655u;
	SYSKEY = 0x556699AAu;
	RSWRSTSET = 1u;
	(void)RSWRST;
	for (;;);
}

static void do_action(int act)
{
	switch (act)
	{
		case ACT_RESET:  hl_reset_pc(); break;
		case ACT_WARM:   hl_warm(); break;
		case ACT_REBOOT: hl_reboot(); break;
		case ACT_RUN:    hl_run(); break;
		default: break;
	}
}

/* ---------------------------------------------------------------------
 * Binary commands. The request and the reply share one buffer: handlers
 * take their arguments (the path is copied) before they write the reply
 * from offset 0. All of them run only while stopped (work != NULL).
 * ------------------------------------------------------------------- */
static int take_path(char *dst, const uint8_t *src, uint32_t n)
{
	if (n == 0 || n >= 256u)
		return 0;
	memcpy(dst, src, n);
	dst[n] = 0;
	return 1;
}

static uint8_t fs_status(FRESULT fr)
{
	return fr == FR_OK ? ST_OK : (uint8_t)(ST_FS + fr);
}

static uint8_t cmd_list(uint8_t *b, const uint8_t *p, uint32_t n, uint16_t *rlen)
{
	char path[256];
	uint16_t start, idx = 0;
	uint32_t o = 1;
	FRESULT fr;

	if (n < 2u)
		return ST_ARGS;
	start = get16(p);
	if (n == 2u)
		strcpy(path, "/");
	else if (!take_path(path, p + 2, n - 2u))
		return ST_ARGS;
	fr = f_opendir(&work->dir, path);
	if (fr != FR_OK)
		return fs_status(fr);
	b[0] = 0;				/* more */
	for (;;)
	{
		uint32_t nl;
		fr = f_readdir(&work->dir, &work->fno);
		if (fr != FR_OK || work->fno.fname[0] == 0)
			break;
		if (idx++ < start)
			continue;
		nl = strlen(work->fno.fname);
		if (nl > 255u)
			nl = 255u;
		if (o + 6u + nl > HL_DATA_MAX)
		{
			b[0] = 1;		/* ask again from the next index */
			break;
		}
		b[o] = work->fno.fattrib;
		put32(&b[o + 1], (uint32_t)work->fno.fsize);
		b[o + 5] = (uint8_t)nl;
		memcpy(&b[o + 6], work->fno.fname, nl);
		o += 6u + nl;
	}
	f_closedir(&work->dir);
	*rlen = (uint16_t)o;
	return fs_status(fr);
}

static uint8_t cmd_stat(uint8_t *b, const uint8_t *p, uint32_t n, uint16_t *rlen)
{
	char path[256];
	FRESULT fr;
	if (!take_path(path, p, n))
		return ST_ARGS;
	xf_close();				/* size of a file written just now */
	fr = f_stat(path, &work->fno);
	if (fr != FR_OK)
		return fs_status(fr);
	b[0] = work->fno.fattrib;
	put32(&b[1], (uint32_t)work->fno.fsize);
	*rlen = 5;
	return ST_OK;
}

static uint8_t cmd_read(uint8_t *b, const uint8_t *p, uint32_t n, uint16_t *rlen)
{
	char path[256];
	uint32_t off, len;
	UINT br = 0;
	FRESULT fr;
	if (n < 7u || !take_path(path, p + 6, n - 6u))
		return ST_ARGS;
	off = get32(p);
	len = get16(p + 4);
	if (len > HL_DATA_MAX)
		return ST_ARGS;
	fr = xf_open(path, 0, 0);
	if (fr == FR_OK)
		fr = f_lseek(&work->xf, off);
	if (fr == FR_OK && off < f_size(&work->xf))
		fr = f_read(&work->xf, b, len, &br);
	*rlen = (uint16_t)br;
	return fs_status(fr);
}

static uint8_t cmd_write(uint8_t *b, const uint8_t *p, uint32_t n, uint16_t *rlen)
{
	char path[256];
	uint32_t off, plen, dlen;
	uint8_t flags;
	UINT bw = 0;
	FRESULT fr;
	if (n < 6u)
		return ST_ARGS;
	off = get32(p);
	flags = p[4];
	plen = p[5];
	if (n < 6u + plen || !take_path(path, p + 6, plen))
		return ST_ARGS;
	dlen = n - 6u - plen;
	if (dlen > HL_DATA_MAX)
		return ST_ARGS;
	/* the emulator's own FIL of this image would be stale */
	if (AT_DiskCloseFile(path))
		disks_closed = 1;
	fr = xf_open(path, 1, (flags & 1u) != 0);
	if (fr == FR_OK)
		fr = f_lseek(&work->xf, off);
	if (fr == FR_OK && dlen)
		fr = f_write(&work->xf, p + 6 + plen, dlen, &bw);
	if (fr == FR_OK && bw != dlen)
		fr = FR_DENIED;		/* card full */
	put32(b, bw);			/* the data was used above */
	*rlen = 4;
	return fs_status(fr);
}

/* CRC32 of count blocks of blk bytes from off (short or empty past EOF) */
static uint8_t cmd_crc(uint8_t *b, const uint8_t *p, uint32_t n, uint16_t *rlen)
{
	char path[256];
	uint8_t *chunk;
	uint32_t off, blk, i;
	uint16_t count;
	FRESULT fr;
	if (n < 11u || !take_path(path, p + 10, n - 10u))
		return ST_ARGS;
	off = get32(p);
	blk = get32(p + 4);
	count = get16(p + 8);
	if (blk == 0u || blk > 0x100000u || count == 0u || count > HL_DATA_MAX / 4u)
		return ST_ARGS;
	chunk = b + HL_DATA_MAX;	/* past the CRC list: 300 bytes spare, use 256 */
	fr = xf_open(path, 0, 0);
	if (fr == FR_OK)
		fr = f_lseek(&work->xf, off);
	for (i = 0; i < count && fr == FR_OK; i++)
	{
		uint32_t crc = 0, left = blk;
		while (left)
		{
			UINT br = 0;
			uint32_t k = left > 256u ? 256u : left;
			fr = f_read(&work->xf, chunk, k, &br);
			if (fr != FR_OK)
				break;
			crc = crc32_update(crc, chunk, br);
			left -= k;
			if (br < k)
				break;		/* end of file */
		}
		put32(&b[i * 4u], crc);
	}
	*rlen = (uint16_t)(count * 4u);
	return fs_status(fr);
}

static uint8_t cmd_path_op(uint8_t cmd, const uint8_t *p, uint32_t n)
{
	char path[256];
	FRESULT fr;
	if (!take_path(path, p, n))
		return ST_ARGS;
	xf_close();
	if (cmd == CMD_DELETE)
	{
		if (AT_DiskCloseFile(path))
			disks_closed = 1;
		fr = f_unlink(path);
	}
	else
		fr = f_mkdir(path);
	return fs_status(fr);
}

static uint16_t cmd_info(uint8_t *b)
{
	int n;
	b[0] = HL_PROTO;
	b[1] = hostlink_run;
	b[2] = FileSestem_Present() ? 1u : 0u;
	b[3] = disks_closed;
	put32(&b[4], UART_RxLost());
	put16(&b[8], HL_DATA_MAX);
	n = snprintf((char *)&b[10], HL_SMALL_MAX - 10u, "PC_AT %s", Ver_SW);
	if (n > (int)HL_SMALL_MAX - 11)
		n = (int)HL_SMALL_MAX - 11;
	return (uint16_t)(10 + n);
}

/* SCREEN reply sent straight from video memory (no buffer):
 * mode cols rows cx cy, then cols*rows chars (flags bit0: char,attr pairs).
 * Bit 7 of mode: blinking is off, attribute bit 7 is a bright background. */
static void screen_reply(uint8_t seq, uint8_t flags)
{
	ScrInfo si;
	uint8_t hdr[12];
	uint32_t n, i, crc;
	int attr = (flags & 1u) != 0;
	screen_info(&si);
	n = (uint32_t)si.cols * si.rows * (attr ? 2u : 1u);
	hdr[0] = HL_SYNC0;
	hdr[1] = HL_SYNC1_RESP;
	hdr[2] = CMD_SCREEN;
	hdr[3] = seq;
	hdr[4] = ST_OK;
	put16(&hdr[5], (uint16_t)(5u + n));
	hdr[7] = (uint8_t)(si.mode | (CGA_GetBlink() ? 0u : 0x80u));
	hdr[8] = si.cols;
	hdr[9] = si.rows;
	hdr[10] = si.cx;
	hdr[11] = si.cy;
	crc = crc32_update(0, &hdr[2], 10u);
	tx_bytes(hdr, 12u);
	for (i = 0; i < n; i++)
	{
		uint8_t b = screen_byte(&si, i, attr);
		crc = crc32_update(crc, &b, 1u);
		UART_Write((char)b);
	}
	put32(hdr, crc);
	tx_bytes(hdr, 4u);
}

/* ---------------------------------------------------------------------
 * Graphics screenshot (EGA planar or CGA 4/6). GFXINFO: kind (0 none,
 * 1 EGA, 2 CGA 320x200x4, 3 CGA 640x200x2), width, height, start, bytes
 * per line, 16 colours RGB565. GFXREAD: plane, offset, length -> bytes
 * (EGA plane 0..3; CGA: plane 0 = B8000). Sent straight from memory.
 * ------------------------------------------------------------------- */
static uint16_t gfx_info(uint8_t *b)
{
	uint16_t w = 0, h = 0, st = 0, bpl = 0, fg;
	const uint16_t *pal = 0;
	uint8_t kind = 0;
	int i;
	memset(b, 0, 9u + 32u);
	if (EGA_ShotInfo(&w, &h, &st, &bpl, &pal))
		kind = 1;
	else if (CGA_IsGraphics())
	{
		static uint16_t p16[16];
		const uint16_t *p4;
		CGA_ShotPalette(&p4, &fg);
		kind = (CGA_GetMode() == VMODE_640x200_2) ? 3u : 2u;
		w = (kind == 3u) ? 640u : 320u;
		h = 200;
		bpl = 80;
		for (i = 0; i < 4; i++)
			p16[i] = p4[i];
		p16[0] = 0;
		p16[1] = (kind == 3u) ? fg : p4[1];
		pal = p16;
	}
	b[0] = kind;
	put16(&b[1], w);
	put16(&b[3], h);
	put16(&b[5], st);
	put16(&b[7], bpl);
	if (pal)
		for (i = 0; i < 16; i++)
			put16(&b[9 + i * 2], pal[i]);
	return 9u + 32u;
}

static void gfx_read_reply(uint8_t seq, const uint8_t *p, uint16_t n)
{
	uint8_t hdr[7];
	uint32_t crc, i, off, len = 0;
	uint8_t plane = 0, st = ST_OK;
	int ega = EGA_IsActive();
	if (n < 7u)
		st = ST_ARGS;
	else
	{
		plane = p[0];
		off = get32(&p[1]);
		len = get16(&p[5]);
		if (len > HL_DATA_MAX || plane > 3u || (!ega && plane) ||
			off + len > (ega ? 0x10000u : (uint32_t)CGA_MEM_SIZE))
		{
			st = ST_ARGS;
			len = 0;
		}
	}
	hdr[0] = HL_SYNC0;
	hdr[1] = HL_SYNC1_RESP;
	hdr[2] = CMD_GFXREAD;
	hdr[3] = seq;
	hdr[4] = st;
	put16(&hdr[5], (uint16_t)len);
	crc = crc32_update(0, &hdr[2], 5u);
	tx_bytes(hdr, 7u);
	for (i = 0; i < len; i++)
	{
		uint8_t v = ega ? EGA_PlaneByte(plane, (uint16_t)(off + i))
			: cpu_read8(CGA_BASE + off + i);
		crc = crc32_update(crc, &v, 1u);
		UART_Write((char)v);
	}
	put32(hdr, crc);
	tx_bytes(hdr, 4u);
}

/* buf: the received frame (cmd seq len16 payload crc32), or NULL when the
 * payload did not fit and was skipped; hdr_in holds cmd seq len16 */
static void frame_exec(uint8_t *buf, const uint8_t *hdr_in)
{
	uint8_t cmd = hdr_in[0], seq = hdr_in[1];
	uint16_t len = get16(&hdr_in[2]);
	uint16_t rlen = 0;
	uint8_t st = ST_OK;
	int act = ACT_NONE;
	uint8_t *b = buf;
	uint8_t hdr[7];
	uint32_t crc;

	if (!buf)
		st = hostlink_run ? ST_RUNNING : (work ? ST_ARGS : ST_NOBUF);
	else if (crc32_update(0, buf, 4u + len) != get32(&buf[4 + len]))
		st = ST_CRC;
	else if (cmd == CMD_SCREEN)
	{
		screen_reply(seq, len ? buf[4] : 0u);
		return;
	}
	else if (cmd == CMD_GFXREAD)
	{
		gfx_read_reply(seq, &buf[4], len);
		return;
	}
	else if (cmd == CMD_GFXINFO)
		rlen = gfx_info(b);
	else if (cmd == CMD_MOUSE)
	{
		/* int16 dx, int16 dy, u8 buttons: as from the PS/2 mouse */
		if (len < 5u)
			st = ST_ARGS;
		else
			Mouse_ExtMotion((int16_t)get16(&buf[4]), (int16_t)get16(&buf[6]), buf[8]);
	}
	else if (cmd == CMD_KEYS)
	{
		uint16_t i;
		if (kq_free() < len)
			st = ST_KBFULL;		/* try again a little later */
		else
			for (i = 0; i < len; i++)
				kq_put(buf[4 + i]);
		put16(b, (uint16_t)kq_free());
		rlen = 2;
	}
	else if (cmd >= CMD_LIST && cmd != CMD_CLOSE)
	{
		const uint8_t *p = &buf[4];
		if (hostlink_run)
			st = ST_RUNNING;
		else if (!work)
			st = ST_NOBUF;
		else if (!FileSestem_Present())
			st = ST_NOSD;
		else
			switch (cmd)
			{
				case CMD_LIST:   st = cmd_list(b, p, len, &rlen); break;
				case CMD_STAT:   st = cmd_stat(b, p, len, &rlen); break;
				case CMD_READ:   st = cmd_read(b, p, len, &rlen); break;
				case CMD_WRITE:  st = cmd_write(b, p, len, &rlen); break;
				case CMD_CRC:    st = cmd_crc(b, p, len, &rlen); break;
				case CMD_DELETE:
				case CMD_MKDIR:  st = cmd_path_op(cmd, p, len); break;
				default:         st = ST_UNKNOWN; break;
			}
	}
	else
		switch (cmd)
		{
			case CMD_INFO:   rlen = cmd_info(b); break;
			case CMD_STOP:   hl_stop(); break;
			case CMD_RUN:    act = ACT_RUN; break;
			case CMD_RESET:  act = ACT_RESET; break;
			case CMD_WARM:   act = ACT_WARM; break;
			case CMD_REBOOT: act = ACT_REBOOT; break;
			case CMD_CLOSE:  xf_close(); break;
			default:         st = ST_UNKNOWN; break;
		}

	hdr[0] = HL_SYNC0;
	hdr[1] = HL_SYNC1_RESP;
	hdr[2] = cmd;
	hdr[3] = seq;
	hdr[4] = st;
	put16(&hdr[5], rlen);
	crc = crc32_update(0, &hdr[2], 5u);
	if (rlen)
		crc = crc32_update(crc, b, rlen);
	tx_bytes(hdr, 7u);
	if (rlen)
		tx_bytes(b, rlen);
	put32(hdr, crc);
	tx_bytes(hdr, 4u);
	do_action(act);
}

/* ---------------------------------------------------------------------
 * Text commands
 * ------------------------------------------------------------------- */
static char line[128];
static uint8_t line_n;

static void text_dir(const char *path)
{
	FRESULT fr;
	if (!work)
	{
		printf(hostlink_run ? "STOP first\r\n" : "no PSRAM: SD access unavailable\r\n");
		return;
	}
	if (!FileSestem_Present())
	{
		printf("no SD card\r\n");
		return;
	}
	xf_close();
	fr = f_opendir(&work->dir, *path ? path : "/");
	if (fr != FR_OK)
	{
		printf("error %d\r\n", (int)fr);
		return;
	}
	while (f_readdir(&work->dir, &work->fno) == FR_OK && work->fno.fname[0])
		printf("%-24s %s %10lu\r\n", work->fno.fname,
			(work->fno.fattrib & AM_DIR) ? "<DIR>" : "     ",
			(unsigned long)work->fno.fsize);
	f_closedir(&work->dir);
}

static void text_exec(void)
{
	char *arg;
	int i;
	line[line_n] = 0;
	for (i = 0; line[i] && line[i] != ' '; i++)
		if (line[i] >= 'a' && line[i] <= 'z')
			line[i] = (char)(line[i] - 32);
	arg = &line[i];
	while (*arg == ' ')
		*arg++ = 0;
	line[i] = 0;
	printf("\r\n");
	if (!line[0])
		return;
	if (!strcmp(line, "STOP"))
		hl_stop();
	else if (!strcmp(line, "RUN"))
		hl_run();
	else if (!strcmp(line, "RESET"))
		hl_reset_pc();
	else if (!strcmp(line, "WARM"))
		hl_warm();
	else if (!strcmp(line, "REBOOT"))
		hl_reboot();
	else if (!strcmp(line, "PERF"))
	{
		/* last full second of the main loop (PC_AT.c) */
		uint32_t tot = perf_last.run + perf_last.render + perf_last.poll + perf_last.other;
		if (!tot)
			tot = 1;
		printf("guest %lu instr/s (%lu slices), CPU: emulation %lu%%, screen %lu%%,"
			" devices %lu%%, other %lu%%; screen lines drawn %lu/s;"
			" PSRAM fills %lu/s, write-backs %lu/s\r\n",
			(unsigned long)perf_last.instr, (unsigned long)perf_last.slices,
			(unsigned long)(perf_last.run * 100ull / tot),
			(unsigned long)(perf_last.render * 100ull / tot),
			(unsigned long)(perf_last.poll * 100ull / tot),
			(unsigned long)(perf_last.other * 100ull / tot),
			(unsigned long)perf_last.lines,
			(unsigned long)perf_last.fills, (unsigned long)perf_last.wbs);
	}
	else if (!strcmp(line, "STATUS"))
		printf("emulation %s, SD %s%s, UART bytes lost %lu\r\n",
			hostlink_run ? "running" : "STOPPED",
			FileSestem_Present() ? "present" : "absent",
			disks_closed ? ", images closed (RUN restarts the PC)" : "",
			(unsigned long)UART_RxLost());
	else if (!strcmp(line, "DIR"))
		text_dir(arg);
	else if (!strcmp(line, "TYPE"))
	{
		if (kq_free() < strlen(arg) * 6u)
			printf("keyboard queue full\r\n");
		else
			kq_type(arg);
	}
	else if (!strcmp(line, "KEY"))
	{
		char *t = arg;
		while (*t)
		{
			char *e = strchr(t, ' ');
			int j;
			if (e)
				*e = 0;
			for (j = 0; t[j]; j++)
				if (t[j] >= 'a' && t[j] <= 'z')
					t[j] = (char)(t[j] - 32);
			if (*t && !kq_combo(t))
				printf("unknown key or queue full: %s\r\n", t);
			if (!e)
				break;
			t = e + 1;
			while (*t == ' ')
				t++;
		}
	}
	else if (!strcmp(line, "MOUSE"))
	{
		int dx = 0, dy = 0, bt = 0;
		int x, y, b, sh, fl;
		if (sscanf(arg, "%d %d %d", &dx, &dy, &bt) >= 2)
			Mouse_ExtMotion(dx, dy, (uint8_t)bt);
		Mouse_GetState(&x, &y, &b, &sh, &fl);
		printf("MOUSE x=%d y=%d buttons=%d show=%d%s%s%s%s\r\n", x, y, b, sh,
			(fl & 1) ? " other-driver" : "", (fl & 2) ? " gfx-pointer" : "",
			(fl & 4) ? " text-pointer" : "", (fl & 8) ? " com1-on" : "");
		Mouse_SerDebug();
	}
	else if (!strcmp(line, "SB"))
		SB_Debug(arg);
	else if (!strcmp(line, "SCREEN"))
	{
		ScrInfo si;
		uint32_t r, c;
		if (!screen_info(&si))
			printf("graphics mode %02Xh: no text\r\n", si.mode);
		else
		{
			for (r = 0; r < si.rows; r++)
			{
				char row[81];
				uint32_t e = 0;
				for (c = 0; c < si.cols; c++)
				{
					uint8_t ch = screen_byte(&si, r * si.cols + c, 0);
					row[c] = (ch >= 0x20u && ch < 0x7Fu) ? (char)ch : (ch ? '.' : ' ');
					if (row[c] != ' ')
						e = c + 1u;
				}
				row[e] = 0;
				printf("%s\r\n", row);
			}
			printf("[mode %u, %ux%u, cursor %u,%u]\r\n", si.mode, si.cols, si.rows, si.cx, si.cy);
		}
	}
	else if (!strcmp(line, "HELP") || !strcmp(line, "?"))
		printf("STOP    stop the emulation (needed for SD card access)\r\n"
			"RUN     continue (restarts the PC if a disk image was written)\r\n"
			"RESET   PC cold start (POST)\r\n"
			"WARM    Ctrl+Alt+Del\r\n"
			"REBOOT  reset the MCU\r\n"
			"STATUS  state\r\n"
			"PERF    speed of the last second\r\n"
			"DIR [path]  list the SD card (stopped)\r\n"
			"TYPE text   type text on the PC keyboard\r\n"
			"KEY ENTER ESC F1..F12 UP DOWN LEFT RIGHT CTRL+C ALT+X CTRL+ALT+DEL ...\r\n"
			"SCREEN      text screen of the PC\r\n"
			"MOUSE dx dy [buttons]  mouse motion as from the PS/2 mouse\r\n"
			"Files: Tools/pcat_link.py on the PC\r\n");
	else
		printf("unknown command, HELP for the list\r\n");
}

/* ---------------------------------------------------------------------
 * Receive state machine
 * ------------------------------------------------------------------- */
enum { RX_TEXT, RX_SYNC, RX_HEAD, RX_BODY, RX_SKIP };
static uint8_t rx_state = RX_TEXT;
static uint8_t rx_hdr[4];		/* cmd seq len16 */
static uint8_t *rx_buf;
static uint32_t rx_pos, rx_need;
static uint32_t rx_last;

void HostLink_Service(void)
{
	int c;
	uint32_t now = ms_now();

	if (rx_state != RX_TEXT && now - rx_last > HL_TIMEOUT_MS)
		rx_state = RX_TEXT;		/* frame broken off: back to text */
	if (xf_state && now - xf_used > HL_IDLE_MS)
		xf_close();
	kq_pump(now);

	while ((c = UART_RxByte()) >= 0)
	{
		rx_last = now;
		switch (rx_state)
		{
			case RX_TEXT:
				if (c == HL_SYNC0)
					rx_state = RX_SYNC;
				else if (c == '\r' || c == '\n')
				{
					if (line_n)
						text_exec();
					line_n = 0;
				}
				else if (c == 0x08 || c == 0x7F)
				{
					if (line_n)
					{
						line_n--;
						PutS_UART("\b \b");
					}
				}
				else if (c >= 0x20 && c < 0x7F && line_n < sizeof(line) - 1u)
				{
					line[line_n++] = (char)c;
					UART_Write((char)c);	/* echo */
				}
				break;
			case RX_SYNC:
				if (c == HL_SYNC1_REQ)
				{
					rx_state = RX_HEAD;
					rx_pos = 0;
				}
				else if (c != HL_SYNC0)
					rx_state = RX_TEXT;
				break;
			case RX_HEAD:
				rx_hdr[rx_pos++] = (uint8_t)c;
				if (rx_pos == 4u)
				{
					uint32_t len = get16(&rx_hdr[2]);
					uint32_t cap = work ? HL_REQ_MAX : HL_SMALL_MAX;
					rx_buf = work ? work->fbuf : small_buf;
					rx_need = 4u + len + 4u;
					if (len > cap)
					{
						rx_pos = 4u;	/* consume it, then answer with an error */
						rx_state = RX_SKIP;
					}
					else
					{
						memcpy(rx_buf, rx_hdr, 4u);
						rx_state = RX_BODY;
					}
				}
				break;
			case RX_BODY:
				rx_buf[rx_pos++] = (uint8_t)c;
				if (rx_pos == rx_need)
				{
					rx_state = RX_TEXT;
					frame_exec(rx_buf, rx_hdr);
					now = ms_now();
				}
				break;
			case RX_SKIP:
				if (++rx_pos == rx_need)
				{
					rx_state = RX_TEXT;
					frame_exec(0, rx_hdr);
					now = ms_now();
				}
				break;
		}
	}
}
