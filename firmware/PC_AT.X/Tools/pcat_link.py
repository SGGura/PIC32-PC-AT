#!/usr/bin/env python3
"""pcat_link - PC_AT emulator board control and SD card files over UART4.

Windows: no extra modules (the COM port is opened through kernel32).
Linux / macOS: pip install pyserial.  Files inside images: pip install pyfatfs.

  python pcat_link.py -p COM5 info
  python pcat_link.py -p COM5 stop | run | reset | warm | reboot
  python pcat_link.py -p COM5 ls [/path]
  python pcat_link.py -p COM5 get /HDD.IMG [local]
  python pcat_link.py -p COM5 put local [/remote]
  python pcat_link.py -p COM5 sync local [/remote]   (only changed 4 KB blocks)
  python pcat_link.py -p COM5 rm /path | mkdir /path

Part of a file (numbers: decimal, 0x hex, K/M suffix, or 's' = 512-byte sectors):
  python pcat_link.py -p COM5 get /HDD.IMG mbr.bin --offset 0 --length 512
  python pcat_link.py -p COM5 get /HDD.IMG --offset 17s --length 1s --hex
  python pcat_link.py -p COM5 put mbr.bin /HDD.IMG --offset 0
     (writes mbr.bin over that place; the rest of the file is kept)

Files inside a disk image on the card (FAT12/16/32; needs: pip install pyfatfs).
Only the sectors needed are transferred, the image is not copied whole:
  python pcat_link.py -p COM5 img ls  /HDD.IMG [/DOS]
  python pcat_link.py -p COM5 img get /HDD.IMG /DOS/COMMAND.COM [local]
  python pcat_link.py -p COM5 img put /HDD.IMG prog.exe [/UTILS/]
  (a directory is copied with its contents; hard disk images: the first
   FAT partition, or --part N; names are written as DOS 8.3, upper case)
  python pcat_link.py -p COM5 say STATUS              (text command, prints reply)

Keyboard and screen of the emulated PC:
  python pcat_link.py -p COM5 type "dir c:\\n"        (\\n Enter, \\t Tab, \\e Esc, \\b BS)
  python pcat_link.py -p COM5 key F10 ENTER CTRL+C ALT+X CTRL+ALT+DEL UP DOWN
  python pcat_link.py -p COM5 screen [--attr]
  python pcat_link.py -p COM5 wait "bytes free" [--timeout 30]   (exit 1 on timeout)

Mouse (as from the PS/2 mouse; counts, +y = down) and graphics screenshot:
  python pcat_link.py -p COM5 mouse 40 -20 [L|R|LR]  (move, buttons held after)
  python pcat_link.py -p COM5 click [L|R] [--count 2]
  python pcat_link.py -p COM5 shot screen.png        (text, CGA or EGA screen -> PNG)

SD card access needs the emulation stopped; the tool stops it itself.
After reading it lets the emulation run again if it was running.
After writing it stays stopped: 'run' continues (the PC restarts when a
disk image of the emulator was changed). Port also from env PCAT_PORT.
Protocol: Source/HostLink.h of the firmware project.
"""
import argparse
import io
import os
import struct
import sys
import time
import zlib

PROTO = 1
CMD = dict(INFO=0x01, STOP=0x02, RUN=0x03, RESET=0x04, WARM=0x05, REBOOT=0x06,
           KEYS=0x08, SCREEN=0x09, MOUSE=0x0A, GFXINFO=0x0B, GFXREAD=0x0C,
           LIST=0x10, STAT=0x11, READ=0x12, WRITE=0x13, CRC=0x14, CLOSE=0x15,
           DELETE=0x16, MKDIR=0x17)
FRESULT = ["OK", "DISK_ERR", "INT_ERR", "NOT_READY", "NO_FILE", "NO_PATH",
           "INVALID_NAME", "DENIED (or card full)", "EXIST", "INVALID_OBJECT",
           "WRITE_PROTECTED", "INVALID_DRIVE", "NOT_ENABLED", "NO_FILESYSTEM",
           "MKFS_ABORTED", "TIMEOUT", "LOCKED", "NOT_ENOUGH_CORE",
           "TOO_MANY_OPEN_FILES", "INVALID_PARAMETER"]
STATUS = {1: "bad CRC", 2: "unknown command", 3: "bad arguments",
          4: "emulation running (STOP first)", 5: "no SD card",
          6: "no PSRAM: SD access unavailable", 7: "keyboard queue full"}
AM_DIR = 0x10
BLOCK = 4096


class LinkError(Exception):
    pass


class StatusError(LinkError):
    def __init__(self, cmd, st):
        self.st = st
        if st >= 0x20:
            n = st - 0x20
            text = "FatFs " + (FRESULT[n] if n < len(FRESULT) else str(n))
        else:
            text = STATUS.get(st, "status %d" % st)
        LinkError.__init__(self, "%s: %s" % (cmd, text))


def status_text(st):
    return str(StatusError("", st))[2:]


