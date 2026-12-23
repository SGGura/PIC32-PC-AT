import sys
def szdd(data):
    assert data[:8] == b'SZDD\x88\xf0\x27\x33', 'not SZDD'
    size = int.from_bytes(data[10:14], 'little')
    win = bytearray(b' ' * 4096); pos = 4096 - 16
    out = bytearray(); i = 14
    while i < len(data) and len(out) < size:
        flags = data[i]; i += 1
        for bit in range(8):
            if i >= len(data) or len(out) >= size: break
            if flags & (1 << bit):
                b = data[i]; i += 1
                out.append(b); win[pos] = b; pos = (pos + 1) & 4095
            else:
                if i + 1 >= len(data): break
                b1, b2 = data[i], data[i + 1]; i += 2
                off = b1 | ((b2 & 0xF0) << 4); ln = (b2 & 0x0F) + 3
                for k in range(ln):
                    b = win[(off + k) & 4095]
                    out.append(b); win[pos] = b; pos = (pos + 1) & 4095
    return bytes(out[:size])
src, dst = sys.argv[1], sys.argv[2]
d = szdd(open(src, 'rb').read())
open(dst, 'wb').write(d)
print(dst, len(d), d[:2])
