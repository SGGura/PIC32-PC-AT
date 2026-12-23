#include <string.h>
#include "i286_pm.h"
#include "AT/pc_at.h"

extern uint8_t  cpu_read8(uint32_t addr);
extern uint16_t cpu_read16(uint32_t addr);
extern void     cpu_write8(uint32_t addr, uint8_t v);
extern void     cpu_write16(uint32_t addr, uint16_t v);

/* System descriptor types (S=0) */
#define SYS_AVAIL_TSS16  0x01
#define SYS_LDT          0x02
#define SYS_BUSY_TSS16   0x03
#define SYS_CALL_GATE    0x04
#define SYS_TASK_GATE    0x05
#define SYS_INT_GATE16   0x06
#define SYS_TRAP_GATE16  0x07

uint16_t pm_err;

/* fail with exception exc, error code code */
static int pmf(int exc, uint16_t code)
{
	pm_err = code;
	return exc;
}

void cpu_init_real_caches(State286 *c)
{
	cpu_set_seg_real(c, 0, c->es);
	cpu_set_seg_real(c, 1, c->cs);
	cpu_set_seg_real(c, 2, c->ss);
	cpu_set_seg_real(c, 3, c->ds);
	c->cpl = 0;
	c->gdtr_base = 0;
	c->gdtr_limit = 0xFFFFu;
	c->idtr_base = 0;
	c->idtr_limit = 0x03FFu;
	c->ldtr = 0;
	c->tr = 0;
	c->cache_ldtr.valid = 0;
	c->cache_tr.valid = 0;
	c->msw = 0;
}

/* The 286 can only leave protected mode through RESET.  POST normally
 * interprets CMOS shutdown status and restores the caller before it ever
 * reaches a program.  The emulator performs that BIOS path directly: clear
 * the protected-mode state, but do not power-on-reset the general registers,
 * segment values, A20 state, RAM, or PSRAM cache.  The shutdown frame itself
 * supplies the final register values. */
void cpu_leave_pm_for_shutdown(State286 *c)
{
	c->msw = 0;
	c->cpl = 0;
	c->gdtr_base = 0;
	c->gdtr_limit = 0xFFFFu;
	c->idtr_base = 0;
	c->idtr_limit = 0x03FFu;
	c->ldtr = 0;
	c->tr = 0;
	c->cache_ldtr.valid = 0;
	c->cache_tr.valid = 0;
	c->int_shadow = 0;
	c->hlt = 0;
	c->seg_override = -1;
	c->rep_mode = 0;

	/* A 286 reset makes all visible segments ordinary real-mode segments.
	 * Preserve their selectors until the shutdown frame overwrites them. */
	cpu_set_seg_real(c, 0, c->es);
	cpu_set_seg_real(c, 1, c->cs);
	cpu_set_seg_real(c, 2, c->ss);
	cpu_set_seg_real(c, 3, c->ds);
}

static void parse_desc(const uint8_t d[8], uint32_t *base, uint16_t *limit, uint8_t *access)
{
	*limit = (uint16_t)(d[0] | ((uint16_t)d[1] << 8));
	*base = (uint32_t)d[2] | ((uint32_t)d[3] << 8) | ((uint32_t)d[4] << 16);
	*access = d[5];
}

/* LOADALL cache entry: base15-0, base23-16, access, limit (6 bytes) */
static void load_cache6(SegCache *sc, uint16_t sel, uint32_t phys)
{
	uint16_t base_lo = cpu_read16(phys);
	uint8_t base_hi = cpu_read8(phys + 2u);
	uint8_t access = cpu_read8(phys + 3u);
	uint16_t limit = cpu_read16(phys + 4u);
	sc->sel = sel;
	sc->base = ((uint32_t)base_lo | ((uint32_t)base_hi << 16)) & 0xFFFFFFu;
	sc->access = access;
	sc->limit = limit;
	sc->valid = (access & AR_PRESENT) ? 1 : 0;
}

static void load_dtr6(uint32_t phys, uint32_t *base, uint16_t *limit)
{
	uint16_t base_lo = cpu_read16(phys);
	uint8_t base_hi = cpu_read8(phys + 2u);
	/* byte 3 unused/0 for GDT/IDT */
	*limit = cpu_read16(phys + 4u);
	*base = ((uint32_t)base_lo | ((uint32_t)base_hi << 16)) & 0xFFFFFFu;
}

int cpu_read_descriptor(State286 *c, uint16_t sel,
	uint32_t *base, uint16_t *limit, uint8_t *access)
{
	uint32_t table_base;
	uint16_t table_limit;
	uint32_t off;
	uint8_t d[8];
	int i;

	if ((sel & 0xFFFC) == 0)
		return pmf(13, 0);

	if (sel & 0x4)
	{
		if (!c->cache_ldtr.valid)
			return pmf(13, sel & 0xFFFC);
		table_base = c->cache_ldtr.base;
		table_limit = c->cache_ldtr.limit;
	}
	else
	{
		table_base = c->gdtr_base;
		table_limit = c->gdtr_limit;
	}

	off = (uint32_t)(sel & 0xFFF8u);
	if (off + 7u > (uint32_t)table_limit)
		return pmf(13, sel & 0xFFFC);

	for (i = 0; i < 8; i++)
		d[i] = cpu_read8(table_base + off + (uint32_t)i);

	parse_desc(d, base, limit, access);
	if (!(*access & AR_PRESENT))
		return pmf(11, sel & 0xFFFC);
	return 0;
}

