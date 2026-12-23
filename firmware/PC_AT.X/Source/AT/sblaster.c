/*
 * Sound Blaster 2.0 (DSP 2.01), digital part only: 8-bit mono DMA output.
 * Port 220h, IRQ 7, DMA 1 (SET BLASTER=A220 I7 D1 T3). No FM (OPL2).
 *
 * Guest side: DSP ports 22x, 8237 DMA controller (ch 0..3 registers,
 * only channel 1 is ever transferred), IRQ 7 through the 8259.
 * Host side: SB_Pump() in the main loop moves DMA bytes into a ring
 * buffer (guest memory may be PSRAM: never read from an interrupt);
 * the Timer9 interrupt runs at the sample rate and puts one byte into
 * the OC8 PWM duty (Timer6, 8 bit, ~490 kHz carrier) on RD12 - the PC
 * speaker pin. RD12 goes back to the speaker GPIO when the card is idle.
 */
#include <stdlib.h>
#include <xc.h>
#include <sys/attribs.h>
#include <sys/kmem.h>
#include <stdint.h>
#include <stdio.h>
#include "Board.h"
#include "sblaster.h"
#include "pc_at.h"
#include "i286.h"
#include "opl2.h"
#include "aps6404l.h"

#define CP0_HZ          (GetSystemClock() / 2u)

#define SB_IRQ		7
#define SB_DMA		1

/* ---------------------------------------------------------------------
 * 8237 DMA controller (first one, channels 0..3)
 * ------------------------------------------------------------------- */
static struct
{
	uint16_t base_addr[4], base_cnt[4];
	uint16_t addr[4], cnt[4];
	uint8_t  page[4];
	uint8_t  mode[4];
	uint8_t  mask;		/* bit n = channel n masked */
	uint8_t  status;	/* bits 0..3 TC reached */
	uint8_t  flip;
} dma = { .mask = 0x0F };

static const uint8_t page_port_ch[8] = { 0xFF, 2, 3, 1, 0xFF, 0xFF, 0xFF, 0 };	/* 80h+n */

/* one byte of channel ch: from memory (dir 0, "read" transfer) or to
 * memory (dir 1). 0 = channel masked (the device waits) */
static int dma_xfer(int ch, uint8_t *b, int to_mem)
{
	uint32_t a;
	if (dma.mask & (1u << ch))
		return 0;
	a = ((uint32_t)dma.page[ch] << 16) | dma.addr[ch];
	if (to_mem)
		cpu_write8(a, *b);
	else
		*b = cpu_read8(a);
	if (dma.mode[ch] & 0x20)
		dma.addr[ch]--;
	else
		dma.addr[ch]++;
	if (dma.cnt[ch]-- == 0)
	{
		dma.status |= (uint8_t)(1u << ch);	/* terminal count */
		if (dma.mode[ch] & 0x10)
		{
			dma.addr[ch] = dma.base_addr[ch];	/* auto-init */
			dma.cnt[ch] = dma.base_cnt[ch];
		}
		else
			dma.mask |= (uint8_t)(1u << ch);
	}
	return 1;
}

static int dma_out(uint16_t port, uint8_t v)
{
	if (port < 0x08)
	{
		int ch = port >> 1;
		uint16_t *b = (port & 1) ? &dma.base_cnt[ch] : &dma.base_addr[ch];
		uint16_t *c = (port & 1) ? &dma.cnt[ch] : &dma.addr[ch];
		if (!dma.flip)
			*b = (uint16_t)((*b & 0xFF00) | v);
		else
			*b = (uint16_t)((*b & 0x00FF) | ((uint16_t)v << 8));
		*c = *b;
		dma.flip ^= 1;
		return 1;
	}
	switch (port)
	{
		case 0x08: case 0x09: return 1;	/* command, request */
		case 0x0A:
			if (v & 4) dma.mask |= (uint8_t)(1u << (v & 3));
			else       dma.mask &= (uint8_t)~(1u << (v & 3));
			return 1;
		case 0x0B: dma.mode[v & 3] = v; return 1;
		case 0x0C: dma.flip = 0; return 1;
		case 0x0D: dma.flip = 0; dma.status = 0; dma.mask = 0x0F; return 1;
		case 0x0E: dma.mask = 0; return 1;
		case 0x0F: dma.mask = (uint8_t)(v & 0x0F); return 1;
		default: break;
	}
	if (port >= 0x81 && port <= 0x87 && page_port_ch[port - 0x80] != 0xFF)
	{
		dma.page[page_port_ch[port - 0x80]] = v;
		return 1;
	}
	return 0;
}

static int dma_in(uint16_t port, uint8_t *v)
{
	if (port < 0x08)
	{
		int ch = port >> 1;
		uint16_t w = (port & 1) ? dma.cnt[ch] : dma.addr[ch];
		*v = dma.flip ? (uint8_t)(w >> 8) : (uint8_t)w;
		dma.flip ^= 1;
		return 1;
	}
	if (port == 0x08)
	{
		*v = dma.status;
		dma.status &= 0xF0;	/* TC bits clear on read */
		return 1;
	}
	if (port >= 0x81 && port <= 0x87 && page_port_ch[port - 0x80] != 0xFF)
	{
		*v = dma.page[page_port_ch[port - 0x80]];
		return 1;
	}
	return 0;
}