class Link:
    """Request/response over a byte stream with read(n)/write(b)/timeout."""

    def __init__(self, port, verbose=False):
        self.port = port
        self.seq = 0
        self.verbose = verbose
        self.text = bytearray()        # log text seen between frames

    def _log(self, b):
        self.text += b
        if self.verbose:
            sys.stderr.write(b.decode("cp1251", "replace"))

    def _read_exact(self, n, deadline):
        out = bytearray()
        while len(out) < n:
            if time.monotonic() > deadline:
                return None
            chunk = self.port.read(n - len(out))
            if chunk:
                out += chunk
        return bytes(out)

    def _recv(self, cmd, seq, deadline):
        """Wait for AA 56 cmd seq; anything else is log text."""
        prev = None
        while True:
            b = self._read_exact(1, deadline)
            if b is None:
                return None
            if prev == 0xAA and b[0] == 0x56:
                hdr = self._read_exact(5, deadline)
                if hdr is None:
                    return None
                rcmd, rseq, st, ln = struct.unpack("<BBBH", hdr)
                body = self._read_exact(ln + 4, deadline)
                if body is None:
                    return None
                data, crc = body[:ln], struct.unpack("<I", body[ln:])[0]
                if zlib.crc32(hdr + data) != crc:
                    raise LinkError("bad CRC in reply")
                if rcmd == cmd and rseq == seq:
                    return st, data
                prev = None             # stale reply of an earlier try
                continue
            if prev == 0xAA:
                self._log(bytes([prev]))
            if b[0] != 0xAA:
                self._log(b)
                prev = None
            else:
                prev = 0xAA

    def request(self, name, payload=b"", timeout=2.0, tries=4, ok=(0,), ok_retry=()):
        """ok_retry: statuses that mean success on a repeat (the reply to
        the first try was lost, e.g. DELETE then says NO_FILE)"""
        cmd = CMD[name]
        last = "no reply"
        for attempt in range(tries):
            self.seq = (self.seq + 1) & 0xFF
            body = struct.pack("<BBH", cmd, self.seq, len(payload)) + payload
            frame = b"\xAA\x55" + body + struct.pack("<I", zlib.crc32(body))
            self.port.write(frame)
            try:
                r = self._recv(cmd, self.seq, time.monotonic() + timeout)
            except LinkError as e:
                last = str(e)
                time.sleep(0.6)         # board drops a broken frame after 0.5 s
                continue
            if r is None:
                last = "no reply (timeout)"
                time.sleep(0.6)
                continue
            st, data = r
            if st == 1:                 # board saw a bad CRC: send again
                last = "board: bad CRC"
                continue
            if st not in ok and not (attempt and st in ok_retry):
                raise StatusError(name, st)
            return data
        raise LinkError("%s: %s" % (name, last))

    def text_command(self, line, wait=0.5):
        self.port.write(line.encode("ascii") + b"\r")
        end = time.monotonic() + wait
        out = bytearray()
        while time.monotonic() < end:
            c = self.port.read(256)
            if c:
                out += c
                end = max(end, time.monotonic() + 0.15)
        return out.decode("cp1251", "replace")


class Board:
    def __init__(self, link):
        self.l = link
        self.was_running = None
        self.wrote = False

    # ---- control ----
    def info(self):
        d = self.l.request("INFO")
        proto, run, sd, closed, lost, maxd = struct.unpack("<BBBBIH", d[:10])
        return dict(proto=proto, running=bool(run), sd=bool(sd),
                    disks_closed=bool(closed), rx_lost=lost, max_data=maxd,
                    version=d[10:].decode("ascii", "replace"))

    def stop(self):
        self.l.request("STOP")

    def run(self):
        self.l.request("RUN")    # repeat is harmless: already running = no-op

    def ensure_stopped(self):
        if self.was_running is None:
            inf = self.info()
            if inf["proto"] != PROTO:
                raise LinkError("board protocol %d, tool %d" % (inf["proto"], PROTO))
            self.was_running = inf["running"]
            if not inf["sd"]:
                raise LinkError("no SD card in the board")
        self.stop()

    def finish(self):
        """after the files: resume if it was running and nothing was written"""
        try:
            self.l.request("CLOSE")
        except LinkError:
            pass
        if self.was_running and not self.wrote:
            self.run()
        elif self.wrote:
            print("emulation stopped; 'run' continues it"
                  " (restarts the PC if a disk image was changed)")

    # ---- files ----
    @staticmethod
    def _p(path):
        b = path.replace("\\", "/").encode("cp1251")
        if not 0 < len(b) < 256:
            raise LinkError("bad path " + path)
        return b

    def ls(self, path="/"):
        out, start = [], 0
        while True:
            d = self.l.request("LIST", struct.pack("<H", start) + self._p(path))
            more, o = d[0], 1
            while o < len(d):
                attr, size, nl = struct.unpack("<BIB", d[o:o + 6])
                out.append((d[o + 6:o + 6 + nl].decode("cp1251", "replace"), attr, size))
                o += 6 + nl
                start += 1
            if not more:
                return out

    def stat(self, path):
        try:
            d = self.l.request("STAT", self._p(path))
        except StatusError as e:
            if e.st in (0x20 + 4, 0x20 + 5):   # NO_FILE, NO_PATH
                return None
            raise
        attr, size = struct.unpack("<BI", d)
        return attr, size

    def read(self, path, off, n):
        return self.l.request("READ", struct.pack("<IH", off, n) + self._p(path))

    def write(self, path, off, data, create=False):
        p = self._p(path)
        self.wrote = True
        d = self.l.request("WRITE", struct.pack("<IBB", off, 1 if create else 0, len(p)) + p + data)
        if struct.unpack("<I", d)[0] != len(data):
            raise LinkError("short write")

    def crcs(self, path, off, blk, count):
        d = self.l.request("CRC", struct.pack("<IIH", off, blk, count) + self._p(path),
                           timeout=2.0 + blk * count / 300e3)
        return list(struct.unpack("<%dI" % count, d))

    def rm(self, path):
        self.wrote = True
        self.l.request("DELETE", self._p(path), ok_retry=(0x20 + 4,))      # NO_FILE

    def mkdir(self, path):
        self.wrote = True
        self.l.request("MKDIR", self._p(path), ok_retry=(0x20 + 8,))       # EXIST


class Progress:
    def __init__(self, total, what):
        self.total, self.what, self.t0, self.last = max(total, 1), what, time.monotonic(), 0

    def __call__(self, done, final=False):
        now = time.monotonic()
        if not final and now - self.last < 0.3:
            return
        self.last = now
        dt = max(now - self.t0, 1e-6)
        sys.stdout.write("\r%s %5.1f%%  %d/%d  %.1f KB/s   " % (
            self.what, 100.0 * done / self.total, done, self.total, done / dt / 1024))
        if final:
            sys.stdout.write("\n")
        sys.stdout.flush()