static int read_desc_raw(State286 *c, uint16_t sel, uint8_t d[8])
{
	uint32_t table_base;
	uint16_t table_limit;
	uint32_t off;
	int i;

	if ((sel & 0xFFFC) == 0)
		return pmf(13, 0);
	if (sel & 0x4)
	{
		if (!c->cache_ldtr.valid)
			return pmf(13, sel & 0xFFFC);
		table_base = c->cache_ldtr.base;
		table_limit = c->cache_ldtr.limit;
	}
	else
	{
		table_base = c->gdtr_base;
		table_limit = c->gdtr_limit;
	}
	off = (uint32_t)(sel & 0xFFF8u);
	if (off + 7u > (uint32_t)table_limit)
		return pmf(13, sel & 0xFFFC);
	for (i = 0; i < 8; i++)
		d[i] = cpu_read8(table_base + off + (uint32_t)i);
	return 0;
}

static void write_desc_byte(State286 *c, uint16_t sel, int bi, uint8_t v)
{
	uint32_t table_base;
	uint32_t off;
	if (sel & 0x4)
		table_base = c->cache_ldtr.base;
	else
		table_base = c->gdtr_base;
	off = (uint32_t)(sel & 0xFFF8u) + (uint32_t)bi;
	cpu_write8(table_base + off, v);
}

static int load_seg(State286 *c, int idx, uint16_t sel, int is_jmp_cs);

/* error code: the selector; null CS/SS → #GP(0); not-present SS → #SS */
int cpu_load_seg(State286 *c, int idx, uint16_t sel, int is_jmp_cs)
{
	int err = load_seg(c, idx, sel, is_jmp_cs);
	if (err)
	{
		if (err == 11 && (idx & 3) == 2)
			err = 12;
		pm_err = (uint16_t)(sel & 0xFFFC);
	}
	return err;
}

static int load_seg(State286 *c, int idx, uint16_t sel, int is_jmp_cs)
{
	SegCache *sc;
	uint32_t base;
	uint16_t limit;
	uint8_t access;
	int err;
	int rpl;
	int dpl;
	int is_code;
	int is_data;

	idx &= 3;
	sc = cpu_seg_cache(c, idx);

	if (!cpu_in_pm(c))
	{
		cpu_set_seg_real(c, idx, sel);
		return 0;
	}

	if ((sel & 0xFFFC) == 0)
	{
		if (idx == 1 || idx == 2)
			return 13;
		sc->sel = sel;
		sc->base = 0;
		sc->limit = 0;
		sc->access = 0;
		sc->valid = 0;
		if (idx == 0)
			c->es = sel;
		else
			c->ds = sel;
		return 0;
	}

	err = cpu_read_descriptor(c, sel, &base, &limit, &access);
	if (err)
		return err;

	rpl = sel & 3;
	dpl = (access & AR_DPL) >> 5;
	is_code = (access & AR_S) && (access & AR_CODE);
	is_data = (access & AR_S) && !(access & AR_CODE);

	if (idx == 1)
	{
		if (!is_code)
			return 13;
		if (access & AR_EC)
		{
			if (dpl > c->cpl)
				return 13;
		}
		else
		{
			if (!is_jmp_cs)
			{
				if (rpl != c->cpl || dpl != c->cpl)
					return 13;
			}
			else if (dpl > c->cpl)
				return 13;
		}
	}
	else if (idx == 2)
	{
		if (!is_data || !(access & AR_RW))
			return 13;
		if (rpl != c->cpl || dpl != c->cpl)
			return 13;
	}
	else
	{
		if (!(access & AR_S))
			return 13;
		if (is_code && !(access & AR_RW))
			return 13;
		{
			int need = c->cpl;
			if (rpl > need)
				need = rpl;
			if (is_data || (is_code && (access & AR_RW)))
			{
				if (!(access & AR_EC) && dpl < need)
					return 13;
				if ((access & AR_CODE) && (access & AR_EC) && dpl > c->cpl)
					return 13;
			}
		}
	}

	sc->sel = sel;
	sc->base = base & 0xFFFFFFu;
	sc->limit = limit;
	sc->access = access | AR_ACCESSED;
	sc->valid = 1;
	/* mark accessed in table */
	write_desc_byte(c, sel, 5, (uint8_t)(access | AR_ACCESSED));

	switch (idx)
	{
		case 0: c->es = sel; break;
		case 1:
			c->cs = sel;
			/* non-conforming: CPL = RPL (== DPL); conforming code keeps the
			 * CPL the caller set (CALL/JMP/INT: unchanged, RET: RPL) */
			if (!(access & AR_EC))
				c->cpl = (uint8_t)(sel & 3);
			break;
		case 2: c->ss = sel; break;
		default: c->ds = sel; break;
	}
	return 0;
}

void cpu_load_dtr(State286 *c, uint32_t ea, uint16_t *limit, uint32_t *base)
{
	uint16_t lim;
	uint32_t b;
	(void)c;
	lim = cpu_read16(ea);
	b = (uint32_t)cpu_read16(ea + 2u)
		| ((uint32_t)cpu_read8(ea + 4u) << 16);
	*limit = lim;
	*base = b & 0xFFFFFFu;
}

void cpu_store_dtr(State286 *c, uint32_t ea, uint16_t limit, uint32_t base)
{
	(void)c;
	cpu_write16(ea, limit);
	cpu_write16(ea + 2u, (uint16_t)base);
	cpu_write8(ea + 4u, (uint8_t)(base >> 16));
	cpu_write8(ea + 5u, 0);
}

