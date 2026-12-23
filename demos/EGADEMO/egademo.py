# EGADEMO.COM: EGA 640x350x16 demo, 4 scenes with palette cycling
import math, sys
sys.path.insert(0, __import__("os").path.dirname(__file__))
from asm16 import Asm

def enc(r, g, b):  # EGA 6-bit colour, components 0..3
    return ((r >> 1) << 2) | ((r & 1) << 5) | ((g >> 1) << 1) | ((g & 1) << 4) | (b >> 1) | ((b & 1) << 3)

RAMPS = {
 'hue':  [(3,0,0),(3,1,0),(3,2,0),(3,3,0),(2,3,0),(0,3,0),(0,3,1),(0,3,3),(0,2,3),(0,0,3),(1,0,3),(2,0,3),(3,0,3),(3,0,1)],
 'blue': [(0,0,1),(0,0,2),(0,0,3),(0,1,3),(0,2,3),(0,3,3),(1,3,3),(3,3,3),(1,3,3),(0,3,3),(0,2,3),(0,1,3),(0,0,3),(0,0,2)],
 'fire': [(1,0,0),(2,0,0),(3,0,0),(3,1,0),(3,2,0),(3,3,0),(3,3,1),(3,3,3),(3,3,1),(3,3,0),(3,2,0),(3,1,0),(3,0,0),(2,0,0)],
 'pink': [(1,0,1),(2,0,2),(3,0,3),(3,1,3),(3,2,3),(3,3,3),(3,2,3),(3,1,3),(3,0,3),(2,0,3),(1,0,3),(0,0,3),(0,0,2),(0,0,1)],
}
def db(name, data, per=16):
    out = name + ':\n'
    for i in range(0, len(data), per):
        out += '  db ' + ','.join(str(v) for v in data[i:i + per]) + '\n'
    return out
def dw(name, data, per=12):
    out = name + ':\n'
    for i in range(0, len(data), per):
        out += '  dw ' + ','.join(str(v) for v in data[i:i + per]) + '\n'
    return out

FILL_PIX = ''.join('''
  call [fn]
  xor ah, ah
  mov bp, ax
  mov al, [bp+modtab]
  shr al, 1
  rcl bl, 1
  shr al, 1
  rcl bh, 1
  shr al, 1
  rcl dl, 1
  shr al, 1
  rcl dh, 1
  inc si''' for _ in range(8))