def parse_num(t):
    """123, 0x1F0, 64K, 2M, 17s (sectors of 512)"""
    if t is None:
        return None
    t = t.strip().lower()
    mul = 1
    for suf, m in (("s", 512), ("k", 1024), ("m", 1024 * 1024)):
        if t.endswith(suf) and not t.startswith("0x"):
            t, mul = t[:-1], m
    try:
        return int(t, 0) * mul
    except ValueError:
        raise LinkError("bad number: " + t)


def hexdump(data, base):
    for i in range(0, len(data), 16):
        row = data[i:i + 16]
        print("%08X  %-48s %s" % (base + i, " ".join("%02X" % c for c in row),
                                 "".join(chr(c) if 32 <= c < 127 else "." for c in row)))


def remote_name(local, remote):
    if not remote:
        return "/" + os.path.basename(local)
    if remote.endswith("/"):
        return remote + os.path.basename(local)
    return remote


def do_get(b, remote, local, start=None, length=None, hexout=False):
    st = b.stat(remote)
    if st is None:
        raise LinkError("no such file: " + remote)
    if st[0] & AM_DIR:
        raise LinkError(remote + " is a directory")
    fsize = st[1]
    start = start or 0
    if start > fsize:
        raise LinkError("offset %d is past the end (%d bytes)" % (start, fsize))
    end = fsize if length is None else min(fsize, start + length)
    if length is not None and start + length > fsize:
        print("note: file is %d bytes, reading %d" % (fsize, end - start))
    size = end - start
    if hexout:
        out = bytearray()
        while start + len(out) < end:
            d = b.read(remote, start + len(out), min(BLOCK, end - start - len(out)))
            if not d:
                raise LinkError("file got shorter on the card")
            out += d
        hexdump(out, start)
        return
    local = local or os.path.basename(remote.rstrip("/"))
    if os.path.isdir(local):
        local = os.path.join(local, os.path.basename(remote))
    pr = Progress(size, "get")
    with open(local + ".part", "wb") as f:
        off = start
        while off < end:
            d = b.read(remote, off, min(BLOCK, end - off))
            if not d:
                raise LinkError("file got shorter on the card")
            f.write(d)
            off += len(d)
            pr(off - start)
    pr(size, True)
    os.replace(local + ".part", local)
    if start or end != fsize:
        print("%s [%d..%d) -> %s (%d bytes)" % (remote, start, end, local, size))
    else:
        print("%s -> %s (%d bytes)" % (remote, local, size))


def do_put_at(b, local, remote, start, length=None):
    """write local over remote from start; the rest of the file is kept"""
    remote = remote_name(local, remote)
    data = open(local, "rb").read()
    if length is not None:
        data = data[:length]
    st = b.stat(remote)
    if st is None:
        raise LinkError("no such file: %s (a part is written only into an existing file)" % remote)
    if start > st[1]:
        raise LinkError("offset %d is past the end (%d bytes)" % (start, st[1]))
    pr = Progress(len(data), "put")
    off = 0
    while off < len(data):
        b.write(remote, start + off, data[off:off + BLOCK])
        off += BLOCK
        pr(min(off, len(data)))
    pr(len(data), True)
    if not same_range(b, remote, start, data):
        raise LinkError("verify: CRC differs")
    grew = start + len(data) - st[1]
    print("%s -> %s at %d (%d bytes%s)" % (local, remote, start, len(data),
          ", file grew by %d" % grew if grew > 0 else ""))


def do_put(b, local, remote):
    remote = remote_name(local, remote)
    data = open(local, "rb").read()
    pr = Progress(len(data), "put")
    off = 0
    b.write(remote, 0, data[:BLOCK], create=True)
    off = min(BLOCK, len(data))
    pr(off)
    while off < len(data):
        b.write(remote, off, data[off:off + BLOCK])
        off += BLOCK
        pr(min(off, len(data)))
    pr(len(data), True)
    verify(b, remote, data)
    print("%s -> %s (%d bytes)" % (local, remote, len(data)))


def remote_crcs(b, remote, size):
    n = (size + BLOCK - 1) // BLOCK
    out, i = [], 0
    pr = Progress(size, "compare")
    while i < n:
        k = min(256, n - i)                    # 1 MB per request
        out += b.crcs(remote, i * BLOCK, BLOCK, k)
        i += k
        pr(min(i * BLOCK, size))
    pr(size, True)
    return out


def same_range(b, remote, start, data):
    """CRC of data against the card, 1 MB per request (board limit)"""
    step = 1024 * 1024
    for o in range(0, len(data), step):
        part = data[o:o + step]
        if b.crcs(remote, start + o, len(part), 1)[0] != zlib.crc32(part):
            return False
    return True


def verify(b, remote, data):
    st = b.stat(remote)
    if st is None or st[1] != len(data):
        raise LinkError("verify: size on the card %s, expected %d" % (st and st[1], len(data)))
    if not same_range(b, remote, 0, data):
        raise LinkError("verify: CRC differs")


def do_sync(b, local, remote):
    remote = remote_name(local, remote)
    data = open(local, "rb").read()
    st = b.stat(remote)
    if st is None or st[1] != len(data):
        print("size differs or no file on the card: full copy")
        return do_put(b, local, remote)
    rc = remote_crcs(b, remote, len(data))
    diff = [i for i, c in enumerate(rc)
            if zlib.crc32(data[i * BLOCK:(i + 1) * BLOCK]) != c]
    if not diff:
        print("%s: no changes" % remote)
        return
    pr = Progress(len(diff) * BLOCK, "sync")
    for k, i in enumerate(diff):
        b.write(remote, i * BLOCK, data[i * BLOCK:(i + 1) * BLOCK])
        pr((k + 1) * BLOCK)
    pr(len(diff) * BLOCK, True)
    verify(b, remote, data)
    print("%s: %d of %d blocks written" % (remote, len(diff), len(rc)))


