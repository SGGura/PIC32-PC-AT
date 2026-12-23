# Capture the FM register log (lines "d RR VV", d = 100 us since the previous write) from the board: python fmcap.py COM5 seconds out.log [command...]
# The commands (HostLink text commands, e.g. "TYPE prince" "KEY ENTER") are sent after the log starts.
import sys, time, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../PC_AT.X/Tools"))
from pcat_link import open_serial
port, secs, out = sys.argv[1], float(sys.argv[2]), sys.argv[3]
cmds = sys.argv[4:]
s = open_serial(port, 921600)
s.write(b"SB LOG 1\r"); time.sleep(0.2)
for c in cmds:
    s.write(c.encode() + b"\r"); time.sleep(0.3)
buf = bytearray(); end = time.time() + secs
while time.time() < end:
    buf += s.read(65536)
buf = bytearray()   # the log itself comes with "SB LOG 0"
s.write(b"SB LOG 0\r"); end = time.time() + 60
while time.time() < end and b"FM log end" not in buf:
    buf += s.read(65536)
open(out, "wb").write(buf)
n = sum(1 for l in buf.decode("ascii", "replace").splitlines() if len(l.split()) == 3)
print(out, len(buf), "bytes,", n, "register writes")