SRC = r'''
start:
  cld
  mov byte [scene], 0
mainloop:
  mov byte [key], 0
  mov ax, 0x0010
  int 0x10
  mov bl, [scene]
  xor bh, bh
  shl bx, 3
  add bx, stab
  mov [cur], bx
  mov ax, [bx]
  mov [ramp], ax
  mov word [tt], 0
  call palstep
  mov bx, [cur]
  mov ax, [bx+2]
  or ax, ax
  jz .lines
  mov [fn], ax
  mov ax, [bx+4]
  mov [lfn], ax
  call fill
  jmps .drawn
.lines:
  call s_lines
.drawn:
  cmp byte [key], 0
  jne .after
  mov bx, [cur]
  mov si, [bx+6]
  mov dh, 1
  call caption
  mov si, hint
  mov dh, 23
  call caption
  call cycle
.after:
  cmp byte [key], 2
  je .exit
  mov al, [scene]
  inc al
  cmp al, 4
  jb .s
  xor al, al
.s:
  mov [scene], al
  jmp mainloop
.exit:
  mov ax, 0x0003
  int 0x10
  mov ah, 9
  mov dx, byemsg
  int 0x21
  mov ax, 0x4C00
  int 0x21

; ---- palette: entries 1..14 = ramp rotated by tt, 15 white, 0 black
palstep:
  push cs
  pop es
  mov si, [ramp]
  add si, [tt]
  mov di, paltab+1
  mov cx, 14
  rep movsb
  mov ax, 0x1002
  mov dx, paltab
  int 0x10
  mov ax, [tt]
  inc ax
  cmp ax, 14
  jb .s
  xor ax, ax
.s:
  mov [tt], ax
  ret

; ---- poll: palette step on every timer tick, keyboard -> [key] (1 any, 2 ESC)
poll:
  pusha
  push es
  xor ax, ax
  mov es, ax
  mov ax, es:[0x46C]
  cmp ax, [lasttick]
  je .k
  mov [lasttick], ax
  call palstep
  dec word [left]
.k:
  mov ah, 1
  int 0x16
  jz .r
  mov ah, 0
  int 0x16
  mov byte [key], 1
  cmp al, 27
  jne .r
  mov byte [key], 2
.r:
  pop es
  popa
  ret

; ---- run the palette animation ~10 s or until a key
cycle:
  mov word [left], 182
.c:
  call poll
  cmp byte [key], 0
  jne .x
  cmp word [left], 0
  jg .c
.x:
  ret

; ---- caption: si -> len,text; dh = row; centred, white on black
caption:
  push cs
  pop es
  mov cl, [si]
  xor ch, ch
  lea bp, [si+1]
  mov dl, 80
  sub dl, cl
  shr dl, 1
  mov ax, 0x1300
  mov bx, 0x000F
  int 0x10
  ret

; ---- full screen per-pixel fill: [fn](si=x) -> al, [lfn] per line
fill:
  mov ax, 0xA000
  mov es, ax
  xor di, di
  mov word [cury], 0
.line:
  call poll
  cmp byte [key], 0
  je .go
  jmp .done
.go:
  call [lfn]
  xor si, si
  mov byte [bcnt], 80
.byte:
''' + FILL_PIX + r'''
  mov [p23], dx
  mov dx, 0x3C4
  mov ax, 0x0102
  out dx, ax
  mov es:[di], bl
  mov ax, 0x0202
  out dx, ax
  mov es:[di], bh
  mov ax, 0x0402
  out dx, ax
  mov al, [p23]
  mov es:[di], al
  mov ax, 0x0802
  out dx, ax
  mov al, [p23+1]
  mov es:[di], al
  inc di
  dec byte [bcnt]
  jz .eol
  jmp .byte
.eol:
  inc word [cury]
  cmp word [cury], 350
  jae .done
  jmp .line
.done:
  mov dx, 0x3C4
  mov ax, 0x0F02
  out dx, ax
  ret

; ---- scene 1: plasma
l_plasma:
  call l_zone
  mov ax, [cury]
  mov cx, ax
  shr cx, 1
  add ax, cx
  and ax, 0xFF
  mov bp, ax
  mov al, [bp+sint]
  xor ah, ah
  mov [sb], ax
  ret
f_plasma:
  mov bp, si
  shr bp, 1
  and bp, 0xFF
  mov al, [bp+sint]
  xor ah, ah
  mov cx, ax
  mov ax, si
  shr ax, 1
  add ax, [cury]
  and ax, 0xFF
  mov bp, ax
  mov al, [bp+sint]
  xor ah, ah
  add cx, ax
  mov ax, si
  sub ax, 320
  jns .a
  neg ax
.a:
  mov bp, ax
  shl bp, 1
  mov ax, [bp+sq]
  add ax, [sy]
  shr ax, 5
  and ax, 0xFF
  mov bp, ax
  mov al, [bp+sint]
  xor ah, ah
  add ax, cx
  add ax, [sb]
  shr ax, 2
  ret

; ---- scene 2: tunnel of rectangles
l_tunnel:
  mov ax, [cury]
  sub ax, 175
  jns .a
  neg ax
.a:
  mov cx, ax
  shl ax, 1
  shr cx, 3
  sub ax, cx
  mov [ty], ax
  ret
f_tunnel:
  mov ax, si
  sub ax, 320
  jns .a
  neg ax
.a:
  mov cx, [ty]
  cmp ax, cx
  jae .b
  xchg ax, cx
.b:
  shr cx, 2
  add ax, cx
  shr ax, 3
  ret

; ---- scene 3: zone plate (rings of r^2)
l_zone:
  mov ax, [cury]
  sub ax, 175
  jns .a
  neg ax
.a:
  mov cx, ax
  shl cx, 1
  add cx, ax
  shr cx, 3
  add ax, cx
  mov bp, ax
  shl bp, 1
  mov ax, [bp+sq]
  mov [sy], ax
  ret
f_zone:
  mov ax, si
  sub ax, 320
  jns .a
  neg ax
.a:
  mov bp, ax
  shl bp, 1
  mov ax, [bp+sq]
  add ax, [sy]
  shr ax, 6
  ret

; ---- scene 4: fan of lines from the centre (moire), write mode 2
s_lines:
  mov dx, 0x3CE
  mov ax, 0x0205
  out dx, ax
  mov ax, 0xA000
  mov es, ax
  mov byte [lc], 0
  mov word [ex], 0
  mov word [ey], 0
.t:
  call fanline
  add word [ex], 2
  cmp word [ex], 640
  jb .t
  mov word [ex], 639
  mov word [ey], 0
.r:
  call fanline
  add word [ey], 2
  cmp word [ey], 350
  jb .r
  mov word [ex], 639
  mov word [ey], 349
.b:
  call fanline
  sub word [ex], 2
  jns .b
  mov word [ex], 0
  mov word [ey], 349
.l:
  call fanline
  sub word [ey], 2
  jns .l
  mov dx, 0x3CE
  mov ax, 0x0005
  out dx, ax
  mov ax, 0xFF08
  out dx, ax
  ret

fanline:
  cmp byte [key], 0
  je .go
  ret
.go:
  call poll
  mov al, [lc]
  inc byte [lc]
  shr al, 1
  xor ah, ah
  mov bp, ax
  mov al, [bp+modtab]
  mov [lcol], al
  mov si, 320
  mov di, 175
  mov ax, [ex]
  sub ax, si
  mov word [sx], 1
  jns .p1
  neg ax
  mov word [sx], -1
.p1:
  mov [ddx], ax
  mov ax, [ey]
  sub ax, di
  mov word [sy_], 1
  jns .p2
  neg ax
  mov word [sy_], -1
.p2:
  neg ax
  mov [ddy], ax
  mov bp, [ddx]
  add bp, ax
.loop:
  imul bx, di, 80
  mov ax, si
  shr ax, 3
  add bx, ax
  mov cx, si
  and cl, 7
  mov ah, 0x80
  shr ah, cl
  mov al, 8
  mov dx, 0x3CE
  out dx, ax
  mov al, es:[bx]
  mov al, [lcol]
  mov es:[bx], al
  cmp si, [ex]
  jne .step
  cmp di, [ey]
  je .end
.step:
  mov ax, bp
  shl ax, 1
  cmp ax, [ddy]
  jl .n1
  add bp, [ddy]
  add si, [sx]
.n1:
  cmp ax, [ddx]
  jg .loop
  add bp, [ddx]
  add di, [sy_]
  jmps .loop
.end:
  ret

; ---- data
stab:
  dw ramp_hue, f_plasma, l_plasma, t1
  dw ramp_blue, f_tunnel, l_tunnel, t2
  dw ramp_fire, f_zone, l_zone, t3
  dw ramp_pink, 0, 0, t4
t1: db 30, " 1/4  PLASMA  (palette cycling) "
t2: db 26, " 2/4  TUNNEL OF RECTANGLES "
t3: db 32, " 3/4  ZONE PLATE  (rings of R^2) "
t4: db 26, " 4/4  LINE FAN  (moire) "
hint: db 38, " PC/AT EGA DEMO   ESC exit, key: next "
byemsg: db "EGA demo - PC/AT emulator on PIC32MZ", 13, 10, "$"
paltab: db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,63,0
scene: db 0
key: db 0
bcnt: db 0
lc: db 0
lcol: db 0
tt: dw 0
ramp: dw 0
cur: dw 0
fn: dw 0
lfn: dw 0
cury: dw 0
lasttick: dw 0
left: dw 0
p23: dw 0
ty: dw 0
sy: dw 0
sb: dw 0
ex: dw 0
ey: dw 0
sx: dw 0
sy_: dw 0
ddx: dw 0
ddy: dw 0
'''
for k, v in RAMPS.items():
    e = [enc(*c) for c in v]
    SRC += db('ramp_' + k, e + e, 14)
