# 3DTEST.COM: flat-shaded rotating solids, EGA 640x350, two pages
import math, sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from asm16 import Asm

def enc(r, g, b):
    return ((r >> 1) << 2) | ((r & 1) << 5) | ((g >> 1) << 1) | ((g & 1) << 4) | (b >> 1) | ((b & 1) << 3)

Z0, KX, KY = 320, 256, 187
LX, LY, LZ = -29, -35, -45          # direction to the light, length 64

def solid(verts, faces):
    out_f, out_n = [], []
    for f in faces:
        p = [verts[i] for i in f]
        a = [p[1][k] - p[0][k] for k in range(3)]
        b = [p[2][k] - p[0][k] for k in range(3)]
        n = [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
        c = [sum(q[k] for q in p) for k in range(3)]
        if sum(n[k]*c[k] for k in range(3)) < 0:
            f = list(reversed(f)); n = [-v for v in n]
        L = math.sqrt(sum(v*v for v in n))
        out_f.append(f); out_n.append([int(round(v / L * 64)) for v in n])
    return out_f, out_n

# cube
s = 72
cv = [(x, y, z) for x in (-s, s) for y in (-s, s) for z in (-s, s)]
cf = [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]]
ch = [0,0,1,1,2,2]
# octahedron
r = 112
ov = [(r,0,0),(-r,0,0),(0,r,0),(0,-r,0),(0,0,r),(0,0,-r)]
of = [[a,b,c] for a in (0,1) for b in (2,3) for c in (4,5)]
oh = [(i ^ (i >> 1) ^ (i >> 2)) % 3 for i in range(8)]
oh = [0,1,2,0,1,2,0,1][:0] or [((i>>2)+(i>>1&1)*1+(i&1)*2) % 3 for i in range(8)]
# icosahedron
t = (1 + 5 ** 0.5) / 2
iv0 = [(-1,t,0),(1,t,0),(-1,-t,0),(1,-t,0),(0,-1,t),(0,1,t),(0,-1,-t),(0,1,-t),(t,0,-1),(t,0,1),(-t,0,-1),(-t,0,1)]
k = 108 / math.sqrt(1 + t * t)
iv = [tuple(int(round(c * k)) for c in v) for v in iv0]
iff = [[0,11,5],[0,5,1],[0,1,7],[0,7,10],[0,10,11],[1,5,9],[5,11,4],[11,10,2],[10,7,6],[7,1,8],
       [3,9,4],[3,4,2],[3,2,6],[3,6,8],[3,8,9],[4,9,5],[2,4,11],[6,2,10],[8,6,7],[9,8,1]]
ih = [i % 3 for i in range(20)]

PALS = {
 'cube': [[(2,0,0),(3,0,0),(3,1,1),(3,2,2)], [(0,2,0),(0,3,0),(1,3,1),(2,3,2)], [(0,0,2),(0,0,3),(1,1,3),(2,2,3)]],
 'octa': [[(2,2,0),(3,3,0),(3,3,1),(3,3,2)], [(0,2,2),(0,3,3),(1,3,3),(2,3,3)], [(2,0,2),(3,0,3),(3,1,3),(3,2,3)]],
 'ico':  [[(2,1,0),(3,1,0),(3,2,0),(3,3,1)], [(0,1,2),(0,2,3),(1,2,3),(2,3,3)], [(1,0,2),(2,0,3),(2,1,3),(3,2,3)]],
}
OBJS = [('cube', cv, cf, ch, ' CUBE: 6 faces, 8 vertices '),
        ('octa', ov, of, oh, ' OCTAHEDRON: 8 faces '),
        ('ico', iv, iff, ih, ' ICOSAHEDRON: 20 faces ')]