int cpu_check_limit(State286 *c, const SegCache *sc, uint16_t off, int write)
{
	int expand_down;
	int ok;
	(void)c;
	if (!sc->valid)
		return 1;
	if (write)
	{
		if ((sc->access & AR_CODE) || !(sc->access & AR_RW))
			return 1;
	}
	expand_down = !(sc->access & AR_CODE) && (sc->access & AR_EC);
	if (expand_down)
		ok = (off > sc->limit);
	else
		ok = (off <= sc->limit);
	return ok ? 0 : 1;
}

static void pm_push16(State286 *c, uint16_t v)
{
	c->sp = (uint16_t)(c->sp - 2);
	cpu_write16(seg_lin(&c->cache_ss, c->sp), v);
}

static uint16_t pm_pop16(State286 *c)
{
	uint16_t v = cpu_read16(seg_lin(&c->cache_ss, c->sp));
	c->sp = (uint16_t)(c->sp + 2);
	return v;
}

/* ---- TSS (286, 44 bytes) ----
 * 0:link 2:sp0 4:ss0 6:sp1 8:ss1 10:sp2 12:ss2
 * 14:ip 16:flags 18:ax.. 34:es 36:cs 38:ss 40:ds 42:ldt
 */
#define TSS_SIZE 44u

static int tss_read_regs(State286 *c, uint32_t base)
{
	c->ip = cpu_read16(base + 14u);
	c->flags = FLAGS_NORM_PM(cpu_read16(base + 16u));
	c->ax = cpu_read16(base + 18u);
	c->cx = cpu_read16(base + 20u);
	c->dx = cpu_read16(base + 22u);
	c->bx = cpu_read16(base + 24u);
	c->sp = cpu_read16(base + 26u);
	c->bp = cpu_read16(base + 28u);
	c->si = cpu_read16(base + 30u);
	c->di = cpu_read16(base + 32u);
	return 0;
}

static void tss_write_regs(State286 *c, uint32_t base)
{
	cpu_write16(base + 14u, c->ip);
	cpu_write16(base + 16u, c->flags);
	cpu_write16(base + 18u, c->ax);
	cpu_write16(base + 20u, c->cx);
	cpu_write16(base + 22u, c->dx);
	cpu_write16(base + 24u, c->bx);
	cpu_write16(base + 26u, c->sp);
	cpu_write16(base + 28u, c->bp);
	cpu_write16(base + 30u, c->si);
	cpu_write16(base + 32u, c->di);
	cpu_write16(base + 34u, c->es);
	cpu_write16(base + 36u, c->cs);
	cpu_write16(base + 38u, c->ss);
	cpu_write16(base + 40u, c->ds);
	cpu_write16(base + 42u, c->ldtr);
}

static int switch_to_tss(State286 *c, uint16_t new_tr, int nested)
{
	uint32_t base, obase;
	uint16_t lim;
	uint8_t access;
	uint16_t old_tr;
	int err;
	uint16_t nes, ncs, nss, nds, nldt;

	err = cpu_read_descriptor(c, new_tr, &base, &lim, &access);
	if (err)
		return err;
	if ((access & AR_S) || (((access & AR_TYPE) != SYS_AVAIL_TSS16)
		&& ((access & AR_TYPE) != SYS_BUSY_TSS16)))
		return pmf(13, new_tr & 0xFFFC);
	if (lim < TSS_SIZE - 1u)
		return pmf(10, new_tr & 0xFFFC);	/* #TS */

	old_tr = c->tr;
	obase = c->cache_tr.base;

	/* save old task if we have a valid TR */
	if (c->cache_tr.valid && (old_tr & 0xFFFC))
	{
		tss_write_regs(c, obase);
		if (nested)
			cpu_write16(obase + 0u, new_tr);	/* back-link filled by nested */
		/* mark old TSS available if not nested */
		if (!nested)
		{
			uint8_t a = c->cache_tr.access;
			a = (uint8_t)((a & ~AR_TYPE) | SYS_AVAIL_TSS16);
			write_desc_byte(c, old_tr, 5, a);
		}
	}

	/* mark new TSS busy */
	{
		uint8_t a = (uint8_t)((access & ~AR_TYPE) | SYS_BUSY_TSS16);
		write_desc_byte(c, new_tr, 5, a);
		access = a;
	}

	c->tr = new_tr;
	c->cache_tr.sel = new_tr;
	c->cache_tr.base = base;
	c->cache_tr.limit = lim;
	c->cache_tr.access = access;
	c->cache_tr.valid = 1;

	tss_read_regs(c, base);
	nes = cpu_read16(base + 34u);
	ncs = cpu_read16(base + 36u);
	nss = cpu_read16(base + 38u);
	nds = cpu_read16(base + 40u);
	nldt = cpu_read16(base + 42u);

	if (nested)
		c->flags |= F_NT;
	else
		c->flags &= (uint16_t)~F_NT;

	/* LDT */
	if ((nldt & 0xFFFC) == 0)
	{
		c->ldtr = nldt;
		c->cache_ldtr.valid = 0;
	}
	else
	{
		uint32_t lb;
		uint16_t ll;
		uint8_t la;
		err = cpu_read_descriptor(c, nldt, &lb, &ll, &la);
		if (err || (la & AR_S) || ((la & AR_TYPE) != SYS_LDT))
			return pmf(10, nldt & 0xFFFC);
		c->ldtr = nldt;
		c->cache_ldtr.sel = nldt;
		c->cache_ldtr.base = lb;
		c->cache_ldtr.limit = ll;
		c->cache_ldtr.access = la;
		c->cache_ldtr.valid = 1;
	}

	err = cpu_load_seg(c, 1, ncs, 1);
	if (err)
		return err;
	err = cpu_load_seg(c, 2, nss, 0);
	if (err)
		return err;
	err = cpu_load_seg(c, 0, nes, 0);
	if (err)
		return err;
	err = cpu_load_seg(c, 3, nds, 0);
	if (err)
		return err;

	c->msw |= MSW_TS;
	c->hlt = 0;
	AT_ATTENTION();
	return 0;
}

