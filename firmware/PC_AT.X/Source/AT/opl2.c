/* Simplified YM3812 (OPL2) for the Sound Blaster / AdLib emulation.
 *
 * Log-sin and exp tables as in the chip (out = exp(logsin(phase) + att)),
 * so an operator costs two table lookups and no multiplications.
 * Cheaper than the chip, by design:
 *  - 11025 Hz instead of 49716 Hz;
 *  - envelope, tremolo and vibrato are stepped every OPL_ENVDIV samples;
 *  - vibrato shifts the phase once per step instead of the per-sample step;
 *  - silent channels cost nothing (skipped).
 * Python model with the same arithmetic: Soft/DEMO/SBTEST/opl2_model.py */

#include <stdint.h>
#include <string.h>
#include "sblaster.h"
#if SB_FM
#include "opl2.h"
#include "opl2_tab.h"

enum { EG_OFF, EG_ATT, EG_DEC, EG_SUS, EG_REL };

typedef struct
{
	uint32_t phase;		/* 2^32 = one cycle */
	uint32_t inc;
	uint16_t env;		/* attenuation, 9.7 fixed point */
	uint16_t att;		/* (env + TL + KSL + AM) << 3, used per sample */
	uint16_t tll;		/* TL*4 + KSL, 9-bit units */
	uint8_t  state;
	uint8_t  key;		/* bit0 channel KON, bit1 rhythm */
	uint8_t  r20, r40, r60, r80, wf;
	int16_t  o0, o1;	/* last two outputs (modulator feedback) */
} op_t;

static op_t op[18];
static struct { uint8_t a0, b0, c0, ksv; } ch[9];
static uint8_t r01, r08, rbd;
static uint16_t am_cnt, vib_cnt;
static uint32_t noise = 1;

static const uint8_t mul2[16] = { 1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30 };
/* register offset 00..15 -> slot, 0xFF = none */
static const uint8_t slot_of[24] =
{
	0, 1, 2, 3, 4, 5, 0xFF, 0xFF, 6, 7, 8, 9, 10, 11, 0xFF, 0xFF,
	12, 13, 14, 15, 16, 17, 0xFF, 0xFF
};
/* slot -> channel */
static const uint8_t ch_of[18] = { 0, 1, 2, 0, 1, 2, 3, 4, 5, 3, 4, 5, 6, 7, 8, 6, 7, 8 };

#define MOD_SLOT(c)	((uint8_t)(((c) / 3u) * 6u + (c) % 3u))

static void op_freq(uint8_t s)
{
	op_t *o = &op[s];
	uint8_t c = ch_of[s];
	uint32_t fnum = ch[c].a0 | ((uint32_t)(ch[c].b0 & 3u) << 8);
	uint32_t block = (ch[c].b0 >> 2) & 7u;
	int32_t k;

	o->inc = (uint32_t)((uint64_t)(fnum << block) * mul2[o->r20 & 15u] * OPL_INC_K);
	k = ((int32_t)opl_kslrom[fnum >> 6] << 2) - ((int32_t)(8u - block) << 5);
	if (k < 0)
		k = 0;
	{
		static const uint8_t kshift[4] = { 8, 1, 2, 0 };
		o->tll = (uint16_t)(((o->r40 & 63u) << 2) + ((uint32_t)k >> kshift[o->r40 >> 6]));
	}
}

static void ch_freq(uint8_t c)
{
	uint32_t fnum = ch[c].a0 | ((uint32_t)(ch[c].b0 & 3u) << 8);
	uint32_t block = (ch[c].b0 >> 2) & 7u;
	uint32_t fbit = (r08 & 0x40) ? (fnum >> 8) & 1u : (fnum >> 9) & 1u;
	uint8_t m = MOD_SLOT(c);
	ch[c].ksv = (uint8_t)((block << 1) | fbit);
	op_freq(m);
	op_freq((uint8_t)(m + 3u));
}

static void set_key(uint8_t s, uint8_t mask, int on)
{
	op_t *o = &op[s];
	uint8_t old = o->key;
	o->key = on ? (uint8_t)(old | mask) : (uint8_t)(old & ~mask);
	if (!old && o->key)
	{
		o->phase = 0;
		o->state = EG_ATT;
	}
	else if (old && !o->key && o->state != EG_OFF)
		o->state = EG_REL;
}

void OPL_Reset(void)
{
	unsigned i;
	memset(op, 0, sizeof op);
	memset(ch, 0, sizeof ch);
	for (i = 0; i < 18u; i++)
	{
		op[i].env = 511u << 7;
		op[i].att = 511u << 3;
	}
	r01 = r08 = rbd = 0;
	am_cnt = vib_cnt = 0;
	noise = 1;
}

