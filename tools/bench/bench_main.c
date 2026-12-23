/* CPU-core benchmark for the MPLAB PIC32MZ simulator.
 * Same guest x86 code on the XT (8088) and AT (286) interpreter cores.
 * Guest RAM: 0..256 KB MCU SRAM, 256..640 KB PSRAM (the project's own
 * aps6404l.c cache over the psram_sim.c chip model).
 * Results land in bench_* globals, read by mdb after the run. */
#include <xc.h>
#include <string.h>
#include <stdint.h>
#include "PSRAM/aps6404l.h"

#if CORE_AT
#include "286/i286.h"
#include "286/i286_pm.h"
typedef State286 CPU;
#else
#include "8088/i8088.h"
typedef State8088 CPU;
#endif

void bench_psram_enable(void);		/* appended to the aps6404l.c copy */
extern volatile uint32_t bench_psram_wire, bench_psram_fills, bench_psram_wbytes;

/* per test: CPU ticks, modelled SPI wire ticks, line fills, bytes written
 * back. Plain scalars: mdb prints arrays as a byte string. */
#define R4(t) volatile uint32_t bench_cpu##t, bench_spi##t, bench_fill##t, bench_wb##t
R4(0); R4(1); R4(2); R4(3); R4(4);
static volatile uint32_t *const bench_res[5][4] =
{
	{ &bench_cpu0, &bench_spi0, &bench_fill0, &bench_wb0 },
	{ &bench_cpu1, &bench_spi1, &bench_fill1, &bench_wb1 },
	{ &bench_cpu2, &bench_spi2, &bench_fill2, &bench_wb2 },
	{ &bench_cpu3, &bench_spi3, &bench_fill3, &bench_wb3 },
	{ &bench_cpu4, &bench_spi4, &bench_fill4, &bench_wb4 },
};
volatile uint32_t bench_done;
volatile uint16_t bench_check, bench_pcheck;

/* 2000 iterations x 11 instructions of typical real-mode code */
static const uint8_t prog_mix[] =
{
	0xB9, 0xD0, 0x07,			/* mov cx,2000          */
	/* L: */
	0x8B, 0x40, 0x04,			/* mov ax,[bx+si+4]     */
	0x01, 0xD0,					/* add ax,dx            */
	0x89, 0x45, 0x02,			/* mov [di+2],ax        */
	0x50,						/* push ax              */
	0x5A,						/* pop dx               */
	0x46,						/* inc si               */
	0x81, 0xE6, 0xFF, 0x00,		/* and si,00FFh         */
	0x3B, 0xF3,					/* cmp si,bx            */
	0x74, 0x00,					/* je $+2               */
	0xD1, 0xE0,					/* shl ax,1             */
	0xE2, 0xE7,					/* loop L               */
	0xF4						/* hlt                  */
};

/* REP MOVSW 4 KB: DS:0000 -> ES:8000 */
static const uint8_t prog_mov[] =
{
	0xB9, 0x00, 0x08,			/* mov cx,0800h */
	0x31, 0xF6,					/* xor si,si    */
	0xBF, 0x00, 0x80,			/* mov di,8000h */
	0xFC,						/* cld          */
	0xF3, 0xA5,					/* rep movsw    */
	0xF4						/* hlt          */
};

volatile uint32_t bench_ok3, bench_ok4;	/* copy results verified: 1 = ok */

/* REP MOVSW 48 KB: DS:0000 -> ES:0000 (96 KB touched > 64 KB cache) */
static const uint8_t prog_big[] =
{
	0xB9, 0x00, 0x60,			/* mov cx,6000h */
	0x31, 0xF6,					/* xor si,si    */
	0x31, 0xFF,					/* xor di,di    */
	0xFC,						/* cld          */
	0xF3, 0xA5,					/* rep movsw    */
	0xF4						/* hlt          */
};

static CPU *c;

static void setup(uint16_t cs, uint16_t ds, uint16_t es, uint16_t ss, uint16_t ip)
{
#if CORE_AT
	Reset286(c);
	cpu_set_seg_real(c, 1, cs);
	cpu_set_seg_real(c, 3, ds);
	cpu_set_seg_real(c, 0, es);
	cpu_set_seg_real(c, 2, ss);
#else
	Reset8088(c);
	c->cs = cs; c->ds = ds; c->es = es; c->ss = ss;
#endif
	c->sp = 0xFFFE; c->ip = ip;
	c->bx = 0x0080; c->si = 0; c->di = 0x0100; c->dx = 3;
	c->flags = 0x0002;
}