static int gate_type(uint8_t access)
{
	return access & AR_TYPE;
}

/* CS/SS state before a control transfer: restored when it faults half way,
 * so the faulting instruction can be restarted (IP/SP: cpu_fault). */
typedef struct
{
	SegCache cs_c, ss_c;
	uint16_t cs, ss, sp, flags;
	uint8_t  cpl;
} PmSnap;

static void snap_take(const State286 *c, PmSnap *s)
{
	s->cs_c = c->cache_cs;
	s->ss_c = c->cache_ss;
	s->cs = c->cs;
	s->ss = c->ss;
	s->sp = c->sp;
	s->flags = c->flags;
	s->cpl = c->cpl;
}

static int snap_back(State286 *c, const PmSnap *s, int err)
{
	c->cache_cs = s->cs_c;
	c->cache_ss = s->ss_c;
	c->cs = s->cs;
	c->ss = s->ss;
	c->sp = s->sp;
	c->flags = s->flags;
	c->cpl = s->cpl;
	return err;
}

/* inner stack for privilege level dpl from the current TSS */
static int tss_stack(State286 *c, int dpl, uint16_t *nss, uint16_t *nsp)
{
	uint32_t o = 2u + 4u * (uint32_t)dpl;
	if (!c->cache_tr.valid)
		return pmf(10, c->tr & 0xFFFC);
	if (o + 3u > c->cache_tr.limit)
		return pmf(10, c->tr & 0xFFFC);
	*nsp = cpu_read16(c->cache_tr.base + o);
	*nss = cpu_read16(c->cache_tr.base + o + 2u);
	return 0;
}

/* switch to the stack of privilege dpl (CPL becomes dpl first: SS must
 * have DPL == RPL == new CPL) */
static int stack_switch(State286 *c, int dpl)
{
	uint16_t nss, nsp;
	int err = tss_stack(c, dpl, &nss, &nsp);
	if (err)
		return err;
	c->cpl = (uint8_t)dpl;
	err = cpu_load_seg(c, 2, nss, 0);
	if (err)
		return pmf(err == 12 ? 12 : 10, nss & 0xFFFC);	/* #TS / #SS(sel) */
	c->sp = nsp;
	return 0;
}

/*
 * Interrupt / exception through the IDT. is_int_insn: INT n / INT3 / INTO
 * (gate DPL checked against CPL); 0 for hardware IRQs and exceptions
 * (error codes then carry EXT). Nothing is changed when it fails.
 */
int cpu_pm_interrupt_err(State286 *c, int int_num, int is_int_insn,
	int has_err, uint16_t errcode)
{
	uint16_t vcode = (uint16_t)((unsigned)int_num * 8u + 2u + (is_int_insn ? 0u : 1u));
	uint32_t gate_ea;
	uint8_t d[8];
	uint16_t off, sel;
	uint8_t access;
	int i, err, dpl, typ, new_dpl;
	uint16_t old_flags, old_cs, old_ip, old_ss, old_sp;
	uint32_t cb;
	uint16_t cl;
	uint8_t ca;
	PmSnap s;

	pm_err = 0;
	if ((uint32_t)int_num * 8u + 7u > (uint32_t)c->idtr_limit)
		return pmf(13, vcode);
	gate_ea = c->idtr_base + (uint32_t)int_num * 8u;
	for (i = 0; i < 8; i++)
		d[i] = cpu_read8(gate_ea + (uint32_t)i);

	off = (uint16_t)(d[0] | ((uint16_t)d[1] << 8));
	sel = (uint16_t)(d[2] | ((uint16_t)d[3] << 8));
	access = d[5];
	typ = gate_type(access);
	dpl = (access & AR_DPL) >> 5;

	if ((access & AR_S) || (typ != SYS_TASK_GATE && typ != SYS_INT_GATE16
		&& typ != SYS_TRAP_GATE16))
		return pmf(13, vcode);
	if (is_int_insn && c->cpl > dpl)
		return pmf(13, vcode);
	if (!(access & AR_PRESENT))
		return pmf(11, vcode);

	if (typ == SYS_TASK_GATE)
	{
		err = switch_to_tss(c, sel, 1);
		if (!err && has_err)
			pm_push16(c, errcode);
		return err;
	}

	/* target code segment */
	err = cpu_read_descriptor(c, sel, &cb, &cl, &ca);
	if (err)
		return err;
	if (!(ca & AR_S) || !(ca & AR_CODE))
		return pmf(13, sel & 0xFFFC);
	new_dpl = (ca & AR_EC) ? c->cpl : (ca & AR_DPL) >> 5;
	if (new_dpl > c->cpl)
		return pmf(13, sel & 0xFFFC);
	if (off > cl)
		return pmf(13, 0);

	snap_take(c, &s);
	old_flags = c->flags;
	old_cs = c->cs;
	old_ip = c->ip;
	old_ss = c->ss;
	old_sp = c->sp;
	if (new_dpl < c->cpl)
	{
		err = stack_switch(c, new_dpl);
		if (err)
			return snap_back(c, &s, err);
		pm_push16(c, old_ss);
		pm_push16(c, old_sp);
	}
	pm_push16(c, FLAGS_NORM_PM(old_flags));
	pm_push16(c, old_cs);
	pm_push16(c, old_ip);
	if (has_err)
		pm_push16(c, errcode);

	c->cpl = (uint8_t)new_dpl;
	err = cpu_load_seg(c, 1, (uint16_t)((sel & 0xFFFC) | (uint16_t)new_dpl), 1);
	if (err)
		return snap_back(c, &s, err);
	c->ip = off;
	c->flags &= ~(F_TF | F_NT);
	if (typ == SYS_INT_GATE16)
		c->flags &= ~F_IF;
	c->hlt = 0;
	AT_ATTENTION();
	return 0;
}

