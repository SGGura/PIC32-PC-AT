# Minimal 8086/80186 assembler for .COM files (subset, Intel syntax).
import re
R16 = dict(ax=0, cx=1, dx=2, bx=3, sp=4, bp=5, si=6, di=7)
R8 = dict(al=0, cl=1, dl=2, bl=3, ah=4, ch=5, dh=6, bh=7)
SR = dict(es=0, cs=1, ss=2, ds=3)
SEGP = dict(es=0x26, cs=0x2E, ss=0x36, ds=0x3E)
CC = dict(o=0, no=1, b=2, c=2, nae=2, ae=3, nb=3, nc=3, e=4, z=4, ne=5, nz=5, be=6, na=6,
          a=7, nbe=7, s=8, ns=9, p=10, pe=10, np=11, po=11, l=12, nge=12, ge=13, nl=13,
          le=14, ng=14, g=15, nle=15)
ALU = dict(add=0, or_=1, adc=2, sbb=3, and_=4, sub=5, xor=6, cmp=7)
SHF = dict(rol=0, ror=1, rcl=2, rcr=3, shl=4, sal=4, shr=5, sar=7)
GRP3 = dict(not_=2, neg=3, mul=4, div=6, idiv=7)
SIMPLE = dict(cld=b'\xfc', std=b'\xfd', cli=b'\xfa', sti=b'\xfb', cbw=b'\x98', cwd=b'\x99',
              xlat=b'\xd7', stosb=b'\xaa', stosw=b'\xab', lodsb=b'\xac', lodsw=b'\xad',
              movsb=b'\xa4', movsw=b'\xa5', rep=b'\xf3', ret=b'\xc3', pusha=b'\x60',
              popa=b'\x61', iret=b'\xcf', nop=b'\x90', pushf=b'\x9c', popf=b'\x9d', hlt=b'\xf4')
RMTAB = {('bx', 'si'): 0, ('bx', 'di'): 1, ('bp', 'si'): 2, ('bp', 'di'): 3,
         ('si',): 4, ('di',): 5, ('bp',): 6, ('bx',): 7}