# ---------------------------------------------------------------------------
# Files inside a disk image on the card: pyfatfs on a file object whose
# 4 KB blocks are read from the card on demand and written back on flush.
# ---------------------------------------------------------------------------
class RemoteFile(io.RawIOBase):
    def __init__(self, board, path, writable):
        st = board.stat(path)
        if st is None:
            raise LinkError("no such file: " + path)
        if st[0] & AM_DIR:
            raise LinkError(path + " is a directory")
        self.b, self.path, self.size, self.w = board, path, st[1], writable
        self.pos = 0
        self.cache = {}
        self.dirty = set()
        self.blocks_read = 0

    def readable(self):
        return True

    def seekable(self):
        return True

    def writable(self):
        return self.w

    def seek(self, off, whence=0):
        if whence == 1:
            off += self.pos
        elif whence == 2:
            off += self.size
        if off < 0:
            raise OSError("negative seek")
        self.pos = off
        return off

    def tell(self):
        return self.pos

    def _blk(self, i):
        blk = self.cache.get(i)
        if blk is None:
            n = min(BLOCK, self.size - i * BLOCK)
            blk = bytearray(self.b.read(self.path, i * BLOCK, n))
            if len(blk) != n:
                raise LinkError("image got shorter on the card")
            self.cache[i] = blk
            self.blocks_read += 1
        return blk

    def readinto(self, buf):
        n = min(len(buf), self.size - self.pos)
        if n <= 0:
            return 0
        mv = memoryview(buf).cast("B")
        done = 0
        while done < n:
            i, o = divmod(self.pos, BLOCK)
            blk = self._blk(i)
            k = min(n - done, len(blk) - o)
            mv[done:done + k] = blk[o:o + k]
            done += k
            self.pos += k
        return n

    def write(self, data):
        if not self.w:
            raise io.UnsupportedOperation("image opened read-only")
        data = bytes(data)
        if self.pos + len(data) > self.size:
            raise LinkError("write past the end of the image")
        done = 0
        while done < len(data):
            i, o = divmod(self.pos, BLOCK)
            blk = self._blk(i)
            k = min(len(data) - done, len(blk) - o)
            blk[o:o + k] = data[done:done + k]
            self.dirty.add(i)
            done += k
            self.pos += k
        return len(data)

    def flush(self):
        if not self.dirty:
            return
        pr = Progress(len(self.dirty) * BLOCK, "write")
        for k, i in enumerate(sorted(self.dirty)):
            self.b.write(self.path, i * BLOCK, bytes(self.cache[i]))
            pr((k + 1) * BLOCK)
        pr(len(self.dirty) * BLOCK, True)
        print("%d blocks of 4 KB written to %s" % (len(self.dirty), self.path))
        self.dirty.clear()

    def close(self):
        pass        # flushed explicitly while the link is up


FAT_TYPES = (0x01, 0x04, 0x06, 0x0B, 0x0C, 0x0E)


def fs_offset(rf, part):
    """byte offset of the FAT file system: 0 for a floppy, else partition"""
    rf.seek(0)
    s0 = rf.read(512)
    bpb = (s0[0] in (0xEB, 0xE9) and struct.unpack("<H", s0[11:13])[0] == 512
           and s0[16] in (1, 2) and s0[21] >= 0xF0)
    if part is None and bpb:
        return 0
    if s0[510:512] != b"\x55\xAA":
        raise LinkError("no FAT boot sector and no partition table")
    ents = []
    for k in range(4):
        e = s0[446 + 16 * k:462 + 16 * k]
        ents.append((e[4], struct.unpack("<I", e[8:12])[0]))
    if part is not None:
        if not 1 <= part <= 4 or not ents[part - 1][1]:
            raise LinkError("no partition %d" % part)
        return ents[part - 1][1] * 512
    for typ, lba in ents:
        if typ in FAT_TYPES and lba:
            return lba * 512
    raise LinkError("no FAT partition in the image")


class ImageFS:
    def __init__(self, board, image, writable, part=None):
        import warnings
        try:
            with warnings.catch_warnings():
                warnings.simplefilter("ignore")      # pkg_resources deprecation in fs
                from pyfatfs.PyFatFS import PyFatBytesIOFS
        except ImportError:
            raise LinkError("pyfatfs is needed:  pip install pyfatfs")
        self.rf = RemoteFile(board, image, writable)
        off = fs_offset(self.rf, part)
        self.rf.seek(0)
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")      # "not cleanly unmounted"
            self.fs = PyFatBytesIOFS(self.rf, encoding="cp866", offset=off,
                                     preserve_case=False)

    def close(self):
        self.fs.close()          # FAT written back, volume marked clean
        self.rf.flush()


def img_path(p):
    p = (p or "/").replace("\\", "/")
    return p if p.startswith("/") else "/" + p


def do_img_ls(b, image, path, part):
    im = ImageFS(b, image, False, part)
    try:
        path = img_path(path)
        if not im.fs.isdir(path):
            raise LinkError("not a directory in the image: " + path)
        total = 0
        for e in sorted(im.fs.scandir(path, namespaces=["details"]),
                        key=lambda e: (not e.is_dir, e.name)):
            t = e.modified.strftime("%Y-%m-%d %H:%M") if e.modified else ""
            if e.is_dir:
                print("%-14s %12s  %s" % (e.name, "<DIR>", t))
            else:
                print("%-14s %12d  %s" % (e.name, e.size, t))
                total += e.size
        free = im.fs.fs.bytes_per_cluster * sum(1 for c in im.fs.fs.fat[2:] if c == 0)
        print("%d bytes in files, %d bytes free" % (total, free))
    finally:
        im.close()
    print("(%d KB read from the card)" % (im.rf.blocks_read * 4))


