# Python model of PC_AT.X/Source/AT/opl2.c: the same integer arithmetic,
# line by line. Used to check the synth on the PC (notes, envelopes, WAV)
# and to render register logs captured from the board ("SB LOG").
import math, struct, sys

RATE = 11025
DIV = 16
SHIFT = 6
M32 = 0xFFFFFFFF

_R = 49716 / RATE
LOGSIN = [round(-math.log2(math.sin((i + 0.5) * math.pi / 512)) * 256) for i in range(256)]
EXP = [round(1024 * 2 ** ((255 - i) / 256)) for i in range(256)]
EGSTEP, ATTMUL = [], []
for Rr in range(64):
    if Rr < 4:
        EGSTEP.append(0); ATTMUL.append(65535); continue
    q = min(Rr, 60); k, r = q >> 2, q & 3
    inc = (4 + r) * 2 ** k / 32768.0
    EGSTEP.append(min(65535, round(inc * _R * DIV * 128)))
    f = 1 - inc / 8
    ATTMUL.append(0 if (f <= 0 or Rr >= 60) else min(65535, round(65536 * f ** (_R * DIV))))
KSLROM = [0, 32, 40, 45, 48, 51, 53, 55, 56, 58, 59, 60, 61, 62, 63, 64]
INC_K = round(_R * 2 ** 11)
MUL2 = [1, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 20, 24, 24, 30, 30]
SLOT_OF = [0, 1, 2, 3, 4, 5, None, None, 6, 7, 8, 9, 10, 11, None, None,
           12, 13, 14, 15, 16, 17, None, None]
CH_OF = [0, 1, 2, 0, 1, 2, 3, 4, 5, 3, 4, 5, 6, 7, 8, 6, 7, 8]
OFF, ATT, DEC, SUS, REL = range(5)


