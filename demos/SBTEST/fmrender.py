# Render a register log from fmcap.py to WAV with the model: python fmrender.py in.log out.wav [shift]
import sys, re
import opl2_model as M
log, out = sys.argv[1], sys.argv[2]
if len(sys.argv) > 3: M.SHIFT = int(sys.argv[3])
o = M.OPL(); samples = []; t = 0.0; peaks = []
for line in open(log, errors='replace'):
    m = re.fullmatch(r'(\d+) ([0-9A-F]{2}) ([0-9A-F]{2})', line.strip())
    if not m: continue
    t += int(m.group(1)) * 1e-4 * M.RATE
    while len(samples) + M.DIV <= t:
        b, p = o.render(M.DIV); samples += b; peaks.append(p)
    o.write(int(m.group(2), 16), int(m.group(3), 16))
for _ in range(M.RATE // M.DIV):
    b, p = o.render(M.DIV); samples += b; peaks.append(p)
M.write_wav(out, samples)
import statistics
nz = sorted(p for p in peaks if p)
clip = sum(1 for v in samples if v in (127, -128))
print(out, '%.1f s' % (len(samples) / M.RATE), 'peak max', max(peaks), 'p99', nz[int(len(nz) * .99)] if nz else 0,
      'p50', nz[len(nz) // 2] if nz else 0, 'clipped %.2f%%' % (100.0 * clip / len(samples)))
