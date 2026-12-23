# SNDTEST.COM: test signals for debugging the sound output (amplifier, filter, speaker).
# Sound Blaster (A220 I7 D1): sine/square from a 256-entry table, 8 bit, auto-init DMA,
# 8192-byte looped buffer at 7000:0000; PC speaker square; OPL2 (AdLib) sine.
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from asm16 import Asm

TC = 211                          # DSP time constant: rate = 1e6 / (256 - TC)
RATE = 1000000 / (256 - TC)       # 22222 Hz
BUF = 8192                        # samples in the looped buffer
STEP_Q = 65536 // BUF             # phase step must be a multiple of this to loop seamlessly


def step(f):
    s = round(f * 65536 / RATE / STEP_Q) * STEP_Q
    return s, s * RATE / 65536


def amp(db):
    return min(127, round(127 * 10 ** (db / 20)))


# key, name, freq, dB (None = silence), wave 0 = sine, 1 = square
TESTS = [
    ('1', 'Sine 1 kHz, 0 dB (full scale)', 1000, 0, 0),
    ('2', 'Sine 1 kHz, -6 dB', 1000, -6, 0),
    ('3', 'Sine 1 kHz, -20 dB', 1000, -20, 0),
    ('4', 'Sine 100 Hz, -6 dB', 100, -6, 0),
    ('5', 'Sine 440 Hz, -6 dB', 440, -6, 0),
    ('6', 'Sine 5 kHz, -6 dB', 5000, -6, 0),
    ('7', 'Sine 10 kHz, -6 dB', 10000, -6, 0),
    ('8', 'Square 1 kHz, full scale', 1000, 0, 1),
    ('9', 'Silence: DMA running, level 128 (PWM 50%)', 1000, None, 0),
]
SWEEP = [100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000,
         2500, 3150, 4000, 5000, 6300, 8000, 10000]

sine = [round(127 * math.sin(2 * math.pi * i / 256)) for i in range(256)]
sq = [127 if i < 128 else -127 for i in range(256)]

tab = ''
names = ''
for i, (k, n, f, db, w) in enumerate(TESTS):
    s, fa = step(f)
    a = 0 if db is None else amp(db)
    tab += '  dw %d\n  db %d, %d\n  dw nm%d\n' % (s, a, w, i)
    names += 'nm%d: db "%s", 13, 10, "$"\n' % (i, n)
sw = ''
for f in SWEEP:
    s, fa = step(f)
    sw += '  dw %d, %d\n' % (s, round(fa))

menu = ['', 'SNDTEST - sound output test: Sound Blaster A220 I7 D1, 8 bit, %d Hz' % round(RATE), '']
menu += [' %s  %s' % (k, n) for k, n, *_ in TESTS]
menu += [' 0  Sweep 100 Hz - 10 kHz, -6 dB, 1/3 octave, 0.5 s per step',
         ' P  PC speaker, square 1 kHz',
         ' F  AdLib (OPL2), sine 440 Hz',
         ' Space - stop,  Esc - exit', '']
menu_src = ''.join('  db "%s", 13, 10\n' % l for l in menu) + '  db "$"\n'

# OPL2 channel 0: modulator silent (TL 3Fh), carrier sine, sustained, 440 Hz block 4
FNUM = round(440 * 2 ** (20 - 4) / 49716)
OPL_ON = [(0x01, 0x00), (0x20, 0x21), (0x23, 0x21), (0x40, 0x3F), (0x43, 0x00),
          (0x60, 0xF0), (0x63, 0xF0), (0x80, 0x05), (0x83, 0x05), (0xE0, 0), (0xE3, 0),
          (0xC0, 0x00), (0xA0, FNUM & 0xFF), (0xB0, 0x20 | 4 << 2 | FNUM >> 8)]
opl_src = ''.join('  db 0x%02X, 0x%02X\n' % rv for rv in OPL_ON)

