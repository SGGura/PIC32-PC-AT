#ifndef I286_PM_H
#define I286_PM_H

#include "i286.h"

/* Segment register index: 0=ES 1=CS 2=SS 3=DS — inline for hot MOV/POP seg. */
static inline __attribute__((always_inline)) SegCache *cpu_seg_cache(State286 *c, int idx)
{
	switch (idx & 3)
	{
		case 0: return &c->cache_es;
		case 1: return &c->cache_cs;
		case 2: return &c->cache_ss;
		default: return &c->cache_ds;
	}
}

/* Real-mode cache fill: base = sel<<4, limit=FFFF. Inlined — DOS does this often. */
static inline __attribute__((always_inline)) void cpu_set_seg_real(State286 *c, int idx, uint16_t sel)
{
	SegCache *sc = cpu_seg_cache(c, idx);
	sc->sel = sel;
	/* Do not truncate to 20 bits here.  The A20 mask is applied by the
	 * memory access path, so real-mode SS:SP can legitimately address the
	 * HMA after an 80286 protected-mode reset. */
	sc->base = ((uint32_t)sel << 4) & 0xFFFFFFu;
	sc->limit = 0xFFFFu;
	if ((idx & 3) == 1)
		sc->access = (uint8_t)(AR_PRESENT | AR_S | AR_CODE | AR_RW);
	else
		sc->access = (uint8_t)(AR_PRESENT | AR_S | AR_RW);
	sc->valid = 1;
	switch (idx & 3)
	{
		case 0: c->es = sel; break;
		case 1: c->cs = sel; break;
		case 2: c->ss = sel; break;
		default: c->ds = sel; break;
	}
}

/* Error code for the exception the last failing PM helper returned:
 * the selector (RPL bits 0, bit 1 = IDT, bit 0 = EXT) or 0. */
extern uint16_t pm_err;

/* Reload hidden descriptor from selector. Returns 0 on success, else
 * exception number (typically 13=#GP, 11=#NP, 12=#SS); error code in pm_err. */
int cpu_load_seg(State286 *c, int idx, uint16_t sel, int is_jmp_cs);

void cpu_init_real_caches(State286 *c);

void cpu_load_dtr(State286 *c, uint32_t ea, uint16_t *limit, uint32_t *base);
void cpu_store_dtr(State286 *c, uint32_t ea, uint16_t limit, uint32_t base);

int cpu_read_descriptor(State286 *c, uint16_t sel,
	uint32_t *base, uint16_t *limit, uint8_t *access);

/* Deliver an exception (pushes error code when needed). A fault while
 * delivering → #DF; a fault while delivering #DF → shutdown (CPU reset,
 * as the AT board does). Does not restore IP: see cpu_fault in i286.c. */
int cpu_exception(State286 *c, int exc, uint16_t errcode);

/* Protected-mode interrupt / exception via IDT. */
int cpu_pm_interrupt(State286 *c, int int_num, int is_int_insn);
int cpu_pm_interrupt_err(State286 *c, int int_num, int is_int_insn, int has_err, uint16_t errcode);

/* Far control transfer helpers (CALL/JMP/RET/IRET) — gates & TSS. */
int cpu_far_jmp(State286 *c, uint16_t new_cs, uint16_t new_ip, int is_call);
int cpu_far_ret(State286 *c, uint16_t pop_extra, int is_iret);

int cpu_check_limit(State286 *c, const SegCache *sc, uint16_t off, int write);

/* 0F-prefix: PM system ops + LOADALL (0F05). */
int cpu_exec_0f(State286 *c, int *cycles_out);

/* 286 LOADALL from physical 000800h (102 bytes). */
void cpu_loadall(State286 *c);

#endif