# which sign of the screen cross product means "facing the viewer"
def proj(v):
    x, y, z = v
    return (320 + x * KX // (z + Z0), 175 + y * KY // (z + Z0))
ff, fn = solid(cv, cf)
front = [i for i, n in enumerate(fn) if n[2] < 0][0]
p = [proj(cv[i]) for i in ff[front]]
cr = (p[1][0]-p[0][0])*(p[2][1]-p[0][1]) - (p[1][1]-p[0][1])*(p[2][0]-p[0][0])
VIS = '''  cmp word [c_hi], 0
  jl .vis
  jmp .skip''' if cr < 0 else '''  cmp word [c_hi], 0
  jg .vis
  jl .skip0
  cmp word [c_lo], 0
  jne .vis
.skip0:
  jmp .skip'''

FIX = '''  shl ax, 1
  rcl dx, 1
  shl ax, 1
  rcl dx, 1'''
def mul(src, m):
    return '  mov ax, %s\n  imul word [%s]\n%s\n' % (src, m, FIX)

SRC = r'''
start:
  cld
  mov ax, 0x0010
  int 0x10
  mov byte [obj], 0
newobj:
  mov byte [key], 0
  mov ax, 0x0010
  int 0x10
  mov word [page], 0x8000
  mov byte [pageno], 1
  mov dx, 0x3D4
  mov ax, 0x000C
  out dx, ax
  mov ax, 0xA000
  mov es, ax
  mov dx, 0x3CE
  mov ax, 0x0000
  out dx, ax
  mov ax, 0x0F01
  out dx, ax
  xor di, di
  mov cx, 0x8000
  rep stosw
  mov ax, 0x0001
  out dx, ax
  mov bl, [obj]
  xor bh, bh
  shl bx, 4
  add bx, otab
  mov [cur], bx
  push cs
  pop es
  mov dx, [bx+10]
  mov ax, 0x1002
  int 0x10
  mov bx, [cur]
  mov si, [bx+12]
  mov bh, 0
  mov dh, 1
  call caption
  mov bx, [cur]
  mov si, [bx+12]
  mov bh, 1
  mov dh, 1
  call caption
  mov si, hint
  mov bh, 0
  mov dh, 24
  call caption
  mov si, hint
  mov bh, 1
  mov dh, 24
  call caption
  mov ax, 0xA000
  mov es, ax
  mov word [left], 273
frame:
  call poll
  cmp byte [key], 0
  jne .k
  cmp word [left], 0
  jle .next
  add byte [angx], 2
  add byte [angy], 3
  add byte [angz], 1
  call setrot
  call xform
  call clear
  call drawobj
  call showfps
  call flip
  inc word [frames]
  jmp frame
.k:
  cmp byte [key], 2
  je .exit
.next:
  mov al, [obj]
  inc al
  cmp al, 3
  jb .s
  xor al, al
.s:
  mov [obj], al
  jmp newobj
.exit:
  mov ax, 0x0003
  int 0x10
  mov ah, 9
  mov dx, byemsg
  int 0x21
  mov ax, 0x4C00
  int 0x21

; ---- timer tick: count down, frames per second; keys -> [key]
poll:
  pusha
  push es
  xor ax, ax
  mov es, ax
  mov ax, es:[0x46C]
  cmp ax, [lasttick]
  je .k
  mov [lasttick], ax
  dec word [left]
  inc byte [tcnt]
  cmp byte [tcnt], 18
  jb .k
  mov byte [tcnt], 0
  mov ax, [frames]
  mov [fps], ax
  mov word [frames], 0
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

; ---- caption: si -> len,text; dh row; bh page
caption:
  push es
  push cs
  pop es
  mov cl, [si]
  xor ch, ch
  lea bp, [si+1]
  mov dl, 80
  sub dl, cl
  shr dl, 1
  mov ax, 0x1300
  mov bl, 0x0F
  int 0x10
  pop es
  ret

; ---- "FPS nn" on the page being drawn
showfps:
  mov ax, [fps]
  cmp ax, 99
  jbe .a
  mov ax, 99
.a:
  mov bl, 10
  div bl
  add ax, 0x3030
  mov [fpstxt+6], al
  mov [fpstxt+7], ah
  mov si, fpstxt
  mov bh, [pageno]
  mov dh, 3
  call caption
  ret

; ---- sin/cos of the three angles (x16384)
setrot:
  xor bh, bh
  mov bl, [angx]
  shl bx, 1
  mov ax, [bx+sinw]
  mov [sx_], ax
  mov ax, [bx+cosw]
  mov [cx_], ax
  mov bl, [angy]
  xor bh, bh
  shl bx, 1
  mov ax, [bx+sinw]
  mov [sy_], ax
  mov ax, [bx+cosw]
  mov [cy_], ax
  mov bl, [angz]
  xor bh, bh
  shl bx, 1
  mov ax, [bx+sinw]
  mov [sz_], ax
  mov ax, [bx+cosw]
  mov [cz_], ax
  ret

; ---- rotate [rx,ry,rz] -> [ox,oy,oz]  (Y, then X, then Z)
rotate:
''' + mul('[rx]', 'cy_') + '  mov cx, dx\n' + mul('[rz]', 'sy_') + '  add cx, dx\n  mov [t_x1], cx\n' \
    + mul('[rz]', 'cy_') + '  mov bx, dx\n' + mul('[rx]', 'sy_') + '  sub bx, dx\n  mov [t_z1], bx\n' \
    + mul('[ry]', 'cx_') + '  mov cx, dx\n' + mul('[t_z1]', 'sx_') + '  sub cx, dx\n  mov [t_y2], cx\n' \
    + mul('[ry]', 'sx_') + '  mov bx, dx\n' + mul('[t_z1]', 'cx_') + '  add bx, dx\n  mov [oz], bx\n' \
    + mul('[t_x1]', 'cz_') + '  mov cx, dx\n' + mul('[t_y2]', 'sz_') + '  sub cx, dx\n  mov [ox], cx\n' \
    + mul('[t_x1]', 'sz_') + '  mov cx, dx\n' + mul('[t_y2]', 'cz_') + '  add cx, dx\n  mov [oy], cx\n' + r'''  ret

; ---- all vertices -> screen
xform:
  mov bx, [cur]
  mov cx, [bx]
  mov si, [bx+2]
  xor di, di
.v:
  push cx
  mov ax, [si]
  mov [rx], ax
  mov ax, [si+2]
  mov [ry], ax
  mov ax, [si+4]
  mov [rz], ax
  push si
  push di
  call rotate
  pop di
  pop si
  mov bx, [oz]
  add bx, ''' + str(Z0) + r'''
  mov ax, [ox]
  mov cx, ''' + str(KX) + r'''
  imul cx
  idiv bx
  add ax, 320
  mov [di+scrx], ax
  mov ax, [oy]
  mov cx, ''' + str(KY) + r'''
  imul cx
  idiv bx
  add ax, 175
  mov [di+scry], ax
  add si, 6
  add di, 2
  pop cx
  loop .v
  ret

; ---- clear rows 44..305 of the page being drawn
clear:
  mov dx, 0x3CE
  mov ax, 0x0000
  out dx, ax
  mov ax, 0x0F01
  out dx, ax
  mov ax, 0xFF08
  out dx, ax
  mov di, [page]
  add di, 3520
  mov cx, 10480
  rep stosw
  ret

; ---- show the drawn page, draw into the other one
flip:
  mov dx, 0x3D4
  mov al, 0x0C
  mov ah, [page+1]
  out dx, ax
  xor word [page], 0x8000
  xor byte [pageno], 1
  ret

; ---- faces: cull, light, fill
drawobj:
  mov bx, [cur]
  mov cx, [bx+4]
  mov si, [bx+6]
  mov di, [bx+8]
.f:
  push cx
  push si
  push di
  mov al, [si+2]
  xor ah, ah
  shl ax, 1
  mov bx, ax
  mov al, [si+3]
  xor ah, ah
  shl ax, 1
  mov bp, ax
  mov al, [si+4]
  xor ah, ah
  shl ax, 1
  mov di, ax
  mov ax, [bp+scrx]
  sub ax, [bx+scrx]
  mov [e1x], ax
  mov ax, [bp+scry]
  sub ax, [bx+scry]
  mov [e1y], ax
  mov ax, [di+scrx]
  sub ax, [bx+scrx]
  mov [e2x], ax
  mov ax, [di+scry]
  sub ax, [bx+scry]
  mov [e2y], ax
  mov ax, [e1x]
  imul word [e2y]
  mov [c_lo], ax
  mov [c_hi], dx
  mov ax, [e1y]
  imul word [e2x]
  sub [c_lo], ax
  sbb [c_hi], dx
''' + VIS + r'''
.vis:
  pop di
  push di
  mov ax, [di]
  mov [rx], ax
  mov ax, [di+2]
  mov [ry], ax
  mov ax, [di+4]
  mov [rz], ax
  call rotate
  imul ax, [ox], ''' + str(LX) + r'''
  imul cx, [oy], ''' + str(LY) + r'''
  add ax, cx
  imul cx, [oz], ''' + str(LZ) + r'''
  add ax, cx
  sar ax, 6
  add ax, 64
  shl ax, 2
  sar ax, 7
  jns .p
  xor ax, ax
.p:
  cmp ax, 3
  jbe .q
  mov ax, 3
.q:
  pop di
  pop si
  push si
  push di
  mov cl, [si+1]
  shl cl, 2
  add al, cl
  inc al
  mov ah, al
  mov al, 0
  mov dx, 0x3CE
  out dx, ax
  call fillpoly
.skip:
  pop di
  pop si
  pop cx
  mov al, [si]
  xor ah, ah
  add si, ax
  add si, 2
  add di, 6
  dec cx
  jz .done
  jmp .f
.done:
  mov dx, 0x3CE
  mov ax, 0x0001
  out dx, ax
  mov ax, 0xFF08
  out dx, ax
  ret

; ---- convex polygon, si -> n, hue, idx...; colour already in set/reset
fillpoly:
  mov word [ymin], 32767
  mov word [ymax], -32768
  mov cl, [si]
  xor ch, ch
  lea bp, [si+2]
.mm:
  mov al, [bp]
  xor ah, ah
  shl ax, 1
  mov bx, ax
  mov ax, [bx+scry]
  cmp ax, [ymin]
  jge .a
  mov [ymin], ax
.a:
  cmp ax, [ymax]
  jle .b
  mov [ymax], ax
.b:
  inc bp
  loop .mm
  mov bx, [ymin]
  shl bx, 1
  mov cx, [ymax]
  sub cx, [ymin]
  inc cx
.i:
  mov word [bx+xl], 32767
  mov word [bx+xr], -32768
  add bx, 2
  loop .i
  mov cl, [si]
  xor ch, ch
  lea bp, [si+2]
.e:
  mov al, [bp]
  xor ah, ah
  shl ax, 1
  mov bx, ax
  mov al, [bp+1]
  cmp cx, 1
  jne .n
  mov al, [si+2]
.n:
  xor ah, ah
  shl ax, 1
  mov di, ax
  push cx
  push bp
  push si
  mov ax, [bx+scrx]
  mov bx, [bx+scry]
  mov cx, [di+scrx]
  mov dx, [di+scry]
  call edge
  pop si
  pop bp
  pop cx
  inc bp
  loop .e
  mov bx, [ymin]
.s:
  push bx
  mov di, bx
  shl di, 1
  mov ax, [di+xl]
  mov cx, [di+xr]
  call hspan
  pop bx
  inc bx
  cmp bx, [ymax]
  jle .s
  ret

; ---- edge (ax,bx)-(cx,dx) into xl/xr
edge:
  cmp bx, dx
  jle .o
  xchg ax, cx
  xchg bx, dx
.o:
  mov si, ax
  mov di, bx
  shl di, 1
  sub cx, ax
  sub dx, bx
  jnz .w
  mov ax, si
  call upd
  mov ax, si
  add ax, cx
  call upd
  ret
.w:
  mov [edy], dx
  mov bp, dx
  inc bp
  mov [ecnt], bp
  mov ax, cx
  cwd
  idiv word [edy]
  mov [eq], ax
  mov word [esg], 1
  or dx, dx
  jns .p
  neg dx
  mov word [esg], -1
.p:
  mov [er], dx
  xor bp, bp
.l:
  mov ax, si
  call upd
  add si, [eq]
  add bp, [er]
  cmp bp, [edy]
  jl .m
  sub bp, [edy]
  add si, [esg]
.m:
  add di, 2
  dec word [ecnt]
  jnz .l
  ret
upd:
  cmp ax, [di+xl]
  jge .a
  mov [di+xl], ax
.a:
  cmp ax, [di+xr]
  jle .b
  mov [di+xr], ax
.b:
  ret

; ---- horizontal span y=bx, x ax..cx (set/reset on, write mode 0)
hspan:
  cmp ax, cx
  jle .go
  ret
.go:
  imul di, bx, 80
  add di, [page]
  mov si, ax
  shr si, 3
  mov bp, cx
  shr bp, 3
  push cx
  mov cx, ax
  and cl, 7
  mov bl, 0xFF
  shr bl, cl
  pop cx
  and cl, 7
  mov bh, 0x80
  sar bh, cl
  mov dx, 0x3CE
  add di, si
  mov cx, bp
  sub cx, si
  jnz .multi
  and bl, bh
  mov ah, bl
  mov al, 8
  out dx, ax
  mov al, es:[di]
  mov es:[di], al
  ret
.multi:
  mov ah, bl
  mov al, 8
  out dx, ax
  mov al, es:[di]
  mov es:[di], al
  inc di
  dec cx
  jz .right
  mov ax, 0xFF08
  out dx, ax
  rep stosb
.right:
  mov ah, bh
  mov al, 8
  out dx, ax
  mov al, es:[di]
  mov es:[di], al
  ret

; ---- data
hint: db 38, " PC/AT 3D TEST   ESC exit, key: next "
fpstxt: db 9, " FPS 00 "
byemsg: db "3D test - PC/AT emulator on PIC32MZ", 13, 10, "$"
obj: db 0
key: db 0
pageno: db 0
tcnt: db 0
angx: db 0
angy: db 0
angz: db 0
page: dw 0
cur: dw 0
left: dw 0
lasttick: dw 0
frames: dw 0
fps: dw 0
sx_: dw 0
cx_: dw 0
sy_: dw 0
cy_: dw 0
sz_: dw 0
cz_: dw 0
rx: dw 0
ry: dw 0
rz: dw 0
ox: dw 0
oy: dw 0
oz: dw 0
t_x1: dw 0
t_z1: dw 0
t_y2: dw 0
e1x: dw 0
e1y: dw 0
e2x: dw 0
e2y: dw 0
c_lo: dw 0
c_hi: dw 0
ymin: dw 0
ymax: dw 0
edy: dw 0
ecnt: dw 0
eq: dw 0
esg: dw 0
er: dw 0
'''
def dws(name, data, per=12):
    o = name + ':\n'
    for i in range(0, len(data), per):
        o += '  dw ' + ','.join(str(v) for v in data[i:i + per]) + '\n'
    return o
def dbs(name, data, per=16):
    o = name + ':\n'
    for i in range(0, len(data), per):
        o += '  db ' + ','.join(str(v) for v in data[i:i + per]) + '\n'
    return o
SRC += 'otab:\n'
for name, v, f, h, title in OBJS:
    fs, ns = solid(v, f)
    SRC += '  dw %d, v_%s, %d, f_%s, n_%s, p_%s, t_%s, 0\n' % (len(v), name, len(fs), name, name, name, name)
for name, v, f, h, title in OBJS:
    fs, ns = solid(v, f)
    SRC += dws('v_' + name, [c for p in v for c in p])
    fb = []
    for i, fc in enumerate(fs):
        fb += [len(fc), h[i]] + fc
    SRC += dbs('f_' + name, fb)
    SRC += dws('n_' + name, [c for n in ns for c in n])
    pal = [0] + [enc(*c) for hue in PALS[name] for c in hue] + [0, 0, 63, 0]
    SRC += dbs('p_' + name, pal)
    SRC += 't_%s: db %d, "%s"\n' % (name, len(title), title)
SRC += dws('sinw', [int(round(16384 * math.sin(2 * math.pi * i / 256))) for i in range(256)])
SRC += dws('cosw', [int(round(16384 * math.cos(2 * math.pi * i / 256))) for i in range(256)])
SRC += 'scrx:\n  resb 32\nscry:\n  resb 32\nxl:\n  resb 700\nxr:\n  resb 700\n'
SRC = re.sub(r'db \d+, ("[^"]*")', lambda m: 'db %d, %s' % (len(m.group(1)) - 2, m.group(1)), SRC)

a = Asm()
code = a.assemble(SRC)
out = sys.argv[1] if len(sys.argv) > 1 else '3DTEST.COM'
open(out, 'wb').write(code)
print(len(code), 'bytes, visible if cross', '<0' if cr < 0 else '>0')
if '-l' in sys.argv:
    from capstone import Cs, CS_ARCH_X86, CS_MODE_16
    md = Cs(CS_ARCH_X86, CS_MODE_16)
    for pc, b, src in a.listing:
        if src.split()[0].rstrip(':') in ('db', 'dw', 'resb') or ' db ' in ' ' + src or ' dw ' in ' ' + src: continue
        d = list(md.disasm(b, pc))
        txt = ' | '.join('%s %s' % (i.mnemonic, i.op_str) for i in d)
        ok = len(d) >= 1 and sum(i.size for i in d) == len(b)
        print('%04x %-22s %-30s %s%s' % (pc, b.hex(), src, txt, '' if ok else '   <<<< BAD'))
