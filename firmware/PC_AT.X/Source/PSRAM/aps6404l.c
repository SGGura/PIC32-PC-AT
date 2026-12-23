#include <xc.h>
#include <string.h>
#include <stdio.h>
#include "Board.h"
#include "aps6404l.h"

/* RA4 / RA15 — GPIO CS (active-low). LAT=1 before TRIS=0 avoids select glitch. */
#define PSRAM_CS_HIGH()  do { LATASET = (1u << 4); } while (0)
#define PSRAM_CS_LOW()   do { LATACLR = (1u << 4); } while (0)
#define FLASH_CS_HIGH()  do { LATASET = (1u << 15); } while (0)

static void flash_cs_idle(void)
{
	/* NOR FLASH on same SPI4 — must stay deselected (RA15 high) */
	FLASH_CS_HIGH();
	TRISAbits.TRISA15 = 0;
}

static void psram_cs_gpio(void)
{
	PSRAM_CS_HIGH();
	TRISAbits.TRISA4 = 0;
}

#define CMD_READ       0x03
#define CMD_FAST_READ  0x0B
#define CMD_WRITE      0x02
#define CMD_RESET_EN   0x66
#define CMD_RESET      0x99
#define CMD_READ_ID    0x9F
#define CMD_EXIT_QPI   0xF5

#define APM_VENDOR_ID  0x0D

/*
 * SPI4 on PBCLK2 (bus shared with the on-board NOR FLASH).
 * Fsck = PBCLK2 / (2*(BRG+1)), PBCLK2 = 126 MHz:
 *   BRG 0 = 63 MHz, 1 = 31.5 MHz, 2 = 21 MHz (turbo 300 MHz: PBCLK2 =
 *   150 MHz, 75 / 37.5 / 25 MHz - the pattern test picks what works).
 * APS6404L: Fast Read (0Bh) / Write up to 133 MHz, Read ID ~33 MHz.
 * PIC32MZ EF datasheet: SPI SCK up to 50 MHz, so 63 MHz is beyond the MCU
 * spec: at start-up the fastest clock that passes a read/write pattern test
 * is taken (63 -> 31.5 -> 21 MHz). PSRAM_SPI_BRG_MIN = 1 keeps the run
 * clock inside the MCU spec, 2 = the old 21 MHz.
 */
#define SPI_BRG_PROBE      150	/* slow probe */
#ifndef PSRAM_SPI_BRG_MIN
#define PSRAM_SPI_BRG_MIN  0
#endif

/*
 * Host cache for the guest RAM that lives in PSRAM (256..640 KB).
 *  - 256-byte lines: a miss moves 256 bytes, not 1 KB;
 *  - fully associative through a page table: any guest page may sit in any
 *    line, lookup is one table read (no conflicts between code, data and
 *    stack that happen to be 16 KB apart);
 *  - CLOCK replacement (second chance): recently used pages stay;
 *  - write-back of the modified 32-byte sub-blocks only.
 */
#define CACHE_SHIFT    8
#define CACHE_LINE     (1u << CACHE_SHIFT)			/* 256 B */
#define CACHE_LINES    256u							/* 64 KB */
#define CACHE_PAGES    (0xA0000u >> CACHE_SHIFT)	/* guest RAM below 640 KB */
/* EMS page frame (64 KB at D000): 256 more cache keys after the guest
 * pages. A key is "what the guest sees"; the line also keeps the PSRAM
 * page it came from, which for the frame depends on the EMS mapping. */
#define FRAME_KEYS     (0x10000u >> CACHE_SHIFT)
#define FRAME_KEY0     CACHE_PAGES
/* EGA: upper 32 KB of each of the 4 planes (256 KB card), PSRAM
 * EGAHI_PSRAM.. (between guest RAM and EMS); key = PSRAM page there. */
#define EGAHI_PSRAM    0xC0000u
#define EGAHI_BYTES    0x20000u
#define EGAHI_KEYS     (EGAHI_BYTES >> CACHE_SHIFT)
#define EGAHI_KEY0     (FRAME_KEY0 + FRAME_KEYS)
#define CACHE_KEYS     (EGAHI_KEY0 + EGAHI_KEYS)	/* keys with a page_line entry */
/* XMS (guest 1..5 MB = PSRAM 100000h..4FFFFFh): too many pages for a direct
 * table (16384 x 2 B); a direct-mapped hash slot per XMS_HASH pages instead.
 * Two XMS pages XMS_HASH*256 B apart cannot be cached together. */
