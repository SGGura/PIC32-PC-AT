#ifndef I286_H
#define I286_H

#include <stdint.h>
#include <stdbool.h>

/* FLAGS */
#define F_CF   0x0001u
#define F_PF   0x0004u
#define F_AF   0x0010u
#define F_ZF   0x0040u
#define F_SF   0x0080u
#define F_TF   0x0100u
#define F_IF   0x0200u
#define F_DF   0x0400u
#define F_OF   0x0800u
#define F_IOPL 0x3000u
#define F_NT   0x4000u

/* 80286 real mode: bits 12..15 always read as 0; bit 1 always 1.
 * In protected mode IOPL/NT are writable (still bit1=1). */
#define FLAGS_VALID_RM  0x0FD5u
#define FLAGS_VALID_PM  0x7FD5u
#define FLAGS_FIXED     0x0002u
#define FLAGS_NORM_RM(f) ((uint16_t)(((f) & FLAGS_VALID_RM) | FLAGS_FIXED))
#define FLAGS_NORM_PM(f) ((uint16_t)(((f) & FLAGS_VALID_PM) | FLAGS_FIXED))
#define FLAGS_NORM(f)    FLAGS_NORM_RM(f)

/* MSW / CR0 low word */
#define MSW_PE 0x0001u
#define MSW_MP 0x0002u
#define MSW_EM 0x0004u
#define MSW_TS 0x0008u

/* Access-rights byte (descriptor) */
#define AR_ACCESSED 0x01u
#define AR_RW       0x02u	/* data writable / code readable */
#define AR_EC       0x04u	/* expand-down / conforming */
#define AR_CODE     0x08u
#define AR_S        0x10u	/* 1 = code/data, 0 = system */
#define AR_DPL      0x60u
#define AR_PRESENT  0x80u
#define AR_TYPE     0x0Fu

typedef struct SegCache
{
	uint16_t sel;
	uint32_t base;		/* 24-bit physical base */
	uint16_t limit;
	uint8_t  access;
	uint8_t  valid;
} SegCache;

typedef struct State286
{
	uint16_t ax, cx, dx, bx;
	uint16_t sp, bp, si, di;
	uint16_t es, cs, ss, ds;
	uint16_t ip;
	uint16_t flags;

	SegCache cache_es, cache_cs, cache_ss, cache_ds;
	SegCache cache_ldtr, cache_tr;

	uint32_t gdtr_base;
	uint16_t gdtr_limit;
	uint32_t idtr_base;
	uint16_t idtr_limit;
	uint16_t ldtr;
	uint16_t tr;
	uint16_t msw;		/* PE/MP/EM/TS */
	uint8_t  cpl;		/* current privilege level 0..3 */

	uint8_t  *memory;		/* fast internal part of conventional RAM */
	uint32_t mem_internal;	/* bytes in MCU RAM (low addresses) */
	uint32_t mem_size;		/* total conventional RAM (typ. 640 KB) */
	uint8_t  use_psram;		/* high part [mem_internal .. mem_size) in APS6404L */
	uint8_t  *cga;			/* B8000 mirror, 16 KB (always internal) */
	const uint8_t *bios;	/* F0000..FFFFF image */
	uint32_t bios_size;
	uint8_t  hlt;
	int8_t   seg_override;	/* -1 none, 0 ES .. 3 DS */
	uint8_t  rep_mode;		/* 0 none, 1 REPZ/REPE, 2 REPNZ/REPNE */
	uint8_t  int_shadow;	/* 1 after MOV/POP SS, STI: no IRQ before next insn */
	uint8_t  a20_enabled;	/* AT A20 gate (1 = full 24-bit) */
	uint32_t cycles;
} State286;

#define cpu_in_pm(c)  (((c)->msw & MSW_PE) != 0)

/* Hybrid conventional RAM: low in MCU, high in PSRAM. */
State286 *Init286_Hybrid(uint32_t internal_bytes, uint32_t total_bytes);

extern State286 *cpu286;

uint8_t  cpu_read8(uint32_t addr);
uint16_t cpu_read16(uint32_t addr);
void     cpu_write8(uint32_t addr, uint8_t v);
void     cpu_write16(uint32_t addr, uint16_t v);

uint8_t  cpu_in8(uint16_t port);
void     cpu_out8(uint16_t port, uint8_t v);

State286 *Init286(uint32_t ram_size);
void Reset286(State286 *cpu);
/* Leave 286 protected mode for the AT shutdown-return path.  Unlike a
 * power-on reset this preserves RAM and the register frame that BIOS will
 * restore from the caller's stack. */
void cpu_leave_pm_for_shutdown(State286 *cpu);
int  Emulate_286(void);
/* n instructions; AT_Tick() whenever at_attention is raised (main loop) */
void Run_286(int n);
void GenInterrupt286(int int_num);
/* hardware IRQ: no gate DPL check in protected mode */
void GenHwInterrupt286(int int_num);
/* Update A20 gate + hot-path address mask (port 92h / keyboard ctrl). */
void cpu_set_a20(int enable);
/* Guest linear block copy through the CPU's memory caches (INT 15h AH=87h). */
void cpu_block_copy(uint32_t dst, uint32_t src, uint32_t n);

/* Real-mode linear address.  A20 controls the wrap at 1 MB, not segment
 * loading: with A20 enabled a real-mode segment can address the HMA. */
static inline uint32_t seg_phys(uint16_t seg, uint16_t off)
{
	uint32_t a = ((uint32_t)seg << 4) + (uint32_t)off;
	return a & ((cpu286 && cpu286->a20_enabled) ? 0xFFFFFFu : 0xFFFFFu);
}

/* Linear address from a loaded segment cache (24-bit). */
uint8_t *cpu_host_block(uint32_t lin, uint32_t n);	/* MCU RAM or NULL */

static inline uint32_t seg_lin(const SegCache *sc, uint16_t off)
{
	return (sc->base + (uint32_t)off) & 0xFFFFFFu;
}

#endif
