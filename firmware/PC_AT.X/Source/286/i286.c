/* the decoder (run_loop ~25 KB) is larger than the 16 KB I-cache: no loop
 * unrolling here, it only makes it bigger */
#pragma GCC optimize ("no-unroll-loops")
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <setjmp.h>
#include <stdio.h>
#include "i286.h"
#include "i286_pm.h"
#include "AT/pc_at.h"
#include "AT/ega.h"
#include "AT/ems.h"
#include "AT/bios_hle.h"
#include "AT/mouse.h"
#include "PSRAM/aps6404l.h"

State286 *cpu286;

static void cpu_fault(State286 *c, int exc);

/* ---- conventional RAM: [0 .. mem_internal) MCU, rest PSRAM ---- */

static uint8_t conv_read8(uint32_t addr)
{
	if (addr < cpu286->mem_internal)
		return cpu286->memory[addr];
	if (cpu286->use_psram && addr < cpu286->mem_size)
		return APS6404L_Read8(addr);
	return 0xFF;
}

static void conv_write8(uint32_t addr, uint8_t v)
{
	if (addr < cpu286->mem_internal)
	{
		cpu286->memory[addr] = v;
		return;
	}
	if (cpu286->use_psram && addr < cpu286->mem_size)
		APS6404L_Write8(addr, v);
}

/* ---- XMS / extended RAM (1..5 MB): the PSRAM cache of aps6404l.c, reached
 * through the PSRAM TLB below like the conventional RAM above 256 KB ---- */
#define XMS_BASE   APS6404L_XMS_BASE

/* ---- memory / IO bus ---- */

static uint8_t *g_mem;			/* == cpu286->memory */
static uint32_t g_mem_int;		/* == cpu286->mem_internal */
/* End of conventional RAM reachable in PSRAM (== mem_internal when PSRAM is
 * off): the most common "slow" case is tested first, one compare. */
static uint32_t g_conv_end;
/* Bytes of extended memory at XMS_BASE (0 when PSRAM is off) */
static uint32_t g_xms_len;

/* guest RAM that lives in PSRAM: conventional above mem_internal, or XMS */
static inline __attribute__((always_inline)) int psram_ram(uint32_t a)
{
	return (a - g_mem_int < g_conv_end - g_mem_int) || (a - XMS_BASE < g_xms_len);
}

/* PSRAM TLB: guest page (256 B) -> host pointer into the APS6404L cache
 * line and its dirty mask. Direct-mapped; a hit is one compare and one
 * load, no call into aps6404l.c. Flushed whenever that cache evicts or
 * drops a line (APS6404L_EvictHook), so a pointer is never stale. */
#define PTLB_N     32u
#define PTLB_NONE  0xFFFFFFFFu
static uint32_t ptlb_tag[PTLB_N];
static uint8_t *ptlb_line[PTLB_N];
static uint8_t *ptlb_dirty[PTLB_N];

static uint32_t ptlb_gen;		/* +1 per flush: host pointers taken before are stale */

void APS6404L_EvictHook(void)
{
	unsigned i;
	for (i = 0; i < PTLB_N; i++)
		ptlb_tag[i] = PTLB_NONE;
	ptlb_gen++;
}

/* a cache miss evicts one line: drop only the TLB entry that points there
 * (flushing all 32 cost 32 refills after every miss) */
void APS6404L_EvictLineHook(const uint8_t *line)
{
	unsigned i;
	for (i = 0; i < PTLB_N; i++)
		if (ptlb_line[i] == line)
			ptlb_tag[i] = PTLB_NONE;
	ptlb_gen++;
}

/* before the cache picks a victim: the pages in the TLB are in use */
void APS6404L_RefHook(void)
{
	unsigned i;
	for (i = 0; i < PTLB_N; i++)
		if (ptlb_tag[i] != PTLB_NONE)
			APS6404L_MarkRef(ptlb_line[i]);
}

/* psram_ram(addr) */
static inline __attribute__((always_inline)) unsigned ptlb_slot(uint32_t addr)
{
	uint32_t pg = addr >> 8;
	unsigned i = pg & (PTLB_N - 1u);
	if (__builtin_expect(ptlb_tag[i] != pg, 0))
	{
		/* may evict (hook clears the tags), so the tag is set after */
		ptlb_line[i] = APS6404L_LinePtr(addr, &ptlb_dirty[i]);
		ptlb_tag[i] = pg;
	}
	return i;
}

static inline __attribute__((always_inline)) uint8_t psram_rd8(uint32_t addr)
{
	unsigned i = ptlb_slot(addr);
	return ptlb_line[i][addr & 0xFFu];
}

static inline __attribute__((always_inline)) void psram_wr8(uint32_t addr, uint8_t v)
{
	unsigned i = ptlb_slot(addr);
	uint32_t off = addr & 0xFFu;
	ptlb_line[i][off] = v;
	*ptlb_dirty[i] |= (uint8_t)(1u << (off >> 5));
}

static uint8_t __attribute__((noinline)) read8_slow(uint32_t addr)
{
	if (addr < g_conv_end)
		return psram_rd8(addr);		/* addr >= mem_internal here */
	if (addr - XMS_BASE < g_xms_len)
		return psram_rd8(addr);		/* extended memory (protected mode, HIMEM) */
	if (addr >= CGA_BASE && addr < CGA_BASE + CGA_MEM_SIZE)
		return cpu286->cga[addr - CGA_BASE];
	if (addr - EGA_WINDOW_BASE < EGA_WINDOW_SIZE)
		return EGA_MemRead(addr - EGA_WINDOW_BASE);
	if (addr - EMS_FRAME_BASE < EMS_FRAME_SIZE)
		return APS6404L_FrameRead8(addr - EMS_FRAME_BASE);
	if (addr >= BIOS_BASE)
	{
		uint8_t fv;
		if (EGA_RomRead(addr, &fv))
			return fv;	/* 8x8 / 8x14 font tables (INT 1Fh/43h, F000:FA6E) */
		/* Reset vector FFFF:0000 → JMP F000:0205 (reset trap, see
		 * BIOS_RESETVEC_IP) */
		if (addr >= 0xFFFF0u && addr <= 0xFFFF4u)
		{
			static const uint8_t rst[5] = { 0xEA, (uint8_t)BIOS_RESETVEC_IP,
				(uint8_t)(BIOS_RESETVEC_IP >> 8), 0x00, 0xF0 };
			return rst[addr - 0xFFFF0u];
		}
		/* FFFF:0005 — BIOS release date, as in the IBM AT BIOS 11/15/85 */
		if (addr >= 0xFFFF5u && addr <= 0xFFFFCu)
			return (uint8_t)"11/15/85"[addr - 0xFFFF5u];
		/* FFFF:000E — IBM machine identity (FC = AT) */
		if (addr == 0xFFFFEu)
			return 0xFC;
		/* Soft ROM body at F000:0100 (IRET) … F000:0200 (INT19) */
		if (addr >= 0xF0100u && cpu286->bios)
		{
			uint32_t off = addr - 0xF0100u;
			if (off < cpu286->bios_size)
				return cpu286->bios[off];
		}
		return 0xFF;
	}
	if (addr < cpu286->mem_size)
		return conv_read8(addr);
	return 0xFF;
}

static void __attribute__((noinline)) write8_slow(uint32_t addr, uint8_t v)
{
	if (addr < g_conv_end || addr - XMS_BASE < g_xms_len)
	{
		psram_wr8(addr, v);
		return;
	}
	if (addr >= CGA_BASE && addr < CGA_BASE + CGA_MEM_SIZE)
	{
		cpu286->cga[addr - CGA_BASE] = v;
		return;
	}
	if (addr - EGA_WINDOW_BASE < EGA_WINDOW_SIZE)
	{
		EGA_MemWrite(addr - EGA_WINDOW_BASE, v);
		return;
	}
	if (addr - EMS_FRAME_BASE < EMS_FRAME_SIZE)
	{
		APS6404L_FrameWrite8(addr - EMS_FRAME_BASE, v);
		return;
	}
	if (addr >= BIOS_BASE && addr < 0x100000u)
		return;
	if (addr < cpu286->mem_size)
		conv_write8(addr, v);
}

/* ---- hot path: low conventional RAM (IVT, BDA, DOS, programs, stack)
 * lives in MCU SRAM; one compare instead of the full address decode ---- */
/* A20: one AND per access (no branch / pointer chase). Updated by cpu_set_a20. */
static uint32_t g_addr_mask = 0x0FFFFFu;

void cpu_set_a20(int enable)
{
	g_addr_mask = enable ? 0xFFFFFFu : 0x0FFFFFu;
	if (cpu286)
		cpu286->a20_enabled = enable ? 1 : 0;
}

static inline __attribute__((always_inline)) uint8_t rd8(uint32_t addr)
{
	addr &= g_addr_mask;
	if (addr < g_mem_int)
		return g_mem[addr];
	return read8_slow(addr);
}

static inline __attribute__((always_inline)) void wr8(uint32_t addr, uint8_t v)
{
	addr &= g_addr_mask;
	if (addr < g_mem_int)
	{
		g_mem[addr] = v;
		return;
	}
	write8_slow(addr, v);
}

static uint16_t __attribute__((noinline)) read16_slow(uint32_t addr)
{
	/* PSRAM, both bytes in one 256-byte line: one TLB lookup */
	if ((addr & 0xFFu) != 0xFFu && psram_ram(addr))
	{
		unsigned i = ptlb_slot(addr);
		const uint8_t *p = ptlb_line[i] + (addr & 0xFFu);
		return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
	}
	return (uint16_t)(rd8(addr) | ((uint16_t)rd8(addr + 1u) << 8));
}

static void __attribute__((noinline)) write16_slow(uint32_t addr, uint16_t v)
{
	if ((addr & 0xFFu) != 0xFFu && psram_ram(addr))
	{
		unsigned i = ptlb_slot(addr);
		uint32_t off = addr & 0xFFu;
		ptlb_line[i][off] = (uint8_t)v;
		ptlb_line[i][off + 1u] = (uint8_t)(v >> 8);
		/* the pair may straddle two 32-byte dirty blocks */
		*ptlb_dirty[i] |= (uint8_t)((1u << (off >> 5)) | (1u << ((off + 1u) >> 5)));
		return;
	}
	wr8(addr, (uint8_t)v);
	wr8(addr + 1u, (uint8_t)(v >> 8));
}

static inline __attribute__((always_inline)) uint16_t rd16(uint32_t addr)
{
	addr &= g_addr_mask;
	if (addr + 1u < g_mem_int)
		return (uint16_t)(g_mem[addr] | ((uint16_t)g_mem[addr + 1u] << 8));
	return read16_slow(addr);
}

static inline __attribute__((always_inline)) void wr16(uint32_t addr, uint16_t v)
{
	addr &= g_addr_mask;
	if (addr + 1u < g_mem_int)
	{
		g_mem[addr] = (uint8_t)v;
		g_mem[addr + 1u] = (uint8_t)(v >> 8);
		return;
	}
	write16_slow(addr, v);
}

/* Host pointer for a guest linear span [lin, lin+n) that lies entirely in
 * plain host memory (MCU conventional RAM or the CGA buffer), else NULL.
 * lin is the unmasked 24-bit address: below 256 KB A20 masking is a no-op. */
static uint8_t *host_span(uint32_t lin, uint32_t n)
{
	if (lin + n <= g_mem_int)
		return g_mem + lin;
	if (lin >= CGA_BASE && lin + n <= CGA_BASE + CGA_MEM_SIZE)
		return cpu286->cga + (lin - CGA_BASE);
	return NULL;
}

/* INT 13h: guest buffer [lin, lin+n) as one host block (MCU RAM), so
 * sectors go straight from/to the card; NULL: byte by byte */
uint8_t *cpu_host_block(uint32_t lin, uint32_t n)
{
	lin &= g_addr_mask;
	if (lin + n <= g_mem_int)
		return g_mem + lin;
	return NULL;
}

/* Host pointer for [lin, lin+n): MCU RAM / CGA (host_span), or one
 * 256-byte PSRAM line through the TLB (write: marks the blocks dirty). */