/* ---------------------------------------------------------------------
 * Output. Timer9 (IPL4) at OUT_RATE mixes:
 *  - digital: ring[] filled by SB_Pump from DMA, resampled from sb_rate;
 *  - FM: fmq[] filled by the Timer5-flag interrupt (IPL1, software-raised)
 *    from opl2.c at OUT_RATE/2, linear interpolation in between.
 * Sum -> OC8 PWM duty (Timer6, 8 bit) on RD12.
 * Neither interrupt touches guest memory (PSRAM is main-loop only).
 * ------------------------------------------------------------------- */
#define OUT_RATE	(2u * OPL_RATE)	/* 22050 Hz */
#define RING	256u
static uint8_t ring[RING];
static volatile uint8_t ring_r, ring_w;	/* RING = 256: uint8_t wraps */
static volatile uint8_t out_level = 0x80;	/* digital level, held when the ring is empty */
static volatile uint32_t isr_n, under_n;
static volatile uint8_t playing;		/* DMA transfer running: empty ring = underrun */
static uint32_t dstep;					/* sb_rate / OUT_RATE, 16.16 */
static uint32_t dacc;
static uint8_t  out_on;
static uint32_t last_use;		/* CP0 count of the last activity */

#if SB_FM
#define FMQ		128u			/* FM samples, 11.6 ms */
#define FM_BLK	64u
static int8_t fmq[FMQ];
static volatile uint8_t fm_r, fm_w;		/* free-running, & (FMQ-1) */
static volatile uint8_t fm_on;			/* operators sounding */
static int8_t fm_prev, fm_cur;
static uint8_t fm_tick;
static volatile uint32_t fm_under, fm_cyc, fm_blocks, fm_peak, fm_writes;
static uint32_t fm_quiet, fm_quiet_w;	/* silent samples, writes seen then */
#endif

/* Output by DMA: Timer9 only paces channel 0, which copies one byte per
 * period from dmabuf[] (uncached) to OC8RS. The DMA interrupt comes when
 * a half is played and mixes the next 32 samples into it: ~690 interrupts
 * per second instead of 22050 (measured: 0.9 % CPU by a per-sample ISR). */
#define DMAB	64u
static uint8_t __attribute__((coherent, aligned(16))) dmabuf[DMAB];

/* debug ("SB CAP n"): count jumps between neighbouring output samples larger
 * than n and keep where the first JMP_N happened (output sample number,
 * previous and new level); DMA interrupt counters by flag, interrupts
 * ignored because their half was already mixed (dup_n) and the largest
 * interrupt latency in samples (max_lat). */
#define JMP_N	8u
static volatile uint32_t jmp_thr = 256u, jmp_cnt, max_lat, half_n, done_n, isr_calls, none_n;
static uint32_t jmp_pos[JMP_N];
static uint16_t jmp_val[JMP_N];
static uint8_t jmp_prev;
static uint8_t lvl_prev = 0x80;		/* previous input sample, for interpolation */