#define XMS_KEY0       CACHE_KEYS
#define XMS_HASH       2048u
#define SUB_SHIFT      5							/* 32-byte dirty granules */
#define PAGE_NONE      0xFFFFu

static uint8_t  line_data[CACHE_LINES][CACHE_LINE] __attribute__((aligned(8)));
static uint8_t  cache_lent;				/* line_data lent out (APS6404L_Borrow) */
static uint16_t line_page[CACHE_LINES];		/* cache key held by the line */
static uint16_t line_addr[CACHE_LINES];		/* PSRAM page (256 B) of the line */
static uint16_t frame_base[4];				/* PSRAM page of each 16 KB frame page */
static uint8_t  line_dirty[CACHE_LINES];	/* bit n: sub-block n modified */
static uint8_t  line_ref[CACHE_LINES];		/* CLOCK reference bit */
static uint16_t page_line[CACHE_KEYS];		/* key -> line, PAGE_NONE */
static uint16_t xms_slot[XMS_HASH];			/* XMS key hash -> line, PAGE_NONE */
static uint16_t clock_hand;
static uint8_t psram_ok;
static uint8_t spi_ready;
static uint8_t last_id[4];

static void delay_us(unsigned us)
{
	unsigned long t0 = _CP0_GET_COUNT();
	unsigned long wait = (unsigned long)us * (GetSystemClock() / 2u / 1000000u);
	if (wait < 50ul)
		wait = 50ul;
	while ((_CP0_GET_COUNT() - t0) < wait);
}

/*
 * APS6404L: CE# may stay low at most tCEM (~8 us, see datasheet) — the chip
 * needs CE# high to run its internal DRAM refresh. Every transfer is split
 * into bursts so that (header + burst) bytes take well under tCEM; the CPU
 * keeps the FIFO fed at ~0.13 us/byte at best, so 63 MHz is CPU-bound:
 *   21 MHz:   (5 + 12) B x 0.38 us = 6.5 us
 *   31.5 MHz: (5 + 20) B x 0.25 us = 6.3 us
 *   63 MHz:   (5 + 32) B x ~0.13 us = ~4.8 us
 * Interrupts are off for one burst (a few us) so an ISR cannot stretch
 * CE# low past tCEM.
 */
static const uint8_t brg_burst[3] = { 32, 20, 12 };	/* by BRG 0..2 */
static unsigned spi_brg_run = 2;
static unsigned psram_burst = 12;

/* SPI4 runs with ENHBUF=1 (16-deep FIFOs): RX-ready is "not RX empty". */
static inline uint8_t spi_xchg(uint8_t v)
{
	SPI4BUF = v;
	while (SPI4STATbits.SPIRBE);
	return (uint8_t)SPI4BUF;
}

static void spi_rx_drain(void)
{
	while (!SPI4STATbits.SPIRBE)
		(void)SPI4BUF;
}

/*
 * Stream hdr[0..hn) followed by n data bytes (tx==NULL -> 0xFF fill) with
 * the FIFO kept busy; RX bytes after the header go to rx (if not NULL).
 * At most 12 bytes in flight: the 16-deep RX FIFO can never overrun.
 */
static void spi_stream(const uint8_t *hdr, unsigned hn,
	const uint8_t *tx, uint8_t *rx, unsigned n)
{
	unsigned total = hn + n;
	unsigned ti, ri = 0;

	for (ti = 0; ti < hn; ti++)		/* FIFO empty here: header fits */
		SPI4BUF = hdr[ti];
	while (ri < total)
	{
		while (ti < total && (ti - ri) < 12u && !SPI4STATbits.SPITBF)
		{
			SPI4BUF = tx ? tx[ti - hn] : 0xFFu;
			ti++;
		}
		if (!SPI4STATbits.SPIRBE)
		{
			uint8_t b = (uint8_t)SPI4BUF;
			if (ri >= hn && rx)
				rx[ri - hn] = b;
			ri++;
		}
	}
}
static void spi_set_brg(unsigned brg)
{
	SPI4CONbits.ON = 0;
	spi_rx_drain();
	SPI4STATCLR = _SPI4STAT_SPIROV_MASK;
	SPI4BRG = brg;
	SPI4CONbits.ON = 1;
}