class Asm:
    def __init__(s):
        s.labels = {}

    def val(s, e):
        """evaluate an expression; returns (value, has_label)"""
        e = e.strip()
        haslab = False
        tot = 0
        for sign, t in re.findall(r'([+-]?)\s*([^+\-\s]+)', e):
            t = t.strip()
            if re.fullmatch(r'0x[0-9a-fA-F]+|\d+', t):
                v = int(t, 0)
            elif re.fullmatch(r"'.'", t):
                v = ord(t[1])
            else:
                haslab = True
                v = s.labels.get(t, 0) if s.pass2 is False else s.labels[t]
            tot += -v if sign == '-' else v
        return tot, haslab

    def operand(s, o):
        o = o.strip()
        size = None
        m = re.match(r'(byte|word)\s+(.*)', o)
        if m:
            size = 8 if m.group(1) == 'byte' else 16
            o = m.group(2).strip()
        if o in R16: return dict(k='r', n=R16[o], sz=16)
        if o in R8: return dict(k='r', n=R8[o], sz=8)
        if o in SR: return dict(k='s', n=SR[o], sz=16)
        seg = None
        m = re.match(r'(es|cs|ss|ds):(.*)', o)
        if m:
            seg = m.group(1); o = m.group(2).strip()
        if o.startswith('['):
            inner = o[1:-1]
            regs = []
            rest = []
            for sign, t in re.findall(r'([+-]?)\s*([^+\-\s]+)', inner):
                if t in ('bx', 'bp', 'si', 'di'):
                    regs.append(t)
                else:
                    rest.append(sign + t)
            regs.sort(key=lambda r: ['bx', 'bp', 'si', 'di'].index(r))
            disp, lab = s.val(''.join(rest)) if rest else (0, False)
            return dict(k='m', regs=tuple(regs), disp=disp, lab=lab, sz=size, seg=seg)
        v, lab = s.val(o)
        return dict(k='i', v=v, lab=lab, sz=size)

    def modrm(s, reg, op):
        """reg field + r/m operand -> bytes (prefix handled by caller)"""
        if op['k'] == 'r':
            return bytes([0xC0 | reg << 3 | op['n']])
        regs, d, lab = op['regs'], op['disp'], op['lab']
        if not regs:
            return bytes([reg << 3 | 6]) + (d & 0xFFFF).to_bytes(2, 'little')
        rm = RMTAB[regs]
        if not lab and d == 0 and regs != ('bp',):
            return bytes([reg << 3 | rm])
        if not lab and -128 <= d < 128:
            return bytes([0x40 | reg << 3 | rm, d & 0xFF])
        return bytes([0x80 | reg << 3 | rm]) + (d & 0xFFFF).to_bytes(2, 'little')

    def pre(s, op):
        return bytes([SEGP[op['seg']]]) if op.get('k') == 'm' and op['seg'] else b''

    def imm(s, v, sz):
        return (v & 0xFF).to_bytes(1, 'little') if sz == 8 else (v & 0xFFFF).to_bytes(2, 'little')

    def small(s, op):
        return not op['lab'] and -128 <= op['v'] < 128

    def ins(s, mn, ops, pc):
        mn0 = mn
        A = [] if mn in ('db', 'dw', 'resb') else [s.operand(o) for o in ops]
        if mn in ('or', 'and', 'not'): mn = mn + '_'
        if mn in SIMPLE: return SIMPLE[mn]
        if mn == 'db':
            out = b''
            for o in ops:
                o = o.strip()
                if o.startswith('"'): out += o[1:-1].encode('latin1')
                else: out += bytes([s.val(o)[0] & 0xFF])
            return out
        if mn == 'dw':
            return b''.join((s.val(o)[0] & 0xFFFF).to_bytes(2, 'little') for o in ops)
        if mn == 'resb':
            return bytes(s.val(ops[0])[0])
        def size(a, b=None):
            z = a.get('sz') or (b.get('sz') if b else None)
            if z is None: raise Exception('size unknown')
            return z
        if mn in ALU:
            d, sx = A
            n = ALU[mn]
            if sx['k'] == 'i':
                z = size(d)
                if z == 16 and s.small(sx):
                    return s.pre(d) + b'\x83' + s.modrm(n, d) + s.imm(sx['v'], 8)
                return s.pre(d) + (b'\x80' if z == 8 else b'\x81') + s.modrm(n, d) + s.imm(sx['v'], z)
            if sx['k'] == 'r':
                return s.pre(d) + bytes([n * 8 + (0 if sx['sz'] == 8 else 1)]) + s.modrm(sx['n'], d)
            return s.pre(sx) + bytes([n * 8 + 2 + (0 if d['sz'] == 8 else 1)]) + s.modrm(d['n'], sx)
        if mn == 'mov':
            d, sx = A
            if d['k'] == 's':
                return s.pre(sx) + b'\x8e' + s.modrm(d['n'], sx)
            if sx['k'] == 's':
                return s.pre(d) + b'\x8c' + s.modrm(sx['n'], d)
            if sx['k'] == 'i':
                z = size(d)
                if d['k'] == 'r':
                    return bytes([(0xB0 if z == 8 else 0xB8) + d['n']]) + s.imm(sx['v'], z)
                return s.pre(d) + (b'\xc6' if z == 8 else b'\xc7') + s.modrm(0, d) + s.imm(sx['v'], z)
            if sx['k'] == 'r':
                return s.pre(d) + (b'\x88' if sx['sz'] == 8 else b'\x89') + s.modrm(sx['n'], d)
            return s.pre(sx) + (b'\x8a' if d['sz'] == 8 else b'\x8b') + s.modrm(d['n'], sx)
        if mn == 'test':
            d, sx = A
            if sx['k'] == 'i':
                z = size(d)
                return s.pre(d) + (b'\xf6' if z == 8 else b'\xf7') + s.modrm(0, d) + s.imm(sx['v'], z)
            return s.pre(d) + (b'\x84' if sx['sz'] == 8 else b'\x85') + s.modrm(sx['n'], d)
        if mn in ('xchg',):
            d, sx = A
            return s.pre(sx) + (b'\x86' if d['sz'] == 8 else b'\x87') + s.modrm(d['n'], sx)
        if mn in ('lea', 'les'):
            d, sx = A
            return s.pre(sx) + (b'\x8d' if mn == 'lea' else b'\xc4') + s.modrm(d['n'], sx)
        if mn in ('inc', 'dec'):
            d, = A
            n = 0 if mn == 'inc' else 1
            if d['k'] == 'r' and d['sz'] == 16:
                return bytes([0x40 + 8 * n + d['n']])
            return s.pre(d) + (b'\xfe' if size(d) == 8 else b'\xff') + s.modrm(n, d)
        if mn in GRP3 or (mn == 'imul' and len(A) == 1):
            d, = A
            n = 5 if mn == 'imul' else GRP3[mn]
            return s.pre(d) + (b'\xf6' if size(d) == 8 else b'\xf7') + s.modrm(n, d)
        if mn == 'imul':
            d, sx, i = A
            if s.small(i):
                return s.pre(sx) + b'\x6b' + s.modrm(d['n'], sx) + s.imm(i['v'], 8)
            return s.pre(sx) + b'\x69' + s.modrm(d['n'], sx) + s.imm(i['v'], 16)
        if mn in SHF:
            d, c = A
            n = SHF[mn]
            z = size(d)
            w = 0 if z == 8 else 1
            if c['k'] == 'r':
                assert c['n'] == 1 and c['sz'] == 8
                return s.pre(d) + bytes([0xD2 + w]) + s.modrm(n, d)
            if c['v'] == 1:
                return s.pre(d) + bytes([0xD0 + w]) + s.modrm(n, d)
            return s.pre(d) + bytes([0xC0 + w]) + s.modrm(n, d) + s.imm(c['v'], 8)
        if mn == 'push':
            d, = A
            if d['k'] == 'r': return bytes([0x50 + d['n']])
            if d['k'] == 's': return bytes([0x06 + 8 * d['n']])
            if d['k'] == 'i':
                return b'\x6a' + s.imm(d['v'], 8) if s.small(d) else b'\x68' + s.imm(d['v'], 16)
            return s.pre(d) + b'\xff' + s.modrm(6, d)
        if mn == 'pop':
            d, = A
            if d['k'] == 'r': return bytes([0x58 + d['n']])
            if d['k'] == 's': return bytes([0x07 + 8 * d['n']])
            return s.pre(d) + b'\x8f' + s.modrm(0, d)
        if mn == 'int':
            return bytes([0xCD, A[0]['v'] & 0xFF])
        if mn == 'in':
            if A[1]['k'] == 'i':
                return bytes([0xE4 if A[0]['sz'] == 8 else 0xE5, A[1]['v'] & 0xFF])
            return b'\xec' if A[0]['sz'] == 8 else b'\xed'
        if mn == 'out':
            if A[0]['k'] == 'i':
                return bytes([0xE6 if A[1]['sz'] == 8 else 0xE7, A[0]['v'] & 0xFF])
            return b'\xee' if A[1]['sz'] == 8 else b'\xef'
        if mn in ('call', 'jmp'):
            d, = A
            if d['k'] == 'i':
                r = d['v'] - (pc + 3)
                return (b'\xe8' if mn == 'call' else b'\xe9') + s.imm(r, 16)
            return s.pre(d) + b'\xff' + s.modrm(2 if mn == 'call' else 4, d)
        short = None
        if mn == 'jmps': short = 0xEB
        elif mn == 'loop': short = 0xE2
        elif mn == 'jcxz': short = 0xE3
        elif mn[0] == 'j' and mn[1:] in CC: short = 0x70 + CC[mn[1:]]
        if short is not None:
            r = A[0]['v'] - (pc + 2)
            if s.pass2 and not -128 <= r < 128:
                raise Exception('short jump out of range: %s %s (%d)' % (mn0, ops, r))
            return bytes([short, r & 0xFF])
        raise Exception('unknown: %s %s' % (mn0, ops))

    def assemble(s, src, org=0x100):
        lines = []
        for ln, raw in enumerate(src.split('\n'), 1):
            t, q = '', False
            for ch in raw:
                if ch == '"': q = not q
                if ch == ';' and not q: break
                t += ch
            t = t.strip()
            if not t: continue
            m = re.match(r'([.\w]+):\s*(.*)', t)
            if m:
                lines.append((ln, raw, 'L', m.group(1)))
                t = m.group(2).strip()
                if not t: continue
            parts = t.split(None, 1)
            mn = parts[0].lower()
            ops = []
            if len(parts) > 1:
                cur, q = '', False
                for ch in parts[1]:
                    if ch == '"': q = not q
                    if ch == ',' and not q:
                        ops.append(cur); cur = ''
                    else: cur += ch
                ops.append(cur)
                ops = [o.strip() for o in ops]
            if mn == 'rep' and ops:
                lines.append((ln, raw, 'I', 'rep', []))
                mn, ops = ops[0], []
            lines.append((ln, raw, 'I', mn, ops))
        # local labels: '.x' -> lastglobal.x
        res = []
        g = ''
        for it in lines:
            if it[2] == 'L':
                n = it[3]
                if not n.startswith('.'): g = n
                else: n = g + n
                res.append((it[0], it[1], 'L', n))
            else:
                ops = [re.sub(r'(?<![\w.])(\.\w+)', lambda m: g + m.group(1), o) for o in it[4]]
                res.append((it[0], it[1], 'I', it[3], ops))
        out = b''
        for p2 in (False, True):
            s.pass2 = p2
            pc = org
            out = b''
            s.listing = []
            for it in res:
                if it[2] == 'L':
                    if not p2:
                        if it[3] in s.labels: raise Exception('dup label ' + it[3])
                        s.labels[it[3]] = pc
                    elif s.labels[it[3]] != pc:
                        raise Exception('phase error at ' + it[3])
                    continue
                try:
                    b = s.ins(it[3], it[4], pc)
                except Exception as e:
                    raise Exception('line %d: %s: %s' % (it[0], it[1].strip(), e))
                s.listing.append((pc, b, it[1].strip()))
                out += b
                pc += len(b)
        return out