def mod_slot(c):
    return (c // 3) * 6 + c % 3


class Op:
    def __init__(s):
        s.phase = 0; s.inc = 0; s.env = 511 << 7; s.att = 511 << 3; s.tll = 0
        s.state = OFF; s.key = 0
        s.r20 = s.r40 = s.r60 = s.r80 = s.wf = 0
        s.o0 = s.o1 = 0


def op_calc(idx, att, wf):
    idx &= 1023
    neg = 0
    if wf == 0:
        neg = idx & 512
    elif wf == 1:
        if idx & 512: return 0
    elif wf == 3:
        if idx & 256: return 0
    l = LOGSIN[255 - (idx & 255)] if idx & 256 else LOGSIN[idx & 255]
    l += att
    if l >= 13 * 256: return 0
    v = (EXP[l & 255] << 1) >> (l >> 8)
    return -v if neg else v


def eff_rate(raw, ksv, r20):
    if not raw: return 0
    r = raw * 4 + (ksv if r20 & 0x10 else ksv >> 2)
    return min(r, 63)


class OPL:
    def __init__(s):
        s.op = [Op() for _ in range(18)]
        s.ch = [dict(a0=0, b0=0, c0=0, ksv=0) for _ in range(9)]
        s.r01 = s.r08 = s.rbd = 0
        s.am_cnt = s.vib_cnt = 0
        s.noise = 1

    def op_freq(s, sl):
        o = s.op[sl]; c = s.ch[CH_OF[sl]]
        fnum = c['a0'] | ((c['b0'] & 3) << 8); block = (c['b0'] >> 2) & 7
        o.inc = ((fnum << block) * MUL2[o.r20 & 15] * INC_K) & M32
        k = (KSLROM[fnum >> 6] << 2) - ((8 - block) << 5)
        k = max(k, 0)
        o.tll = ((o.r40 & 63) << 2) + (k >> [8, 1, 2, 0][o.r40 >> 6])

    def ch_freq(s, c):
        ch = s.ch[c]
        fnum = ch['a0'] | ((ch['b0'] & 3) << 8); block = (ch['b0'] >> 2) & 7
        fbit = (fnum >> 8) & 1 if s.r08 & 0x40 else (fnum >> 9) & 1
        ch['ksv'] = (block << 1) | fbit
        m = mod_slot(c)
        s.op_freq(m); s.op_freq(m + 3)

    def set_key(s, sl, mask, on):
        o = s.op[sl]; old = o.key
        o.key = (old | mask) if on else (old & ~mask)
        if not old and o.key:
            o.phase = 0; o.state = ATT
        elif old and not o.key and o.state != OFF:
            o.state = REL

    def write(s, reg, val):
        g = reg & 0xE0
        if g in (0x20, 0x40, 0x60, 0x80, 0xE0):
            if (reg & 0x1F) >= 24 or SLOT_OF[reg & 0x1F] is None: return
            sl = SLOT_OF[reg & 0x1F]; o = s.op[sl]
            if g == 0x20: o.r20 = val; s.op_freq(sl)
            elif g == 0x40: o.r40 = val; s.op_freq(sl)
            elif g == 0x60: o.r60 = val
            elif g == 0x80: o.r80 = val
            else: o.wf = val & 3
            return
        if g == 0xA0:
            if reg == 0xBD:
                s.rbd = val
                if val & 0x20:
                    s.set_key(12, 2, val & 0x10); s.set_key(15, 2, val & 0x10)
                    s.set_key(16, 2, val & 0x08); s.set_key(14, 2, val & 0x04)
                    s.set_key(17, 2, val & 0x02); s.set_key(13, 2, val & 0x01)
                else:
                    for sl in range(12, 18): s.set_key(sl, 2, 0)
                return
            c = reg & 0x0F
            if c > 8: return
            if reg < 0xB0:
                s.ch[c]['a0'] = val
            else:
                m = mod_slot(c); s.ch[c]['b0'] = val
                s.set_key(m, 1, val & 0x20); s.set_key(m + 3, 1, val & 0x20)
            s.ch_freq(c); return
        if g == 0xC0:
            c = reg & 0x0F
            if c <= 8: s.ch[c]['c0'] = val
            return
        if reg == 0x01: s.r01 = val
        elif reg == 0x08:
            s.r08 = val
            for c in range(9): s.ch_freq(c)

    def active(s):
        return sum(o.state != OFF for o in s.op)

    def op_eg(s, o, ksv, vib, trem):
        e = o.env
        if o.state == ATT:
            r = eff_rate(o.r60 >> 4, ksv, o.r20)
            if r >= 60: e = 0
            elif r >= 4: e = (e * ATTMUL[r]) >> 16
            if e < 128: e = 0; o.state = DEC
        elif o.state == DEC:
            sl = o.r80 >> 4
            sl = (31 << 11) if sl == 15 else (sl << 11)
            e += EGSTEP[eff_rate(o.r60 & 15, ksv, o.r20)]
            if e >= sl: e = sl; o.state = SUS
        elif o.state in (SUS, REL):
            if not (o.state == SUS and o.r20 & 0x20):
                e += EGSTEP[eff_rate(o.r80 & 15, ksv, o.r20)]
                if e >= (511 << 7): e = 511 << 7; o.state = OFF
        o.env = e
        a = (e >> 7) + o.tll + (trem if o.r20 & 0x80 else 0)
        o.att = min(a, 511) << 3
        if vib and (o.r20 & 0x40):
            o.phase = (o.phase + (o.inc >> 10) * vib * DIV) & M32

    def render(s, n):
        out = []; peak = 0
        wse = s.r01 & 0x20
        rhythm = bool(s.rbd & 0x20)
        for blk in range(0, n, DIV):
            s.am_cnt = (s.am_cnt + 1) % 186
            t = s.am_cnt if s.am_cnt < 93 else 185 - s.am_cnt
            trem = (t * 72) >> 8
            if not (s.rbd & 0x80): trem >>= 2
            s.vib_cnt = (s.vib_cnt + 1) % 112
            vc = s.vib_cnt
            tv = vc if vc < 28 else (56 - vc if vc < 84 else vc - 112)
            vib = (tv * 73) >> 8
            if not (s.rbd & 0x40): vib = int(vib / 2)   # C: truncates to 0
            if all(op.state == OFF for op in s.op):
                out += [0] * DIV        # C: silent block, nothing advances
                continue
            for i in range(18):
                if s.op[i].state != OFF:
                    s.op_eg(s.op[i], s.ch[CH_OF[i]]['ksv'], vib, trem)
            acc = [0] * DIV
            for c in range(6 if rhythm else 9):
                m = s.op[mod_slot(c)]; k = s.op[mod_slot(c) + 3]
                c0 = s.ch[c]['c0']; fb = (c0 >> 1) & 7
                wm = m.wf if wse else 0; wk = k.wf if wse else 0
                if c0 & 1:
                    if m.state == OFF and k.state == OFF: continue
                else:
                    if k.state == OFF: continue
                for i in range(DIV):
                    fm = ((m.o0 + m.o1) >> (9 - fb)) if fb else 0
                    mv = op_calc((m.phase >> 22) + fm, m.att, wm)
                    m.o0 = m.o1; m.o1 = mv
                    if c0 & 1:
                        acc[i] += mv + op_calc(k.phase >> 22, k.att, wk)
                    else:
                        acc[i] += op_calc((k.phase >> 22) + mv, k.att, wk)
                    m.phase = (m.phase + m.inc) & M32; k.phase = (k.phase + k.inc) & M32
            if rhythm:
                bm, bc = s.op[12], s.op[15]
                hh, sd, tt, tc = s.op[13], s.op[16], s.op[14], s.op[17]
                c0 = s.ch[6]['c0']; fb = (c0 >> 1) & 7
                for i in range(DIV):
                    v = 0
                    fm = ((bm.o0 + bm.o1) >> (9 - fb)) if fb else 0
                    mv = op_calc((bm.phase >> 22) + fm, bm.att, bm.wf if wse else 0)
                    bm.o0 = bm.o1; bm.o1 = mv
                    if bc.state != OFF:
                        v += op_calc((bc.phase >> 22) + (0 if c0 & 1 else mv), bc.att, bc.wf if wse else 0)
                    nb = ((s.noise >> 14) ^ s.noise) & 1
                    s.noise = (s.noise >> 1) | (nb << 22)
                    nb = s.noise & 1
                    p13 = hh.phase >> 22; p17 = tc.phase >> 22
                    x = (((p13 >> 2) ^ (p13 >> 7)) | ((p17 >> 3) ^ (p17 >> 5)) | ((p13 >> 3) ^ (p17 >> 5))) & 1
                    if hh.state != OFF:
                        v += op_calc((x << 9) | (0xD0 if (x ^ nb) else 0x34), hh.att, hh.wf if wse else 0)
                    if sd.state != OFF:
                        b8 = (p13 >> 8) & 1
                        v += op_calc((b8 << 9) | ((b8 ^ nb) << 8), sd.att, sd.wf if wse else 0)
                    if tt.state != OFF:
                        v += op_calc(tt.phase >> 22, tt.att, tt.wf if wse else 0)
                    if tc.state != OFF:
                        v += op_calc((x << 9) | 0x80, tc.att, tc.wf if wse else 0)
                    acc[i] += v * 2
                    for o in (bm, bc, hh, sd, tt, tc):
                        o.phase = (o.phase + o.inc) & M32
            for v in acc:
                peak = max(peak, abs(v))
                v >>= SHIFT
                out.append(max(-128, min(127, v)))
        return out, peak


def write_wav(path, samples, rate=RATE):
    data = bytes((v + 128) & 255 for v in samples)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' +
                struct.pack('<IHHIIHH', 16, 1, 1, rate, rate, 1, 8) +
                b'data' + struct.pack('<I', len(data)) + data)