/* mirror of each project's main loop */
static void run(void)
{
#if CORE_AT
	while (!c->hlt)
		Run_286(512);
#else
	extern volatile uint8_t xt_attention;
	extern void XT_Tick(void);
	int i;
	while (!c->hlt)
		for (i = 0; i < 128; i++)
		{
			(void)Emulate_8088();
			if (xt_attention)
				XT_Tick();
		}
#endif
}

/* guest code into PSRAM through the cache, then a cold cache */
static void psram_load(uint32_t lin, const uint8_t *p, uint32_t n)
{
	while (n--)
		APS6404L_Write8(lin++, *p++);
}

static uint8_t pat(uint32_t i)
{
	return (uint8_t)(i * 13u ^ (i >> 8) ^ 0x5Au);
}

static void psram_fill(uint32_t lin, uint32_t n)
{
	uint32_t i;
	for (i = 0; i < n; i++)
		APS6404L_Write8(lin + i, pat(i));
}

static uint32_t psram_verify(uint32_t lin, uint32_t n)
{
	uint32_t i;
	APS6404L_Flush();
	bench_psram_enable();		/* read back from the chip, not the cache */
	for (i = 0; i < n; i++)
		if (APS6404L_Read8(lin + i) != pat(i))
			return 2u + i;		/* first bad byte */
	return 1u;
}

static void cold_cache(void)
{
	APS6404L_Flush();
	bench_psram_enable();		/* drops every line */
}

static void timed(int t)
{
	uint32_t t0;
	bench_psram_wire = bench_psram_fills = bench_psram_wbytes = 0;
	t0 = _CP0_GET_COUNT();
	run();
	*bench_res[t][0] = _CP0_GET_COUNT() - t0;
	*bench_res[t][1] = bench_psram_wire;
	*bench_res[t][2] = bench_psram_fills;
	*bench_res[t][3] = bench_psram_wbytes;
}

/* mdb breakpoint target: "break bench_end" stops the simulator here */
void __attribute__((noinline)) bench_end(void)
{
	__asm__ volatile ("nop");
}

int main(void)
{
#if CORE_AT
	c = Init286_Hybrid(256u * 1024u, 640u * 1024u);
#else
	c = Init8088_Hybrid(256u * 1024u, 640u * 1024u);
#endif
	c->use_psram = 1;
	bench_psram_enable();

	memcpy(c->memory + 0x1000, prog_mix, sizeof(prog_mix));
	memcpy(c->memory + 0x1100, prog_mov, sizeof(prog_mov));
	memcpy(c->memory + 0x1200, prog_big, sizeof(prog_big));
	psram_load(0x51000u, prog_mix, sizeof(prog_mix));
	psram_load(0x51100u, prog_mov, sizeof(prog_mov));

	/* 0: mix, all in MCU SRAM */
	setup(0x0000, 0x2000, 0x2000, 0x3000, 0x1000);
	timed(0);
	bench_check = c->ax;

	/* 1: REP MOVSW 4 KB in MCU SRAM */
	setup(0x0000, 0x2000, 0x2000, 0x3000, 0x1100);
	timed(1);

	/* 2: mix, code 51000, data 60080/60100, stack 7FFFE: all PSRAM */
	cold_cache();
	setup(0x5000, 0x6000, 0x6000, 0x7000, 0x1000);
	timed(2);
	bench_pcheck = c->ax;

	/* 3: REP MOVSW 4 KB in PSRAM, 60000 -> 68000 */
	psram_fill(0x60000u, 0x1000u);
	cold_cache();
	setup(0x5000, 0x6000, 0x6000, 0x7000, 0x1100);
	timed(3);
	bench_ok3 = psram_verify(0x68000u, 0x1000u);

	/* 4: REP MOVSW 48 KB in PSRAM, 40000 -> 4C000, misses + write-back */
	psram_fill(0x40000u, 0xC000u);
	cold_cache();
	setup(0x0000, 0x4000, 0x4C00, 0x3000, 0x1200);
	timed(4);
	bench_ok4 = psram_verify(0x4C000u, 0xC000u);

	bench_done = 1;
	bench_end();
	while (1)
		;
}