static void spi_ensure(void)
{
	unsigned tmp;

	/* PPS must be unlocked (Board CLK_Initialize clears IOLOCK) */
	CFGCONbits.IOLOCK = 0;

	/* SPI4 pins (shared with the on-board NOR FLASH) */
	TRISDbits.TRISD10 = 0;		/* SCK4 dedicated on RD10 */
	TRISDbits.TRISD0 = 0;		/* SDO */
	TRISDbits.TRISD11 = 1;		/* SDI */
	RPD0Rbits.RPD0R = 0b1000;	/* SDO4 → RD0 */
	SDI4Rbits.SDI4R = 0b0011;	/* SDI4 ← RD11 */

	flash_cs_idle();			/* RA15 high — FLASH off the bus */
	psram_cs_gpio();			/* RA4 high until select */

	SPI4CON = 0;
	SPI4CON2 = 0;
	tmp = SPI4BUF;
	(void)tmp;
	SPI4STATCLR = _SPI4STAT_SPIROV_MASK;
	SPI4CONbits.MSTEN = 1;
	SPI4CONbits.MSSEN = 0;		/* GPIO CS, not SS4 */
	SPI4CONbits.CKE = 1;
	SPI4CONbits.CKP = 0;
	SPI4CONbits.SMP = 1;
	SPI4CONbits.MODE16 = 0;
	SPI4CONbits.MODE32 = 0;
	SPI4CONbits.DISSDO = 0;
	SPI4CONbits.DISSDI = 0;
	SPI4CONbits.ENHBUF = 1;		/* FIFO streaming (see spi_stream) */
	SPI4BRG = SPI_BRG_PROBE;
	SPI4CONbits.ON = 1;
	spi_ready = 1;
}

static void bus_select(void)
{
	flash_cs_idle();			/* always RA15 inactive before PSRAM CS */
	PSRAM_CS_LOW();
}

/* Fast-path deselect for data bursts: no trailing dummy byte. */
static inline void bus_release(void)
{
	PSRAM_CS_HIGH();
}

static void bus_deselect(void)
{
	PSRAM_CS_HIGH();
	flash_cs_idle();
	spi_xchg(0xFF);
}

void APS6404L_Deselect(void)
{
	PSRAM_CS_HIGH();
	flash_cs_idle();
}

static void psram_cmd_byte(uint8_t cmd)
{
	bus_select();
	spi_xchg(cmd);
	bus_deselect();
}

static void psram_cmd_reset(void)
{
	/* If chip left in QPI, try exit (harmless in SPI) */
	psram_cmd_byte(CMD_EXIT_QPI);
	delay_us(10);

	psram_cmd_byte(CMD_RESET_EN);
	delay_us(1);
	psram_cmd_byte(CMD_RESET);
	delay_us(200);	/* tRST + margin */
}

static void psram_raw_read(uint32_t addr, uint8_t *dst, uint32_t len)
{
	uint8_t hdr[5];
	while (len)
	{
		unsigned n = (len > psram_burst) ? psram_burst : (unsigned)len;
		unsigned st;
		hdr[0] = CMD_FAST_READ;
		hdr[1] = (uint8_t)(addr >> 16);
		hdr[2] = (uint8_t)(addr >> 8);
		hdr[3] = (uint8_t)addr;
		hdr[4] = 0xFF;			/* 8 wait cycles of Fast Read */
		st = __builtin_disable_interrupts();
		bus_select();
		spi_stream(hdr, 5, 0, dst, n);
		bus_release();			/* CE# high: tCEM respected, refresh runs */
		if (st & 1u)
			__builtin_enable_interrupts();
		addr += n;
		dst += n;
		len -= n;
	}
}

static void psram_raw_write(uint32_t addr, const uint8_t *src, uint32_t len)
{
	uint8_t hdr[4];
	while (len)
	{
		unsigned n = (len > psram_burst) ? psram_burst : (unsigned)len;
		unsigned st;
		hdr[0] = CMD_WRITE;
		hdr[1] = (uint8_t)(addr >> 16);
		hdr[2] = (uint8_t)(addr >> 8);
		hdr[3] = (uint8_t)addr;
		st = __builtin_disable_interrupts();
		bus_select();
		spi_stream(hdr, 4, src, 0, n);
		bus_release();
		if (st & 1u)
			__builtin_enable_interrupts();
		addr += n;
		src += n;
		len -= n;
	}
}