static uint8_t *span_ptr(uint32_t lin, uint32_t n, int write)
{
	uint8_t *p;
	uint32_t off;
	unsigned i;
	lin &= g_addr_mask;			/* A20 off: FFFF:xxxx wraps to low RAM */
	p = host_span(lin, n);
	if (p)
		return p;
	off = lin & 0xFFu;
	if (n == 0u || off + n > 256u || !psram_ram(lin))
		return NULL;
	i = ptlb_slot(lin);
	if (write)
	{
		uint32_t b0 = off >> 5, b1 = (off + n - 1u) >> 5;
		*ptlb_dirty[i] |= (uint8_t)(((2u << b1) - 1u) & ~((1u << b0) - 1u));
	}
	return ptlb_line[i] + off;
}

/* REP MOVS/STOS, DF=0, guest RAM partly in PSRAM: memmove/memset in chunks
 * that stay inside one 256-byte line on each side. Returns 1 when the whole
 * REP is done; 0 leaves SI/DI/CX consistent for the element loop. */
static int __attribute__((noinline)) rep_chunks(State286 *c, uint8_t op, const SegCache *src)
{
	int word = op & 1;
	int movs = op < 0xAA;
	uint32_t total = (uint32_t)c->cx << word;
	int retry = 0;

	if ((uint32_t)c->di + total > 0x10000u ||
		(movs && (uint32_t)c->si + total > 0x10000u))
		return 0;					/* 64 KB offset wrap: element loop */
	while (c->cx)
	{
		uint32_t dl = seg_lin(&c->cache_es, c->di);
		uint32_t sl = movs ? seg_lin(src, c->si) : 0u;
		uint32_t k = (uint32_t)c->cx << word;
		uint32_t gen;
		uint8_t *dp, *sp = NULL;
		if (k > 256u - (dl & 0xFFu))
			k = 256u - (dl & 0xFFu);
		if (movs && k > 256u - (sl & 0xFFu))
			k = 256u - (sl & 0xFFu);
		k &= ~(uint32_t)word;		/* whole words */
		if (k == 0u)
			return 0;				/* word across a line edge */
		gen = ptlb_gen;
		dp = span_ptr(dl, k, 1);
		if (!dp)
			return 0;
		if (movs)
		{
			sp = span_ptr(sl, k, 0);
			if (!sp)
				return 0;
			if (ptlb_gen != gen)	/* loading src evicted dst's line */
			{
				if (++retry > 2)
					return 0;
				continue;
			}
			if (dp > sp && dp < sp + k)
				return 0;			/* pattern replication: element loop */
			memmove(dp, sp, k);
			c->si = (uint16_t)(c->si + k);
		}
		else if (!word || (uint8_t)c->ax == (uint8_t)(c->ax >> 8))
			memset(dp, (uint8_t)c->ax, k);
		else
		{
			uint32_t j;
			for (j = 0; j < k; j += 2u)
			{
				dp[j] = (uint8_t)c->ax;
				dp[j + 1u] = (uint8_t)(c->ax >> 8);
			}
		}
		retry = 0;
		c->di = (uint16_t)(c->di + k);
		c->cx = (uint16_t)(c->cx - (k >> word));
	}
	return 1;
}

/* Copy n bytes between guest linear addresses (INT 15h AH=87h) through the
 * same caches the CPU uses: memmove per line-sized chunk, byte loop where
 * no host pointer exists (video, ROM, unmapped). Forward copy semantics. */
void cpu_block_copy(uint32_t dst, uint32_t src, uint32_t n)
{
	while (n)
	{
		uint32_t k = n;
		uint32_t gen = ptlb_gen;
		uint8_t *dp, *sp;
		if (k > 256u - (dst & 0xFFu))
			k = 256u - (dst & 0xFFu);
		if (k > 256u - (src & 0xFFu))
			k = 256u - (src & 0xFFu);
		dp = span_ptr(dst, k, 1);
		sp = dp ? span_ptr(src, k, 0) : NULL;
		if (dp && sp && ptlb_gen == gen && !(dp > sp && dp < sp + k))
			memmove(dp, sp, k);
		else
		{
			uint32_t j;
			for (j = 0; j < k; j++)
				wr8(dst + j, rd8(src + j));
		}
		dst += k;
		src += k;
		n -= k;
	}
}

/* external API (BIOS HLE, disk, self-test) */
uint8_t  cpu_read8(uint32_t addr)              { return rd8(addr); }
uint16_t cpu_read16(uint32_t addr)             { return rd16(addr); }
void     cpu_write8(uint32_t addr, uint8_t v)  { wr8(addr, v); }
void     cpu_write16(uint32_t addr, uint16_t v){ wr16(addr, v); }

uint8_t cpu_in8(uint16_t port)
{
	return AT_In8(port);
}

void cpu_out8(uint16_t port, uint8_t v)
{
	AT_Out8(port, v);
}

/* ---- helpers ---- */

/* ax,cx,dx,bx,sp,bp,si,di are consecutive uint16_t in State286 in x86
 * encoding order: index instead of an 8-way switch. */
_Static_assert(offsetof(State286, cx) == offsetof(State286, ax) + 2 &&
	offsetof(State286, di) == offsetof(State286, ax) + 14,
	"State286 GPRs must be consecutive in x86 order");

static inline __attribute__((always_inline)) uint16_t *reg16_ptr(State286 *c, int i)
{
	return &(&c->ax)[i & 7];
}

static inline __attribute__((always_inline)) uint8_t get_reg8(State286 *c, int i)
{
	uint16_t *r = reg16_ptr(c, i & 3);
	if (i & 4)
		return (uint8_t)(*r >> 8);
	return (uint8_t)*r;
}

static inline __attribute__((always_inline)) void set_reg8(State286 *c, int i, uint8_t v)
{
	uint16_t *r = reg16_ptr(c, i & 3);
	if (i & 4)
		*r = (*r & 0x00FFu) | ((uint16_t)v << 8);
	else
		*r = (*r & 0xFF00u) | v;
}

static uint16_t get_seg(State286 *c, int i)
{
	switch (i & 3)
	{
		case 0: return c->es;
		case 1: return c->cs;
		case 2: return c->ss;
		default: return c->ds;
	}
}

static inline __attribute__((always_inline)) void set_seg(State286 *c, int i, uint16_t v)
{
	/* Real mode (DOS): fill cache locally — no call into i286_pm.c */
	if (!cpu_in_pm(c))
	{
		cpu_set_seg_real(c, i, v);
		return;
	}
	{
		int err = cpu_load_seg(c, i, v, 0);
		if (err)
			cpu_fault(c, err);
	}
}

/*
 * Code window: at the start of each instruction, up to 16 bytes of code at
 * CS:IP become one host pointer - straight into MCU RAM, or a copy of the
 * PSRAM cache line (a data access of the same instruction may evict that
 * line). Bytes are then fetched without address checks or slow calls. Like
 * the prefetch queue of a 286, a copy is a snapshot of the instruction.
 * Bytes outside the window (IP changed, near the end of a page/segment)
 * take the normal path.
 */
static const uint8_t *code_p;
static uint16_t code_ip0;
static uint16_t code_n;			/* 0 or 16 */
static uint8_t code_buf[16] __attribute__((aligned(4)));

static inline __attribute__((always_inline)) void code_window(State286 *c)
{
	uint32_t lin = seg_lin(&c->cache_cs, c->ip) & g_addr_mask;
	code_n = 0;
	if (c->ip > 0xFFF0u)
		return;
	code_ip0 = c->ip;
	if (lin + 16u <= g_mem_int)
	{
		code_p = g_mem + lin;
		code_n = 16;
	}
	else if ((lin & 0xFFu) <= 0xF0u && psram_ram(lin))
	{
		unsigned i = ptlb_slot(lin);
		memcpy(code_buf, ptlb_line[i] + (lin & 0xFFu), 16);
		code_p = code_buf;
		code_n = 16;
	}
}

static inline __attribute__((always_inline)) uint16_t fetch8(State286 *c)
{
	uint16_t d = (uint16_t)(c->ip - code_ip0);
	uint8_t v = (d < code_n) ? code_p[d] : rd8(seg_lin(&c->cache_cs, c->ip));
	c->ip++;
	return v;
}

static inline __attribute__((always_inline)) uint16_t fetch16(State286 *c)
{
	uint16_t d = (uint16_t)(c->ip - code_ip0);
	uint16_t v = (d + 1u < code_n) ? (uint16_t)(code_p[d] | (code_p[d + 1] << 8))
		: rd16(seg_lin(&c->cache_cs, c->ip));
	c->ip += 2;
	return v;
}

/* SF|ZF|PF for every byte value — one load instead of three branches and
 * a parity fold on every ALU instruction. */
#define SZP_P(v) ((((v) ^ ((v) >> 1) ^ ((v) >> 2) ^ ((v) >> 3) ^ ((v) >> 4) \
	^ ((v) >> 5) ^ ((v) >> 6) ^ ((v) >> 7)) & 1) ? 0 : F_PF)
#define SZP_E(v) ((uint8_t)(SZP_P(v) | ((v) & 0x80 ? F_SF : 0) | ((v) == 0 ? F_ZF : 0)))
#define SZP_4(v)  SZP_E(v), SZP_E((v) + 1), SZP_E((v) + 2), SZP_E((v) + 3)
#define SZP_16(v) SZP_4(v), SZP_4((v) + 4), SZP_4((v) + 8), SZP_4((v) + 12)
#define SZP_64(v) SZP_16(v), SZP_16((v) + 16), SZP_16((v) + 32), SZP_16((v) + 48)
static const uint8_t szp_tab[256] =
{
	SZP_64(0), SZP_64(64), SZP_64(128), SZP_64(192)
};

static inline __attribute__((always_inline)) void set_flags_szp8(State286 *c, uint8_t r)
{
	c->flags = (uint16_t)((c->flags & ~(F_SF | F_ZF | F_PF)) | szp_tab[r]);
}

static inline __attribute__((always_inline)) void set_flags_szp16(State286 *c, uint16_t r)
{
	/* PF from the low byte; SF/ZF from the whole word */
	uint16_t f = (uint16_t)((szp_tab[r & 0xFFu] & F_PF) | ((r >> 8) & F_SF));
	if (r == 0)
		f |= F_ZF;
	c->flags = (uint16_t)((c->flags & ~(F_SF | F_ZF | F_PF)) | f);
}

static SegCache *def_seg_cache(State286 *c, int base_reg)
{
	if (c->seg_override >= 0)
		return cpu_seg_cache(c, c->seg_override);
	/* BP-based EA defaults to SS */
	if (base_reg == 5 || base_reg == 4)
		return &c->cache_ss;
	return &c->cache_ds;
}

/* Cached EA so RMW does not re-fetch displacement. */
static uint32_t g_ea;
static int g_ea_is_reg;
static uint8_t g_modrm;
static int g_ea_ready;

static uint32_t calc_ea_raw(State286 *c, uint8_t modrm, int *cycles_add)
{
	int mod = (modrm >> 6) & 3;
	int rm = modrm & 7;
	int16_t disp = 0;
	SegCache *sc;
	uint16_t off = 0;
	int uses_bp = 0;

	if (mod == 3)
		return 0;

	if (mod == 1)
		disp = (int8_t)fetch8(c);
	else if (mod == 2 || (mod == 0 && rm == 6))
		disp = (int16_t)fetch16(c);

	switch (rm)
	{
		case 0: off = (uint16_t)(c->bx + c->si); break;
		case 1: off = (uint16_t)(c->bx + c->di); break;
		case 2: off = (uint16_t)(c->bp + c->si); uses_bp = 1; break;
		case 3: off = (uint16_t)(c->bp + c->di); uses_bp = 1; break;
		case 4: off = c->si; break;
		case 5: off = c->di; break;
		case 6:
			if (mod == 0)
				off = (uint16_t)disp;
			else
			{
				off = c->bp;
				uses_bp = 1;
			}
			break;
		case 7: off = c->bx; break;
	}
	if (!(mod == 0 && rm == 6))
		off = (uint16_t)(off + disp);

	sc = def_seg_cache(c, uses_bp ? 5 : 0);
	if (cycles_add)
		*cycles_add += (mod == 0 && rm == 6) ? 6 : 8;
	return seg_lin(sc, off);
}

static void prepare_rm(State286 *c, uint8_t modrm, int *cy)
{
	g_modrm = modrm;
	g_ea_is_reg = (((modrm >> 6) & 3) == 3);
	if (!g_ea_is_reg)
		g_ea = calc_ea_raw(c, modrm, cy);
	g_ea_ready = 1;
}

/* Register operands (mod = 3) are handled inline, without a call; memory
 * operands go to the out-of-line helpers (EA, segment, memory access). */
