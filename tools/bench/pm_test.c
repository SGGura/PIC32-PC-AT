/* 286 protected-mode test for the MPLAB simulator (what Windows 3.x
 * standard mode relies on). Hand-assembled guest code; results in pm_*.
 *  1. MOV ES,sel with P=0      -> #NP(sel), handler sets P, IRET restarts
 *  2. LAR on a P=0 descriptor  -> ZF=1, access byte
 *  3. XMS: data segment at 2 MB (PSRAM through the CPU caches)
 *  4. CALL FAR to P=0 code     -> #NP, restart, the call runs
 *  5. RETF to ring 3, hardware IRQ while in ring 3 (gate DPL 0)
 *  6. INT 81h from ring 3      -> ring 0 handler on the TSS stack
 * pm_fail: bit n set = check n failed; 0 = all passed. */
#include <xc.h>
#include <string.h>
#include <stdint.h>
#include "PSRAM/aps6404l.h"
#include "286/i286.h"
#include "286/i286_pm.h"

void bench_psram_enable(void);

volatile uint32_t pm_done, pm_fail, pm_cpl1, pm_cs1;
volatile uint16_t pm_v[16];

#define GDT   0x10000u
#define IDT   0x10800u
#define TSS   0x11000u
#define CODE0 0x20000u
#define CODE3 0x22000u
#define NPCOD 0x24000u
#define DATA0 0x30000u

static State286 *c;

static void put(uint32_t lin, const uint8_t *p, uint32_t n)
{
	while (n--)
		cpu_write8(lin++, *p++);
}

static void desc(uint16_t sel, uint32_t base, uint16_t limit, uint8_t access)
{
	uint8_t d[8] = { (uint8_t)limit, (uint8_t)(limit >> 8), (uint8_t)base,
		(uint8_t)(base >> 8), (uint8_t)(base >> 16), access, 0, 0 };
	put(GDT + (sel & 0xFFF8u), d, 8);
}

static void gate(int vec, uint16_t off, uint8_t access)
{
	uint8_t d[8] = { (uint8_t)off, (uint8_t)(off >> 8), 0x08, 0x00, 0, access, 0, 0 };
	put(IDT + (uint32_t)vec * 8u, d, 8);
}

static const uint8_t main0[] =
{
	0xB8, 0x10, 0x00,						/* 00 mov ax,10h            */
	0x8E, 0xD8,								/* 03 mov ds,ax             */
	0xB8, 0x20, 0x00,						/* 05 mov ax,20h            */
	0x8E, 0xC0,								/* 08 mov es,ax   (#NP)     */
	0x26, 0xC7, 0x06, 0x00, 0x00, 0x34, 0x12,	/* 0A mov word es:[0],1234h */
	0xB8, 0x50, 0x00,						/* 11 mov ax,50h            */
	0x0F, 0x02, 0xD8,						/* 14 lar bx,ax             */
	0x9C,									/* 17 pushf                 */
	0x8F, 0x06, 0x10, 0x00,					/* 18 pop word [10h]        */
	0x89, 0x1E, 0x12, 0x00,					/* 1C mov [12h],bx          */
	0xB8, 0x30, 0x00,						/* 20 mov ax,30h            */
	0x8E, 0xC0,								/* 23 mov es,ax   (2 MB)    */
	0x26, 0xC7, 0x06, 0x00, 0x01, 0xEF, 0xBE,	/* 25 mov word es:[100h],0BEEFh */
	0x26, 0xA1, 0x00, 0x01,					/* 2C mov ax,es:[100h]      */
	0xA3, 0x14, 0x00,						/* 30 mov [14h],ax          */
	0x9A, 0x00, 0x00, 0x58, 0x00,			/* 33 call 58h:0000 (#NP)   */
	0x6A, 0x43,								/* 38 push 43h   (SS3)      */
	0x68, 0x00, 0x10,						/* 3A push 1000h (SP3)      */
	0x6A, 0x3B,								/* 3D push 3Bh   (CS3)      */
	0x6A, 0x00,								/* 3F push 0     (IP3)      */
	0xCB									/* 41 retf -> ring 3        */
};