static uint8_t psram_probe_read8(uint32_t addr)
{
	uint8_t v;
	bus_select();
	spi_xchg(CMD_READ);
	spi_xchg((uint8_t)(addr >> 16));
	spi_xchg((uint8_t)(addr >> 8));
	spi_xchg((uint8_t)addr);
	v = spi_xchg(0xFF);
	bus_deselect();
	return v;
}

static void psram_probe_write8(uint32_t addr, uint8_t v)
{
	bus_select();
	spi_xchg(CMD_WRITE);
	spi_xchg((uint8_t)(addr >> 16));
	spi_xchg((uint8_t)(addr >> 8));
	spi_xchg((uint8_t)addr);
	spi_xchg(v);
	bus_deselect();
}

static int psram_functional_test(void)
{
	static const uint32_t addrs[] =
	{
		0x000000ul,
		0x001000ul,
		0x020000ul,
		0x040000ul
	};
	uint8_t pat[4] = { 0xA5, 0x5A, 0x3C, 0xC3 };
	unsigned i;

	for (i = 0; i < 4; i++)
		psram_probe_write8(addrs[i], pat[i]);
	delay_us(10);
	for (i = 0; i < 4; i++)
	{
		if (psram_probe_read8(addrs[i]) != pat[i])
			return 0;
	}
	for (i = 0; i < 4; i++)
		psram_probe_write8(addrs[i], (uint8_t)~pat[i]);
	delay_us(10);
	for (i = 0; i < 4; i++)
	{
		if (psram_probe_read8(addrs[i]) != (uint8_t)~pat[i])
			return 0;
	}
	return 1;
}

/* Called whenever a cache line changes owner or is dropped: whoever keeps
 * host pointers into line_data (the CPU core, APS6404L_LinePtr) drops them.
 * Rare path: misses that evict, EMS remaps, reset. */
void __attribute__((weak)) APS6404L_EvictHook(void)
{
}

/* One line is evicted: only pointers to it go (the rest of the core's TLB
 * stays valid). Weak default: drop everything. */
void __attribute__((weak)) APS6404L_EvictLineHook(const uint8_t *line)
{
	(void)line;
	APS6404L_EvictHook();
}

/* Lines the core reads through its TLB never call APS6404L_LinePtr, so
 * their CLOCK bit is not refreshed: before a victim is chosen the core
 * marks them (APS6404L_MarkRef). Weak default: nothing. */
void __attribute__((weak)) APS6404L_RefHook(void)
{
}

void APS6404L_MarkRef(const uint8_t *line)
{
	uint32_t li = (uint32_t)(line - &line_data[0][0]) >> CACHE_SHIFT;
	if (li < CACHE_LINES)
		line_ref[li] = 1;
}

static void cache_reset(void)
{
	uint32_t i;
	APS6404L_EvictHook();
	for (i = 0; i < CACHE_LINES; i++)
	{
		line_page[i] = PAGE_NONE;
		line_dirty[i] = 0;
		line_ref[i] = 0;
	}
	for (i = 0; i < CACHE_KEYS; i++)
		page_line[i] = PAGE_NONE;
	for (i = 0; i < XMS_HASH; i++)
		xms_slot[i] = PAGE_NONE;
	for (i = 0; i < 4; i++)
		frame_base[i] = PAGE_NONE;
	clock_hand = 0;
}

/* write back runs of consecutive dirty 32-byte sub-blocks */
uint32_t g_psram_fills, g_psram_wbs;	/* statistics (PERF over UART) */

static void line_writeback(uint16_t li)
{
	g_psram_wbs++;
	uint8_t d = line_dirty[li];
	uint32_t base = (uint32_t)line_addr[li] << CACHE_SHIFT;
	while (d)
	{
		unsigned s = 0, e;
		while (!(d & (1u << s)))
			s++;
		e = s;
		while (e + 1u < 8u && (d & (1u << (e + 1u))))
			e++;
		psram_raw_write(base + (s << SUB_SHIFT), &line_data[li][s << SUB_SHIFT],
			(e - s + 1u) << SUB_SHIFT);
		d &= (uint8_t)~(((1u << (e + 1u)) - 1u) & ~((1u << s) - 1u));
	}
	line_dirty[li] = 0;
}