static uint8_t __attribute__((noinline)) read_rm8_mem(State286 *c, uint8_t modrm, int *cy)
{
	prepare_rm(c, modrm, cy);
	if (g_ea_is_reg)
		return get_reg8(c, modrm & 7);
	return rd8(g_ea);
}

static void __attribute__((noinline)) write_rm8_mem(State286 *c, uint8_t modrm, uint8_t v, int *cy)
{
	if (!g_ea_ready)
		prepare_rm(c, modrm, cy);
	if (g_ea_is_reg)
		set_reg8(c, modrm & 7, v);
	else
		wr8(g_ea, v);
	g_ea_ready = 0;
}

static uint16_t __attribute__((noinline)) read_rm16_mem(State286 *c, uint8_t modrm, int *cy)
{
	prepare_rm(c, modrm, cy);
	if (g_ea_is_reg)
		return *reg16_ptr(c, modrm & 7);
	return rd16(g_ea);
}

static void __attribute__((noinline)) write_rm16_mem(State286 *c, uint8_t modrm, uint16_t v, int *cy)
{
	if (!g_ea_ready)
		prepare_rm(c, modrm, cy);
	if (g_ea_is_reg)
		*reg16_ptr(c, modrm & 7) = v;
	else
		wr16(g_ea, v);
	g_ea_ready = 0;
}

static inline __attribute__((always_inline)) uint8_t read_rm8(State286 *c, uint8_t modrm, int *cy)
{
	if (modrm >= 0xC0u)
	{
		g_modrm = modrm;
		g_ea_is_reg = 1;
		g_ea_ready = 1;
		return get_reg8(c, modrm & 7);
	}
	return read_rm8_mem(c, modrm, cy);
}

static inline __attribute__((always_inline)) void write_rm8(State286 *c, uint8_t modrm, uint8_t v, int *cy)
{
	if (modrm >= 0xC0u)
	{
		set_reg8(c, modrm & 7, v);
		g_ea_ready = 0;
		return;
	}
	write_rm8_mem(c, modrm, v, cy);
}

static inline __attribute__((always_inline)) uint16_t read_rm16(State286 *c, uint8_t modrm, int *cy)
{
	if (modrm >= 0xC0u)
	{
		g_modrm = modrm;
		g_ea_is_reg = 1;
		g_ea_ready = 1;
		return *reg16_ptr(c, modrm & 7);
	}
	return read_rm16_mem(c, modrm, cy);
}

static inline __attribute__((always_inline)) void write_rm16(State286 *c, uint8_t modrm, uint16_t v, int *cy)
{
	if (modrm >= 0xC0u)
	{
		*reg16_ptr(c, modrm & 7) = v;
		g_ea_ready = 0;
		return;
	}
	write_rm16_mem(c, modrm, v, cy);
}

static uint32_t calc_ea(State286 *c, uint8_t modrm, int *cycles_add)
{
	prepare_rm(c, modrm, cycles_add);
	return g_ea;
}

static void push16(State286 *c, uint16_t v)
{
	c->sp -= 2;
	wr16(seg_lin(&c->cache_ss, c->sp), v);
}

static uint16_t pop16(State286 *c)
{
	uint16_t v = rd16(seg_lin(&c->cache_ss, c->sp));
	c->sp += 2;
	return v;
}

/* ALU flags without branches: all six arithmetic flags computed and
 * stored at once (CF from the carry/borrow bit of the wide result, AF from
 * bit 4 of d^s^res, OF from the sign bits, SZP from the table). */
#define ARITH_FLAGS  (F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF)

static inline __attribute__((always_inline)) uint16_t szp16(uint16_t r)
{
	return (uint16_t)((szp_tab[r & 0xFFu] & F_PF) | ((r >> 8) & F_SF) | (r ? 0u : F_ZF));
}

static inline __attribute__((always_inline)) uint8_t op_add8(State286 *c, uint8_t d, uint8_t s, int adc)
{
	unsigned res = (unsigned)d + s + (adc ? (c->flags & F_CF) : 0u);
	unsigned f = ((res >> 8) & 1u) | ((d ^ s ^ res) & 0x10u) |
		(((~(d ^ s) & (d ^ res)) & 0x80u) << 4) | szp_tab[res & 0xFFu];
	c->flags = (uint16_t)((c->flags & ~ARITH_FLAGS) | f);
	return (uint8_t)res;
}

static inline __attribute__((always_inline)) uint16_t op_add16(State286 *c, uint16_t d, uint16_t s, int adc)
{
	unsigned res = (unsigned)d + s + (adc ? (c->flags & F_CF) : 0u);
	unsigned f = ((res >> 16) & 1u) | ((d ^ s ^ res) & 0x10u) |
		(((~(d ^ s) & (d ^ res)) & 0x8000u) >> 4) | szp16((uint16_t)res);
	c->flags = (uint16_t)((c->flags & ~ARITH_FLAGS) | f);
	return (uint16_t)res;
}

static inline __attribute__((always_inline)) uint8_t op_sub8(State286 *c, uint8_t d, uint8_t s, int sbb)
{
	unsigned res = (unsigned)d - s - (sbb ? (c->flags & F_CF) : 0u);
	unsigned f = ((res >> 8) & 1u) | ((d ^ s ^ res) & 0x10u) |
		((((d ^ s) & (d ^ res)) & 0x80u) << 4) | szp_tab[res & 0xFFu];
	c->flags = (uint16_t)((c->flags & ~ARITH_FLAGS) | f);
	return (uint8_t)res;
}

static inline __attribute__((always_inline)) uint16_t op_sub16(State286 *c, uint16_t d, uint16_t s, int sbb)
{
	unsigned res = (unsigned)d - s - (sbb ? (c->flags & F_CF) : 0u);
	unsigned f = ((res >> 16) & 1u) | ((d ^ s ^ res) & 0x10u) |
		((((d ^ s) & (d ^ res)) & 0x8000u) >> 4) | szp16((uint16_t)res);
	c->flags = (uint16_t)((c->flags & ~ARITH_FLAGS) | f);
	return (uint16_t)res;
}

static inline __attribute__((always_inline)) uint8_t op_logic8(State286 *c, uint8_t r)
{
	c->flags = (uint16_t)((c->flags & ~ARITH_FLAGS) | szp_tab[r]);
	return r;
}

static inline __attribute__((always_inline)) uint16_t op_logic16(State286 *c, uint16_t r)
{
	c->flags = (uint16_t)((c->flags & ~ARITH_FLAGS) | szp16(r));
	return r;
}

/* ---- protected-mode faults: restart the faulting instruction ----
 * IP and SP at the start of the instruction being executed. A fault
 * (#GP/#NP/#SS/#TS, #DE, BOUND) goes back to them before the exception is
 * delivered, so the handler's IRET re-executes the instruction (Windows
 * loads discarded segments in its #NP handler and returns to the CALL).
 * The rest of the instruction is abandoned with longjmp to the run loop. */
static uint16_t insn_ip, insn_sp;
static jmp_buf *fault_jb;

static void deliver_fault(State286 *c, int exc)
{
	c->ip = insn_ip;
	c->sp = insn_sp;
	(void)cpu_exception(c, exc, pm_err);
}

/* exception exc (error code in pm_err); does not return inside Run_286 */
static void __attribute__((noinline)) cpu_fault(State286 *c, int exc)
{
	deliver_fault(c, exc);
	if (fault_jb)
		longjmp(*fault_jb, 1);
}

/* #DE / BOUND: fault in protected mode, the old INT path in real mode */
static void gen_exception(State286 *c, int exc)
{
	if (cpu_in_pm(c))
	{
		pm_err = 0;
		cpu_fault(c, exc);
	}
	GenInterrupt286(exc);
}

/* Hardware IRQ (between instructions): in protected mode the gate DPL is
 * not checked and a failing delivery raises its fault here. */
void GenHwInterrupt286(int int_num)
{
	State286 *c = cpu286;
	if (cpu_in_pm(c))
	{
		int err;
		insn_ip = c->ip;
		insn_sp = c->sp;
		err = cpu_pm_interrupt_err(c, int_num, 0, 0, 0);
		if (err)
			deliver_fault(c, err);		/* no longjmp: called from AT_Tick */
		return;
	}
	GenInterrupt286(int_num);
}

void GenInterrupt286(int int_num)
{
	State286 *c = cpu286;
	uint32_t iv;
	uint16_t ncs;
	uint16_t nip;

	if (cpu_in_pm(c))
	{
		int err = cpu_pm_interrupt(c, int_num, 1);
		if (err)
			cpu_fault(c, err);
		return;
	}

	push16(c, FLAGS_NORM_RM(c->flags));
	c->flags &= ~(F_IF | F_TF);
	push16(c, c->cs);
	push16(c, c->ip);
	iv = (uint32_t)int_num * 4u;
	nip = rd16(iv);
	ncs = rd16(iv + 2);
	cpu_set_seg_real(c, 1, ncs);
	c->ip = nip;
	c->hlt = 0;

	/* DOS EXEC right after POST: clear the kept POST screen (bios_hle.c) */
	if (int_num == 0x21 && at_post_boot && c->ax == 0x4B00)
		AT_BiosOnExec(seg_lin(&c->cache_ds, c->dx));

	/* INT24 = DOS critical error (disk/device): always worth reporting */
	if (ncs < 0xF000 && int_num == 0x24)
		printf("INT24 AX=%04X DI=%04X\r\n", (unsigned)c->ax, (unsigned)c->di);

#if AT_TRACE
	if (ncs < 0xF000 && int_num == 0x21)
	{
		uint8_t ah = (uint8_t)(c->ax >> 8);
		uint16_t i;
		uint8_t ch;

		printf("INT21 AH=%02X AX=%04X DS:DX=%04X:%04X",
			(unsigned)ah, (unsigned)c->ax,
			(unsigned)c->ds, (unsigned)c->dx);
		if (ah == 0x3D || ah == 0x3C || ah == 0x4B)
		{
			printf(" \"");
			for (i = 0; i < 22u; i++)
			{
				ch = rd8(seg_lin(&c->cache_ds, (uint16_t)(c->dx + i)));
				if (ch == 0)
					break;
				printf("%c", (ch >= 32 && ch < 127) ? (char)ch : '.');
			}
			printf("\"");
		}
		printf("\r\n");
	}
#endif

	/* BIOS HLE: vector in F000:xxxx → handle in C and IRET.
	 * HLE updates CF/ZF in c->flags; merge into stacked FLAGS so
	 * `jc`/`jnz` after INT 13/16 see the real result (not pre-INT flags).
	 * INT 19h is bootstrap: BootFloppy sets CS:IP — must NOT IRET or
	 * we return to soft-ROM jmp $ and never run the boot sector. */
	/* INT 08 is not short-circuited: the CPU enters F000:0108, where the
	 * fetch intercept runs the HLE tick and continues into real ROM code
	 * (INT 1Ch, EOI, IRET) — see Emulate_286 / BIOS_INT08_IP. */
	if (ncs == 0xF000 && int_num != 0x08)	/* not FFFF: HMA code */
	{
		uint16_t fl;
		uint8_t act;
		extern void AT_BiosHLE(int int_num);
		AT_BiosHLE(int_num);
		act = AT_BiosHLEAction();
		if (act == HLE_JUMP)
			return;			/* handler set CS:IP itself (warm boot) */
		if (act == HLE_RETRY)
		{
			/* keep the frame; run the BIOS stub again with IF=1 */
			cpu_set_seg_real(c, 1, 0xF000);
			c->ip = BIOS_STUB_IP(int_num);
			c->flags |= F_IF;
			AT_ATTENTION();
			return;
		}
		if (int_num == 0x19)
		{
			(void)pop16(c);
			(void)pop16(c);
			(void)pop16(c);
			return;
		}
		c->ip = pop16(c);
		cpu_set_seg_real(c, 1, pop16(c));
		fl = pop16(c);
		fl = (uint16_t)((fl & ~(F_CF | F_ZF)) | (c->flags & (F_CF | F_ZF)));
		c->flags = FLAGS_NORM_RM(fl);
		AT_ATTENTION();
	}
}

/* Static conventional + CGA — heap is too small/fragmented for 256 KB malloc. */
static uint8_t s_conv_ram[AT_INTERNAL_RAM];
static uint8_t s_cga_ram[CGA_MEM_SIZE] __attribute__((aligned(4)));