def do_img_get(b, image, src, local, part):
    im = ImageFS(b, image, False, part)
    try:
        src = img_path(src)
        if not im.fs.exists(src):
            raise LinkError("no such file in the image: " + src)
        name = src.rstrip("/").split("/")[-1] or "root"
        if local and os.path.isdir(local):
            local = os.path.join(local, name)
        local = local or name
        if im.fs.isdir(src):
            n = 0
            for path in im.fs.walk.files(src):
                rel = path[len(src.rstrip("/")) + 1:]
                dst = os.path.join(local, *rel.split("/"))
                os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
                with open(dst, "wb") as f:
                    f.write(im.fs.readbytes(path))
                n += 1
                print(path, "->", dst)
            print("%d files" % n)
        else:
            data = im.fs.readbytes(src)
            with open(local, "wb") as f:
                f.write(data)
            print("%s:%s -> %s (%d bytes)" % (image, src, local, len(data)))
    finally:
        im.close()
    print("(%d KB read from the card)" % (im.rf.blocks_read * 4))


def dos_name(n):
    return n.upper()


def do_img_put(b, image, local, dest, part):
    if not os.path.exists(local):
        raise LinkError("no such local file: " + local)
    im = ImageFS(b, image, True, part)
    ok = False
    try:
        fs = im.fs
        base = dos_name(os.path.basename(os.path.normpath(local)))
        dest = img_path(dest) if dest else "/"
        if dest.endswith("/") or fs.isdir(dest):
            dest = dest.rstrip("/") + "/" + base
        files = []
        if os.path.isdir(local):
            for root, dirs, names in os.walk(local):
                rel = os.path.relpath(root, local)
                d = dest if rel == "." else dest + "/" + "/".join(
                    dos_name(x) for x in rel.replace("\\", "/").split("/"))
                fs.makedirs(d, recreate=True)
                for nm in sorted(names):
                    files.append((os.path.join(root, nm), d + "/" + dos_name(nm)))
        else:
            parent = dest.rsplit("/", 1)[0] or "/"
            fs.makedirs(parent, recreate=True)
            files.append((local, dest))
        for src, dst in files:
            if fs.isdir(dst):
                raise LinkError("%s is a directory in the image" % dst)
            data = open(src, "rb").read()
            if fs.exists(dst):
                fs.remove(dst)      # pyfatfs cannot overwrite in place reliably
            fs.writebytes(dst, data)
            if fs.readbytes(dst) != data:
                raise LinkError("verify failed: " + dst)
            print("%s -> %s:%s (%d bytes)" % (src, image, dst, len(data)))
        ok = True
    finally:
        if ok:
            im.close()
        else:
            im.rf.dirty.clear()      # half-done change: leave the card as it was
    print("%d files" % len(files))


def run_img(b, args, part):
    x = args + [None] * (4 - len(args))
    try:
        if x[0] == "ls":
            do_img_ls(b, x[1], x[2], part)
        elif x[0] == "get":
            do_img_get(b, x[1], x[2], x[3], part)
        else:
            do_img_put(b, x[1], x[2], x[3], part)
    except LinkError:
        raise
    except Exception as e:       # pyfatfs / fs errors: nothing was written
        raise LinkError("image: %s: %s" % (type(e).__name__, e))


# ---------------------------------------------------------------------------
# Keyboard (XT set 1 scan codes, US layout) and text screen
# ---------------------------------------------------------------------------
def _ascii_map():
    m = {}
    for i, c in enumerate("qwertyuiop"):
        m[c] = (0x10 + i, 0)
    for i, c in enumerate("asdfghjkl"):
        m[c] = (0x1E + i, 0)
    for i, c in enumerate("zxcvbnm"):
        m[c] = (0x2C + i, 0)
    for c in list(m):
        m[c.upper()] = (m[c][0], 1)
    pairs = {0x02: "1!", 0x03: "2@", 0x04: "3#", 0x05: "4$", 0x06: "5%", 0x07: "6^",
             0x08: "7&", 0x09: "8*", 0x0A: "9(", 0x0B: "0)", 0x0C: "-_", 0x0D: "=+",
             0x1A: "[{", 0x1B: "]}", 0x27: ";:", 0x28: "'\"", 0x29: "`~", 0x2B: "\\|",
             0x33: ",<", 0x34: ".>", 0x35: "/?"}
    for sc, pr in pairs.items():
        m[pr[0]] = (sc, 0)
        m[pr[1]] = (sc, 1)
    m[" "] = (0x39, 0)
    m["\n"] = (0x1C, 0)
    m["\t"] = (0x0F, 0)
    m["\x1b"] = (0x01, 0)
    m["\b"] = (0x0E, 0)
    return m


ASCII_SC = _ascii_map()
KEY_NAMES = dict(ENTER=0x1C, ESC=0x01, BS=0x0E, TAB=0x0F, SPACE=0x39,
                 F1=0x3B, F2=0x3C, F3=0x3D, F4=0x3E, F5=0x3F, F6=0x40, F7=0x41,
                 F8=0x42, F9=0x43, F10=0x44, F11=0x57, F12=0x58,
                 UP=0x148, DOWN=0x150, LEFT=0x14B, RIGHT=0x14D, HOME=0x147,
                 END=0x14F, PGUP=0x149, PGDN=0x151, INS=0x152, DEL=0x153,
                 CTRL=0x1D, ALT=0x38, SHIFT=0x2A)


def sc_make(sc, up=False):
    out = [0xE0] if sc & 0x100 else []
    return out + [(sc & 0x7F) | (0x80 if up else 0)]