/* where the line of a key is recorded: page_line, or the XMS hash slot */
static inline uint16_t *key_slot(uint32_t key)
{
	if (key < CACHE_KEYS)
		return &page_line[key];
	return &xms_slot[(key - XMS_KEY0) & (XMS_HASH - 1u)];
}

/* line holding key, or PAGE_NONE */
static inline uint16_t key_line(uint32_t key)
{
	uint16_t li = *key_slot(key);
	if (li != PAGE_NONE && key >= CACHE_KEYS && line_page[li] != key)
		return PAGE_NONE;	/* hash slot taken by another XMS page */
	return li;
}

static void key_drop(uint32_t key);

/* miss: pick a victim with CLOCK, write it back if needed, load the page */
static uint16_t __attribute__((noinline)) cache_fill(uint32_t page, uint32_t paddr)
{
	uint16_t li;
	g_psram_fills++;
	if (page >= CACHE_KEYS)
	{
		/* XMS: free the hash slot (drop the page that shares it) */
		uint16_t old = *key_slot(page);
		if (old != PAGE_NONE)
			key_drop(line_page[old]);
	}
	APS6404L_RefHook();		/* pages in the core's TLB are in use */
	for (;;)
	{
		li = clock_hand;
		clock_hand = (uint16_t)((clock_hand + 1u) & (CACHE_LINES - 1u));
		if (!line_ref[li])
			break;
		line_ref[li] = 0;	/* second chance */
	}
	if (line_page[li] != PAGE_NONE)
	{
		APS6404L_EvictLineHook(line_data[li]);
		if (line_dirty[li])
			line_writeback(li);
		*key_slot(line_page[li]) = PAGE_NONE;
	}
	psram_raw_read(paddr << CACHE_SHIFT, line_data[li], CACHE_LINE);
	line_page[li] = (uint16_t)page;
	line_addr[li] = (uint16_t)paddr;
	*key_slot(page) = li;
	line_dirty[li] = 0;
	return li;
}

/*
 * Run clock: the fastest BRG (from PSRAM_SPI_BRG_MIN) whose bursts pass a
 * pattern test on a scratch area (top of the EMS space, unused at start-up):
 * 2 KB of pseudo-random bytes and their complement, written and read back
 * three times. Falls back to 21 MHz, which the old firmware always used.
 */
#define SPEED_TEST_ADDR   (PSRAM_CHIP_BYTES - 0x1000u)
#define SPEED_TEST_LEN    2048u

static int spi_speed_test(unsigned seed)
{
	/* buffers: the cache lines (all empty at this point, no extra SRAM) */
	uint8_t *w = line_data[0];
	uint8_t *r = line_data[SPEED_TEST_LEN / CACHE_LINE];
	unsigned pass, i;
	uint32_t x = 0x12345678u ^ seed;
	for (pass = 0; pass < 6u; pass++)
	{
		for (i = 0; i < SPEED_TEST_LEN; i++)
		{
			if (pass & 1u)
				w[i] = (uint8_t)~w[i];			/* complement of the last */
			else
			{
				x = x * 1664525u + 1013904223u;	/* LCG */
				w[i] = (uint8_t)(x >> 24);
			}
		}
		/* odd start: bursts cross the 256 B / 1 KB boundaries too */
		psram_raw_write(SPEED_TEST_ADDR + 3u, w, SPEED_TEST_LEN);
		memset(r, 0, SPEED_TEST_LEN);
		psram_raw_read(SPEED_TEST_ADDR + 3u, r, SPEED_TEST_LEN);
		if (memcmp(w, r, SPEED_TEST_LEN) != 0)
			return 0;
	}
	return 1;
}

static void spi_pick_speed(void)
{
	unsigned brg;
	for (brg = PSRAM_SPI_BRG_MIN; brg <= 2u; brg++)
	{
		spi_brg_run = brg;
		psram_burst = brg_burst[brg];
		spi_set_brg(brg);
		if (brg == 2u || spi_speed_test(brg))
			return;
		printf("PSRAM SPI BRG %u failed the pattern test\r\n", brg);
	}
}