State286 *Init286(uint32_t ram_size)
{
	return Init286_Hybrid(ram_size, ram_size);
}

/* Static, not calloc: the heap is kept tiny (4 KB) to leave SRAM for EGA. */
static State286 s_cpu_state;

State286 *Init286_Hybrid(uint32_t internal_bytes, uint32_t total_bytes)
{
	State286 *c = &s_cpu_state;
	memset(c, 0, sizeof(*c));
	if (internal_bytes < 64u * 1024u)
		internal_bytes = 64u * 1024u;
	if (internal_bytes > AT_INTERNAL_RAM)
		internal_bytes = AT_INTERNAL_RAM;
	if (total_bytes < internal_bytes)
		total_bytes = internal_bytes;

	c->memory = s_conv_ram;
	c->cga = s_cga_ram;
	memset(c->memory, 0, internal_bytes);
	memset(c->cga, 0, CGA_MEM_SIZE);
	c->mem_internal = internal_bytes;
	g_mem = c->memory;
	g_mem_int = internal_bytes;
	g_conv_end = internal_bytes;	/* PSRAM off until Reset286 */
	g_xms_len = 0;
	c->mem_size = total_bytes;
	c->use_psram = 0;
	c->seg_override = -1;
	APS6404L_EvictHook();
	cpu286 = c;
	return c;
}

void Reset286(State286 *c)
{
	c->ax = c->cx = c->dx = c->bx = 0;
	c->sp = 0;
	c->bp = c->si = c->di = 0;
	c->es = c->ss = c->ds = 0;
	c->cs = 0xFFFF;
	c->ip = 0x0000;
	c->flags = FLAGS_FIXED;	/* real reset: IF=0; AT_ColdBoot sets IF */
	c->int_shadow = 0;
	c->hlt = 0;
	c->seg_override = -1;
	c->rep_mode = 0;
	c->cycles = 0;
	cpu_set_a20(0);	/* AT boots with A20 off; soft BIOS / port 92h opens it */
	/* use_psram is decided by AT_Init before AT_Reset → here */
	g_conv_end = c->use_psram ? c->mem_size : c->mem_internal;
	g_xms_len = c->use_psram ? APS6404L_XMS_BYTES : 0u;
	APS6404L_EvictHook();	/* empty PSRAM TLB */
	cpu_init_real_caches(c);
}

/* ---- main decode ---- */

static uint16_t unk_n;	/* unknown-opcode log limiter */