def keys_for_text(text):
    out = []
    for ch in text:
        if ch not in ASCII_SC:
            raise LinkError("cannot type %r (US layout, ASCII only)" % ch)
        sc, sh = ASCII_SC[ch]
        if sh:
            out.append(0x2A)
        out += sc_make(sc) + sc_make(sc, True)
        if sh:
            out.append(0xAA)
    return out


def keys_for_combo(combo):
    parts = combo.upper().split("+") if combo != "+" else ["+"]
    codes = []
    for p in parts:
        if p in KEY_NAMES:
            codes.append(KEY_NAMES[p])
        elif len(p) == 1 and p.lower() in ASCII_SC:
            codes.append(ASCII_SC[p.lower()][0])
        else:
            raise LinkError("unknown key: " + p)
    out = []
    for c in codes:
        out += sc_make(c)
    for c in reversed(codes):
        out += sc_make(c, True)
    return out


def unescape(t):
    return (t.replace("\\\\", "\x00").replace("\\n", "\n").replace("\\t", "\t")
             .replace("\\e", "\x1b").replace("\\b", "\b").replace("\x00", "\\"))


def send_keys(link, codes):
    i = 0
    while i < len(codes):
        chunk = bytes(codes[i:i + 64])
        try:
            link.request("KEYS", chunk)
            i += len(chunk)
        except StatusError as e:
            if e.st != 7:
                raise
            time.sleep(0.2)          # queue full: the guest takes 60 keys/s


def read_screen(link, attr=False):
    d = link.request("SCREEN", bytes([1 if attr else 0]), timeout=3.0)
    mode, cols, rows, cx, cy = d[:5]
    bright_bg = bool(mode & 0x80)      # blinking off: attr bit 7 = bright background
    mode &= 0x7F
    body = d[5:]
    lines = []
    for r in range(rows):
        if attr:
            row = body[r * cols * 2:(r + 1) * cols * 2]
            lines.append((row[0::2].decode("cp437"), bytes(row[1::2])))
        else:
            lines.append(body[r * cols:(r + 1) * cols].decode("cp437"))
    return dict(mode=mode, cols=cols, rows=rows, cursor=(cx, cy), lines=lines,
                bright_bg=bright_bg)


def printable(t):
    """box drawing to ASCII when the console cannot show it"""
    enc = getattr(sys.stdout, "encoding", None) or "ascii"
    try:
        t.encode(enc)
        return t
    except UnicodeEncodeError:
        pass
    out = []
    for ch in t:
        try:
            ch.encode(enc)
            out.append(ch)
        except UnicodeEncodeError:
            n = ord(ch)
            if ch in "\u2500\u2550":
                out.append("-")
            elif ch in "\u2502\u2551":
                out.append("|")
            elif 0x2500 <= n <= 0x257F:
                out.append("+")
            elif 0x2580 <= n <= 0x259F:
                out.append("#")
            else:
                out.append("?")
    return "".join(out)


def do_screen(link, attr):
    s = read_screen(link, attr)
    if not s["cols"]:
        print("[graphics mode %02Xh: no text]" % s["mode"])
        return
    for ln in s["lines"]:
        if attr:
            print(printable(ln[0].rstrip()))
            print("".join("%X" % (a & 15) for a in ln[1]).rstrip("7"))
        else:
            print(printable(ln.rstrip()))
    print("[mode %d, %dx%d, cursor %d,%d]" % (s["mode"], s["cols"], s["rows"],
                                             s["cursor"][0], s["cursor"][1]))


BTN = {"": 0, "L": 1, "R": 2, "LR": 3, "RL": 3}