bool APS6404L_Init(void)
{
	uint8_t id[8];
	int i;
	int id_ok;
	int func_ok;

	memset(last_id, 0, sizeof(last_id));

	/* Idle clocks with both CS high (FLASH RA15 + PSRAM RA4) */
	spi_ready = 0;
	spi_ensure();
	spi_set_brg(SPI_BRG_PROBE);
	for (i = 0; i < 16; i++)
		spi_xchg(0xFF);

	delay_us(300);	/* power-up self-init ≥150 us */
	psram_cmd_reset();
	delay_us(150);

	bus_select();
	spi_xchg(CMD_READ_ID);
	spi_xchg(0x00);
	spi_xchg(0x00);
	spi_xchg(0x00);
	for (i = 0; i < 8; i++)
		id[i] = spi_xchg(0xFF);
	bus_deselect();

	last_id[0] = id[0];
	last_id[1] = id[1];
	last_id[2] = id[2];
	last_id[3] = id[3];

	id_ok = (id[0] == APM_VENDOR_ID) ||
		((id[0] != 0x00 && id[0] != 0xFF) && (id[1] == 0x5D || id[1] == 0x55 ||
			(id[1] != 0x00 && id[1] != 0xFF)));

	func_ok = psram_functional_test();
	psram_ok = (func_ok || id_ok) ? 1 : 0;

	/* Prefer functional test — ID alone can false-positive on floating bus */
	if (!func_ok)
		psram_ok = 0;

	cache_reset();

	if (psram_ok)
		spi_pick_speed();

	printf("APS6404L ID %02X %02X %02X %02X id=%s rw=%s -> %s\r\n",
		id[0], id[1], id[2], id[3],
		id_ok ? "OK" : "bad",
		func_ok ? "OK" : "bad",
		psram_ok ? "640K window" : "FAIL");
	if (psram_ok)
	{
		unsigned long khz = GetPeripheralClock() / 2000ul / (spi_brg_run + 1u);
		printf("PSRAM SPI %lu.%lu MHz, burst %u B\r\n", khz / 1000ul, (khz % 1000ul) / 100ul,
			psram_burst);
	}
	return psram_ok != 0;
}

bool APS6404L_Ok(void)
{
	return psram_ok != 0;
}

void APS6404L_GetLastId(uint8_t out[4])
{
	out[0] = last_id[0];
	out[1] = last_id[1];
	out[2] = last_id[2];
	out[3] = last_id[3];
}

uint8_t APS6404L_Read8(uint32_t addr)
{
	uint32_t page = addr >> CACHE_SHIFT;
	uint16_t li;
	if (!psram_ok || page >= CACHE_PAGES)
		return 0xFF;
	li = page_line[page];
	if (li == PAGE_NONE)
		li = cache_fill(page, page);
	line_ref[li] = 1;
	return line_data[li][addr & (CACHE_LINE - 1u)];
}

void APS6404L_Write8(uint32_t addr, uint8_t v)
{
	uint32_t page = addr >> CACHE_SHIFT;
	uint32_t off = addr & (CACHE_LINE - 1u);
	uint16_t li;
	if (!psram_ok || page >= CACHE_PAGES)
		return;
	li = page_line[page];
	if (li == PAGE_NONE)
		li = cache_fill(page, page);
	line_ref[li] = 1;
	line_data[li][off] = v;
	line_dirty[li] |= (uint8_t)(1u << (off >> SUB_SHIFT));
}

/* Word access with one cache lookup (both bytes in the same line) */
uint16_t APS6404L_Read16(uint32_t addr)
{
	uint32_t page = addr >> CACHE_SHIFT;
	uint32_t off = addr & (CACHE_LINE - 1u);
	uint16_t li;
	if (off == CACHE_LINE - 1u || !psram_ok || page >= CACHE_PAGES)
		return (uint16_t)(APS6404L_Read8(addr) | ((uint16_t)APS6404L_Read8(addr + 1u) << 8));
	li = page_line[page];
	if (li == PAGE_NONE)
		li = cache_fill(page, page);
	line_ref[li] = 1;
	return (uint16_t)(line_data[li][off] | ((uint16_t)line_data[li][off + 1u] << 8));
}