void OPL_Write(uint8_t reg, uint8_t val)
{
	uint8_t s, c;
	switch (reg & 0xE0)
	{
		case 0x20: case 0x40: case 0x60: case 0x80: case 0xE0:
			if ((reg & 0x1F) >= 24u || (s = slot_of[reg & 0x1F]) == 0xFF)
				return;
			switch (reg & 0xE0)
			{
				case 0x20: op[s].r20 = val; op_freq(s); break;
				case 0x40: op[s].r40 = val; op_freq(s); break;
				case 0x60: op[s].r60 = val; break;
				case 0x80: op[s].r80 = val; break;
				default:   op[s].wf = (uint8_t)(val & 3u); break;
			}
			return;
		case 0xA0:
			if (reg == 0xBD)
			{
				rbd = val;
				if (val & 0x20)
				{
					set_key(12, 2, val & 0x10);		/* bass drum: both slots */
					set_key(15, 2, val & 0x10);
					set_key(16, 2, val & 0x08);		/* snare */
					set_key(14, 2, val & 0x04);		/* tom-tom */
					set_key(17, 2, val & 0x02);		/* top cymbal */
					set_key(13, 2, val & 0x01);		/* hi-hat */
				}
				else
					for (s = 12; s < 18u; s++)
						set_key(s, 2, 0);
				return;
			}
			c = (uint8_t)(reg & 0x0F);
			if (c > 8u)
				return;
			if (reg < 0xB0)
				ch[c].a0 = val;
			else
			{
				uint8_t m = MOD_SLOT(c);
				ch[c].b0 = val;
				set_key(m, 1, val & 0x20);
				set_key((uint8_t)(m + 3u), 1, val & 0x20);
			}
			ch_freq(c);
			return;
		case 0xC0:
			c = (uint8_t)(reg & 0x0F);
			if (c <= 8u)
				ch[c].c0 = val;
			return;
		default:
			if (reg == 0x01)
				r01 = val;
			else if (reg == 0x08)
			{
				r08 = val;
				for (c = 0; c < 9u; c++)
					ch_freq(c);
			}
			return;
	}
}

int OPL_Active(void)
{
	unsigned i, n = 0;
	for (i = 0; i < 18u; i++)
		n += op[i].state != EG_OFF;
	return (int)n;
}

static uint32_t eff_rate(uint32_t raw, uint32_t ksv, uint8_t r20)
{
	uint32_t r;
	if (!raw)
		return 0;
	r = raw * 4u + ((r20 & 0x10) ? ksv : ksv >> 2);
	return r > 63u ? 63u : r;
}

/* one envelope step; vib = -8..8 phase shift units, trem = 0..26 */
static void op_eg(op_t *o, uint32_t ksv, int32_t vib, uint32_t trem)
{
	uint32_t e = o->env, a, r;
	switch (o->state)
	{
		case EG_ATT:
			r = eff_rate(o->r60 >> 4, ksv, o->r20);
			if (r >= 60u)
				e = 0;
			else if (r >= 4u)
				e = (e * opl_attmul[r]) >> 16;
			if (e < 128u)
			{
				e = 0;
				o->state = EG_DEC;
			}
			break;
		case EG_DEC:
		{
			uint32_t sl = o->r80 >> 4;
			sl = (sl == 15u) ? (31u << 11) : (sl << 11);
			e += opl_egstep[eff_rate(o->r60 & 15u, ksv, o->r20)];
			if (e >= sl)
			{
				e = sl;
				o->state = EG_SUS;
			}
			break;
		}
		case EG_SUS:
			if (o->r20 & 0x20)
				break;				/* EGT: hold while the key is down */
			/* fall through: percussive sound, release at RR */
		case EG_REL:
			e += opl_egstep[eff_rate(o->r80 & 15u, ksv, o->r20)];
			/* inaudible: exp(logsin + att) is 0 from att 416 on */
			if (e >= (511u << 7) || (e >> 7) + o->tll >= 416u)
			{
				e = 511u << 7;
				o->state = EG_OFF;
			}
			break;
		default:
			break;
	}
	o->env = (uint16_t)e;
	a = (e >> 7) + o->tll + ((o->r20 & 0x80) ? trem : 0u);
	o->att = (uint16_t)((a > 511u ? 511u : a) << 3);
	if (vib && (o->r20 & 0x40))
		o->phase += (uint32_t)((int32_t)(o->inc >> 10) * vib * (int32_t)OPL_ENVDIV);
}