def mouse_move(link, dx, dy, buttons=0):
    # in steps of at most 60 counts, ~100 per second like a real mouse
    n = max(1, (max(abs(dx), abs(dy)) + 59) // 60)
    sx = sy = 0
    for i in range(1, n + 1):
        x, y = dx * i // n, dy * i // n
        link.request("MOUSE", struct.pack("<hhB", x - sx, y - sy, buttons))
        sx, sy = x, y
        time.sleep(0.01)


def mouse_click(link, buttons, count):
    for _ in range(count):
        link.request("MOUSE", struct.pack("<hhB", 0, 0, buttons))
        time.sleep(0.08)
        link.request("MOUSE", struct.pack("<hhB", 0, 0, 0))
        time.sleep(0.12)


def png_write(path, w, h, rows):
    import zlib
    raw = b"".join(b"\0" + r for r in rows)
    def chunk(t, d):
        return (struct.pack(">I", len(d)) + t + d +
                struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def rgb565(c):
    r, g, b = (c >> 11) & 31, (c >> 5) & 63, c & 31
    return bytes(((r * 255 + 15) // 31, (g * 255 + 31) // 63, (b * 255 + 15) // 31))


EGA_RGB = [(0, 0, 0), (0, 0, 170), (0, 170, 0), (0, 170, 170), (170, 0, 0),
           (170, 0, 170), (170, 85, 0), (170, 170, 170), (85, 85, 85), (85, 85, 255),
           (85, 255, 85), (85, 255, 255), (255, 85, 85), (255, 85, 255),
           (255, 255, 85), (255, 255, 255)]


def load_font14():
    """CP437 8x14 font from the firmware sources (Source/AT/font_cp437_8x14.inc)"""
    import re
    here = os.path.dirname(os.path.abspath(__file__))
    src = os.path.join(here, "..", "Source", "AT", "font_cp437_8x14.inc")
    with open(src, "rb") as f:
        text = f.read().decode("latin-1")
    body = text[text.index("=") + 1:]
    vals = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})", body)]
    return [vals[i * 14:(i + 1) * 14] for i in range(256)]


def shot_text(link, path):
    """text mode: chars and attributes drawn with the EGA 8x14 font"""
    s = read_screen(link, attr=True)
    font = load_font14()
    cols, nrows = s["cols"], s["rows"]
    sx = 2 if cols <= 40 else 1              # 40-column modes: double width
    pal = [bytes(c) for c in EGA_RGB]
    cx, cy = s["cursor"]
    bgm = 15 if s.get("bright_bg") else 7
    rows = []
    for r, (chars, attrs) in enumerate(s["lines"]):
        codes = chars.encode("cp437", "replace")
        for y in range(14):
            row = bytearray()
            for c in range(cols):
                a = attrs[c] if c < len(attrs) else 7
                fg, bg = pal[a & 15], pal[(a >> 4) & bgm]
                bits = font[codes[c] if c < len(codes) else 32][y]
                if r == cy and c == cx and y >= 12:
                    bits = 0xFF
                for x in range(8):
                    px = fg if bits & (0x80 >> x) else bg
                    row += px * sx
            rows.append(bytes(row))
    png_write(path, cols * 8 * sx, nrows * 14, rows)
    print("%s: %dx%d (text %dx%d)" % (path, cols * 8 * sx, nrows * 14, cols, nrows))


def do_shot(link, path):
    d = link.request("GFXINFO", timeout=3.0)
    kind, w, h, start, bpl = struct.unpack("<BHHHH", d[:9])
    pal = [rgb565(c) for c in struct.unpack("<16H", d[9:41])]
    if kind == 0:
        return shot_text(link, path)
    def read(plane, off, n):
        out = b""
        while n:
            k = min(n, 4096)
            out += link.request("GFXREAD", struct.pack("<BIH", plane, off, k), timeout=3.0)
            off += k
            n -= k
        return out
    rows = []
    if kind == 1:
        size = bpl * h
        planes = [read(p, start, size) if start + size <= 0x10000 else
                  read(p, start, 0x10000 - start) + read(p, 0, size - (0x10000 - start))
                  for p in range(4)]
        for y in range(h):
            row = bytearray()
            for x in range(w):
                i, bit = y * bpl + (x >> 3), 0x80 >> (x & 7)
                v = sum(1 << p for p in range(4) if planes[p][i] & bit)
                row += pal[v]
            rows.append(bytes(row))
    else:
        mem = read(0, 0, 0x4000)
        for y in range(200):
            base = (y & 1) * 0x2000 + (y >> 1) * 80
            row = bytearray()
            for x in range(w):
                if kind == 3:
                    v = (mem[base + (x >> 3)] >> (7 - (x & 7))) & 1
                else:
                    v = (mem[base + (x >> 2)] >> (6 - 2 * (x & 3))) & 3
                row += pal[v]
            rows.append(bytes(row))
    png_write(path, w, h, rows)
    print("%s: %dx%d (%s)" % (path, w, h, {1: "EGA", 2: "CGA 4 colours", 3: "CGA 2 colours"}[kind]))


def do_wait(link, text, timeout):
    end = time.monotonic() + timeout
    while True:
        s = read_screen(link)
        if any(text in ln for ln in s["lines"]):
            print("found: " + text)
            return 0
        if time.monotonic() > end:
            print("timeout: %r not on the screen" % text)
            return 1
        time.sleep(0.3)


def do_ls(b, path):
    for name, attr, size in b.ls(path):
        print("%-28s %s" % (name, "<DIR>" if attr & AM_DIR else "%12d" % size))


class WinSerial:
    """Minimal COM port for Windows through kernel32 (when pyserial is absent)."""

    def __init__(self, port, baud, timeout=0.05):
        import ctypes
        from ctypes import wintypes
        self.k = k = ctypes.WinDLL("kernel32", use_last_error=True)
        k.CreateFileW.restype = wintypes.HANDLE
        name = port if port.startswith("\\\\") else "\\\\.\\" + port
        h = k.CreateFileW(name, 0xC0000000, 0, None, 3, 0, None)
        if h in (None, wintypes.HANDLE(-1).value):
            raise LinkError("cannot open %s (busy or missing), error %d"
                            % (port, ctypes.get_last_error()))
        self.h = h
        self.ct = ctypes

        class DCB(ctypes.Structure):
            _fields_ = [("DCBlength", wintypes.DWORD), ("BaudRate", wintypes.DWORD),
                        ("flags", wintypes.DWORD), ("wReserved", wintypes.WORD),
                        ("XonLim", wintypes.WORD), ("XoffLim", wintypes.WORD),
                        ("ByteSize", ctypes.c_ubyte), ("Parity", ctypes.c_ubyte),
                        ("StopBits", ctypes.c_ubyte), ("XonChar", ctypes.c_char),
                        ("XoffChar", ctypes.c_char), ("ErrorChar", ctypes.c_char),
                        ("EofChar", ctypes.c_char), ("EvtChar", ctypes.c_char),
                        ("wReserved1", wintypes.WORD)]

        class TO(ctypes.Structure):
            _fields_ = [(n, wintypes.DWORD) for n in (
                "ReadIntervalTimeout", "ReadTotalTimeoutMultiplier",
                "ReadTotalTimeoutConstant", "WriteTotalTimeoutMultiplier",
                "WriteTotalTimeoutConstant")]
        d = DCB()
        d.DCBlength = ctypes.sizeof(DCB)
        k.GetCommState(h, ctypes.byref(d))
        d.BaudRate, d.ByteSize, d.Parity, d.StopBits = baud, 8, 0, 0
        d.flags = 0x0001 | 0x0010 | 0x1000     # binary, DTR on, RTS on, no flow control
        if not k.SetCommState(h, ctypes.byref(d)):
            raise LinkError("cannot set up %s" % port)
        t = TO(0xFFFFFFFF, 0xFFFFFFFF, max(1, int(timeout * 1000)), 0, 2000)
        k.SetCommTimeouts(h, ctypes.byref(t))
        k.SetupComm(h, 65536, 65536)
        k.PurgeComm(h, 0x0F)

    def read(self, n):
        buf = self.ct.create_string_buffer(n)
        got = self.ct.c_ulong(0)
        self.k.ReadFile(self.h, buf, n, self.ct.byref(got), None)
        return buf.raw[:got.value]

    def write(self, b):
        got = self.ct.c_ulong(0)
        self.k.WriteFile(self.h, bytes(b), len(b), self.ct.byref(got), None)
        return got.value

    def close(self):
        if self.h:
            self.k.CloseHandle(self.h)
            self.h = None


def open_serial(port, baud):
    try:
        import serial
    except ImportError:
        if os.name == "nt":
            return WinSerial(port, baud)
        sys.exit("pyserial is needed:  pip install pyserial")
    return serial.Serial(port, baud, timeout=0.05)


def main(argv=None, port_obj=None):
    for st in (sys.stdout, sys.stderr):
        try:
            st.reconfigure(errors="replace")     # box drawing on a cp1251 console
        except (AttributeError, ValueError):
            pass
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog=__doc__.split("\n", 2)[2])
    ap.add_argument("-p", "--port", default=os.environ.get("PCAT_PORT"))
    ap.add_argument("-b", "--baud", type=int, default=921600)
    ap.add_argument("-v", "--verbose", action="store_true", help="show the board log")
    ap.add_argument("cmd", choices=["info", "stop", "run", "reset", "warm", "reboot",
                                    "ls", "get", "put", "sync", "rm", "mkdir", "say", "img",
                                    "type", "key", "screen", "wait", "mouse", "click", "shot"])
    ap.add_argument("args", nargs="*")
    ap.add_argument("--offset", help="get/put: start in the remote file")
    ap.add_argument("--length", help="get: bytes to read; put: bytes of the local file to write")
    ap.add_argument("--hex", action="store_true", help="get: print a hex dump instead of a file")
    ap.add_argument("--part", type=int, help="img: partition 1..4 of a hard disk image")
    ap.add_argument("--attr", action="store_true", help="screen: also colour attributes")
    ap.add_argument("--timeout", type=float, default=30, help="wait: seconds")
    ap.add_argument("--count", type=int, default=1, help="click: 2 = double click")
    a = ap.parse_args(argv)
    if port_obj is None:
        if not a.port:
            ap.error("no port: -p COMx or PCAT_PORT")
        port_obj = open_serial(a.port, a.baud)
    link = Link(port_obj, a.verbose)
    b = Board(link)
    args = a.args
    try:
        if a.cmd == "info":
            for k, v in b.info().items():
                print("%-13s %s" % (k, v))
        elif a.cmd == "type":
            send_keys(link, keys_for_text(unescape(" ".join(args))))
        elif a.cmd == "key":
            if not args:
                ap.error("key: name(s) of keys")
            codes = []
            for k in args:
                codes += keys_for_combo(k)
            send_keys(link, codes)
        elif a.cmd == "screen":
            do_screen(link, a.attr)
        elif a.cmd == "mouse":
            if len(args) < 2:
                ap.error("mouse dx dy [L|R|LR]")
            mouse_move(link, int(args[0]), int(args[1]),
                       BTN[args[2].upper()] if len(args) > 2 else 0)
            sys.stdout.write(link.text_command("MOUSE"))
        elif a.cmd == "click":
            mouse_click(link, BTN[args[0].upper()] if args else 1, a.count)
        elif a.cmd == "shot":
            do_shot(link, args[0] if args else "screen.png")
        elif a.cmd == "wait":
            if not args:
                ap.error("wait: text to wait for")
            return_code = do_wait(link, " ".join(args), a.timeout)
            if return_code:
                sys.exit(1)
        elif a.cmd == "say":
            sys.stdout.write(link.text_command(" ".join(args)))
        elif a.cmd in ("stop", "run", "reset", "warm", "reboot"):
            # STOP/RUN repeat safely; RESET/WARM/REBOOT must not run twice
            link.request(a.cmd.upper(), tries=4 if a.cmd in ("stop", "run") else 1)
            print(a.cmd, "ok")
        else:
            need = {"ls": (0, 1), "get": (1, 2), "put": (1, 2), "sync": (1, 2),
                    "rm": (1, 1), "mkdir": (1, 1), "img": (2, 4)}[a.cmd]
            if a.cmd == "img":
                sub = args[0] if args else ""
                lim = {"ls": (2, 3), "get": (3, 4), "put": (3, 4)}.get(sub)
                if lim is None:
                    ap.error("img ls | img get | img put")
                if not lim[0] <= len(args) <= lim[1]:
                    ap.error("img %s: wrong number of arguments" % sub)
            if not need[0] <= len(args) <= need[1]:
                ap.error("%s: wrong number of arguments" % a.cmd)
            if (a.offset or a.length or a.hex) and a.cmd not in ("get", "put"):
                ap.error("--offset/--length/--hex are for get and put")
            b.ensure_stopped()
            try:
                if a.cmd == "ls":
                    do_ls(b, args[0] if args else "/")
                elif a.cmd == "get":
                    do_get(b, args[0], args[1] if len(args) > 1 else None,
                           parse_num(a.offset), parse_num(a.length), a.hex)
                elif a.cmd == "put":
                    if a.offset is not None:
                        do_put_at(b, args[0], args[1] if len(args) > 1 else None,
                                  parse_num(a.offset), parse_num(a.length))
                    else:
                        do_put(b, args[0], args[1] if len(args) > 1 else None)
                elif a.cmd == "sync":
                    do_sync(b, args[0], args[1] if len(args) > 1 else None)
                elif a.cmd == "rm":
                    b.rm(args[0])
                elif a.cmd == "img":
                    run_img(b, args, a.part)
                elif a.cmd == "mkdir":
                    b.mkdir(args[0])
            finally:
                b.finish()
    except LinkError as e:
        sys.exit("error: %s" % e)
    return 0


if __name__ == "__main__":
    main()