int cpu_pm_interrupt(State286 *c, int int_num, int is_int_insn)
{
	return cpu_pm_interrupt_err(c, int_num, is_int_insn, 0, 0);
}

int cpu_exception(State286 *c, int exc, uint16_t errcode)
{
	int has_err;
	int first_delivery_err;

	if (!cpu_in_pm(c))
	{
		extern void GenInterrupt286(int int_num);
		GenInterrupt286(exc);
		return 0;
	}
	/* 286: #DF(8), #TS(10), #NP(11), #SS(12), #GP(13) push an error code */
	has_err = (exc == 8 || (exc >= 10 && exc <= 13));
	first_delivery_err = cpu_pm_interrupt_err(c, exc, 0, has_err, errcode);
	if (first_delivery_err == 0)
		return 0;
	/* fault while delivering: double fault */
	if (exc != 8)
	{
		if (cpu_pm_interrupt_err(c, 8, 0, 1, 0) == 0)
			return 0;
	}
	/* fault while delivering #DF: shutdown; the AT board turns the
	 * shutdown cycle into a CPU reset (CMOS 0Fh decides what follows) */
	AT_Shutdown();
	c->hlt = 1;
	return 8;
}

int cpu_far_jmp(State286 *c, uint16_t dest_sel, uint16_t new_ip, int is_call)
{
	uint8_t d[8];
	uint32_t base;
	uint16_t limit;
	uint8_t access;
	int err;
	int typ;
	int dpl;
	int rpl;
	uint16_t old_cs = c->cs, old_ip = c->ip;
	PmSnap s;

	if (!cpu_in_pm(c))
	{
		if (is_call)
		{
			pm_push16(c, c->cs);
			pm_push16(c, c->ip);
		}
		cpu_set_seg_real(c, 1, dest_sel);
		c->ip = new_ip;
		return 0;
	}

	pm_err = 0;
	err = read_desc_raw(c, dest_sel, d);
	if (err)
		return err;
	parse_desc(d, &base, &limit, &access);
	typ = gate_type(access);
	dpl = (access & AR_DPL) >> 5;
	rpl = dest_sel & 3;
	snap_take(c, &s);

	/* code segment */
	if ((access & AR_S) && (access & AR_CODE))
	{
		err = cpu_load_seg(c, 1, dest_sel, 1);
		if (err)
			return snap_back(c, &s, err);
		if (new_ip > c->cache_cs.limit)
			return snap_back(c, &s, pmf(13, 0));
		if (is_call)
		{
			pm_push16(c, old_cs);
			pm_push16(c, old_ip);
		}
		c->ip = new_ip;
		return 0;
	}

	if (access & AR_S)
		return pmf(13, dest_sel & 0xFFFC);	/* data segment */
	if (typ != SYS_CALL_GATE && typ != SYS_TASK_GATE
		&& typ != SYS_AVAIL_TSS16)
		return pmf(13, dest_sel & 0xFFFC);
	if (c->cpl > dpl || rpl > dpl)
		return pmf(13, dest_sel & 0xFFFC);
	if (!(access & AR_PRESENT))
		return pmf(11, dest_sel & 0xFFFC);

	/* call gate */
	if (typ == SYS_CALL_GATE)
	{
		uint16_t gate_sel = (uint16_t)(d[2] | ((uint16_t)d[3] << 8));
		uint16_t gate_off = (uint16_t)(d[0] | ((uint16_t)d[1] << 8));
		uint8_t wc = d[4] & 0x1F;
		uint32_t cb;
		uint16_t cl;
		uint8_t ca;
		int dest_dpl;
		uint16_t params[31];
		int i;

		err = cpu_read_descriptor(c, gate_sel, &cb, &cl, &ca);
		if (err)
			return err;
		if (!(ca & AR_S) || !(ca & AR_CODE))
			return pmf(13, gate_sel & 0xFFFC);
		dest_dpl = (ca & AR_EC) ? c->cpl : (ca & AR_DPL) >> 5;
		if (dest_dpl > c->cpl || (!is_call && dest_dpl != c->cpl))
			return pmf(13, gate_sel & 0xFFFC);
		if (gate_off > cl)
			return pmf(13, 0);

		if (is_call && dest_dpl < c->cpl)
		{
			uint16_t old_ss = c->ss, old_sp = c->sp;
			for (i = 0; i < (int)wc; i++)
				params[i] = cpu_read16(seg_lin(&c->cache_ss,
					(uint16_t)(c->sp + (uint16_t)(i * 2))));
			err = stack_switch(c, dest_dpl);
			if (err)
				return snap_back(c, &s, err);
			pm_push16(c, old_ss);
			pm_push16(c, old_sp);
			for (i = (int)wc - 1; i >= 0; i--)
				pm_push16(c, params[i]);
		}
		if (is_call)
		{
			pm_push16(c, old_cs);
			pm_push16(c, old_ip);
		}
		c->cpl = (uint8_t)dest_dpl;
		err = cpu_load_seg(c, 1, (uint16_t)((gate_sel & 0xFFFC) | (uint16_t)dest_dpl), 1);
		if (err)
			return snap_back(c, &s, err);
		c->ip = gate_off;
		return 0;
	}

	/* task gate / TSS */
	if (typ == SYS_TASK_GATE)
		return switch_to_tss(c, (uint16_t)(d[2] | ((uint16_t)d[3] << 8)), is_call);
	return switch_to_tss(c, dest_sel, is_call);
}