/* sine operator, branchless: the common case (waveform 0) */
static inline int32_t op_sin(uint32_t idx, uint32_t att)
{
	uint32_t q = (idx ^ (0u - ((idx >> 8) & 1u))) & 255u;	/* mirrored quarter */
	uint32_t l = opl_logsin[q] + att;						/* < 6226: shift < 25 */
	int32_t v = (int32_t)(((uint32_t)opl_exp[l & 255u] << 1) >> (l >> 8));
	int32_t m = -(int32_t)((idx >> 9) & 1u);
	return (v ^ m) - m;
}

/* operator output for a 10-bit phase index, att already << 3 */
static inline int32_t op_calc(uint32_t idx, uint32_t att, uint32_t wf)
{
	uint32_t l;
	int32_t v;
	uint32_t neg = 0;
	idx &= 1023u;
	switch (wf)
	{
		case 0: neg = idx & 512u; break;
		case 1: if (idx & 512u) return 0; break;
		case 2: break;
		default: if (idx & 256u) return 0; break;
	}
	l = (idx & 256u) ? opl_logsin[255u - (idx & 255u)] : opl_logsin[idx & 255u];
	l += att;
	if (l >= 13u * 256u)
		return 0;
	v = (int32_t)(((uint32_t)opl_exp[l & 255u] << 1) >> (l >> 8));
	return neg ? -v : v;
}