static void mix_block(uint8_t *dst)
{
	unsigned i;
	uint32_t acc = dacc, st = dstep;
	uint8_t lvl = out_level, lp = lvl_prev, r = ring_r, w = ring_w;
	uint32_t und = 0;
#if SB_FM
	uint8_t fon = fm_on, fr = fm_r, fw = fm_w;
	int32_t prev = fm_prev, cur = fm_cur;
	uint32_t fund = 0;
#endif
	for (i = 0; i < DMAB / 2u; i++)
	{
		int32_t v;
		acc += st;
		while (acc >= 0x10000u)
		{
			acc -= 0x10000u;
			lp = lvl;
			if (r != w)
				lvl = ring[r++];
			else
				und++;
		}
		/* linear interpolation between the last two input samples: no
		 * dropped or doubled samples when sb_rate != OUT_RATE */
		v = (int32_t)lp + ((((int32_t)lvl - (int32_t)lp) * (int32_t)(acc >> 1)) >> 15);
#if SB_FM
		if (fon)
		{
			if (i & 1u)
				v += cur;
			else
			{
				prev = cur;
				if (fr != fw)
					cur = fmq[fr++ & (FMQ - 1u)];
				else
					fund++;
				v += (prev + cur) >> 1;
			}
		}
#endif
		dst[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
		{
			int d = (int)dst[i] - (int)jmp_prev;
			if ((uint32_t)(d < 0 ? -d : d) > jmp_thr)
			{
				if (jmp_cnt < JMP_N)
				{
					jmp_pos[jmp_cnt] = isr_n + i;
					jmp_val[jmp_cnt] = (uint16_t)(jmp_prev << 8 | dst[i]);
				}
				jmp_cnt++;
			}
			jmp_prev = dst[i];
		}
	}
	dacc = acc;
	out_level = lvl;
	lvl_prev = lp;
	ring_r = r;
	if (playing)
		under_n += und;
#if SB_FM
	if (fon)
	{
		fm_r = fr;
		fm_prev = (int8_t)prev;
		fm_cur = (int8_t)cur;
		fm_under += fund;
		if ((uint8_t)(fm_w - fr) <= FMQ - FM_BLK)
			IFS0SET = _IFS0_T5IF_MASK;	/* refill (IPL1) */
	}
#endif
	isr_n += DMAB / 2u;
}

/* Which half to mix is decided by where the DMA reads now, not by the
 * flags: on this chip the "source half" flag comes twice per pass of the
 * buffer (measured on the board: 9324 half / 4662 done), and mixing the
 * first half again overwrote a block before it was played - a jump of 32
 * samples, seen as a phase reversal of a 1 kHz sine (23.12.2026).
 * A second interrupt for the same half is ignored (dup_n). */
static uint8_t mixed_half = 1;		/* half mixed last: 0 = first, 1 = second */
static volatile uint32_t dup_n;

void __ISR(_DMA0_VECTOR, IPL4AUTO) SbDmaHandler(void)
{
	uint32_t f = DCH0INT, sp;
	uint8_t h;
	DCH0INTCLR = _DCH0INT_CHSHIF_MASK | _DCH0INT_CHSDIF_MASK;
	IFS4CLR = _IFS4_DMA0IF_MASK;
	isr_calls++;
	if (f & _DCH0INT_CHSHIF_MASK) half_n++;
	if (f & _DCH0INT_CHSDIF_MASK) done_n++;
	if (!(f & (_DCH0INT_CHSHIF_MASK | _DCH0INT_CHSDIF_MASK))) none_n++;
	sp = DCH0SPTR;
	h = (uint8_t)(sp < DMAB / 2u);		/* the half the DMA is not reading */
	if (h == mixed_half)
	{
		dup_n++;
		return;
	}
	{
		uint32_t lat = h ? sp : sp - DMAB / 2u;
		if (lat > max_lat)
			max_lat = lat;
	}
	mix_block(dmabuf + (h ? DMAB / 2u : 0u));
	mixed_half = h;
}

#if SB_FM
/* FM synthesis below everything else: it may be preempted at any time */
void __ISR(_TIMER_5_VECTOR, IPL1AUTO) SbFmHandler(void)
{
	uint32_t t0 = _CP0_GET_COUNT();
	IFS0CLR = _IFS0_T5IF_MASK;
	while (fm_on && (uint8_t)(fm_w - fm_r) <= FMQ - FM_BLK)
	{
		int8_t buf[FM_BLK];
		unsigned i;
		uint8_t w = fm_w;
		uint32_t pk = OPL_Render(buf, FM_BLK);
		if (pk > fm_peak)
			fm_peak = pk;
		for (i = 0; i < FM_BLK; i++)
			fmq[(uint8_t)(w + i) & (FMQ - 1u)] = buf[i];
		fm_w = (uint8_t)(w + FM_BLK);
		fm_blocks++;
		/* hung notes too quiet to reach the 8-bit output: after 2 s of
		 * that and no register writes, sleep until the next write */
		if (pk < (1u << OPL_SHIFT) && fm_writes == fm_quiet_w)
			fm_quiet += FM_BLK;
		else
		{
			fm_quiet = 0;
			fm_quiet_w = fm_writes;
		}
		if (fm_quiet >= 2u * OPL_RATE)
			fm_on = 0;
	}
	if (!OPL_Active())
		fm_on = 0;			/* the mixer stops taking FM samples */
	fm_cyc += _CP0_GET_COUNT() - t0;
}
#endif

static unsigned ring_free(void)
{
	return (uint8_t)(ring_r - ring_w - 1u);
}

static uint32_t sb_rate = 11111;	/* Hz, from the time constant */

static void out_rate(void)
{
	uint32_t r = sb_rate > 45454u ? 45454u : sb_rate;
	dstep = (uint32_t)(((uint64_t)r << 16) / OUT_RATE);
}

static void out_start(void)
{
	last_use = _CP0_GET_COUNT();
	if (out_on)
		return;
	/* PWM: Timer6 period 256 ticks, OC8 duty = sample. With OCACLK=1
	 * OC8 takes Timer6 at OCTSEL=0 (measured on the board: "SB" test) */
	T6CON = 0;
	PR6 = 255;
	TMR6 = 0;
	OC8CON = 0;
	OC8R = out_level;
	OC8RS = out_level;
	OC8CONbits.OCTSEL = 0;		/* Timer6 */
	OC8CONbits.OCM = 6;			/* PWM, no fault pin */
	T6CONbits.ON = 1;
	OC8CONbits.ON = 1;
	RPD12R = 12;				/* RD12 = OC8 */
	/* sample clock: Timer9 event -> DMA channel 0 -> OC8RS */
	out_rate();
	dacc = 0;
	mixed_half = 1;		/* the DMA starts in the first half: mix it next */
	{
		unsigned i;
		for (i = 0; i < DMAB; i++)
			dmabuf[i] = out_level;
	}
	T9CON = 0;
	TMR9 = 0;
	PR9 = GetPeripheralClock() / OUT_RATE - 1u;
	IEC1CLR = _IEC1_T9IE_MASK;			/* no CPU interrupt: DMA trigger only */
	DMACONbits.ON = 1;
	DCH0CON = 0;
	DCH0ECON = 0;
	DCH0ECONbits.CHSIRQ = _TIMER_9_VECTOR;
	DCH0ECONbits.SIRQEN = 1;
	DCH0SSA = KVA_TO_PA(dmabuf);
	DCH0DSA = KVA_TO_PA(&OC8RS);
	DCH0SSIZ = DMAB;
	DCH0DSIZ = 1;
	DCH0CSIZ = 1;
	DCH0INT = 0;
	DCH0INTbits.CHSHIE = 1;
	DCH0INTbits.CHSDIE = 1;
	IPC33bits.DMA0IP = 4;
	IPC33bits.DMA0IS = 0;
	IFS4CLR = _IFS4_DMA0IF_MASK;
	IEC4SET = _IEC4_DMA0IE_MASK;
	DCH0CONbits.CHPRI = 3;
	DCH0CONbits.CHAEN = 1;				/* repeat the buffer for ever */
	DCH0CONbits.CHEN = 1;
	T9CONbits.ON = 1;
	out_on = 1;
}

static void out_stop(void)
{
	if (!out_on)
		return;
	T9CONbits.ON = 0;
	IEC4CLR = _IEC4_DMA0IE_MASK;
	DCH0CONbits.CHEN = 0;
	while (DCH0CONbits.CHBUSY)
		;
	IFS4CLR = _IFS4_DMA0IF_MASK;
	IFS1bits.T9IF = 0;
	RPD12R = 0;					/* RD12 back to the speaker GPIO */
	OC8CONbits.ON = 0;
	T6CONbits.ON = 0;
	out_on = 0;
	out_level = 0x80;
	ring_r = ring_w = 0;
#if SB_FM
	fm_prev = fm_cur = 0;
#endif
}

#if SB_FM
/* ---------------------------------------------------------------------
 * FM ports 388h/389h and 228h/229h: index, data, status with timers
 * ------------------------------------------------------------------- */
static struct
{
	uint8_t idx;
	uint8_t t1, t2, ctl;		/* registers 02, 03, 04 */
	uint8_t st;					/* latched flags */
	uint32_t t1_0, t2_0;		/* CP0 at timer start */
	uint8_t log;				/* register log on */
	uint32_t log_t, log_n;
} fm;

/* Register log for the PC model: records in the top 64 KB of PSRAM (the
 * last EMS pages: debug only, never touched unless "SB LOG 1"), dumped by
 * "SB LOG 0". Writing costs one short SPI burst, so the guest's timing
 * stays (printing at once broke the music driver: IRQ0 re-entered). */
#define LOG_BASE	(PSRAM_CHIP_BYTES - 0x10000u)
#define LOG_MAX		(0x10000u / 4u)

static void fm_log(uint8_t r, uint8_t v)
{
	uint32_t now = _CP0_GET_COUNT();
	uint32_t d = (now - fm.log_t) / (CP0_HZ / 10000u);	/* 100 us */
	uint8_t rec[4];
	if (fm.log_n >= LOG_MAX)
		return;
	fm.log_t += d * (CP0_HZ / 10000u);
	if (d > 65535u)
		d = 65535u;
	rec[0] = r;
	rec[1] = v;
	rec[2] = (uint8_t)d;
	rec[3] = (uint8_t)(d >> 8);
	APS6404L_RawWrite(LOG_BASE + fm.log_n * 4u, rec, 4);
	fm.log_n++;
}

static void fm_log_dump(void)
{
	uint32_t i, k;
	uint8_t b[64];
	for (i = 0; i < fm.log_n; i += 16u)
	{
		uint32_t n = fm.log_n - i < 16u ? fm.log_n - i : 16u;
		APS6404L_RawRead(LOG_BASE + i * 4u, b, n * 4u);
		for (k = 0; k < n; k++)
			printf("%u %02X %02X\r\n", b[k * 4 + 2] | (b[k * 4 + 3] << 8), b[k * 4], b[k * 4 + 1]);
	}
	printf("SB: FM log end, %lu writes\r\n", (unsigned long)fm.log_n);
}

static uint8_t fm_status(void)
{
	uint32_t now = _CP0_GET_COUNT();
	if ((fm.ctl & 0x01) && !(fm.ctl & 0x40) &&
		now - fm.t1_0 >= (256u - fm.t1) * (CP0_HZ / 12500u))	/* 80 us */
		fm.st |= 0xC0;
	if ((fm.ctl & 0x02) && !(fm.ctl & 0x20) &&
		now - fm.t2_0 >= (256u - fm.t2) * (CP0_HZ / 3125u))		/* 320 us */
		fm.st |= 0xA0;
	return (uint8_t)(fm.st | 0x06);		/* 06: OPL2, not OPL3 */
}

static void fm_data(uint8_t v)
{
	uint8_t r = fm.idx;
	if (fm.log)
		fm_log(r, v);
	fm_writes++;
	switch (r)
	{
		case 0x02: fm.t1 = v; return;
		case 0x03: fm.t2 = v; return;
		case 0x04:
			if (v & 0x80)
			{
				fm.st = 0;				/* IRQ reset */
				return;
			}
			fm.ctl = v;
			if (v & 0x01) fm.t1_0 = _CP0_GET_COUNT();
			if (v & 0x02) fm.t2_0 = _CP0_GET_COUNT();
			if (v & 0x40) fm.st &= (uint8_t)~0x40;
			if (v & 0x20) fm.st &= (uint8_t)~0x20;
			if (!(fm.st & 0x60)) fm.st = 0;
			return;
		default:
			break;
	}
	IEC0CLR = _IEC0_T5IE_MASK;	/* the synth interrupt sees whole writes */
	OPL_Write(r, v);
	IEC0SET = _IEC0_T5IE_MASK;
	if (!fm_on && OPL_Active())
	{
		fm_quiet = 0;
		fm_quiet_w = fm_writes;
		out_start();
		fm_r = fm_w = 0;
		fm_on = 1;
		IFS0SET = _IFS0_T5IF_MASK;	/* prefill */
	}
}
#endif

/* ---------------------------------------------------------------------
 * DSP
 * ------------------------------------------------------------------- */
static struct
{
	uint8_t reset_hi;
	uint8_t q[8], qr, qw;		/* bytes for the guest to read at 22Ah */
	uint8_t last_read;
	uint8_t cmd, need, got, par[2];
	uint8_t spk;				/* speaker (DAC output) on */
	uint8_t tc;
	uint8_t test;
	uint8_t e2_val, e2_cnt;
	uint16_t blk;				/* block size - 1 (cmd 48h) */
	/* running transfer */
	uint8_t act;				/* 0 none, 1 DMA out, 2 silence */
	uint8_t autoinit, paused, exit_ai;
	uint32_t left;				/* bytes to the end of the block */
	uint32_t len;				/* block length (auto-init reload) */
	uint32_t irqs, bytes;
} dsp;

static void q_put(uint8_t v)
{
	uint8_t n = (uint8_t)((dsp.qw + 1u) & 7u);
	if (n == dsp.qr)
		return;
	dsp.q[dsp.qw] = v;
	dsp.qw = n;
}

static void dsp_reset(void)
{
	dsp.qr = dsp.qw = 0;
	dsp.need = dsp.got = 0;
	dsp.act = 0;
	dsp.autoinit = dsp.paused = dsp.exit_ai = 0;
	dsp.spk = 0;
	q_put(0xAA);
}

static void sb_irq(void)
{
	dsp.irqs++;
	AT_RaiseIRQ(SB_IRQ);
}

static void start_xfer(uint8_t kind, uint32_t len, uint8_t ai)
{
	dsp.act = kind;
	dsp.len = len;
	dsp.left = len;
	dsp.autoinit = ai;
	dsp.exit_ai = 0;
	dsp.paused = 0;
	out_start();
	SB_Pump();
}

static const int16_t e2_tab[4][9] = {
	{  0x01, -0x02, -0x04,  0x08, -0x10,  0x20,  0x40, -0x80, -106 },
	{ -0x01,  0x02, -0x04,  0x08,  0x10, -0x20,  0x40, -0x80,  165 },
	{ -0x01,  0x02,  0x04, -0x08,  0x10, -0x20, -0x40,  0x80, -151 },
	{  0x01, -0x02,  0x04, -0x08, -0x10,  0x20, -0x40,  0x80,   90 }
};

static uint8_t cmd_params(uint8_t c)
{
	switch (c)
	{
		case 0x10: case 0x40: case 0xE0: case 0xE2: case 0xE4: case 0x38:
			return 1;
		case 0x14: case 0x16: case 0x17: case 0x24: case 0x48: case 0x80:
		case 0x74: case 0x75: case 0x76: case 0x77:
			return 2;
		default:
			return 0;
	}
}

static void dsp_exec(void)
{
	uint16_t w = (uint16_t)(dsp.par[0] | (dsp.par[1] << 8));
	switch (dsp.cmd)
	{
		case 0x10:				/* direct DAC */
			out_start();
			out_level = dsp.spk ? dsp.par[0] : 0x80;
			break;
		case 0x14:				/* 8-bit single-cycle DMA output */
		case 0x16: case 0x17: case 0x74: case 0x75: case 0x76: case 0x77:	/* ADPCM: played as 8 bit */
			start_xfer(1, (uint32_t)w + 1u, 0);
			break;
		case 0x1C:				/* 8-bit auto-init DMA output */
		case 0x90:				/* high speed auto-init */
			start_xfer(1, (uint32_t)dsp.blk + 1u, 1);
			break;
		case 0x91:				/* high speed single-cycle */
			start_xfer(1, (uint32_t)dsp.blk + 1u, 0);
			break;
		case 0x20:				/* direct ADC: silence */
			q_put(0x80);
			break;
		case 0x24:				/* DMA input: not supported, just end it */
			sb_irq();
			break;
		case 0x40:
			dsp.tc = dsp.par[0];
			sb_rate = 1000000u / (256u - dsp.tc);
			if (out_on) out_rate();
			break;
		case 0x48: dsp.blk = w; break;
		case 0x80:				/* silence block */
			start_xfer(2, (uint32_t)w + 1u, 0);
			break;
		case 0xD0: dsp.paused = 1; break;
		case 0xD4: dsp.paused = 0; break;
		case 0xD1: dsp.spk = 1; break;
		case 0xD3: dsp.spk = 0; out_level = 0x80; break;
		case 0xD8: q_put(dsp.spk ? 0xFF : 0x00); break;
		case 0xDA: dsp.exit_ai = 1; break;
		case 0xE0: q_put((uint8_t)~dsp.par[0]); break;
		case 0xE1: q_put(0x02); q_put(0x01); break;	/* DSP 2.01 */
		case 0xE2:				/* DMA identification: one byte to memory */
		{
			int i;
			uint8_t b;
			for (i = 0; i < 8; i++)
				if ((dsp.par[0] >> i) & 1)
					dsp.e2_val = (uint8_t)(dsp.e2_val + e2_tab[dsp.e2_cnt & 3][i]);
			dsp.e2_val = (uint8_t)(dsp.e2_val + e2_tab[dsp.e2_cnt & 3][8]);
			dsp.e2_cnt++;
			b = dsp.e2_val;
			(void)dma_xfer(SB_DMA, &b, 1);
			break;
		}
		case 0xE4: dsp.test = dsp.par[0]; break;
		case 0xE8: q_put(dsp.test); break;
		case 0xF2: sb_irq(); break;
		case 0xF8: q_put(0x00); break;
		default: break;			/* MIDI 30h..38h and the rest: ignored */
	}
}

/* main loop: DMA -> ring, block ends -> IRQ 7; idle -> speaker GPIO */
void SB_Pump(void)
{
	playing = (uint8_t)(dsp.act && !dsp.paused);
	if (playing)
	{
		while (ring_free())
		{
			uint8_t b = 0x80;
			if (dsp.act == 1 && !dma_xfer(SB_DMA, &b, 0))
				break;	/* DMA channel masked: wait for the program */
			ring[ring_w] = dsp.spk ? b : 0x80;
			ring_w = (uint8_t)(ring_w + 1u);
			dsp.bytes++;
			if (--dsp.left == 0)
			{
				sb_irq();
				if (dsp.autoinit && !dsp.exit_ai)
					dsp.left = dsp.len;
				else
				{
					dsp.act = 0;
					break;
				}
			}
		}
		last_use = _CP0_GET_COUNT();
	}
#if SB_FM
	else if (fm_on)
		last_use = _CP0_GET_COUNT();
#endif
	else if (out_on && ring_r == ring_w &&
		(int32_t)(_CP0_GET_COUNT() - last_use) > (int32_t)(CP0_HZ / 2u))
		out_stop();	/* 0.5 s idle: the pin belongs to the PC speaker again */
}

int SB_PortOut(uint16_t port, uint8_t v)
{
#if SB_FM
	if (port == 0x388)
	{
		fm.idx = v;
		return 1;
	}
	if (port == 0x389)
	{
		fm_data(v);
		return 1;
	}
#endif
	if (port < 0x10 || (port >= 0x81 && port <= 0x87))
		return dma_out(port, v);
	if ((port & 0xFFF0) != 0x220)
		return 0;
	switch (port & 0x0F)
	{
		case 0x06:				/* reset: 1 then 0 */
			if (v & 1)
				dsp.reset_hi = 1;
			else if (dsp.reset_hi)
			{
				dsp.reset_hi = 0;
				dsp_reset();
			}
			break;
		case 0x0C:				/* command / data */
			if (dsp.need)
			{
				dsp.par[dsp.got++] = v;
				if (dsp.got >= dsp.need)
				{
					dsp.need = 0;
					dsp_exec();
				}
			}
			else
			{
				dsp.cmd = v;
				dsp.got = 0;
				dsp.need = cmd_params(v);
				if (!dsp.need)
					dsp_exec();
			}
			break;
#if SB_FM
		case 0x08:				/* FM index */
			fm.idx = v;
			break;
		case 0x09:				/* FM data */
			fm_data(v);
			break;
#endif
		default:
			break;	/* 220..223 */
	}
	return 1;
}

int SB_PortIn(uint16_t port, uint8_t *v)
{
#if SB_FM
	if (port == 0x388 || port == 0x389)
	{
		*v = fm_status();
		return 1;
	}
#endif
	if (port < 0x10 || (port >= 0x81 && port <= 0x87))
		return dma_in(port, v);
	if ((port & 0xFFF0) != 0x220)
		return 0;
	switch (port & 0x0F)
	{
		case 0x0A:				/* read data */
			if (dsp.qr != dsp.qw)
			{
				dsp.last_read = dsp.q[dsp.qr];
				dsp.qr = (uint8_t)((dsp.qr + 1u) & 7u);
			}
			*v = dsp.last_read;
			break;
		case 0x0C:				/* write status: bit7 = 0 ready */
			*v = 0x7F;
			break;
		case 0x0E:				/* read status (also acknowledges the IRQ) */
			*v = (dsp.qr != dsp.qw) ? 0xFF : 0x7F;
			break;
#if SB_FM
		case 0x08: case 0x09:	/* FM status */
			*v = fm_status();
			break;
#endif
		default:
			*v = 0xFF;
			break;
	}
	return 1;
}

void SB_Init(void)
{
	/* OC7..9 from the alternate timers. CFGCON is behind the system lock */
	int ie = __builtin_disable_interrupts();
	SYSKEY = 0x00000000;
	SYSKEY = 0xAA996655;
	SYSKEY = 0x556699AA;
	CFGCONbits.OCACLK = 1;
	SYSKEY = 0x33333333;
	if (ie & 1)
		__builtin_enable_interrupts();
	dsp.e2_val = 0xAA;
	dsp.tc = 0xA6;
	dsp.blk = 0x7FF;
	dsp.last_read = 0xAA;
#if SB_FM
	OPL_Reset();
	/* Timer5 itself stays off: its flag is raised by software (refill) */
	T5CON = 0;
	IPC6bits.T5IP = 1;
	IPC6bits.T5IS = 0;
	IFS0CLR = _IFS0_T5IF_MASK;
	IEC0SET = _IEC0_T5IE_MASK;
#endif
}

static uint32_t pin_high(void)
{
	uint32_t hi = 0, i;
	for (i = 0; i < 20000u; i++)
		hi += PORTDbits.RD12;
	return hi;
}

/* UART "SB": state, and the RD12 pin really toggling (PWM).
 * "SB LOG 1"/"SB LOG 0": print every FM register write ("us reg val").
 * "SB FMT": synth self-test (compare with opl2_model.py) */
void SB_Debug(const char *arg)
{
	uint32_t hi, t0, c0, n;
	if (arg && arg[0] == 'C')
	{
		unsigned t = 0, i, k;
		if (arg[3] == ' ')
			t = (unsigned)atoi(arg + 4);
		k = jmp_cnt < JMP_N ? jmp_cnt : JMP_N;
		printf("SB CAP: %lu jumps over %lu, max interrupt latency %lu samples, output sample now %lu, CP0 %lu\r\n",
			(unsigned long)jmp_cnt, (unsigned long)jmp_thr, (unsigned long)max_lat,
			(unsigned long)isr_n, (unsigned long)_CP0_GET_COUNT());
		printf("SB CAP: DMA interrupts %lu (half %lu, done %lu, no flag %lu), repeated for the same half %lu\r\n",
			(unsigned long)isr_calls, (unsigned long)half_n, (unsigned long)done_n,
			(unsigned long)none_n, (unsigned long)dup_n);
		for (i = 0; i < k; i++)
			printf("  at %lu: %u -> %u\r\n", (unsigned long)jmp_pos[i],
				jmp_val[i] >> 8, jmp_val[i] & 0xFFu);
		if (t)
		{
			jmp_cnt = 0;
			max_lat = 0;
			dup_n = 0;
			jmp_thr = t;
			printf("SB CAP: counting jumps over %u\r\n", t);
		}
		return;
	}
#if SB_FM
	static uint32_t n_last, cyc_last;
	if (arg && arg[0] == 'L')
	{
		if (!APS6404L_Ok())
		{
			printf("SB: FM log needs PSRAM\r\n");
			return;
		}
		if (arg[4] == '1')
		{
			fm.log_n = 0;
			fm.log_t = _CP0_GET_COUNT();
			fm.log = 1;
			printf("SB: FM log on (PSRAM, max %u writes)\r\n", LOG_MAX);
		}
		else
		{
			fm.log = 0;
			fm_log_dump();
		}
		return;
	}
	if (arg && arg[0] == 'F')
	{
		static const uint8_t pr[][2] =
		{
			{ 0x01, 0x20 }, { 0x20, 0x01 }, { 0x23, 0x01 }, { 0x40, 0x10 }, { 0x43, 0x00 },
			{ 0x60, 0xF0 }, { 0x63, 0xF0 }, { 0x80, 0x77 }, { 0x83, 0x77 }, { 0xC0, 0x06 },
			{ 0xA0, 0x44 }, { 0xB0, 0x32 }
		};
		int8_t b[64];
		uint32_t sum = 0, i, k, t, pk = 0;
		uint8_t was = fm_on;
		fm_on = 0;
		IEC0CLR = _IEC0_T5IE_MASK;
		OPL_Reset();
		for (i = 0; i < sizeof pr / sizeof pr[0]; i++)
			OPL_Write(pr[i][0], pr[i][1]);
		t = _CP0_GET_COUNT();
		for (k = 0; k < 32u; k++)		/* 2048 samples */
		{
			uint32_t p = OPL_Render(b, 64);
			if (p > pk) pk = p;
			for (i = 0; i < 64u; i++)
				sum = sum * 31u + (uint8_t)b[i];
		}
		t = _CP0_GET_COUNT() - t;
		printf("SB FMT: sum %08lX peak %lu last %d %d %d %d, 2048 samples (1 channel) in %lu us\r\n",
			(unsigned long)sum, (unsigned long)pk, b[60], b[61], b[62], b[63],
			(unsigned long)(t / (CP0_HZ / 1000000u)));
		OPL_Reset();
		IEC0SET = _IEC0_T5IE_MASK;
		(void)was;
		{
			extern uint32_t OPL_Bench(int ram, uint32_t n);
			int r;
			uint32_t t2 = _CP0_GET_COUNT();
			for (k = 0; k < 32u; k++)
				(void)OPL_Render(b, 64);		/* all operators off */
			t2 = _CP0_GET_COUNT() - t2;
			printf("SB FMT: 2048 samples, all off: %lu us\r\n", (unsigned long)(t2 / (CP0_HZ / 1000000u)));
			OPL_Write(0x01, 0x20); OPL_Write(0x20, 0x01); OPL_Write(0x23, 0x01); OPL_Write(0x43, 0x00);
			OPL_Write(0x60, 0xF0); OPL_Write(0x63, 0xF0); OPL_Write(0x80, 0x70); OPL_Write(0x83, 0x70);
			OPL_Write(0xC0, 0x00); OPL_Write(0xA0, 0x44); OPL_Write(0xB0, 0x32);
			t2 = _CP0_GET_COUNT();
			for (k = 0; k < 32u; k++)
				(void)OPL_Render(b, 64);		/* 1 channel, no feedback, sustained */
			t2 = _CP0_GET_COUNT() - t2;
			printf("SB FMT: 2048 samples, 1 channel no feedback: %lu us\r\n", (unsigned long)(t2 / (CP0_HZ / 1000000u)));
			for (k = 1; k < 9u; k++)
			{
				uint8_t m = (uint8_t)((k / 3u) * 8u + k % 3u);
				OPL_Write((uint8_t)(0x20 + m), 0x01); OPL_Write((uint8_t)(0x23 + m), 0x01);
				OPL_Write((uint8_t)(0x60 + m), 0xF0); OPL_Write((uint8_t)(0x63 + m), 0xF0);
				OPL_Write((uint8_t)(0x80 + m), 0x70); OPL_Write((uint8_t)(0x83 + m), 0x70);
				OPL_Write((uint8_t)(0xA0 + k), 0x44); OPL_Write((uint8_t)(0xB0 + k), 0x32);
			}
			t2 = _CP0_GET_COUNT();
			for (k = 0; k < 32u; k++)
				(void)OPL_Render(b, 64);		/* 9 channels */
			t2 = _CP0_GET_COUNT() - t2;
			printf("SB FMT: 2048 samples, 9 channels: %lu us (%lu %% CPU at %u Hz)\r\n", (unsigned long)(t2 / (CP0_HZ / 1000000u)),
				(unsigned long)((uint64_t)t2 * OPL_RATE / 2048u * 100u / CP0_HZ), OPL_RATE);
			OPL_Reset();
			if (!out_on)
			{
				/* mixer interrupt cost: the same work with and without it */
				uint32_t ta, tb;
				ta = _CP0_GET_COUNT(); (void)OPL_Bench(0, 200000u); ta = _CP0_GET_COUNT() - ta;
				out_start();
				tb = _CP0_GET_COUNT(); (void)OPL_Bench(0, 200000u); tb = _CP0_GET_COUNT() - tb;
				out_stop();
				printf("SB FMT: mixer interrupt at %u Hz takes %lu.%02lu %% CPU\r\n", OUT_RATE,
					(unsigned long)((tb - ta) * 100u / tb), (unsigned long)((tb - ta) * 10000u / tb % 100u));
			}
			for (r = 0; r < 2; r++)
			{
				uint32_t t1 = _CP0_GET_COUNT(), x = OPL_Bench(r, 100000u);
				t1 = _CP0_GET_COUNT() - t1;
				printf("SB FMT: 100000 operators, tables in %s: %lu us (%lu CPU cycles each) [%lx]\r\n",
					r ? "RAM" : "flash", (unsigned long)(t1 / (CP0_HZ / 1000000u)),
					(unsigned long)(t1 * 2u / 100000u), (unsigned long)x);
			}
		}
		return;
	}
#endif
	t0 = isr_n;
	c0 = _CP0_GET_COUNT();
	hi = pin_high();
	n = isr_n - t0;
	c0 = _CP0_GET_COUNT() - c0;
	printf("SB: out %s, rate %lu Hz (tc %02X), spk %u, act %u%s%s, left %lu, "
		"irqs %lu, bytes %lu, ring %u, underruns %lu\r\n",
		out_on ? "PWM" : "off", (unsigned long)sb_rate, dsp.tc, dsp.spk,
		dsp.act, dsp.autoinit ? " auto" : "", dsp.paused ? " paused" : "",
		(unsigned long)dsp.left, (unsigned long)dsp.irqs, (unsigned long)dsp.bytes,
		(unsigned)(uint8_t)(ring_w - ring_r), (unsigned long)under_n);
	printf("SB: RD12 high %lu/20000 (level %u), output samples %lu in %lu us, DMA1 %02X:%04X cnt %04X mode %02X mask %X\r\n",
		(unsigned long)hi, out_level, (unsigned long)n,
		(unsigned long)(c0 / (CP0_HZ / 1000000u)), dma.page[1], dma.addr[1],
		dma.cnt[1], dma.mode[1], dma.mask);
#if SB_FM
	{
		/* time base: output samples (CP0 wraps every 34 s) */
		uint32_t cyc = fm_cyc, ns = isr_n;
		uint64_t dt = (uint64_t)(ns - n_last) * (CP0_HZ / OUT_RATE);
		uint32_t dc = cyc - cyc_last;
		printf("SB: FM %s, ops %d, writes %lu, blocks %lu, underruns %lu, peak %lu, CPU %lu.%02lu %% of %lu s of output\r\n",
			fm_on ? "on" : "off", OPL_Active(), (unsigned long)fm_writes,
			(unsigned long)fm_blocks, (unsigned long)fm_under, (unsigned long)fm_peak,
			(unsigned long)(dt ? (uint64_t)dc * 100u / dt : 0u),
			(unsigned long)(dt ? (uint64_t)dc * 10000u / dt % 100u : 0u),
			(unsigned long)((ns - n_last) / OUT_RATE));
		n_last = ns;
		cyc_last = cyc;
		fm_peak = 0;
	}
#endif
	if (!out_on)
	{
		/* PWM self-test: duty 64/256 should read ~25 % high */
		out_level = 64;
		out_start();
		DCH0CONbits.CHEN = 0;			/* hold the duty: no DMA */
		OC8RS = 64;
		hi = pin_high();
		printf("SB: PWM self-test, duty 25 %%: RD12 high %lu %%\r\n",
			(unsigned long)(hi / 200u));
		out_stop();
	}
}