int cpu_far_ret(State286 *c, uint16_t pop_extra, int is_iret)
{
	uint16_t nip, ncs, nfl;
	uint16_t nss = 0, nsp = 0;
	int err;
	int outer;
	PmSnap s;

	if (!cpu_in_pm(c))
	{
		nip = pm_pop16(c);
		ncs = pm_pop16(c);
		if (is_iret)
		{
			nfl = pm_pop16(c);
			c->flags = FLAGS_NORM_RM(nfl);
		}
		cpu_set_seg_real(c, 1, ncs);
		c->ip = nip;
		c->sp = (uint16_t)(c->sp + pop_extra);
		AT_ATTENTION();
		return 0;
	}

	pm_err = 0;
	/* Nested task IRET */
	if (is_iret && (c->flags & F_NT))
	{
		uint16_t back;
		if (!c->cache_tr.valid)
			return pmf(10, c->tr & 0xFFFC);
		back = cpu_read16(c->cache_tr.base + 0u);
		return switch_to_tss(c, back, 0);
	}

	snap_take(c, &s);
	nip = pm_pop16(c);
	ncs = pm_pop16(c);
	if (is_iret)
		nfl = pm_pop16(c);
	else
		nfl = c->flags;

	if ((ncs & 3) < c->cpl)
		return snap_back(c, &s, pmf(13, ncs & 0xFFFC));	/* return to inner ring */
	outer = ((ncs & 3) > c->cpl);
	if (outer)
	{
		c->sp = (uint16_t)(c->sp + pop_extra);	/* RET n: parameters on the inner stack */
		nsp = pm_pop16(c);
		nss = pm_pop16(c);
	}

	c->cpl = (uint8_t)(ncs & 3);			/* RET/IRET: CPL = RPL of the new CS */
	err = cpu_load_seg(c, 1, ncs, 1);
	if (err)
		return snap_back(c, &s, err);
	if (nip > c->cache_cs.limit)
		return snap_back(c, &s, pmf(13, 0));
	if (outer)
	{
		err = cpu_load_seg(c, 2, nss, 0);	/* CPL is the outer one now */
		if (err)
			return snap_back(c, &s, err);
		c->sp = (uint16_t)(nsp + pop_extra);	/* RET n: and on the outer stack */
	}
	c->ip = nip;
	if (is_iret)
	{
		uint16_t mask = 0x4DD5u;	/* CF PF AF ZF SF TF DF OF NT */
		if (s.cpl == 0)
			mask |= F_IOPL;
		if (s.cpl <= ((s.flags & F_IOPL) >> 12))
			mask |= F_IF;
		c->flags = FLAGS_NORM_PM((s.flags & ~mask) | (nfl & mask));
	}
	if (outer)
	{
		/* null DS/ES that the outer ring may not use */
		SegCache *sc[2] = { &c->cache_es, &c->cache_ds };
		int idx[2] = { 0, 3 };
		int k;
		for (k = 0; k < 2; k++)
		{
			uint8_t a = sc[k]->access;
			int ddpl = (a & AR_DPL) >> 5;
			int conf_code = (a & AR_CODE) && (a & AR_EC);
			if (sc[k]->valid && !conf_code && ddpl < c->cpl)
				(void)cpu_load_seg(c, idx[k], 0, 0);
		}
	}
	else
		c->sp = (uint16_t)(c->sp + pop_extra);
	AT_ATTENTION();
	return 0;
}

/* ---- LOADALL 0F05: 102 bytes at physical 000800h ---- */
void cpu_loadall(State286 *c)
{
	const uint32_t base = 0x800u;
	uint16_t msw;

	if (cpu_in_pm(c) && c->cpl != 0)
	{
		(void)cpu_exception(c, 13, 0);
		return;
	}

	msw = cpu_read16(base + 0x06u);
	c->tr = cpu_read16(base + 0x16u);
	c->flags = cpu_read16(base + 0x18u);
	c->ip = cpu_read16(base + 0x1Au);
	c->ldtr = cpu_read16(base + 0x1Cu);
	c->ds = cpu_read16(base + 0x1Eu);
	c->ss = cpu_read16(base + 0x20u);
	c->cs = cpu_read16(base + 0x22u);
	c->es = cpu_read16(base + 0x24u);
	c->di = cpu_read16(base + 0x26u);
	c->si = cpu_read16(base + 0x28u);
	c->bp = cpu_read16(base + 0x2Au);
	c->sp = cpu_read16(base + 0x2Cu);
	c->bx = cpu_read16(base + 0x2Eu);
	c->dx = cpu_read16(base + 0x30u);
	c->cx = cpu_read16(base + 0x32u);
	c->ax = cpu_read16(base + 0x34u);

	load_cache6(&c->cache_es, c->es, base + 0x36u);
	load_cache6(&c->cache_cs, c->cs, base + 0x3Cu);
	load_cache6(&c->cache_ss, c->ss, base + 0x42u);
	load_cache6(&c->cache_ds, c->ds, base + 0x48u);
	load_dtr6(base + 0x4Eu, &c->gdtr_base, &c->gdtr_limit);
	load_cache6(&c->cache_ldtr, c->ldtr, base + 0x54u);
	load_dtr6(base + 0x5Au, &c->idtr_base, &c->idtr_limit);
	load_cache6(&c->cache_tr, c->tr, base + 0x60u);

	/* Soft-emu: honour PE from table (needed by HIMEM / DOSX / Win3).
	 * Real Intel silicon refused to clear PE via LOADALL; we allow it. */
	c->msw = msw;
	if (cpu_in_pm(c))
	{
		c->flags = FLAGS_NORM_PM(c->flags);
		c->cpl = (uint8_t)((c->cache_cs.access & AR_DPL) >> 5);
	}
	else
	{
		c->flags = FLAGS_NORM_RM(c->flags);
		c->cpl = 0;
		/* unreal: keep loaded caches even in "real" MSW */
	}
	c->hlt = 0;
	AT_ATTENTION();
}