void APS6404L_Write16(uint32_t addr, uint16_t v)
{
	uint32_t page = addr >> CACHE_SHIFT;
	uint32_t off = addr & (CACHE_LINE - 1u);
	uint16_t li;
	if (off == CACHE_LINE - 1u || !psram_ok || page >= CACHE_PAGES)
	{
		APS6404L_Write8(addr, (uint8_t)v);
		APS6404L_Write8(addr + 1u, (uint8_t)(v >> 8));
		return;
	}
	li = page_line[page];
	if (li == PAGE_NONE)
		li = cache_fill(page, page);
	line_ref[li] = 1;
	line_data[li][off] = (uint8_t)v;
	line_data[li][off + 1u] = (uint8_t)(v >> 8);
	/* off is even-or-odd but never the last byte of the line; the pair may
	 * straddle two dirty sub-blocks */
	line_dirty[li] |= (uint8_t)((1u << (off >> SUB_SHIFT)) | (1u << ((off + 1u) >> SUB_SHIFT)));
}

/* Host pointer to the cached 256-byte line of guest RAM page addr>>8
 * (loads it on a miss) and to its dirty mask (bit n = 32-byte block n).
 * Valid until the next APS6404L_EvictHook(). Caller: PSRAM present and
 * addr < 640 KB or APS6404L_XMS_BASE <= addr < +APS6404L_XMS_BYTES
 * (guest extended memory = the same PSRAM address). */
uint8_t *APS6404L_LinePtr(uint32_t addr, uint8_t **dirty)
{
	uint32_t page = addr >> CACHE_SHIFT;
	uint32_t key = page;
	uint16_t li;
	if (addr >= APS6404L_XMS_BASE)
		key = XMS_KEY0 + ((addr - APS6404L_XMS_BASE) >> CACHE_SHIFT);
	li = key_line(key);
	if (li == PAGE_NONE)
		li = cache_fill(key, page);
	line_ref[li] = 1;
	*dirty = &line_dirty[li];
	return line_data[li];
}

void APS6404L_Read(uint32_t addr, uint8_t *dst, uint32_t len)
{
	while (len--)
		*dst++ = APS6404L_Read8(addr++);
}

void APS6404L_Write(uint32_t addr, const uint8_t *src, uint32_t len)
{
	while (len--)
		APS6404L_Write8(addr++, *src++);
}

/* ---- EMS page frame (D000:0000..FFFF) ------------------------------ */

static void key_drop(uint32_t key)
{
	uint16_t li = key_line(key);
	if (li == PAGE_NONE)
		return;
	APS6404L_EvictHook();
	if (line_dirty[li])
		line_writeback(li);
	*key_slot(key) = PAGE_NONE;
	line_page[li] = PAGE_NONE;
	line_ref[li] = 0;
}

uint8_t APS6404L_FrameRead8(uint32_t off)
{
	uint32_t key = FRAME_KEY0 + (off >> CACHE_SHIFT);
	uint16_t base = frame_base[(off >> 14) & 3u];
	uint16_t li;
	if (base == PAGE_NONE)
		return 0xFF;			/* unmapped frame page */
	li = page_line[key];
	if (li == PAGE_NONE)
		li = cache_fill(key, (uint32_t)base + ((off >> CACHE_SHIFT) & 63u));
	line_ref[li] = 1;
	return line_data[li][off & (CACHE_LINE - 1u)];
}

void APS6404L_FrameWrite8(uint32_t off, uint8_t v)
{
	uint32_t key = FRAME_KEY0 + (off >> CACHE_SHIFT);
	uint16_t base = frame_base[(off >> 14) & 3u];
	uint32_t o = off & (CACHE_LINE - 1u);
	uint16_t li;
	if (base == PAGE_NONE)
		return;
	li = page_line[key];
	if (li == PAGE_NONE)
		li = cache_fill(key, (uint32_t)base + ((off >> CACHE_SHIFT) & 63u));
	line_ref[li] = 1;
	line_data[li][o] = v;
	line_dirty[li] |= (uint8_t)(1u << (o >> SUB_SHIFT));
}

/* Show a 16 KB PSRAM block (addr, 16 KB aligned) in frame page phys
 * (0..3), or nothing (addr = APS6404L_UNMAPPED). Cached lines of the old
 * mapping are written back and dropped. */
