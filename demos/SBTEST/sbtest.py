# SBTEST.COM: Sound Blaster detect + DMA melody (port 220h, IRQ 7, DMA 1)
import sys, os, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from asm16 import Asm

RATE = 11025
NOTES = [262, 330, 392, 523, 392, 330, 262, 0, 523, 659, 784, 1047]
LEN = RATE // 5            # 0.2 s per note
notes_src = ''.join('  dw %d\n' % (RATE // (2 * f) if f else 0) for f in NOTES)

SRC = r'''
start:
  mov dx, m_hello
  call puts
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
  jmp nosb
.got:
  mov dx, 0x22A
  in al, dx
  cmp al, 0xAA
  je .ok
  jmp nosb
.ok:
  mov dx, m_found
  call puts
  mov al, 0xE1
  call dspw
  call dspr
  call hex2
  mov dl, '.'
  mov ah, 2
  int 0x21
  call dspr
  call hex2
  mov dx, m_crlf
  call puts
  ; IRQ 7 = INT 0Fh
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
  mov al, 0xF2
  call dspw
  call waitirq
  mov dx, m_f2
  call puts
  call result
  mov al, 0xD1
  call dspw
  mov al, 0x40
  call dspw
  mov al, ''' + str(256 - 1000000 // RATE) + r'''
  call dspw
  mov dx, m_play
  call puts
  mov si, notes
  mov cx, ''' + str(len(NOTES)) + r'''
.n:
  push cx
  mov bx, [si]
  add si, 2
  push si
  call gen
  call play
  call waitirq
  call result
  pop si
  pop cx
  loop .n
  mov al, 0xD3
  call dspw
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
  mov dx, m_irqs
  call puts
  mov ax, [irqcnt]
  call hex4
  mov dx, m_crlf
  call puts
  mov ax, 0x4C00
  int 0x21
nosb:
  mov dx, m_nosb
  call puts
  mov ax, 0x4C01
  int 0x21

; ---- square wave, half period bx samples (0 = silence) -> 7000:0000
gen:
  push es
  mov ax, 0x7000
  mov es, ax
  xor di, di
  mov cx, ''' + str(LEN) + r'''
  mov dx, bx
  mov al, 0xC0
  or bx, bx
  jnz .l
  mov al, 0x80
.l:
  stosb
  or bx, bx
  jz .n
  dec dx
  jnz .n
  mov dx, bx
  xor al, 0x80
.n:
  loop .l
  pop es
  ret

; ---- DMA 1: 7000:0000, LEN bytes; DSP 14h
play:
  mov byte [done], 0
  mov al, 5
  out 0x0A, al
  xor al, al
  out 0x0C, al
  mov al, 0x49
  out 0x0B, al
  xor al, al
  out 0x02, al
  out 0x02, al
  mov al, 7
  out 0x83, al
  mov al, ''' + str((LEN - 1) & 0xFF) + r'''
  out 0x03, al
  mov al, ''' + str((LEN - 1) >> 8) + r'''
  out 0x03, al
  mov al, 1
  out 0x0A, al
  mov al, 0x14
  call dspw
  mov al, ''' + str((LEN - 1) & 0xFF) + r'''
  call dspw
  mov al, ''' + str((LEN - 1) >> 8) + r'''
  call dspw
  ret

; ---- wait for [done] or 1 s
waitirq:
  push es
  xor ax, ax
  mov es, ax
  mov bx, es:[0x46C]
  add bx, 18
.w:
  cmp byte [done], 0
  jne .x
  mov ax, es:[0x46C]
  cmp ax, bx
  jne .w
  mov byte [tmo], 1
.x:
  mov byte [done], 0
  pop es
  ret

result:
  cmp byte [tmo], 0
  je .ok
  mov byte [tmo], 0
  mov dx, m_tmo
  jmps .p
.ok:
  mov dx, m_dot
.p:
  call puts
  ret

irqh:
  push ax
  push dx
  push ds
  push cs
  pop ds
  inc word [irqcnt]
  mov byte [done], 1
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
dspr:
  mov dx, 0x22E
.w:
  in al, dx
  test al, 0x80
  jz .w
  mov dx, 0x22A
  in al, dx
  ret

puts:
  mov ah, 9
  int 0x21
  ret
hex4:
  push ax
  mov al, ah
  call hex2
  pop ax
hex2:
  push ax
  shr al, 4
  call hex1
  pop ax
hex1:
  and al, 0x0F
  add al, 0x30
  cmp al, 0x39
  jbe .d
  add al, 7
.d:
  mov dl, al
  mov ah, 2
  int 0x21
  ret

m_hello: db "Sound Blaster test (A220 I7 D1)", 13, 10, "$"
m_found: db "DSP found, version $"
m_nosb: db "No Sound Blaster at 220h", 13, 10, "$"
m_f2: db "IRQ 7 test (F2): $"
m_play: db "Playing 12 notes by DMA: $"
m_irqs: db 13, 10, "IRQs taken: $"
m_tmo: db "T$"
m_dot: db "*$"
m_crlf: db 13, 10, "$"
done: db 0
tmo: db 0
irqcnt: dw 0
oldoff: dw 0
oldseg: dw 0
notes:
''' + notes_src

a = Asm()
code = a.assemble(SRC)
out = sys.argv[1] if len(sys.argv) > 1 else 'SBTEST.COM'
open(out, 'wb').write(code)
print(len(code), 'bytes')