static const uint8_t np_handler[] =			/* CODE0:0100 */
{
	0x50, 0x53, 0x56, 0x55, 0x1E, 0x06,		/* push ax bx si bp ds es   */
	0x89, 0xE5,								/* mov bp,sp                */
	0x8B, 0x5E, 0x0C,						/* mov bx,[bp+12] errcode   */
	0xB8, 0x10, 0x00, 0x8E, 0xD8,			/* mov ax,10h; mov ds,ax    */
	0x8B, 0x36, 0x40, 0x00,					/* mov si,[40h]             */
	0x89, 0x5C, 0x42,						/* mov [si+42h],bx          */
	0x83, 0x06, 0x40, 0x00, 0x02,			/* add word [40h],2         */
	0xB8, 0x28, 0x00, 0x8E, 0xC0,			/* mov ax,28h; mov es,ax    */
	0x83, 0xE3, 0xF8,						/* and bx,0FFF8h            */
	0x26, 0x80, 0x4F, 0x05, 0x80,			/* or byte es:[bx+5],80h    */
	0x07, 0x1F, 0x5D, 0x5E, 0x5B, 0x58,		/* pop es ds bp si bx ax    */
	0x83, 0xC4, 0x02,						/* add sp,2                 */
	0xCF									/* iret                     */
};

static const uint8_t gp_handler[] =			/* CODE0:0180 */
{
	0xB8, 0x10, 0x00, 0x8E, 0xD8,			/* mov ax,10h; mov ds,ax    */
	0x58,									/* pop ax (error code)      */
	0xA3, 0x60, 0x00,						/* mov [60h],ax             */
	0xC7, 0x06, 0x62, 0x00, 0xAD, 0xDE,		/* mov word [62h],0DEADh    */
	0xF4, 0xEB, 0xFD						/* hlt; jmp hlt             */
};

static const uint8_t irq_handler[] =		/* CODE0:0200 */
{
	0x1E, 0x50,								/* push ds; push ax         */
	0xB8, 0x10, 0x00, 0x8E, 0xD8,			/* mov ax,10h; mov ds,ax    */
	0xFF, 0x06, 0x04, 0x00,					/* inc word [04h]           */
	0x8C, 0xC8, 0xA3, 0x08, 0x00,			/* mov ax,cs; mov [08h],ax  */
	0xC7, 0x06, 0x10, 0x60, 0x01, 0x00,		/* mov word [6010h],1       */
	0x58, 0x1F,								/* pop ax; pop ds           */
	0xCF									/* iret -> ring 3           */
};

static const uint8_t int81_handler[] =		/* CODE0:0280 */
{
	0xB8, 0x10, 0x00, 0x8E, 0xD8,			/* mov ax,10h; mov ds,ax    */
	0xC7, 0x06, 0x06, 0x00, 0x99, 0x99,		/* mov word [06h],9999h     */
	0x8C, 0xD0, 0xA3, 0x0A, 0x00,			/* mov ax,ss; mov [0Ah],ax  */
	0xF4, 0xEB, 0xFD						/* hlt; jmp hlt             */
};

static const uint8_t np_code[] =			/* NPCOD:0000, selector 58h */
{
	0xC7, 0x06, 0x16, 0x00, 0x78, 0x56,		/* mov word [16h],5678h     */
	0xCB									/* retf                     */
};

static const uint8_t ring3[] =				/* CODE3:0000, selector 3Bh */
{
	0x36, 0x83, 0x3E, 0x10, 0x00, 0x00,		/* 0 cmp word ss:[10h],0    */
	0x74, 0xF8,								/* 6 je 0                   */
	0xCD, 0x81,								/* 8 int 81h                */
	0xEB, 0xFE								/* A jmp $                  */
};

static uint16_t rd(uint32_t lin)
{
	return cpu_read16(lin);
}

void __attribute__((noinline)) bench_end(void)
{
	__asm__ volatile ("nop");
}

