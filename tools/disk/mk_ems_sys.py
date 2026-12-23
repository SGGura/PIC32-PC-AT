#!/usr/bin/env python3
"""Build EMS.SYS: the DOS side of the emulator's EMS (LIM 4.0).

The driver only makes EMS visible to DOS programs; all INT 67h functions
run inside the emulator (firmware/PC_AT.X/Source/AT/ems.c):
  - character device "EMMXXXX0" (programs open it, or look for the name
    at <INT 67h segment>:000A);
  - INT 67h -> driver:0016 = JMP FAR F000:0167 (emulator HLE stub);
  - turns EMS on with INT 67h AX=FFA5h.
Holding Shift (or CC on the built-in keyboard) while DOS boots skips
installation: the device is renamed "$MMXXXX0" and INT 67h stays unhooked.

Resident part: 65 bytes. Usage in CONFIG.SYS:  DEVICE=EMS.SYS

  python mk_ems_sys.py [out.sys]      (default: EMS.SYS next to this script)
"""
from __future__ import print_function
import os
import struct
import sys

MSG_ON = b"EMS 4.0 (PSRAM), page frame D000\r\n$"
MSG_OFF = b"EMS disabled (Shift held)\r\n$"


def build():
    c = bytearray()

    def at(off):
        assert len(c) == off, (hex(len(c)), hex(off))

    # ---- device header
    c += struct.pack('<IHHH', 0xFFFFFFFF, 0x8000, 0x001B, 0x0026)	# next, char dev, strat, intr
    c += b'EMMXXXX0'
    at(0x12)
    c += b'\x00' * 4                     # 0012: request header pointer
    at(0x16)
    c += b'\xEA\x67\x01\x00\xF0'         # 0016: jmp far F000:0167 (INT 67h entry)
    # ---- strategy
    at(0x1B)
    c += b'\x2E\x89\x1E\x12\x00'         # mov cs:[0012],bx
    c += b'\x2E\x8C\x06\x14\x00'         # mov cs:[0014],es
    c += b'\xCB'                         # retf
    # ---- interrupt
    at(0x26)
    c += b'\x1E\x53\x50'                 # push ds / push bx / push ax
    c += b'\x2E\xC5\x1E\x12\x00'         # lds bx,cs:[0012]
    c += b'\x8A\x47\x02'                 # mov al,[bx+2]   (command code)
    c += b'\x0A\xC0'                     # or al,al
    c += b'\x75\x03'                     # jnz done
    c += b'\xE8\x09\x00'                 # call init (0041)
    at(0x38)                             # done:
    c += b'\xC7\x47\x03\x00\x01'         # mov word [bx+3],0100h  (status: done)
    c += b'\x58\x5B\x1F\xCB'             # pop ax / pop bx / pop ds / retf
    res_end = len(c)
    at(0x41)
    # ---- init (discarded after installation)
    c += b'\xC7\x47\x0E' + struct.pack('<H', res_end)	# mov word [bx+0Eh],res_end
    c += b'\x8C\x4F\x10'                 # mov [bx+10h],cs   (break address)
    c += b'\xB4\x02\xCD\x16'             # mov ah,2 / int 16h  (shift flags)
    c += b'\xA8\x03'                     # test al,3 (right/left Shift)
    at(0x4F)
    c += b'\x75\x1C'                     # jnz skip (006D)
    c += b'\x06'                         # push es
    c += b'\x31\xC0\x8E\xC0'             # xor ax,ax / mov es,ax
    c += b'\x26\xC7\x06\x9C\x01\x16\x00' # mov word es:[019Ch],0016h  (INT 67h offset)
    c += b'\x26\x8C\x0E\x9E\x01'         # mov es:[019Eh],cs          (INT 67h segment)
    c += b'\x07'                         # pop es
    c += b'\xB8\xA5\xFF\xCD\x67'         # mov ax,0FFA5h / int 67h  (EMS on)
    at(0x68)
    msg_on = 0x7F
    msg_off = msg_on + len(MSG_ON)
    c += b'\xBA' + struct.pack('<H', msg_on)	# mov dx,msg_on
    c += b'\xEB\x09'                     # jmp print (0076)
    at(0x6D)                             # skip:
    c += b'\x2E\xC6\x06\x0A\x00\x24'     # mov byte cs:[000Ah],'$'  (hide the device)
    c += b'\xBA' + struct.pack('<H', msg_off)	# mov dx,msg_off
    at(0x76)                             # print:
    c += b'\x1E\x0E\x1F'                 # push ds / push cs / pop ds
    c += b'\xB4\x09\xCD\x21'             # mov ah,9 / int 21h
    c += b'\x1F\xC3'                     # pop ds / ret
    at(msg_on)
    c += MSG_ON
    c += MSG_OFF
    return bytes(c)


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    data = build()
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, 'EMS.SYS')
    open(out, 'wb').write(data)
    print('written', out, len(data), 'bytes')


if __name__ == '__main__':
    main()