/* ---- ModR/M EA for 0F group ---- */
static uint32_t pm_calc_ea(State286 *c, uint8_t modrm, int *cy)
{
	int mod = (modrm >> 6) & 3;
	int rm = modrm & 7;
	int16_t disp = 0;
	uint16_t off = 0;
	int uses_bp = 0;
	SegCache *sc;

	if (mod == 3)
		return 0;
	if (mod == 1)
	{
		disp = (int8_t)cpu_read8(seg_lin(&c->cache_cs, c->ip));
		c->ip++;
	}
	else if (mod == 2 || (mod == 0 && rm == 6))
	{
		disp = (int16_t)cpu_read16(seg_lin(&c->cache_cs, c->ip));
		c->ip = (uint16_t)(c->ip + 2);
	}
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

	if (c->seg_override >= 0)
		sc = cpu_seg_cache(c, c->seg_override);
	else if (uses_bp)
		sc = &c->cache_ss;
	else
		sc = &c->cache_ds;

	if (cy)
		*cy += (mod == 0 && rm == 6) ? 6 : 8;
	return seg_lin(sc, off);
}

static uint16_t *reg16_ptr(State286 *c, int i)
{
	switch (i & 7)
	{
		case 0: return &c->ax;
		case 1: return &c->cx;
		case 2: return &c->dx;
		case 3: return &c->bx;
		case 4: return &c->sp;
		case 5: return &c->bp;
		case 6: return &c->si;
		default: return &c->di;
	}
}

/*
 * LAR / LSL / VERR / VERW: descriptor read without the present check
 * (Windows marks discarded segments not-present and asks with LAR).
 * kind: 0 LAR, 1 LSL, 2 VERR, 3 VERW. Returns 1 (ZF=1) when allowed.
 */
static int desc_probe(State286 *c, uint16_t sel, int kind, uint8_t *access, uint16_t *limit)
{
	uint8_t d[8];
	uint32_t base;
	int dpl, rpl, typ;
	uint16_t save = pm_err;
	if (read_desc_raw(c, sel, d))
	{
		pm_err = save;
		return 0;
	}
	parse_desc(d, &base, limit, access);
	dpl = (*access & AR_DPL) >> 5;
	rpl = sel & 3;
	typ = *access & AR_TYPE;
	if (!(*access & AR_S))
	{
		if (kind >= 2)
			return 0;
		if (kind == 0 && !(typ >= SYS_AVAIL_TSS16 && typ <= SYS_TASK_GATE))
			return 0;
		if (kind == 1 && !(typ >= SYS_AVAIL_TSS16 && typ <= SYS_BUSY_TSS16))
			return 0;
	}
	else if (kind == 2 && (*access & AR_CODE) && !(*access & AR_RW))
		return 0;			/* execute-only code */
	else if (kind == 3 && ((*access & AR_CODE) || !(*access & AR_RW)))
		return 0;			/* not writable data */
	if ((*access & AR_S) && (*access & AR_CODE) && (*access & AR_EC))
		return 1;			/* conforming code: no privilege check */
	return dpl >= c->cpl && dpl >= rpl;
}