SRC = r'''
start:
  mov dx, m_menu
  call puts
  call sbreset
  jnc .sb
  mov dx, m_nosb
  call puts
  jmp main
.sb:
  mov byte [sbok], 1
  mov ax, 0x350F
  int 0x21
  mov [oldoff], bx
  mov [oldseg], es
  mov ax, 0x250F
  mov dx, irqh
  int 0x21
  in al, 0x21
  and al, 0x7F
  out 0x21, al

main:
  mov ah, 0
  int 0x16
key:
  cmp al, 27
  jne .k1
  jmp quit
.k1:
  cmp al, 32
  jne .k2
  call stopall
  mov dx, m_stop
  call puts
  jmp main
.k2:
  or al, 0x20
  cmp al, 'p'
  jne .k3
  call stopall
  call pcspk
  jmp main
.k3:
  cmp al, 'f'
  jne .k4
  call stopall
  call fmon
  jmp main
.k4:
  cmp al, '0'
  jne .k5
  call stopall
  jmp sweep
.k5:
  cmp al, '1'
  jb main
  cmp al, '9'
  ja main
  sub al, '1'
  mov ah, 6
  mul ah
  mov si, tests
  add si, ax
  mov dx, m_play
  call puts
  mov dx, [si+4]
  call puts
  cmp byte [sbok], 0
  jne .k6
  mov dx, m_nosb
  call puts
  jmp main
.k6:
  mov bx, [si]
  mov al, [si+2]
  mov [amp], al
  mov al, [si+3]
  mov [wave], al
  call gen
  call stopall
  call sbstart
  jmp main

; ---- sweep: each step 0.5 s, until a key is pressed
sweep:
  mov dx, m_sweep
  call puts
  cmp byte [sbok], 0
  jne .go
  mov dx, m_nosb
  call puts
  jmp main
.go:
  mov si, swtab
  mov cx, ''' + str(len(SWEEP)) + r'''
.st:
  push cx
  push si
  mov byte [amp], ''' + str(amp(-6)) + r'''
  mov byte [wave], 0
  mov bx, [si]
  call gen
  call sbstop
  call sbstart
  mov dl, 13
  mov ah, 2
  int 0x21
  pop si
  push si
  mov ax, [si+2]
  call putdec
  mov dx, m_hz
  call puts
  xor ax, ax
  mov es, ax
  mov bx, es:[0x46C]
  add bx, 9
.w:
  mov ah, 1
  int 0x16
  jnz .key
  mov ax, es:[0x46C]
  cmp ax, bx
  jne .w
  pop si
  pop cx
  add si, 4
  loop .st
  jmp .go
.key:
  pop si
  pop cx
  mov dx, m_crlf
  call puts
  mov ah, 0
  int 0x16
  jmp key

quit:
  call stopall
  cmp byte [sbok], 0
  je .x
  in al, 0x21
  or al, 0x80
  out 0x21, al
  push ds
  mov dx, [oldoff]
  mov ax, [oldseg]
  mov ds, ax
  mov ax, 0x250F
  int 0x21
  pop ds
.x:
  mov dx, m_irqs
  call puts
  mov ax, [irqcnt]
  call putdec
  mov dx, m_crlf
  call puts
  mov ax, 0x4C00
  int 0x21

; ---- fill the idle one of two buffers (7000:0000, 7200:0000), BUF samples:
; 128 + table[phase >> 8] * amp / 128. The playing buffer is not touched, so
; the switch to the new signal is seamless.
gen:
  push es
  mov ax, [bufseg]
  xor ax, ''' + str(BUF // 16) + r'''
  mov [genseg], ax
  mov es, ax
  xor di, di
  mov cx, ''' + str(BUF) + r'''
  xor dx, dx
  mov bp, sinetab
  cmp byte [wave], 0
  je .l
  mov bp, sqtab
.l:
  mov si, dx
  shr si, 8
  mov al, [bp+si]
  imul byte [amp]
  sar ax, 7
  add al, 128
  stosb
  add dx, bx
  loop .l
  pop es
  ret

; ---- DMA 1 auto-init over the whole buffer, DSP 1Ch with IRQ every half
sbstart:
  mov al, 5
  out 0x0A, al
  xor al, al
  out 0x0C, al
  mov al, 0x59
  out 0x0B, al
  mov ax, [genseg]
  mov [bufseg], ax
  sub ax, 0x7000
  shl ax, 4
  out 0x02, al
  mov al, ah
  out 0x02, al
  mov al, 7
  out 0x83, al
  mov al, ''' + str((BUF - 1) & 0xFF) + r'''
  out 0x03, al
  mov al, ''' + str((BUF - 1) >> 8) + r'''
  out 0x03, al
  mov al, 1
  out 0x0A, al
  mov al, 0xD1
  call dspw
  mov al, 0x40
  call dspw
  mov al, ''' + str(TC) + r'''
  call dspw
  mov al, 0x48
  call dspw
  mov al, ''' + str((BUF // 2 - 1) & 0xFF) + r'''
  call dspw
  mov al, ''' + str((BUF // 2 - 1) >> 8) + r'''
  call dspw
  mov al, 0x1C
  call dspw
  mov byte [sbon], 1
  ret

sbstop:
  cmp byte [sbon], 0
  je .x
  mov byte [sbon], 0
  call sbreset
  mov al, 5
  out 0x0A, al
.x:
  ret

; ---- DSP reset; CF = 1 if no DSP
sbreset:
  mov dx, 0x226
  mov al, 1
  out dx, al
  in al, dx
  in al, dx
  in al, dx
  in al, dx
  mov al, 0
  out dx, al
  mov cx, 2000
.w:
  mov dx, 0x22E
  in al, dx
  test al, 0x80
  jnz .got
  loop .w
  db 0xF9          ; stc
  ret
.got:
  mov dx, 0x22A
  in al, dx
  cmp al, 0xAA
  je .ok
  db 0xF9          ; stc
  ret
.ok:
  db 0xF8          ; clc
  ret

stopall:
  call sbstop
  in al, 0x61
  and al, 0xFC
  out 0x61, al
  cmp byte [fmon_], 0
  je .x
  mov byte [fmon_], 0
  mov ax, 0x12B0
  call opw
.x:
  ret

pcspk:
  mov dx, m_pcs
  call puts
  mov al, 0xB6
  out 0x43, al
  mov ax, ''' + str(round(1193182 / 1000)) + r'''
  out 0x42, al
  mov al, ah
  out 0x42, al
  in al, 0x61
  or al, 3
  out 0x61, al
  ret

fmon:
  mov dx, m_fm
  call puts
  mov si, opltab
  mov cx, ''' + str(len(OPL_ON)) + r'''
.l:
  mov al, [si]
  mov ah, [si+1]
  call opw
  add si, 2
  loop .l
  mov byte [fmon_], 1
  ret

; ---- OPL2 write: al = register, ah = value
opw:
  push cx
  mov dx, 0x388
  out dx, al
  mov cx, 6
.a:
  in al, dx
  loop .a
  inc dx
  mov al, ah
  out dx, al
  dec dx
  mov cx, 35
.b:
  in al, dx
  loop .b
  pop cx
  ret

irqh:
  push ax
  push dx
  push ds
  push cs
  pop ds
  inc word [irqcnt]
  mov dx, 0x22E
  in al, dx
  mov al, 0x20
  out 0x20, al
  pop ds
  pop dx
  pop ax
  iret

dspw:
  push ax
  mov dx, 0x22C
.w:
  in al, dx
  test al, 0x80
  jnz .w
  pop ax
  out dx, al
  ret

puts:
  mov ah, 9
  int 0x21
  ret

; ---- ax as unsigned decimal, right-aligned in 5 columns
putdec:
  mov bx, 10
  mov cx, 5
  mov di, decbuf + 5
.d:
  xor dx, dx
  div bx
  add dl, '0'
  dec di
  mov [di], dl
  or ax, ax
  jnz .n
  dec cx
  jmps .sp
.n:
  loop .d
  jmps .p
.sp:
  jcxz .p
.s2:
  dec di
  mov byte [di], 32
  loop .s2
.p:
  mov dx, di
  call puts
  ret

m_menu:
''' + menu_src + r'''
m_nosb: db "  No Sound Blaster at 220h", 13, 10, "$"
m_play: db "Playing: $"
m_stop: db "Stopped", 13, 10, "$"
m_sweep: db "Sweep, -6 dB (any key stops):", 13, 10, "$"
m_hz: db " Hz  $"
m_pcs: db "Playing: PC speaker, square 1 kHz", 13, 10, "$"
m_fm: db "Playing: AdLib (OPL2), sine 440 Hz", 13, 10, "$"
m_irqs: db "SB IRQs taken: $"
m_crlf: db 13, 10, "$"
''' + names + r'''
decbuf: db "     $"
bufseg: dw 0x7000
genseg: dw 0x7000
sbok: db 0
sbon: db 0
fmon_: db 0
amp: db 0
wave: db 0
irqcnt: dw 0
oldoff: dw 0
oldseg: dw 0
tests:
''' + tab + r'''
swtab:
''' + sw + r'''
opltab:
''' + opl_src + r'''
sinetab:
  db ''' + ', '.join(str(v & 0xFF) for v in sine) + r'''
sqtab:
  db ''' + ', '.join(str(v & 0xFF) for v in sq) + '\n'

if __name__ == '__main__':
    a = Asm()
    code = a.assemble(SRC)
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'SNDTEST.COM')
    open(out, 'wb').write(code)
    print(len(code), 'bytes, rate %.1f Hz' % RATE)
    for k, n, f, db, w in TESTS:
        s, fa = step(f)
        print(' %s %-45s step %5d  f=%.1f Hz  amp=%d' % (k, n, s, fa, 0 if db is None else amp(db)))