void APS6404L_FrameMap(unsigned phys, uint32_t addr)
{
	uint32_t k, k0 = FRAME_KEY0 + (phys & 3u) * 64u;
	uint16_t base = (addr == APS6404L_UNMAPPED || !psram_ok)
		? PAGE_NONE : (uint16_t)(addr >> CACHE_SHIFT);
	if (frame_base[phys & 3u] == base)
		return;
	for (k = k0; k < k0 + 64u; k++)
		key_drop(k);
	frame_base[phys & 3u] = base;
}

/* write back and drop every cached frame line (before raw EMS access) */
void APS6404L_FrameSync(void)
{
	uint32_t k;
	for (k = FRAME_KEY0; k < FRAME_KEY0 + FRAME_KEYS; k++)
		key_drop(k);
}

/* ---- EGA planes, upper half (offset 8000h..FFFFh of each plane) ----- */
/* off = plane * 8000h + (plane offset - 8000h), 0..1FFFFh */

uint8_t APS6404L_EgaRead8(uint32_t off)
{
	uint32_t pg = off >> CACHE_SHIFT;
	uint16_t li;
	if (!psram_ok || off >= EGAHI_BYTES || cache_lent)
		return 0xFF;	/* lent: the screen render must not refill lines */
	li = page_line[EGAHI_KEY0 + pg];
	if (li == PAGE_NONE)
		li = cache_fill(EGAHI_KEY0 + pg, (EGAHI_PSRAM >> CACHE_SHIFT) + pg);
	line_ref[li] = 1;
	return line_data[li][off & (CACHE_LINE - 1u)];
}

void APS6404L_EgaWrite8(uint32_t off, uint8_t v)
{
	uint32_t pg = off >> CACHE_SHIFT;
	uint32_t o = off & (CACHE_LINE - 1u);
	uint16_t li;
	if (!psram_ok || off >= EGAHI_BYTES || cache_lent)
		return;
	li = page_line[EGAHI_KEY0 + pg];
	if (li == PAGE_NONE)
		li = cache_fill(EGAHI_KEY0 + pg, (EGAHI_PSRAM >> CACHE_SHIFT) + pg);
	line_ref[li] = 1;
	line_data[li][o] = v;
	line_dirty[li] |= (uint8_t)(1u << (o >> SUB_SHIFT));
}

/* Direct PSRAM block access (bypasses the cache): EMS move/exchange.
 * Call APS6404L_FrameSync() first so no cached frame line is stale. */
void APS6404L_RawRead(uint32_t addr, uint8_t *dst, uint32_t len)
{
	if (psram_ok)
		psram_raw_read(addr, dst, len);
	else
		memset(dst, 0xFF, len);
}

void APS6404L_RawWrite(uint32_t addr, const uint8_t *src, uint32_t len)
{
	if (psram_ok)
		psram_raw_write(addr, src, len);
}

/* Emulation stopped (HostLink): write every dirty line back to the chip,
 * drop all lines (the EMS frame mapping is kept) and lend the 64 KB of
 * line_data as a work buffer. The guest state stays in PSRAM; after
 * APS6404L_Return() the cache simply refills from it. NULL without PSRAM. */
uint8_t *APS6404L_Borrow(uint32_t *size)
{
	uint32_t i;
	if (!psram_ok)
		return 0;
	if (!cache_lent)
	{
		APS6404L_Flush();
		APS6404L_EvictHook();
		for (i = 0; i < CACHE_LINES; i++)
		{
			line_page[i] = PAGE_NONE;
			line_dirty[i] = 0;
			line_ref[i] = 0;
		}
		for (i = 0; i < CACHE_KEYS; i++)
			page_line[i] = PAGE_NONE;
		for (i = 0; i < XMS_HASH; i++)
			xms_slot[i] = PAGE_NONE;
		clock_hand = 0;
		cache_lent = 1;
	}
	*size = sizeof(line_data);
	return &line_data[0][0];
}

/* give line_data back: every line is empty, so nothing the borrower wrote
 * is ever taken for guest memory */
void APS6404L_Return(void)
{
	cache_lent = 0;
}

void APS6404L_Flush(void)
{
	int i;
	for (i = 0; i < (int)CACHE_LINES; i++)
		if (line_page[i] != PAGE_NONE && line_dirty[i])
			line_writeback((uint16_t)i);
}