SRC += db('modtab', [v % 14 + 1 for v in range(256)])
SRC += db('sint', [int(round(32 + 31 * math.sin(2 * math.pi * i / 256))) for i in range(256)])
SRC += dw('sq', [(i * i) >> 4 for i in range(321)])

import re
SRC = re.sub(r'db \d+, ("[^"]*")', lambda m: 'db %d, %s' % (len(m.group(1)) - 2, m.group(1)), SRC)
a = Asm()
code = a.assemble(SRC)
for t in ('t1', 't2', 't3', 't4', 'hint'):
    pass
out = sys.argv[1] if len(sys.argv) > 1 else 'EGADEMO.COM'
open(out, 'wb').write(code)
print(len(code), 'bytes')
if '-l' in sys.argv:
    from capstone import Cs, CS_ARCH_X86, CS_MODE_16
    md = Cs(CS_ARCH_X86, CS_MODE_16)
    bad = 0
    for pc, b, src in a.listing:
        if src.startswith(('db', 'dw')) or ':' in src.split()[0]: continue
        d = list(md.disasm(b, pc))
        txt = ' | '.join('%s %s' % (i.mnemonic, i.op_str) for i in d)
        ok = len(d) >= 1 and sum(i.size for i in d) == len(b)
        if not ok: bad += 1
        print('%04x %-20s %-32s %s%s' % (pc, b.hex(), src, txt, '' if ok else '   <<<< BAD'))
    print('bad', bad)