int main(void)
{
	uint32_t f = 0;
	int i;

	c = Init286_Hybrid(256u * 1024u, 640u * 1024u);
	c->use_psram = 1;
	Reset286(c);
	bench_psram_enable();
	cpu_set_a20(1);

	/* GDT */
	desc(0x08, CODE0, 0xFFFF, 0x9A);		/* code, ring 0            */
	desc(0x10, DATA0, 0xFFFF, 0x92);		/* data, ring 0 (results)  */
	desc(0x18, 0x34000u, 0xFFFF, 0x92);		/* stack, ring 0           */
	desc(0x20, 0x31000u, 0xFFFF, 0x12);		/* data, NOT PRESENT       */
	desc(0x28, GDT, 0x00FF, 0x92);			/* GDT alias               */
	desc(0x30, 0x200000u, 0xFFFF, 0x92);	/* XMS data at 2 MB        */
	desc(0x38, CODE3, 0xFFFF, 0xFA);		/* code, ring 3            */
	desc(0x40, 0x36000u, 0xFFFF, 0xF2);		/* stack, ring 3           */
	desc(0x48, TSS, 0x002B, 0x81);			/* TSS                     */
	desc(0x50, 0x31000u, 0xFFFF, 0x12);		/* data, NOT PRESENT (LAR) */
	desc(0x58, NPCOD, 0xFFFF, 0x1A);		/* code, NOT PRESENT       */
	/* IDT */
	for (i = 0; i < 0x82; i++)
	{
		uint8_t z[8] = { 0 };
		put(IDT + (uint32_t)i * 8u, z, 8);
	}
	gate(8, 0x0180, 0x86);
	gate(10, 0x0180, 0x86);
	gate(11, 0x0100, 0x86);
	gate(12, 0x0180, 0x86);
	gate(13, 0x0180, 0x86);
	gate(0x20, 0x0200, 0x86);				/* IRQ: DPL 0              */
	gate(0x81, 0x0280, 0xE6);				/* INT 81h: DPL 3          */
	/* TSS: SP0/SS0 */
	cpu_write16(TSS + 2u, 0x1000);
	cpu_write16(TSS + 4u, 0x18);
	/* code */
	put(CODE0, main0, sizeof(main0));
	put(CODE0 + 0x100u, np_handler, sizeof(np_handler));
	put(CODE0 + 0x180u, gp_handler, sizeof(gp_handler));
	put(CODE0 + 0x200u, irq_handler, sizeof(irq_handler));
	put(CODE0 + 0x280u, int81_handler, sizeof(int81_handler));
	put(NPCOD, np_code, sizeof(np_code));
	put(CODE3, ring3, sizeof(ring3));

	/* enter protected mode */
	c->gdtr_base = GDT;
	c->gdtr_limit = 0x5F;
	c->idtr_base = IDT;
	c->idtr_limit = 0x81 * 8 + 7;
	c->msw = MSW_PE;
	c->cpl = 0;
	c->tr = 0x48;
	c->cache_tr.sel = 0x48;
	c->cache_tr.base = TSS;
	c->cache_tr.limit = 0x2B;
	c->cache_tr.access = 0x83;
	c->cache_tr.valid = 1;
	(void)cpu_load_seg(c, 1, 0x08, 1);
	(void)cpu_load_seg(c, 2, 0x18, 0);
	(void)cpu_load_seg(c, 3, 0x10, 0);
	(void)cpu_load_seg(c, 0, 0x10, 0);
	c->sp = 0x1000;
	c->ip = 0;
	c->flags = 0x3002;						/* IOPL 3, IF 0 */

	Run_286(400);							/* main -> ring 3 loop */
	pm_cpl1 = c->cpl;
	pm_cs1 = c->cs;
	GenHwInterrupt286(0x20);				/* IRQ while in ring 3 */
	Run_286(400);							/* handler, ring 3, INT 81h */

	for (i = 0; i < 12; i++)
		pm_v[i] = rd(DATA0 + 0x00u + (uint32_t)i * 2u);
	pm_v[12] = rd(0x31000u);
	pm_v[13] = rd(DATA0 + 0x40u);
	pm_v[14] = rd(DATA0 + 0x42u);
	pm_v[15] = rd(DATA0 + 0x44u);

	if (rd(0x31000u) != 0x1234) f |= 1u << 0;					/* #NP restart MOV ES */
	if (!(rd(DATA0 + 0x10u) & 0x40) || rd(DATA0 + 0x12u) != 0x1200) f |= 1u << 1;	/* LAR */
	if (rd(DATA0 + 0x14u) != 0xBEEF) f |= 1u << 2;				/* XMS */
	if (rd(DATA0 + 0x16u) != 0x5678) f |= 1u << 3;				/* CALL to P=0 */
	if (rd(DATA0 + 0x40u) != 4 || rd(DATA0 + 0x42u) != 0x20
		|| rd(DATA0 + 0x44u) != 0x58) f |= 1u << 4;				/* error codes */
	if (pm_cpl1 != 3 || pm_cs1 != 0x3B) f |= 1u << 5;			/* RETF to ring 3 */
	if (rd(DATA0 + 0x04u) != 1 || rd(DATA0 + 0x08u) != 0x08) f |= 1u << 6;	/* IRQ in ring 3 */
	if (rd(DATA0 + 0x06u) != 0x9999 || rd(DATA0 + 0x0Au) != 0x18) f |= 1u << 7;	/* INT 81h */
	if (rd(DATA0 + 0x62u) == 0xDEAD) f |= 1u << 8;				/* unexpected #GP/#DF */
	if (c->cpl != 0 || !c->hlt) f |= 1u << 9;					/* ends in ring 0, HLT */
	pm_fail = f;
	pm_done = 1;
	bench_end();
	while (1)
		;
}