static inline __attribute__((always_inline)) int emulate_one(void)
{
	State286 *c = cpu286;
	uint8_t op;
	uint8_t modrm;
	int cycles = 4;
	int cy = 0;
	int w, d;
	uint16_t tmp16;
	uint8_t tmp8;
	int prefix_budget = 8;

	c->int_shadow = 0;
	if (c->hlt)
		return 2;
	insn_ip = c->ip;
	insn_sp = c->sp;

	/*
	 * MS-DOS 3.x hooks INT13 and does PUSHF / CALL FAR [old_IVT].
	 * Old vector is F000:(100+N). A bare IRET there returns "success"
	 * without transferring sectors → IO.SYS desync / UNK opcodes.
	 * Intercept fetch at HLE stubs and run the same HLE + IRET path.
	 */
	/* == F000, not >= : with DOS=HIGH real code runs at FFFF:xxxx (HMA),
	 * where the same offsets are ordinary DOS code */
	if (c->cs == 0xF000 && !cpu_in_pm(c))	/* in PM CS is a selector */
	{
		int int_num = -1;
		/* markers in the mouse event-handler call routine */
		if (c->ip == MOUSE_ROM_FILL_IP || c->ip == MOUSE_ROM_DONE_IP)
		{
			Mouse_RomHook(c->ip);
			c->ip++;
			return 4;
		}
		/* software jump to FFFF:0000 (WIN.COM after Windows Setup
		 * "Reboot", reboot utilities): the IBM BIOS runs POST from
		 * there, so vectors hooked by HIMEM, EMS.SYS, DOS are reset.
		 * Same path as 8042 FEh: CMOS 0Fh, then warm boot. */
		if (c->ip == BIOS_RESETVEC_IP)
		{
			AT_Shutdown();
			c->hlt = 1;
			return 4;
		}
		switch (c->ip)
		{
			case BIOS_STUB_IP(0x08): int_num = 0x08; break;
			case BIOS_STUB_IP(0x09): int_num = 0x09; break;	/* chained from INT 9 hooks */
			case BIOS_STUB_IP(0x10): int_num = 0x10; break;
			case BIOS_STUB_IP(0x11): int_num = 0x11; break;
			case BIOS_STUB_IP(0x12): int_num = 0x12; break;
			case BIOS_STUB_IP(0x13): int_num = 0x13; break;
			case BIOS_STUB_IP(0x14): int_num = 0x14; break;
			case BIOS_STUB_IP(0x15): int_num = 0x15; break;
			case BIOS_STUB_IP(0x16): int_num = 0x16; break;
			case BIOS_STUB_IP(0x17): int_num = 0x17; break;
			case BIOS_STUB_IP(0x19): int_num = 0x19; break;
			case BIOS_STUB_IP(0x1A): int_num = 0x1A; break;
			case BIOS_STUB_IP(0x1C): int_num = 0x1C; break;
			case BIOS_STUB_IP(0x33): int_num = 0x33; break;	/* mouse */
			case BIOS_STUB_IP(0x67): int_num = 0x67; break;	/* EMS: EMS.SYS jumps here */
			default: break;
		}
		if (int_num >= 0)
		{
			uint16_t fl;
			extern void AT_BiosHLE(int int_num);

			if (int_num == 0x19)
			{
				AT_BiosHLE(0x19);
				return 51;
			}
			if (int_num == 0x08)
			{
				/* tick in C, then real code: INT 1Ch, EOI, IRET */
				AT_BiosHLE(0x08);
				c->ip = BIOS_INT08_IP;
				return 30;
			}
			AT_BiosHLE(int_num);
			switch (AT_BiosHLEAction())
			{
				case HLE_JUMP:
					return 51;		/* warm boot: CS:IP already set */
				case HLE_RETRY:
					/* INT 16h waiting for a key: stay on this stub with
					 * interrupts enabled; IRQ1 -> INT 9 fills the buffer */
					c->flags |= F_IF;
					AT_ATTENTION();
					return 20;
				default:
					break;
			}
			c->ip = pop16(c);
			cpu_set_seg_real(c, 1, pop16(c));
			fl = pop16(c);
			fl = (uint16_t)((fl & ~(F_CF | F_ZF)) |
				(c->flags & (F_CF | F_ZF)));
			c->flags = FLAGS_NORM_RM(fl);
			AT_ATTENTION();
			return 51;
		}
	}

	c->seg_override = -1;
	c->rep_mode = 0;
	g_ea_ready = 0;
	code_window(c);

prefix_again:
	op = (uint8_t)fetch8(c);
	/* Prefixes are cases of the main switch: one jump-table dispatch per
	 * opcode instead of a compare chain in front of every instruction. */
	switch (op)
	{
		case 0x26: c->seg_override = 0; if (--prefix_budget) goto prefix_again; break;
		case 0x2E: c->seg_override = 1; if (--prefix_budget) goto prefix_again; break;
		case 0x36: c->seg_override = 2; if (--prefix_budget) goto prefix_again; break;
		case 0x3E: c->seg_override = 3; if (--prefix_budget) goto prefix_again; break;
		case 0xF0: /* LOCK — ignore, keep next opcode */ if (--prefix_budget) goto prefix_again; break;
		case 0xF2: c->rep_mode = 2; if (--prefix_budget) goto prefix_again; break;
		case 0xF3: c->rep_mode = 1; if (--prefix_budget) goto prefix_again; break;

		/* ALU r/m, r  and  r, r/m  (00..3D family, partial) */
		case 0x00: case 0x01: case 0x02: case 0x03:
		case 0x08: case 0x09: case 0x0A: case 0x0B:
		case 0x10: case 0x11: case 0x12: case 0x13:
		case 0x18: case 0x19: case 0x1A: case 0x1B:
		case 0x20: case 0x21: case 0x22: case 0x23:
		case 0x28: case 0x29: case 0x2A: case 0x2B:
		case 0x30: case 0x31: case 0x32: case 0x33:
		case 0x38: case 0x39: case 0x3A: case 0x3B:
		{
			w = op & 1;
			d = (op >> 1) & 1;
			modrm = (uint8_t)fetch8(c);
			{
				int reg = (modrm >> 3) & 7;
				int alu = (op >> 3) & 7;
				if (!w)
				{
					uint8_t rm = read_rm8(c, modrm, &cy);
					uint8_t rg = get_reg8(c, reg);
					uint8_t src = d ? rm : rg;
					uint8_t dst = d ? rg : rm;
					uint8_t res = dst;
					switch (alu)
					{
						case 0: res = op_add8(c, dst, src, 0); break;
						case 1: res = op_logic8(c, dst | src); break;
						case 2: res = op_add8(c, dst, src, 1); break;
						case 3: res = op_sub8(c, dst, src, 1); break;
						case 4: res = op_logic8(c, dst & src); break;
						case 5: res = op_sub8(c, dst, src, 0); break;
						case 6: res = op_logic8(c, dst ^ src); break;
						case 7: (void)op_sub8(c, dst, src, 0); break;
					}
					if (alu != 7)
					{
						if (d)
							set_reg8(c, reg, res);
						else
							write_rm8(c, modrm, res, &cy);
					}
				}
				else
				{
					uint16_t rm = read_rm16(c, modrm, &cy);
					uint16_t rg = *reg16_ptr(c, reg);
					uint16_t src = d ? rm : rg;
					uint16_t dst = d ? rg : rm;
					uint16_t res = dst;
					switch (alu)
					{
						case 0: res = op_add16(c, dst, src, 0); break;
						case 1: res = op_logic16(c, dst | src); break;
						case 2: res = op_add16(c, dst, src, 1); break;
						case 3: res = op_sub16(c, dst, src, 1); break;
						case 4: res = op_logic16(c, dst & src); break;
						case 5: res = op_sub16(c, dst, src, 0); break;
						case 6: res = op_logic16(c, dst ^ src); break;
						case 7: (void)op_sub16(c, dst, src, 0); break;
					}
					if (alu != 7)
					{
						if (d)
							*reg16_ptr(c, reg) = res;
						else
							write_rm16(c, modrm, res, &cy);
					}
				}
			}
			cycles = 3 + cy;
			break;
		}

		case 0x04: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_add8(c, (uint8_t)c->ax, tmp8, 0); cycles = 4; break;
		case 0x05: tmp16 = fetch16(c); c->ax = op_add16(c, c->ax, tmp16, 0); cycles = 4; break;
		case 0x0C: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_logic8(c, (uint8_t)c->ax | tmp8); cycles = 4; break;
		case 0x0D: tmp16 = fetch16(c); c->ax = op_logic16(c, c->ax | tmp16); cycles = 4; break;
		case 0x14: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_add8(c, (uint8_t)c->ax, tmp8, 1); cycles = 4; break;
		case 0x15: tmp16 = fetch16(c); c->ax = op_add16(c, c->ax, tmp16, 1); cycles = 4; break;
		case 0x1C: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_sub8(c, (uint8_t)c->ax, tmp8, 1); cycles = 4; break;
		case 0x1D: tmp16 = fetch16(c); c->ax = op_sub16(c, c->ax, tmp16, 1); cycles = 4; break;
		case 0x24: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_logic8(c, (uint8_t)c->ax & tmp8); cycles = 4; break;
		case 0x25: tmp16 = fetch16(c); c->ax = op_logic16(c, c->ax & tmp16); cycles = 4; break;
		case 0x2C: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_sub8(c, (uint8_t)c->ax, tmp8, 0); cycles = 4; break;
		case 0x2D: tmp16 = fetch16(c); c->ax = op_sub16(c, c->ax, tmp16, 0); cycles = 4; break;
		case 0x34: tmp8 = (uint8_t)fetch8(c); c->ax = (c->ax & 0xFF00) | op_logic8(c, (uint8_t)c->ax ^ tmp8); cycles = 4; break;
		case 0x35: tmp16 = fetch16(c); c->ax = op_logic16(c, c->ax ^ tmp16); cycles = 4; break;
		case 0x3C: tmp8 = (uint8_t)fetch8(c); (void)op_sub8(c, (uint8_t)c->ax, tmp8, 0); cycles = 4; break;
		case 0x3D: tmp16 = fetch16(c); (void)op_sub16(c, c->ax, tmp16, 0); cycles = 4; break;

		case 0x27: /* DAA */
		{
			uint8_t al = (uint8_t)c->ax;
			uint8_t old_al = al;
			uint16_t old_cf = c->flags & F_CF;
			c->flags &= ~F_CF;
			if ((al & 0x0F) > 9 || (c->flags & F_AF))
			{
				al = (uint8_t)(al + 6);
				c->flags |= F_AF;
			}
			else
				c->flags &= ~F_AF;
			if (old_al > 0x99 || old_cf)
			{
				al = (uint8_t)(al + 0x60);
				c->flags |= F_CF;
			}
			c->ax = (c->ax & 0xFF00) | al;
			set_flags_szp8(c, al);
			cycles = 4;
			break;
		}
		case 0x2F: /* DAS */
		{
			uint8_t al = (uint8_t)c->ax;
			uint8_t old_al = al;
			uint16_t old_cf = c->flags & F_CF;
			c->flags &= ~F_CF;
			if ((al & 0x0F) > 9 || (c->flags & F_AF))
			{
				al = (uint8_t)(al - 6);
				c->flags |= F_AF;
			}
			else
				c->flags &= ~F_AF;
			if (old_al > 0x99 || old_cf)
			{
				al = (uint8_t)(al - 0x60);
				c->flags |= F_CF;
			}
			c->ax = (c->ax & 0xFF00) | al;
			set_flags_szp8(c, al);
			cycles = 4;
			break;
		}
		case 0x37: /* AAA */
		{
			uint8_t al = (uint8_t)c->ax;
			if ((al & 0x0F) > 9 || (c->flags & F_AF))
			{
				al = (uint8_t)((al + 6) & 0x0F);
				c->ax = (uint16_t)(((c->ax + 0x100) & 0xFF00) | al);
				c->flags |= (F_AF | F_CF);
			}
			else
			{
				c->ax = (c->ax & 0xFF00) | (al & 0x0F);
				c->flags &= ~(F_AF | F_CF);
			}
			cycles = 4;
			break;
		}
		case 0x3F: /* AAS */
		{
			uint8_t al = (uint8_t)c->ax;
			if ((al & 0x0F) > 9 || (c->flags & F_AF))
			{
				al = (uint8_t)((al - 6) & 0x0F);
				c->ax = (uint16_t)(((c->ax - 0x100) & 0xFF00) | al);
				c->flags |= (F_AF | F_CF);
			}
			else
			{
				c->ax = (c->ax & 0xFF00) | (al & 0x0F);
				c->flags &= ~(F_AF | F_CF);
			}
			cycles = 4;
			break;
		}

		case 0x06: push16(c, c->es); cycles = 10; break;
		case 0x07: set_seg(c, 0, pop16(c)); cycles = 8; break;
		case 0x0E: push16(c, c->cs); cycles = 10; break;
		case 0x16: push16(c, c->ss); cycles = 10; break;
		case 0x17: set_seg(c, 2, pop16(c)); c->int_shadow = 1; cycles = 8; break;
		case 0x1E: push16(c, c->ds); cycles = 10; break;
		case 0x1F: set_seg(c, 3, pop16(c)); cycles = 8; break;

		case 0x40: case 0x41: case 0x42: case 0x43:
		case 0x44: case 0x45: case 0x46: case 0x47:
		{
			uint16_t cf = c->flags & F_CF;
			*reg16_ptr(c, op & 7) = op_add16(c, *reg16_ptr(c, op & 7), 1, 0);
			c->flags = (c->flags & ~F_CF) | cf;
			cycles = 2;
			break;
		}
		case 0x48: case 0x49: case 0x4A: case 0x4B:
		case 0x4C: case 0x4D: case 0x4E: case 0x4F:
		{
			uint16_t cf = c->flags & F_CF;
			*reg16_ptr(c, op & 7) = op_sub16(c, *reg16_ptr(c, op & 7), 1, 0);
			c->flags = (c->flags & ~F_CF) | cf;
			cycles = 2;
			break;
		}

		case 0x54:
			/* 286 PUSH SP stores the original SP (8086 stored SP-2). */
			tmp16 = c->sp;
			c->sp = (uint16_t)(c->sp - 2);
			wr16(seg_lin(&c->cache_ss, c->sp), tmp16);
			cycles = 11;
			break;
		case 0x50: case 0x51: case 0x52: case 0x53:
		case 0x55: case 0x56: case 0x57:
			push16(c, *reg16_ptr(c, op & 7)); cycles = 11; break;
		case 0x58: case 0x59: case 0x5A: case 0x5B:
		case 0x5C: case 0x5D: case 0x5E: case 0x5F:
			*reg16_ptr(c, op & 7) = pop16(c); cycles = 8; break;

		/* 186+ helpers — harmless on 8088 paths; avoids desync if seen */
		case 0x60: /* PUSHA */
			tmp16 = c->sp;
			push16(c, c->ax); push16(c, c->cx); push16(c, c->dx); push16(c, c->bx);
			push16(c, tmp16); push16(c, c->bp); push16(c, c->si); push16(c, c->di);
			cycles = 19; break;
		case 0x61: /* POPA */
			c->di = pop16(c); c->si = pop16(c); c->bp = pop16(c);
			(void)pop16(c); /* skip SP */
			c->bx = pop16(c); c->dx = pop16(c); c->cx = pop16(c); c->ax = pop16(c);
			cycles = 19; break;
		case 0x62: /* BOUND r16, m16&16 */
			modrm = (uint8_t)fetch8(c);
			{
				uint32_t ea = calc_ea(c, modrm, &cy);
				int16_t low = (int16_t)rd16(ea);
				int16_t high = (int16_t)rd16(ea + 2);
				int16_t idx = (int16_t)*reg16_ptr(c, (modrm >> 3) & 7);
				if (idx < low || idx > high)
					gen_exception(c, 5);
			}
			cycles = 13 + cy;
			break;
		case 0x63: /* ARPL r/m16, r16 */
			modrm = (uint8_t)fetch8(c);
			{
				uint16_t dest = read_rm16(c, modrm, &cy);
				uint16_t src = *reg16_ptr(c, (modrm >> 3) & 7);
				if ((dest & 3) < (src & 3))
				{
					dest = (uint16_t)((dest & ~3u) | (src & 3u));
					write_rm16(c, modrm, dest, &cy);
					c->flags |= F_ZF;
				}
				else
				{
					g_ea_ready = 0;
					c->flags &= ~F_ZF;
				}
			}
			cycles = 10 + cy;
			break;
		case 0x68: /* PUSH imm16 */
			push16(c, fetch16(c)); cycles = 3; break;
		case 0x69: /* IMUL r16, r/m16, imm16 */
			modrm = (uint8_t)fetch8(c);
			{
				int16_t a = (int16_t)read_rm16(c, modrm, &cy);
				int16_t imm = (int16_t)fetch16(c);
				int32_t r = (int32_t)a * (int32_t)imm;
				*reg16_ptr(c, (modrm >> 3) & 7) = (uint16_t)r;
				c->flags &= ~(F_CF | F_OF);
				if ((int16_t)r != r)
					c->flags |= (F_CF | F_OF);
			}
			cycles = 21 + cy;
			break;
		case 0x6A: /* PUSH imm8 (sign-extended) */
			push16(c, (uint16_t)(int16_t)(int8_t)fetch8(c)); cycles = 3; break;
		case 0x6B: /* IMUL r16, r/m16, imm8 */
			modrm = (uint8_t)fetch8(c);
			{
				int16_t a = (int16_t)read_rm16(c, modrm, &cy);
				int16_t imm = (int16_t)(int8_t)fetch8(c);
				int32_t r = (int32_t)a * (int32_t)imm;
				*reg16_ptr(c, (modrm >> 3) & 7) = (uint16_t)r;
				c->flags &= ~(F_CF | F_OF);
				if ((int16_t)r != r)
					c->flags |= (F_CF | F_OF);
			}
			cycles = 21 + cy;
			break;
		case 0x6C: /* INSB */
		case 0x6D: /* INSW */
		case 0x6E: /* OUTSB */
		case 0x6F: /* OUTSW */
		{
			int step = (c->flags & F_DF) ? -1 : 1;
			if (op == 0x6C)
			{
				wr8(seg_lin(&c->cache_es, c->di), cpu_in8(c->dx));
				c->di = (uint16_t)(c->di + step);
			}
			else if (op == 0x6D)
			{
				wr16(seg_lin(&c->cache_es, c->di),
					(uint16_t)(cpu_in8(c->dx) | ((uint16_t)cpu_in8((uint16_t)(c->dx + 1)) << 8)));
				c->di = (uint16_t)(c->di + 2 * step);
			}
			else if (op == 0x6E)
			{
				cpu_out8(c->dx, rd8(seg_lin(def_seg_cache(c, 0), c->si)));
				c->si = (uint16_t)(c->si + step);
			}
			else
			{
				tmp16 = rd16(seg_lin(def_seg_cache(c, 0), c->si));
				cpu_out8(c->dx, (uint8_t)tmp16);
				cpu_out8((uint16_t)(c->dx + 1), (uint8_t)(tmp16 >> 8));
				c->si = (uint16_t)(c->si + 2 * step);
			}
			cycles = 8;
			break;
		}

		case 0x70: case 0x71: case 0x72: case 0x73:
		case 0x74: case 0x75: case 0x76: case 0x77:
		case 0x78: case 0x79: case 0x7A: case 0x7B:
		case 0x7C: case 0x7D: case 0x7E: case 0x7F:
		{
			/* condition = bit of a table: index from CF ZF SF OF PF, one
			 * word per Jcc (made by a script, same as the old switch) */
			static const uint32_t jcc_tab[16] = { 0xFF00FF00u, 0x00FF00FFu, 0xAAAAAAAAu, 0x55555555u, 0xCCCCCCCCu, 0x33333333u, 0xEEEEEEEEu, 0x11111111u, 0xF0F0F0F0u, 0x0F0F0F0Fu, 0xFFFF0000u, 0x0000FFFFu, 0x0FF00FF0u, 0xF00FF00Fu, 0xCFFCCFFCu, 0x30033003u };
			int8_t rel = (int8_t)fetch8(c);
			unsigned f = c->flags;
			unsigned idx = (f & F_CF) | ((f >> 5) & 6u) | ((f >> 8) & 8u) | ((f << 2) & 16u);
			if ((jcc_tab[op & 0x0F] >> idx) & 1u)
			{
				c->ip = (uint16_t)(c->ip + rel);
				cycles = 16;
			}
			else
				cycles = 4;
			break;
		}

		case 0x80: case 0x81: case 0x82: case 0x83:
		{
			/* Encoding: modrm, displacement, THEN immediate — EA before imm. */
			w = op & 1;
			modrm = (uint8_t)fetch8(c);
			prepare_rm(c, modrm, &cy);
			{
				int alu = (modrm >> 3) & 7;
				if (!w)
				{
					uint8_t imm = (uint8_t)fetch8(c);
					uint8_t dst = g_ea_is_reg ? get_reg8(c, modrm & 7) : rd8(g_ea);
					uint8_t res = dst;
					switch (alu)
					{
						case 0: res = op_add8(c, dst, imm, 0); break;
						case 1: res = op_logic8(c, dst | imm); break;
						case 2: res = op_add8(c, dst, imm, 1); break;
						case 3: res = op_sub8(c, dst, imm, 1); break;
						case 4: res = op_logic8(c, dst & imm); break;
						case 5: res = op_sub8(c, dst, imm, 0); break;
						case 6: res = op_logic8(c, dst ^ imm); break;
						case 7: (void)op_sub8(c, dst, imm, 0); break;
					}
					if (alu != 7)
						write_rm8(c, modrm, res, &cy);
					else
						g_ea_ready = 0;
				}
				else
				{
					uint16_t imm;
					uint16_t dst;
					uint16_t res;
					if (op == 0x83)
						imm = (uint16_t)(int16_t)(int8_t)fetch8(c);
					else
						imm = fetch16(c);
					dst = g_ea_is_reg ? *reg16_ptr(c, modrm & 7) : rd16(g_ea);
					res = dst;
					switch (alu)
					{
						case 0: res = op_add16(c, dst, imm, 0); break;
						case 1: res = op_logic16(c, dst | imm); break;
						case 2: res = op_add16(c, dst, imm, 1); break;
						case 3: res = op_sub16(c, dst, imm, 1); break;
						case 4: res = op_logic16(c, dst & imm); break;
						case 5: res = op_sub16(c, dst, imm, 0); break;
						case 6: res = op_logic16(c, dst ^ imm); break;
						case 7: (void)op_sub16(c, dst, imm, 0); break;
					}
					if (alu != 7)
						write_rm16(c, modrm, res, &cy);
					else
						g_ea_ready = 0;
				}
			}
			cycles = 4 + cy;
			break;
		}

		case 0x84: case 0x85:
		{
			w = op & 1;
			modrm = (uint8_t)fetch8(c);
			if (!w)
				(void)op_logic8(c, read_rm8(c, modrm, &cy) & get_reg8(c, (modrm >> 3) & 7));
			else
				(void)op_logic16(c, read_rm16(c, modrm, &cy) & *reg16_ptr(c, (modrm >> 3) & 7));
			cycles = 3 + cy;
			break;
		}

		case 0x86: case 0x87:
		{
			w = op & 1;
			modrm = (uint8_t)fetch8(c);
			if (!w)
			{
				tmp8 = read_rm8(c, modrm, &cy);
				write_rm8(c, modrm, get_reg8(c, (modrm >> 3) & 7), &cy);
				set_reg8(c, (modrm >> 3) & 7, tmp8);
			}
			else
			{
				tmp16 = read_rm16(c, modrm, &cy);
				write_rm16(c, modrm, *reg16_ptr(c, (modrm >> 3) & 7), &cy);
				*reg16_ptr(c, (modrm >> 3) & 7) = tmp16;
			}
			cycles = 4 + cy;
			break;
		}

		case 0x88: case 0x89: case 0x8A: case 0x8B:
		{
			w = op & 1;
			d = (op >> 1) & 1;
			modrm = (uint8_t)fetch8(c);
			if (!w)
			{
				if (d)
					set_reg8(c, (modrm >> 3) & 7, read_rm8(c, modrm, &cy));
				else
					write_rm8(c, modrm, get_reg8(c, (modrm >> 3) & 7), &cy);
			}
			else
			{
				if (d)
					*reg16_ptr(c, (modrm >> 3) & 7) = read_rm16(c, modrm, &cy);
				else
					write_rm16(c, modrm, *reg16_ptr(c, (modrm >> 3) & 7), &cy);
			}
			cycles = 2 + cy;
			break;
		}

		case 0x8C:
			modrm = (uint8_t)fetch8(c);
			write_rm16(c, modrm, get_seg(c, (modrm >> 3) & 3), &cy);
			cycles = 2 + cy;
			break;
		case 0x8E:
			modrm = (uint8_t)fetch8(c);
			set_seg(c, (modrm >> 3) & 3, read_rm16(c, modrm, &cy));
			if (((modrm >> 3) & 3) == 2)
				c->int_shadow = 1;	/* MOV SS: protect following MOV SP */
			cycles = 2 + cy;
			break;
		case 0x8D:
			modrm = (uint8_t)fetch8(c);
			{
				/* LEA: effective offset only */
				int mod = (modrm >> 6) & 3;
				int rm = modrm & 7;
				int16_t disp = 0;
				uint16_t off = 0;
				if (mod == 1)
					disp = (int8_t)fetch8(c);
				else if (mod == 2 || (mod == 0 && rm == 6))
					disp = (int16_t)fetch16(c);
				switch (rm)
				{
					case 0: off = c->bx + c->si; break;
					case 1: off = c->bx + c->di; break;
					case 2: off = c->bp + c->si; break;
					case 3: off = c->bp + c->di; break;
					case 4: off = c->si; break;
					case 5: off = c->di; break;
					case 6: off = (mod == 0) ? (uint16_t)disp : c->bp; break;
					case 7: off = c->bx; break;
				}
				if (!(mod == 0 && rm == 6))
					off = (uint16_t)(off + disp);
				*reg16_ptr(c, (modrm >> 3) & 7) = off;
			}
			cycles = 2;
			break;

		case 0x8F:
			modrm = (uint8_t)fetch8(c);
			write_rm16(c, modrm, pop16(c), &cy);
			cycles = 8 + cy;
			break;

		case 0x90: cycles = 3; break; /* NOP / XCHG AX,AX */
		case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97:
			tmp16 = c->ax; c->ax = *reg16_ptr(c, op & 7); *reg16_ptr(c, op & 7) = tmp16; cycles = 3; break;

		case 0x98: /* CBW */
			c->ax = (uint16_t)(int16_t)(int8_t)(c->ax & 0xFF);
			cycles = 2;
			break;
		case 0x99: /* CWD */
			c->dx = (c->ax & 0x8000) ? 0xFFFF : 0;
			cycles = 5;
			break;

		case 0x9B: /* WAIT / FWAIT — no FPU */ cycles = 4; break;
		case 0x9A: /* CALL far imm */
		{
			uint16_t nip = fetch16(c);
			uint16_t ncs = fetch16(c);
			if (!cpu_in_pm(c))
			{
				push16(c, c->cs);
				push16(c, c->ip);
				cpu_set_seg_real(c, 1, ncs);
				c->ip = nip;
			}
			else
			{
				int err = cpu_far_jmp(c, ncs, nip, 1);
				if (err)
					cpu_fault(c, err);
			}
			cycles = 28;
			break;
		}
		case 0x9C:
			/* DOS is almost always real mode — avoid PM branch cost in the common case */
			if (!cpu_in_pm(c))
				push16(c, FLAGS_NORM_RM(c->flags));
			else
				push16(c, FLAGS_NORM_PM(c->flags));
			cycles = 10;
			break;
		case 0x9D:
			if (!cpu_in_pm(c))
				c->flags = FLAGS_NORM_RM(pop16(c));
			else
			{
				uint16_t nfl = pop16(c);
				uint16_t mask = 0x4DD5u;	/* CF..OF, NT (not IF/IOPL) */
				if (c->cpl == 0)
					mask |= F_IOPL;
				if (c->cpl <= ((c->flags & F_IOPL) >> 12))
					mask |= F_IF;
				c->flags = FLAGS_NORM_PM((c->flags & ~mask) | (nfl & mask));
			}
			AT_ATTENTION();
			cycles = 8;
			break;
		case 0x9E: /* SAHF */
			c->flags = (c->flags & 0xFF00) | ((c->ax >> 8) & 0xD5) | 0x02;
			cycles = 4;
			break;
		case 0x9F: /* LAHF */
			c->ax = (c->ax & 0x00FF) | (uint16_t)((((c->flags & 0xD5) | 0x02) << 8));
			cycles = 4;
			break;

		case 0xA0: tmp16 = fetch16(c); c->ax = (c->ax & 0xFF00) | rd8(seg_lin(def_seg_cache(c, 0), tmp16)); cycles = 10; break;
		case 0xA1: tmp16 = fetch16(c); c->ax = rd16(seg_lin(def_seg_cache(c, 0), tmp16)); cycles = 10; break;
		case 0xA2: tmp16 = fetch16(c); wr8(seg_lin(def_seg_cache(c, 0), tmp16), (uint8_t)c->ax); cycles = 10; break;
		case 0xA3: tmp16 = fetch16(c); wr16(seg_lin(def_seg_cache(c, 0), tmp16), c->ax); cycles = 10; break;

		case 0xA8: /* TEST AL, imm8 — was NOP: skipped imm → opcode desync / hang */
			tmp8 = (uint8_t)fetch8(c);
			(void)op_logic8(c, (uint8_t)c->ax & tmp8);
			cycles = 4;
			break;
		case 0xA9: /* TEST AX, imm16 */
			tmp16 = fetch16(c);
			(void)op_logic16(c, c->ax & tmp16);
			cycles = 4;
			break;

		case 0xA4: /* MOVSB */
		case 0xA5: /* MOVSW */
		case 0xA6: /* CMPSB */
		case 0xA7: /* CMPSW */
		case 0xAA: /* STOSB */
		case 0xAB: /* STOSW */
		case 0xAC: /* LODSB */
		case 0xAD: /* LODSW */
		case 0xAE: /* SCASB */
		case 0xAF: /* SCASW */
		{
			int step = (c->flags & F_DF) ? -1 : 1;
			int do_rep = c->rep_mode != 0;
			/* REP with CX=0 executes zero iterations (not 65536) */
			if (do_rep && c->cx == 0)
			{
				cycles = 9;
				break;
			}
			/* Bulk fast path: REP MOVS/STOS, DF=0, whole block inside MCU
			 * RAM or CGA RAM, no 64 KB offset wrap. */
			if (do_rep && step == 1 &&
				(op == 0xA4 || op == 0xA5 || op == 0xAA || op == 0xAB))
			{
				uint32_t n = (uint32_t)c->cx << (op & 1);
				uint8_t *dp = NULL;
				if ((uint32_t)c->di + n <= 0x10000u)
					dp = host_span(seg_lin(&c->cache_es, c->di), n);
				if (dp && op >= 0xAA)
				{
					if (op == 0xAA || (uint8_t)c->ax == (uint8_t)(c->ax >> 8))
						memset(dp, (uint8_t)c->ax, n);
					else
					{
						uint32_t k;
						for (k = 0; k < n; k += 2)
						{
							dp[k] = (uint8_t)c->ax;
							dp[k + 1u] = (uint8_t)(c->ax >> 8);
						}
					}
					c->di = (uint16_t)(c->di + n);
					c->cx = 0;
					cycles = 9 + (int)n;
					break;
				}
				if (dp && (uint32_t)c->si + n <= 0x10000u)
				{
					uint8_t *sp = host_span(seg_lin(def_seg_cache(c, 0), c->si), n);
					/* forward copy == memmove unless dst lies inside (src, src+n):
					 * that case replicates a pattern — keep the element loop */
					if (sp && (dp <= sp || dp >= sp + n))
					{
						memmove(dp, sp, n);
						c->si = (uint16_t)(c->si + n);
						c->di = (uint16_t)(c->di + n);
						c->cx = 0;
						cycles = 9 + (int)n;
						break;
					}
				}
				/* guest RAM in PSRAM: line-sized chunks via the TLB */
				if (g_xms_len && rep_chunks(c, op, def_seg_cache(c, 0)))
				{
					cycles = 9 + (int)n;
					break;
				}
			}
			do
			{
				SegCache *dseg_sc = def_seg_cache(c, 0);
				if (op == 0xA4 || op == 0xA5)
				{
					if (op == 0xA4)
					{
						wr8(seg_lin(&c->cache_es, c->di), rd8(seg_lin(dseg_sc, c->si)));
						c->si = (uint16_t)(c->si + step);
						c->di = (uint16_t)(c->di + step);
					}
					else
					{
						wr16(seg_lin(&c->cache_es, c->di), rd16(seg_lin(dseg_sc, c->si)));
						c->si = (uint16_t)(c->si + 2 * step);
						c->di = (uint16_t)(c->di + 2 * step);
					}
				}
				else if (op == 0xAA || op == 0xAB)
				{
					if (op == 0xAA)
					{
						wr8(seg_lin(&c->cache_es, c->di), (uint8_t)c->ax);
						c->di = (uint16_t)(c->di + step);
					}
					else
					{
						wr16(seg_lin(&c->cache_es, c->di), c->ax);
						c->di = (uint16_t)(c->di + 2 * step);
					}
				}
				else if (op == 0xAC || op == 0xAD)
				{
					if (op == 0xAC)
					{
						c->ax = (c->ax & 0xFF00) | rd8(seg_lin(dseg_sc, c->si));
						c->si = (uint16_t)(c->si + step);
					}
					else
					{
						c->ax = rd16(seg_lin(dseg_sc, c->si));
						c->si = (uint16_t)(c->si + 2 * step);
					}
				}
				else if (op == 0xA6 || op == 0xAE)
				{
					uint8_t a = (op == 0xA6) ? rd8(seg_lin(dseg_sc, c->si)) : (uint8_t)c->ax;
					uint8_t b = rd8(seg_lin(&c->cache_es, c->di));
					(void)op_sub8(c, a, b, 0);
					if (op == 0xA6)
						c->si = (uint16_t)(c->si + step);
					c->di = (uint16_t)(c->di + step);
				}
				else /* A7/AF */
				{
					uint16_t a = (op == 0xA7) ? rd16(seg_lin(dseg_sc, c->si)) : c->ax;
					uint16_t b = rd16(seg_lin(&c->cache_es, c->di));
					(void)op_sub16(c, a, b, 0);
					if (op == 0xA7)
						c->si = (uint16_t)(c->si + 2 * step);
					c->di = (uint16_t)(c->di + 2 * step);
				}
				cycles += 8;
				if (do_rep)
				{
					c->cx--;
					if (c->cx == 0)
						break;
					if ((op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF))
					{
						int z = (c->flags & F_ZF) != 0;
						if (c->rep_mode == 1 && !z)
							break;
						if (c->rep_mode == 2 && z)
							break;
					}
				}
			} while (do_rep);
			break;
		}

		case 0xB0: case 0xB1: case 0xB2: case 0xB3:
		case 0xB4: case 0xB5: case 0xB6: case 0xB7:
			set_reg8(c, op & 7, (uint8_t)fetch8(c)); cycles = 4; break;
		case 0xB8: case 0xB9: case 0xBA: case 0xBB:
		case 0xBC: case 0xBD: case 0xBE: case 0xBF:
			*reg16_ptr(c, op & 7) = fetch16(c); cycles = 4; break;

		case 0x0F: /* 286 protected-mode / system opcodes */
		{
			int err = cpu_exec_0f(c, &cycles);
			if (err)
				cpu_fault(c, err);
			break;
		}
		case 0xC0: case 0xC1: /* shift/rotate r/m, imm8 (186+) */
		{
			w = op & 1;
			modrm = (uint8_t)fetch8(c);
			{
				int which = (modrm >> 3) & 7;
				int cnt = (int)fetch8(c) & 0x1F;
				if (!w)
				{
					uint8_t v = read_rm8(c, modrm, &cy);
					while (cnt--)
					{
						uint8_t cf;
						switch (which)
						{
							case 0:
								cf = (v >> 7) & 1;
								v = (uint8_t)((v << 1) | cf);
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 1:
								cf = v & 1;
								v = (uint8_t)((v >> 1) | (cf << 7));
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 2:
								cf = (v >> 7) & 1;
								v = (uint8_t)((v << 1) | ((c->flags & F_CF) ? 1 : 0));
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 3:
								cf = v & 1;
								v = (uint8_t)((v >> 1) | ((c->flags & F_CF) ? 0x80 : 0));
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 4: case 6:
								cf = (v >> 7) & 1;
								v <<= 1;
								c->flags = (c->flags & ~F_CF) | cf;
								set_flags_szp8(c, v);
								break;
							case 5:
								cf = v & 1;
								v >>= 1;
								c->flags = (c->flags & ~F_CF) | cf;
								set_flags_szp8(c, v);
								break;
							case 7:
								cf = v & 1;
								v = (uint8_t)((int8_t)v >> 1);
								c->flags = (c->flags & ~F_CF) | cf;
								set_flags_szp8(c, v);
								break;
						}
					}
					write_rm8(c, modrm, v, &cy);
				}
				else
				{
					uint16_t v = read_rm16(c, modrm, &cy);
					while (cnt--)
					{
						uint16_t cf;
						switch (which)
						{
							case 0:
								cf = (v >> 15) & 1;
								v = (uint16_t)((v << 1) | cf);
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 1:
								cf = v & 1;
								v = (uint16_t)((v >> 1) | (cf << 15));
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 2:
								cf = (v >> 15) & 1;
								v = (uint16_t)((v << 1) | ((c->flags & F_CF) ? 1 : 0));
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 3:
								cf = v & 1;
								v = (uint16_t)((v >> 1) | ((c->flags & F_CF) ? 0x8000 : 0));
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 4: case 6:
								cf = (v >> 15) & 1;
								v <<= 1;
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								set_flags_szp16(c, v);
								break;
							case 5:
								cf = v & 1;
								v >>= 1;
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								set_flags_szp16(c, v);
								break;
							case 7:
								cf = v & 1;
								v = (uint16_t)((int16_t)v >> 1);
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								set_flags_szp16(c, v);
								break;
						}
					}
					write_rm16(c, modrm, v, &cy);
				}
			}
			cycles = 5 + cy;
			break;
		}
		case 0xC2: /* RET imm16 */
			tmp16 = fetch16(c);
			c->ip = pop16(c);
			c->sp = (uint16_t)(c->sp + tmp16);
			cycles = 16;
			break;
		case 0xC3: c->ip = pop16(c); cycles = 16; break;
		case 0xC8: /* ENTER imm16, level */
		{
			uint16_t size = fetch16(c);
			uint8_t level = (uint8_t)fetch8(c) & 0x1F;
			uint16_t frame;
			push16(c, c->bp);
			frame = c->sp;
			if (level)
			{
				uint8_t i;
				for (i = 1; i < level; i++)
				{
					c->bp = (uint16_t)(c->bp - 2);
					push16(c, rd16(seg_lin(&c->cache_ss, c->bp)));
				}
				push16(c, frame);
			}
			c->bp = frame;
			c->sp = (uint16_t)(c->sp - size);
			cycles = 11;
			break;
		}
		case 0xC9: /* LEAVE */
			c->sp = c->bp;
			c->bp = pop16(c);
			cycles = 5;
			break;
		case 0xC4: /* LES r16, m16:16 */
		case 0xC5: /* LDS r16, m16:16 */
			modrm = (uint8_t)fetch8(c);
			{
				uint32_t ea = calc_ea(c, modrm, &cy);
				uint16_t off = rd16(ea);
				uint16_t seg = rd16(ea + 2);
				*reg16_ptr(c, (modrm >> 3) & 7) = off;
				set_seg(c, (op == 0xC4) ? 0 : 3, seg);
			}
			cycles = 16 + cy;
			break;
		case 0xC6: case 0xC7:
			/* MOV r/m,imm: modrm + displacement, THEN imm (not imm before disp). */
			modrm = (uint8_t)fetch8(c);
			prepare_rm(c, modrm, &cy);
			if ((op & 1) == 0)
			{
				tmp8 = (uint8_t)fetch8(c);
				write_rm8(c, modrm, tmp8, &cy);
			}
			else
			{
				tmp16 = fetch16(c);
				write_rm16(c, modrm, tmp16, &cy);
			}
			cycles = 4 + cy;
			break;
		case 0xCA: /* RETF imm */
			tmp16 = fetch16(c);
			if (!cpu_in_pm(c))
			{
				c->ip = pop16(c);
				cpu_set_seg_real(c, 1, pop16(c));
				c->sp = (uint16_t)(c->sp + tmp16);
			}
			else
			{
				int err = cpu_far_ret(c, tmp16, 0);
				if (err)
					cpu_fault(c, err);
			}
			cycles = 18;
			break;
		case 0xCB:
			if (!cpu_in_pm(c))
			{
				c->ip = pop16(c);
				cpu_set_seg_real(c, 1, pop16(c));
			}
			else
			{
				int err = cpu_far_ret(c, 0, 0);
				if (err)
					cpu_fault(c, err);
			}
			cycles = 18;
			break;
		case 0xCC: GenInterrupt286(3); cycles = 52; break;
		case 0xCD: GenInterrupt286((int)fetch8(c)); cycles = 51; break;
		case 0xCE: if (c->flags & F_OF) GenInterrupt286(4); cycles = 4; break;
		case 0xCF:
			if (!cpu_in_pm(c))
			{
				c->ip = pop16(c);
				cpu_set_seg_real(c, 1, pop16(c));
				c->flags = FLAGS_NORM_RM(pop16(c));
				AT_ATTENTION();
			}
			else
			{
				int err = cpu_far_ret(c, 0, 1);
				if (err)
					cpu_fault(c, err);
			}
			cycles = 24;
			break;

		case 0xE0: case 0xE1: case 0xE2: /* LOOP* */
		{
			int8_t rel = (int8_t)fetch8(c);
			c->cx--;
			{
				int take = 0;
				if (op == 0xE2)
					take = c->cx != 0;
				else if (op == 0xE1)
					take = c->cx != 0 && (c->flags & F_ZF);
				else
					take = c->cx != 0 && !(c->flags & F_ZF);
				if (take)
				{
					c->ip = (uint16_t)(c->ip + rel);
					cycles = 17;
				}
				else
					cycles = 5;
			}
			break;
		}
		case 0xE3: /* JCXZ */
		{
			int8_t rel = (int8_t)fetch8(c);
			if (c->cx == 0)
			{
				c->ip = (uint16_t)(c->ip + rel);
				cycles = 18;
			}
			else
				cycles = 6;
			break;
		}
		case 0xE4: c->ax = (c->ax & 0xFF00) | cpu_in8((uint8_t)fetch8(c)); cycles = 10; break;
		case 0xE5: /* IN AX, imm8 — port is a BYTE operand */
			tmp8 = (uint8_t)fetch8(c);
			c->ax = (uint16_t)(cpu_in8(tmp8) | ((uint16_t)cpu_in8((uint16_t)(tmp8 + 1u)) << 8));
			cycles = 14;
			break;
		case 0xE6: cpu_out8((uint8_t)fetch8(c), (uint8_t)c->ax); cycles = 10; break;
		case 0xE7: /* OUT imm8, AX */
			tmp8 = (uint8_t)fetch8(c);
			cpu_out8(tmp8, (uint8_t)c->ax);
			cpu_out8((uint16_t)(tmp8 + 1u), (uint8_t)(c->ax >> 8));
			cycles = 14;
			break;
		case 0xE8: /* CALL rel16 */
			tmp16 = fetch16(c);
			push16(c, c->ip);
			c->ip = (uint16_t)(c->ip + (int16_t)tmp16);
			cycles = 19;
			break;
		case 0xE9: /* JMP rel16 */
			tmp16 = fetch16(c);
			c->ip = (uint16_t)(c->ip + (int16_t)tmp16);
			cycles = 15;
			break;
		case 0xEA: /* JMP far */
		{
			uint16_t nip = fetch16(c);
			uint16_t ncs = fetch16(c);
			if (!cpu_in_pm(c))
			{
				cpu_set_seg_real(c, 1, ncs);
				c->ip = nip;
			}
			else
			{
				int err = cpu_far_jmp(c, ncs, nip, 0);
				if (err)
					cpu_fault(c, err);
			}
			cycles = 15;
			break;
		}
		case 0xEB:
		{
			int8_t rel = (int8_t)fetch8(c);
			c->ip = (uint16_t)(c->ip + rel);
			cycles = 15;
			break;
		}
		case 0xEC: c->ax = (c->ax & 0xFF00) | cpu_in8(c->dx); cycles = 8; break;
		case 0xEE: cpu_out8(c->dx, (uint8_t)c->ax); cycles = 8; break;
		case 0xED: c->ax = cpu_in8(c->dx) | ((uint16_t)cpu_in8((uint16_t)(c->dx + 1)) << 8); cycles = 8; break;
		case 0xEF: cpu_out8(c->dx, (uint8_t)c->ax); cpu_out8((uint16_t)(c->dx + 1), (uint8_t)(c->ax >> 8)); cycles = 8; break;

		case 0xF1: /* ICEBP / INT1 — treat as NOP on 8088 */ cycles = 2; break;
		case 0xF4: c->hlt = 1; cycles = 2; break;
		case 0xF5: c->flags ^= F_CF; cycles = 2; break;
		case 0xF8: c->flags &= ~F_CF; cycles = 2; break;
		case 0xF9: c->flags |= F_CF; cycles = 2; break;
		case 0xFA:
			if (cpu_in_pm(c) && c->cpl > ((c->flags & F_IOPL) >> 12))
				{ pm_err = 0; cpu_fault(c, 13); }
			else
				c->flags &= ~F_IF;
			cycles = 2;
			break;
		case 0xFB:
			if (cpu_in_pm(c) && c->cpl > ((c->flags & F_IOPL) >> 12))
				{ pm_err = 0; cpu_fault(c, 13); }
			else
			{
				c->flags |= F_IF;
				c->int_shadow = 1;
				AT_ATTENTION();
			}
			cycles = 2;
			break;
		case 0xFC: c->flags &= ~F_DF; cycles = 2; break;
		case 0xFD: c->flags |= F_DF; cycles = 2; break;

		case 0xF6: case 0xF7:
		{
			w = op & 1;
			modrm = (uint8_t)fetch8(c);
			{
				int which = (modrm >> 3) & 7;
				if (!w)
				{
					uint8_t v = read_rm8(c, modrm, &cy);
					switch (which)
					{
						case 0: case 1: /* TEST */
							(void)op_logic8(c, v & (uint8_t)fetch8(c));
							break;
						case 2: write_rm8(c, modrm, op_logic8(c, ~v), &cy); break;
						case 3: write_rm8(c, modrm, op_sub8(c, 0, v, 0), &cy); break;
						case 4: /* MUL */
						{
							uint16_t r = (uint16_t)(uint8_t)c->ax * v;
							c->ax = r;
							if (c->ax >> 8)
								c->flags |= (F_CF | F_OF);
							else
								c->flags &= ~(F_CF | F_OF);
							break;
						}
						case 5: /* IMUL */
						{
							int16_t r = (int16_t)(int8_t)(c->ax & 0xFF) * (int16_t)(int8_t)v;
							c->ax = (uint16_t)r;
							if ((int8_t)c->ax != r)
								c->flags |= (F_CF | F_OF);
							else
								c->flags &= ~(F_CF | F_OF);
							break;
						}
						case 6: /* DIV */
							if (v == 0)
							{
								c->ax = 0xFFFF;
								gen_exception(c, 0);
							}
							else
							{
								uint16_t num = c->ax;
								c->ax = (uint16_t)((num / v) & 0xFF) | (uint16_t)((num % v) << 8);
							}
							break;
						case 7: /* IDIV */
							if (v == 0)
							{
								c->ax = 0xFFFF;
								gen_exception(c, 0);
							}
							else
							{
								int16_t num = (int16_t)c->ax;
								int8_t q = (int8_t)(num / (int8_t)v);
								int8_t r = (int8_t)(num % (int8_t)v);
								c->ax = (uint16_t)(uint8_t)q | ((uint16_t)(uint8_t)r << 8);
							}
							break;
					}
				}
				else
				{
					uint16_t v = read_rm16(c, modrm, &cy);
					switch (which)
					{
						case 0: case 1:
							(void)op_logic16(c, v & fetch16(c));
							break;
						case 2: write_rm16(c, modrm, op_logic16(c, ~v), &cy); break;
						case 3: write_rm16(c, modrm, op_sub16(c, 0, v, 0), &cy); break;
						case 4:
						{
							uint32_t r = (uint32_t)c->ax * v;
							c->ax = (uint16_t)r;
							c->dx = (uint16_t)(r >> 16);
							if (c->dx)
								c->flags |= (F_CF | F_OF);
							else
								c->flags &= ~(F_CF | F_OF);
							break;
						}
						case 5:
						{
							int32_t r = (int32_t)(int16_t)c->ax * (int32_t)(int16_t)v;
							c->ax = (uint16_t)r;
							c->dx = (uint16_t)(r >> 16);
							if ((int16_t)c->ax != r)
								c->flags |= (F_CF | F_OF);
							else
								c->flags &= ~(F_CF | F_OF);
							break;
						}
						case 6:
							if (v == 0)
							{
								c->ax = 0xFFFF;
								c->dx = 0xFFFF;
								gen_exception(c, 0);
							}
							else
							{
								uint32_t num = ((uint32_t)c->dx << 16) | c->ax;
								c->ax = (uint16_t)(num / v);
								c->dx = (uint16_t)(num % v);
							}
							break;
						case 7:
							if (v == 0)
							{
								c->ax = 0xFFFF;
								c->dx = 0xFFFF;
								gen_exception(c, 0);
							}
							else
							{
								int32_t num = (int32_t)(((uint32_t)c->dx << 16) | c->ax);
								c->ax = (uint16_t)(num / (int16_t)v);
								c->dx = (uint16_t)(num % (int16_t)v);
							}
							break;
					}
				}
			}
			cycles = 10 + cy;
			break;
		}

		case 0xFE: case 0xFF:
		{
			modrm = (uint8_t)fetch8(c);
			{
				int which = (modrm >> 3) & 7;
				if (op == 0xFE)
				{
					uint8_t v = read_rm8(c, modrm, &cy);
					uint8_t cf = c->flags & F_CF;
					if (which == 0)
						v = op_add8(c, v, 1, 0);
					else if (which == 1)
						v = op_sub8(c, v, 1, 0);
					c->flags = (c->flags & ~F_CF) | cf;
					write_rm8(c, modrm, v, &cy);
				}
				else
				{
					if (which == 0 || which == 1)
					{
						uint16_t v = read_rm16(c, modrm, &cy);
						uint8_t cf = c->flags & F_CF;
						if (which == 0)
							v = op_add16(c, v, 1, 0);
						else
							v = op_sub16(c, v, 1, 0);
						c->flags = (c->flags & ~F_CF) | cf;
						write_rm16(c, modrm, v, &cy);
					}
					else if (which == 2) /* CALL rm */
					{
						tmp16 = read_rm16(c, modrm, &cy);
						push16(c, c->ip);
						c->ip = tmp16;
					}
					else if (which == 3) /* CALL far */
					{
						uint32_t ea = calc_ea(c, modrm, &cy);
						uint16_t nip = rd16(ea);
						uint16_t ncs = rd16(ea + 2);
						if (!cpu_in_pm(c))
						{
							push16(c, c->cs);
							push16(c, c->ip);
							cpu_set_seg_real(c, 1, ncs);
							c->ip = nip;
						}
						else
						{
							int err = cpu_far_jmp(c, ncs, nip, 1);
							if (err)
								cpu_fault(c, err);
						}
					}
					else if (which == 4) /* JMP rm */
						c->ip = read_rm16(c, modrm, &cy);
					else if (which == 5)
					{
						uint32_t ea = calc_ea(c, modrm, &cy);
						uint16_t nip = rd16(ea);
						uint16_t ncs = rd16(ea + 2);
						if (!cpu_in_pm(c))
						{
							cpu_set_seg_real(c, 1, ncs);
							c->ip = nip;
						}
						else
						{
							int err = cpu_far_jmp(c, ncs, nip, 0);
							if (err)
								cpu_fault(c, err);
						}
					}
					else if (which == 6)
						push16(c, read_rm16(c, modrm, &cy));
				}
			}
			cycles = 6 + cy;
			break;
		}

		case 0xD4: /* AAM */
		{
			uint8_t base = (uint8_t)fetch8(c);
			uint8_t al = (uint8_t)c->ax;
			if (base == 0)
			{
				gen_exception(c, 0);
				cycles = 50;
				break;
			}
			c->ax = (uint16_t)(((al / base) << 8) | (al % base));
			set_flags_szp8(c, (uint8_t)c->ax);
			cycles = 83;
			break;
		}
		case 0xD5: /* AAD */
		{
			uint8_t base = (uint8_t)fetch8(c);
			uint8_t al = (uint8_t)(((c->ax >> 8) * base + (uint8_t)c->ax) & 0xFF);
			c->ax = al;
			set_flags_szp8(c, al);
			cycles = 60;
			break;
		}
		case 0xD6: /* SALC — undocumented 8088: AL = CF ? 0xFF : 0x00 */
			c->ax = (c->ax & 0xFF00) | ((c->flags & F_CF) ? 0xFF : 0x00);
			cycles = 3;
			break;
		case 0xD7: /* XLAT */
		{
			uint16_t off = (uint16_t)(c->bx + (uint8_t)c->ax);
			uint8_t v = rd8(seg_lin(def_seg_cache(c, 0), off));
			c->ax = (c->ax & 0xFF00) | v;
			cycles = 11;
			break;
		}
		case 0xD8: case 0xD9: case 0xDA: case 0xDB:
		case 0xDC: case 0xDD: case 0xDE: case 0xDF:
			/* x87 ESC — no FPU: still must consume ModR/M (+disp) or stream desyncs */
			modrm = (uint8_t)fetch8(c);
			prepare_rm(c, modrm, &cy);
			g_ea_ready = 0;
			cycles = 4 + cy;
			break;

		case 0xD0: case 0xD1: case 0xD2: case 0xD3:
		{
			w = op & 1;
			modrm = (uint8_t)fetch8(c);
			{
				int which = (modrm >> 3) & 7;
				int cnt = (op & 2) ? (c->cx & 0xFF) : 1;
				if (!w)
				{
					uint8_t v = read_rm8(c, modrm, &cy);
					while (cnt--)
					{
						uint8_t cf;
						switch (which)
						{
							case 0: /* ROL */
								cf = (v >> 7) & 1;
								v = (uint8_t)((v << 1) | cf);
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 1: /* ROR */
								cf = v & 1;
								v = (uint8_t)((v >> 1) | (cf << 7));
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 2: /* RCL */
								cf = (v >> 7) & 1;
								v = (uint8_t)((v << 1) | ((c->flags & F_CF) ? 1 : 0));
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 3: /* RCR */
								cf = v & 1;
								v = (uint8_t)((v >> 1) | ((c->flags & F_CF) ? 0x80 : 0));
								c->flags = (c->flags & ~F_CF) | cf;
								break;
							case 4: case 6: /* SHL/SAL */
								cf = (v >> 7) & 1;
								v <<= 1;
								c->flags = (c->flags & ~F_CF) | cf;
								set_flags_szp8(c, v);
								break;
							case 5: /* SHR */
								cf = v & 1;
								v >>= 1;
								c->flags = (c->flags & ~F_CF) | cf;
								set_flags_szp8(c, v);
								break;
							case 7: /* SAR */
								cf = v & 1;
								v = (uint8_t)((int8_t)v >> 1);
								c->flags = (c->flags & ~F_CF) | cf;
								set_flags_szp8(c, v);
								break;
						}
					}
					write_rm8(c, modrm, v, &cy);
				}
				else
				{
					uint16_t v = read_rm16(c, modrm, &cy);
					while (cnt--)
					{
						uint16_t cf;
						switch (which)
						{
							case 0:
								cf = (v >> 15) & 1;
								v = (uint16_t)((v << 1) | cf);
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 1:
								cf = v & 1;
								v = (uint16_t)((v >> 1) | (cf << 15));
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 2:
								cf = (v >> 15) & 1;
								v = (uint16_t)((v << 1) | ((c->flags & F_CF) ? 1 : 0));
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 3:
								cf = v & 1;
								v = (uint16_t)((v >> 1) | ((c->flags & F_CF) ? 0x8000 : 0));
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								break;
							case 4: case 6:
								cf = (v >> 15) & 1;
								v <<= 1;
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								set_flags_szp16(c, v);
								break;
							case 5:
								cf = v & 1;
								v >>= 1;
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								set_flags_szp16(c, v);
								break;
							case 7:
								cf = v & 1;
								v = (uint16_t)((int16_t)v >> 1);
								c->flags = (c->flags & ~F_CF) | (uint16_t)cf;
								set_flags_szp16(c, v);
								break;
						}
					}
					write_rm16(c, modrm, v, &cy);
				}
			}
			cycles = 4 + cy;
			break;
		}

		default:
		{
			if (unk_n < 32u)
			{
				printf("UNK op=%02X at %04X:%04X\r\n",
					(unsigned)op, (unsigned)c->cs,
					(unsigned)(c->ip - 1));
				unk_n++;
			}
			cycles = 3;
			break;
		}
	}

	return cycles;		/* c->cycles was never read: no store per instruction */
}

/* Single step (self-test, external callers) */
int Emulate_286(void)
{
	jmp_buf jb;
	jmp_buf *prev = fault_jb;
	int r = 4;
	fault_jb = &jb;
	if (!setjmp(jb))
		r = emulate_one();
	fault_jb = prev;
	return r;
}

/* Hot loop: the decoder is inlined here, so the ~20 register saves/restores
 * of its prologue/epilogue are paid once per slice, not per instruction. */
static int run_left;	/* survives the longjmp of a fault */

/* the decoder is inlined here; kept apart from the setjmp in Run_286 so
 * the compiler optimises the loop without setjmp restrictions */
static void __attribute__((noinline)) run_loop(void)
{
	int n = run_left;
	while (n > 0)
	{
		n--;
		run_left = n;		/* a fault resumes with the instructions left */
		(void)emulate_one();
		if (at_attention)
			AT_Tick();
	}
	run_left = 0;
}

void Run_286(int n)
{
	jmp_buf jb;
	jmp_buf *prev = fault_jb;
	run_left = n;
	fault_jb = &jb;
	if (setjmp(jb))
	{
		/* a fault abandoned the instruction; the exception is delivered */
		if (at_attention)
			AT_Tick();
	}
	run_loop();
	fault_jb = prev;
}