uint32_t OPL_Render(int8_t *out, unsigned n)
{
	int32_t acc[OPL_ENVDIV];
	uint32_t peak = 0;
	unsigned blk, i, c;
	uint32_t wse = r01 & 0x20;
	int rhythm = (rbd & 0x20) != 0;

	for (blk = 0; blk < n; blk += OPL_ENVDIV)
	{
		/* LFOs: tremolo 3.7 Hz, vibrato 6.1 Hz (steps of OPL_ENVDIV samples) */
		uint32_t t, trem;
		int32_t vib, tv;
		if (++am_cnt >= 186u)		/* 689 steps/s: 3.7 Hz */
			am_cnt = 0;
		t = am_cnt < 93u ? am_cnt : 185u - am_cnt;
		trem = (t * 72u) >> 8;			/* 0..26 = 4.8 dB */
		if (!(rbd & 0x80))
			trem >>= 2;
		if (++vib_cnt >= 112u)			/* 6.15 Hz */
			vib_cnt = 0;
		tv = vib_cnt < 28u ? (int32_t)vib_cnt : vib_cnt < 84u ? 56 - (int32_t)vib_cnt : (int32_t)vib_cnt - 112;
		vib = (tv * 73) >> 8;			/* -8..8 = 14 cents */
		if (!(rbd & 0x40))
			vib /= 2;

		{
			uint32_t any = 0;
			for (i = 0; i < 18u; i++)
				if (op[i].state != EG_OFF)
				{
					op_eg(&op[i], ch[ch_of[i]].ksv, vib, trem);
					any = 1;
				}
			if (!any)
			{
				/* silence: nothing to mix (fm_on drops after this call) */
				memset(out + blk, 0, OPL_ENVDIV);
				continue;
			}
		}

		memset(acc, 0, sizeof acc);
		for (c = 0; c < (rhythm ? 6u : 9u); c++)
		{
			op_t *m = &op[MOD_SLOT(c)], *k = m + 3;
			if ((ch[c].c0 & 1u) ? (m->state == EG_OFF && k->state == EG_OFF)
				: (k->state == EG_OFF || k->att >= 416u << 3))
				continue;			/* silent channel: no loads, no loop */
			{
			uint32_t fb = (ch[c].c0 >> 1) & 7u;
			uint32_t wm = wse ? m->wf : 0u, wk = wse ? k->wf : 0u;
			uint32_t pm = m->phase, pk = k->phase, im = m->inc, ik = k->inc;
			uint32_t am = m->att, ak = k->att;
			int32_t o0 = m->o0, o1 = m->o1, mv, kv;
			if (ch[c].c0 & 1u)
			{
				/* additive: both operators sound */
				if (m->state == EG_OFF && k->state == EG_OFF)
					continue;
				for (i = 0; i < OPL_ENVDIV; i++)
				{
					mv = op_calc((pm >> 22) + (fb ? (uint32_t)((o0 + o1) >> (9u - fb)) : 0u), am, wm);
					o0 = o1; o1 = mv;
					kv = op_calc(pk >> 22, ak, wk);
					acc[i] += mv + kv;
					pm += im; pk += ik;
				}
			}
			else
			{
				/* FM: only the carrier sounds */
				if (k->state == EG_OFF || ak >= 416u << 3)
					continue;
				if (!(wm | wk))
				{
					uint32_t fs = fb ? 9u - fb : 0u;
					int32_t fm = fb ? -1 : 0;
					for (i = 0; i < OPL_ENVDIV; i++)
					{
						mv = op_sin((pm >> 22) + (uint32_t)(((o0 + o1) >> fs) & fm), am);
						o0 = o1; o1 = mv;
						acc[i] += op_sin((pk >> 22) + (uint32_t)mv, ak);
						pm += im; pk += ik;
					}
				}
				else for (i = 0; i < OPL_ENVDIV; i++)
				{
					mv = op_calc((pm >> 22) + (fb ? (uint32_t)((o0 + o1) >> (9u - fb)) : 0u), am, wm);
					o0 = o1; o1 = mv;
					acc[i] += op_calc((pk >> 22) + (uint32_t)mv, ak, wk);
					pm += im; pk += ik;
				}
			}
			m->phase = pm; k->phase = pk;
			m->o0 = (int16_t)o0; m->o1 = (int16_t)o1;
			}
		}

		if (rhythm)
		{
			op_t *bm = &op[12], *bc = &op[15];
			op_t *hh = &op[13], *sd = &op[16], *tt = &op[14], *tc = &op[17];
			uint32_t fb = (ch[6].c0 >> 1) & 7u;
			for (i = 0; i < OPL_ENVDIV; i++)
			{
				int32_t mv, v = 0;
				uint32_t p13, p17, x, nb;
				/* bass drum: channel 6, doubled */
				mv = op_calc((bm->phase >> 22) + (fb ? (uint32_t)((bm->o0 + bm->o1) >> (9u - fb)) : 0u),
					bm->att, wse ? bm->wf : 0u);
				bm->o0 = bm->o1; bm->o1 = (int16_t)mv;
				if (bc->state != EG_OFF)
					v += op_calc((bc->phase >> 22) + ((ch[6].c0 & 1u) ? 0u : (uint32_t)mv),
						bc->att, wse ? bc->wf : 0u);
				/* noise and the hi-hat / top cymbal phase bits (as in the chip) */
				nb = ((noise >> 14) ^ noise) & 1u;
				noise = (noise >> 1) | (nb << 22);
				nb = noise & 1u;
				p13 = hh->phase >> 22;
				p17 = tc->phase >> 22;
				x = (((p13 >> 2) ^ (p13 >> 7)) | ((p17 >> 3) ^ (p17 >> 5)) | ((p13 >> 3) ^ (p17 >> 5))) & 1u;
				if (hh->state != EG_OFF)
					v += op_calc((x << 9) | ((x ^ nb) ? 0xD0u : 0x34u), hh->att, wse ? hh->wf : 0u);
				if (sd->state != EG_OFF)
				{
					uint32_t b8 = (p13 >> 8) & 1u;
					v += op_calc((b8 << 9) | ((b8 ^ nb) << 8), sd->att, wse ? sd->wf : 0u);
				}
				if (tt->state != EG_OFF)
					v += op_calc(tt->phase >> 22, tt->att, wse ? tt->wf : 0u);
				if (tc->state != EG_OFF)
					v += op_calc((x << 9) | 0x80u, tc->att, wse ? tc->wf : 0u);
				acc[i] += v * 2;
				bm->phase += bm->inc; bc->phase += bc->inc;
				hh->phase += hh->inc; sd->phase += sd->inc;
				tt->phase += tt->inc; tc->phase += tc->inc;
			}
		}

		{
			int32_t hi = 0, lo = 0;
			for (i = 0; i < OPL_ENVDIV; i++)
			{
				int32_t v = acc[i];
				if (v > hi) hi = v;
				if (v < lo) lo = v;
				v >>= OPL_SHIFT;
				out[blk + i] = (int8_t)(v > 127 ? 127 : v < -128 ? -128 : v);
			}
			if ((uint32_t)hi > peak) peak = (uint32_t)hi;
			if ((uint32_t)-lo > peak) peak = (uint32_t)-lo;
		}
	}
	return peak;
}

/* benchmark: the same sine operator with the tables in flash and in RAM */
uint32_t OPL_Bench(int ram, uint32_t n)
{
	uint16_t ls[256], ex[256];
	const uint16_t *pl = opl_logsin, *pe = opl_exp;
	uint32_t i, idx = 0, sum = 0;
	if (ram)
	{
		memcpy(ls, opl_logsin, sizeof ls);
		memcpy(ex, opl_exp, sizeof ex);
		pl = ls;
		pe = ex;
	}
	for (i = 0; i < n; i++)
	{
		uint32_t q = (idx ^ (0u - ((idx >> 8) & 1u))) & 255u;
		uint32_t l = pl[q] + 400u;
		int32_t v = (int32_t)(((uint32_t)pe[l & 255u] << 1) >> (l >> 8));
		int32_t m = -(int32_t)((idx >> 9) & 1u);
		sum += (uint32_t)((v ^ m) - m);
		idx = (idx + 37u) & 1023u;
	}
	return sum;
}
#endif /* SB_FM */