int cpu_exec_0f(State286 *c, int *cycles_out)
{
	uint8_t op2;
	uint8_t modrm;
	int cy = 0;
	int err;
	uint32_t ea;
	uint16_t lim;
	uint32_t base;
	uint8_t access;
	uint16_t sel;

	pm_err = 0;
	op2 = cpu_read8(seg_lin(&c->cache_cs, c->ip));
	c->ip++;

	switch (op2)
	{
		case 0x00:	/* SLDT / STR / LLDT / LTR / VERR / VERW */
			modrm = cpu_read8(seg_lin(&c->cache_cs, c->ip));
			c->ip++;
			{
				int which = (modrm >> 3) & 7;
				int is_reg = ((modrm >> 6) & 3) == 3;
				if (which == 0)
				{
					if (is_reg)
						*reg16_ptr(c, modrm & 7) = c->ldtr;
					else
						cpu_write16(pm_calc_ea(c, modrm, &cy), c->ldtr);
				}
				else if (which == 1)
				{
					if (is_reg)
						*reg16_ptr(c, modrm & 7) = c->tr;
					else
						cpu_write16(pm_calc_ea(c, modrm, &cy), c->tr);
				}
				else if (which == 2)
				{
					sel = is_reg ? *reg16_ptr(c, modrm & 7)
						: cpu_read16(pm_calc_ea(c, modrm, &cy));
					if ((sel & 0xFFFC) == 0)
					{
						c->ldtr = sel;
						c->cache_ldtr.valid = 0;
					}
					else
					{
						err = cpu_read_descriptor(c, sel, &base, &lim, &access);
						if (err || (access & AR_S) || ((access & AR_TYPE) != SYS_LDT))
						{
							*cycles_out = 11 + cy;
							return err ? err : 13;
						}
						c->ldtr = sel;
						c->cache_ldtr.sel = sel;
						c->cache_ldtr.base = base;
						c->cache_ldtr.limit = lim;
						c->cache_ldtr.access = access;
						c->cache_ldtr.valid = 1;
					}
				}
				else if (which == 3)
				{
					sel = is_reg ? *reg16_ptr(c, modrm & 7)
						: cpu_read16(pm_calc_ea(c, modrm, &cy));
					err = cpu_read_descriptor(c, sel, &base, &lim, &access);
					if (err || (access & AR_S) ||
						(((access & AR_TYPE) != SYS_AVAIL_TSS16) &&
						 ((access & AR_TYPE) != SYS_BUSY_TSS16)))
					{
						*cycles_out = 11 + cy;
						return err ? err : 13;
					}
					/* mark busy */
					access = (uint8_t)((access & ~AR_TYPE) | SYS_BUSY_TSS16);
					write_desc_byte(c, sel, 5, access);
					c->tr = sel;
					c->cache_tr.sel = sel;
					c->cache_tr.base = base;
					c->cache_tr.limit = lim;
					c->cache_tr.access = access;
					c->cache_tr.valid = 1;
				}
				else if (which == 4 || which == 5)
				{
					sel = is_reg ? *reg16_ptr(c, modrm & 7)
						: cpu_read16(pm_calc_ea(c, modrm, &cy));
					c->flags &= ~F_ZF;
					if (desc_probe(c, sel, which == 4 ? 2 : 3, &access, &lim))
						c->flags |= F_ZF;
				}
			}
			*cycles_out = 11 + cy;
			return 0;

		case 0x01:
			modrm = cpu_read8(seg_lin(&c->cache_cs, c->ip));
			c->ip++;
			{
				int which = (modrm >> 3) & 7;
				int is_reg = ((modrm >> 6) & 3) == 3;
				if (which == 0)
				{
					ea = pm_calc_ea(c, modrm, &cy);
					cpu_store_dtr(c, ea, c->gdtr_limit, c->gdtr_base);
				}
				else if (which == 1)
				{
					ea = pm_calc_ea(c, modrm, &cy);
					cpu_store_dtr(c, ea, c->idtr_limit, c->idtr_base);
				}
				else if (which == 2)
				{
					if (is_reg)
					{
						*cycles_out = 11;
						return 6;
					}
					ea = pm_calc_ea(c, modrm, &cy);
					cpu_load_dtr(c, ea, &c->gdtr_limit, &c->gdtr_base);
				}
				else if (which == 3)
				{
					if (is_reg)
					{
						*cycles_out = 11;
						return 6;
					}
					ea = pm_calc_ea(c, modrm, &cy);
					cpu_load_dtr(c, ea, &c->idtr_limit, &c->idtr_base);
				}
				else if (which == 4)
				{
					if (is_reg)
						*reg16_ptr(c, modrm & 7) = c->msw;
					else
						cpu_write16(pm_calc_ea(c, modrm, &cy), c->msw);
				}
				else if (which == 6)
				{
					uint16_t v = is_reg ? *reg16_ptr(c, modrm & 7)
						: cpu_read16(pm_calc_ea(c, modrm, &cy));
					c->msw = (uint16_t)((c->msw & MSW_PE) |
						(v & (MSW_PE | MSW_MP | MSW_EM | MSW_TS)));
				}
			}
			*cycles_out = 11 + cy;
			return 0;

		case 0x02:
			modrm = cpu_read8(seg_lin(&c->cache_cs, c->ip));
			c->ip++;
			{
				int is_reg = ((modrm >> 6) & 3) == 3;
				sel = is_reg ? *reg16_ptr(c, modrm & 7)
					: cpu_read16(pm_calc_ea(c, modrm, &cy));
				c->flags &= ~F_ZF;
				if (desc_probe(c, sel, 0, &access, &lim))
				{
					*reg16_ptr(c, (modrm >> 3) & 7) =
						(uint16_t)((uint16_t)access << 8);
					c->flags |= F_ZF;
				}
			}
			*cycles_out = 14 + cy;
			return 0;

		case 0x03:
			modrm = cpu_read8(seg_lin(&c->cache_cs, c->ip));
			c->ip++;
			{
				int is_reg = ((modrm >> 6) & 3) == 3;
				sel = is_reg ? *reg16_ptr(c, modrm & 7)
					: cpu_read16(pm_calc_ea(c, modrm, &cy));
				c->flags &= ~F_ZF;
				if (desc_probe(c, sel, 1, &access, &lim))
				{
					*reg16_ptr(c, (modrm >> 3) & 7) = lim;
					c->flags |= F_ZF;
				}
			}
			*cycles_out = 14 + cy;
			return 0;

		case 0x05:	/* LOADALL — undocumented, critical for HIMEM/DOSX/Win3 */
			if (cpu_in_pm(c) && c->cpl != 0)
			{
				*cycles_out = 3;
				return 13;
			}
			cpu_loadall(c);
			*cycles_out = 195;
			return 0;

		case 0x06:
			c->msw &= (uint16_t)~MSW_TS;
			*cycles_out = 2;
			return 0;

		default:
			*cycles_out = 3;
			/* All unimplemented 0F opcodes are undefined on an 80286.
			 * Windows probes the processor with 0F FF and expects #UD/INT 6;
			 * treating it as a NOP loses the probe's control flow and later
			 * corrupts the protected-mode shutdown return. */
			return 6;
	}
}
