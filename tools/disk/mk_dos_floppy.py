#!/usr/bin/env python3
"""Build a bootable MS-DOS floppy image (A:) for the PIC32-PC-AT emulator.

Takes the files from the root directories of one or more DOS floppy images
(for example the two 360 KB disks of the MS-DOS 3.30 distribution) and/or
plain folders, and writes them into one new floppy image together with the
emulator's EMS.SYS, a CONFIG.SYS and an AUTOEXEC.BAT.

The boot sector is taken from the first source IMAGE, its BPB is rewritten
for the new disk size. IO.SYS and MSDOS.SYS (or IBMBIO.COM and IBMDOS.COM)
are written first: the MS-DOS 3.x boot sector requires them to be the
first two root directory entries and IO.SYS to start at the first cluster.

Usage:
  python mk_dos_floppy.py OUT.IMG SRC [SRC ...] [options]
  python mk_dos_floppy.py B.IMG --empty [--add FILE ...]   (formatted, no system)

  SRC            a FAT12 floppy image (.IMG, any standard size) or a folder;
                 the first SRC must be a bootable image (system disk).
  --size KB      360, 720, 1200 or 1440 (default 1440)
  --label NAME   volume label (default MSDOS)
  --add FILE     extra file for the root (repeatable); replaces a file
                 with the same name
  --no-ems       do not add EMS.SYS (it is taken from this script's folder)
  --no-config    do not write CONFIG.SYS / AUTOEXEC.BAT
  --himem PATH   add DEVICE=PATH to CONFIG.SYS, e.g. C:\\HIMEM.SYS
  --shell CMD    last line of AUTOEXEC.BAT, e.g. "C:" or "B:\\VC"
  --empty        an empty formatted data disk (no DOS, no SRC needed); the
                 emulator's BIOS cannot format diskettes, so FORMAT B: does
                 not work on the board - make empty disks with this instead

Example (MS-DOS 3.30 on two 360 KB disks -> one 1.44 MB disk):
  python mk_dos_floppy.py DOS.IMG DISK01.IMG DISK02.IMG --himem C:\\HIMEM.SYS

Files from later sources do not replace files already taken from earlier
ones; files given with --add and the generated CONFIG.SYS / AUTOEXEC.BAT do.
Only the root directory of each source is read; subdirectories are skipped.
"""
import argparse
import os
import struct
import sys
import time

BPS = 512
# size KB: (total sectors, sectors/cluster, root entries, sectors/FAT,
#           sectors/track, heads, media byte)
FORMATS = {
	360:  (720,  2, 112, 2, 9,  2, 0xFD),
	720:  (1440, 2, 112, 3, 9,  2, 0xF9),
	1200: (2400, 1, 224, 7, 15, 2, 0xF9),
	1440: (2880, 1, 224, 9, 18, 2, 0xF0),
}
SYSTEM_PAIRS = [(b"IO      SYS", b"MSDOS   SYS"), (b"IBMBIO  COM", b"IBMDOS  COM")]
TEXT_EXT = (".BAT", ".TXT", ".BAS")


def fat12_get(fat, cl):
	i = cl * 3 // 2
	v = fat[i] | (fat[i + 1] << 8)
	return (v >> 4) if cl & 1 else (v & 0xFFF)


def fat12_set(fat, cl, val):
	i = cl * 3 // 2
	if cl & 1:
		fat[i] = (fat[i] & 0x0F) | ((val & 0x0F) << 4)
		fat[i + 1] = (val >> 4) & 0xFF
	else:
		fat[i] = val & 0xFF
		fat[i + 1] = (fat[i + 1] & 0xF0) | ((val >> 8) & 0x0F)


def dos_name(fname):
	base = os.path.basename(fname).upper()
	name, _, ext = base.partition(".")
	if not name or len(name) > 8 or len(ext) > 3:
		raise SystemExit("not a DOS 8.3 file name: %s" % base)
	return (name.ljust(8) + ext.ljust(3)).encode("ascii")


def show(name):
	n = name[:8].decode("ascii", "replace").rstrip()
	e = name[8:].decode("ascii", "replace").rstrip()
	return n + ("." + e if e else "")


def dos_datetime(t):
	lt = time.localtime(t)
	tm = (lt.tm_hour << 11) | (lt.tm_min << 5) | (lt.tm_sec // 2)
	dt = ((max(lt.tm_year, 1980) - 1980) << 9) | (lt.tm_mon << 5) | lt.tm_mday
	return struct.pack("<HH", tm, dt)


def read_image(path):
	"""Return (boot sector, [(name11, attr, time4, data)]) of a FAT12 image."""
	img = open(path, "rb").read()
	if len(img) < 160 * 1024:
		raise SystemExit("%s: too small for a floppy image" % path)
	bps = struct.unpack_from("<H", img, 0x0B)[0]
	spc = img[0x0D]
	rs = struct.unpack_from("<H", img, 0x0E)[0]
	nf = img[0x10]
	root = struct.unpack_from("<H", img, 0x11)[0]
	spf = struct.unpack_from("<H", img, 0x16)[0]
	if bps != 512 or spc == 0 or nf == 0 or root == 0 or spf == 0:
		raise SystemExit("%s: no valid DOS 2.0+ boot sector (BPB)" % path)
	fat = img[rs * bps:(rs + spf) * bps]
	root_off = (rs + nf * spf) * bps
	data_off = root_off + root * 32
	csize = spc * bps
	files = []
	for i in range(root):
		e = img[root_off + i * 32:root_off + i * 32 + 32]
		if e[0] == 0:
			break
		if e[0] == 0xE5 or e[11] & 0x08:
			continue
		if e[11] & 0x10:
			print("  skip folder %s in %s" % (show(e[0:11]), path))
			continue
		cl = struct.unpack_from("<H", e, 26)[0]
		size = struct.unpack_from("<I", e, 28)[0]
		out = bytearray()
		while 2 <= cl < 0xFF0 and len(out) < size:
			off = data_off + (cl - 2) * csize
			out += img[off:off + csize]
			cl = fat12_get(fat, cl)
		if len(out) < size:
			raise SystemExit("%s: broken cluster chain of %s" % (path, show(e[0:11])))
		files.append((bytes(e[0:11]), e[11], bytes(e[22:26]), bytes(out[:size])))
	return img[:BPS], files


def read_folder(path):
	files = []
	for n in sorted(os.listdir(path)):
		p = os.path.join(path, n)
		if os.path.isfile(p):
			files.append(file_entry(p))
	return files


def file_entry(path, data=None):
	if data is None:
		data = open(path, "rb").read()
		text = os.path.splitext(path)[1].upper() in TEXT_EXT or \
			os.path.basename(path).upper() == "CONFIG.SYS"
		if text and b"\0" not in data:
			data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
	return (dos_name(path), 0x20, dos_datetime(os.path.getmtime(path)), data)


def text_entry(fname, lines):
	data = ("\r\n".join(lines) + "\r\n").encode("ascii")
	return (dos_name(fname), 0x20, dos_datetime(time.time()), data)


def build(boot_src, files, size_kb, label, label_after=2):
	total, spc, root_ents, spf, spt, heads, media = FORMATS[size_kb]
	img = bytearray(total * BPS)
	boot = bytearray(boot_src)
	struct.pack_into("<H", boot, 0x0B, BPS)
	boot[0x0D] = spc
	struct.pack_into("<H", boot, 0x0E, 1)
	boot[0x10] = 2
	struct.pack_into("<H", boot, 0x11, root_ents)
	struct.pack_into("<H", boot, 0x13, total)
	boot[0x15] = media
	struct.pack_into("<H", boot, 0x16, spf)
	struct.pack_into("<H", boot, 0x18, spt)
	struct.pack_into("<H", boot, 0x1A, heads)
	struct.pack_into("<I", boot, 0x1C, 0)
	if boot[0x26] == 0x29:                  # DOS 4+ extended BPB
		struct.pack_into("<I", boot, 0x20, 0)
		boot[0x24] = 0x00
		boot[0x2B:0x36] = (label.upper() + " " * 11)[:11].encode("ascii")
	boot[0x1FE:0x200] = b"\x55\xAA"
	img[0:BPS] = boot

	fat = bytearray(spf * BPS)
	fat12_set(fat, 0, 0xF00 | media)
	fat12_set(fat, 1, 0xFFF)
	root_off = (1 + 2 * spf) * BPS
	data_off = root_off + root_ents * 32
	csize = spc * BPS
	clusters = (total - 1 - 2 * spf - root_ents * 32 // BPS) // spc
	state = {"next": 2, "slot": 0}

	def put_entry(ent):
		if state["slot"] >= root_ents:
			raise SystemExit("root directory full (%u entries)" % root_ents)
		o = root_off + state["slot"] * 32
		img[o:o + 32] = ent
		state["slot"] += 1

	def put_label():
		v = bytearray(32)
		v[0:11] = (label.upper() + " " * 11)[:11].encode("ascii")
		v[11] = 0x08
		v[22:26] = dos_datetime(time.time())
		put_entry(v)

	if label_after == 0:
		put_label()
	for done, (name, attr, tm, data) in enumerate(files, 1):
		first = 0
		n = (len(data) + csize - 1) // csize
		if n:
			first = state["next"]
			if first + n - 2 > clusters:
				raise SystemExit("disk full: %s does not fit on %u KB" % (show(name), size_kb))
			for k in range(n):
				cl = first + k
				o = data_off + (cl - 2) * csize
				chunk = data[k * csize:(k + 1) * csize]
				img[o:o + len(chunk)] = chunk
				fat12_set(fat, cl, cl + 1 if k + 1 < n else 0xFFF)
			state["next"] = first + n
		ent = bytearray(32)
		ent[0:11] = name
		ent[11] = attr & 0x27
		ent[22:26] = tm
		struct.pack_into("<H", ent, 26, first)
		struct.pack_into("<I", ent, 28, len(data))
		put_entry(ent)
		if done == label_after:            # label right after the system files
			put_label()
		print("  %-12s %7u bytes" % (show(name), len(data)))

	for k in range(2):
		o = (1 + k * spf) * BPS
		img[o:o + len(fat)] = fat
	free = (clusters + 2 - state["next"]) * csize
	return img, free


def main():
	ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
	ap.add_argument("out")
	ap.add_argument("src", nargs="*")
	ap.add_argument("--size", type=int, default=1440, choices=sorted(FORMATS))
	ap.add_argument("--label", default="MSDOS")
	ap.add_argument("--add", action="append", default=[])
	ap.add_argument("--no-ems", action="store_true")
	ap.add_argument("--no-config", action="store_true")
	ap.add_argument("--himem")
	ap.add_argument("--shell")
	ap.add_argument("--empty", action="store_true")
	a = ap.parse_args()
	if a.empty:
		if a.src:
			raise SystemExit("--empty takes no SRC (use --add for files)")
		a.no_ems = a.no_config = True
	elif not a.src:
		raise SystemExit("give at least one source image (or --empty)")

	boot = None
	order = []
	by_name = {}
	for src in a.src:
		print("reading", src)
		if os.path.isdir(src):
			files = read_folder(src)
		else:
			bs, files = read_image(src)
			if boot is None:
				boot = bs
		for f in files:
			if f[0] in by_name:
				print("  keep first copy of", show(f[0]))
				continue
			by_name[f[0]] = f
			order.append(f[0])
	if a.empty:
		# not bootable: the code prints nothing and lets the BIOS try the next disk
		boot = bytearray(BPS)
		boot[0:3] = b"\xEB\x3C\x90"
		boot[3:11] = b"IBM  3.3"
		boot[0x3E:0x40] = b"\xCD\x18"        # INT 18h
	elif boot is None:
		raise SystemExit("the first source must be a bootable floppy IMAGE (boot sector)")
	elif boot[0] not in (0xEB, 0xE9):
		raise SystemExit("the first image has no DOS boot sector")

	extra = []
	here = os.path.dirname(os.path.abspath(__file__))
	if not a.no_ems:
		ems = os.path.join(here, "EMS.SYS")
		if not os.path.isfile(ems):
			raise SystemExit("EMS.SYS not found next to the script (use --no-ems)")
		extra.append(file_entry(ems, open(ems, "rb").read()))
	if not a.no_config:
		cfg = ["FILES=20", "BUFFERS=15"]
		if a.himem:
			cfg.append("DEVICE=" + a.himem)
		if not a.no_ems:
			cfg.append("DEVICE=EMS.SYS")
		extra.append(text_entry("CONFIG.SYS", cfg))
		bat = ["@ECHO OFF", "PROMPT $P$G", "PATH A:\\;C:\\",
			"SET COMSPEC=A:\\COMMAND.COM", "SET BLASTER=A220 I7 D1 T3"]
		if a.shell:
			bat.append(a.shell)
		extra.append(text_entry("AUTOEXEC.BAT", bat))
	extra += [file_entry(p) for p in a.add]
	for f in extra:
		if f[0] not in by_name:
			order.append(f[0])
		by_name[f[0]] = f

	sysfiles = None
	for pair in SYSTEM_PAIRS:
		if pair[0] in by_name and pair[1] in by_name:
			sysfiles = pair
	if a.empty:
		sysfiles = ()
	elif sysfiles is None:
		raise SystemExit("no IO.SYS + MSDOS.SYS (or IBMBIO.COM + IBMDOS.COM) in the sources: "
			"the first source must be a DOS system disk")
	first = list(sysfiles)
	if b"COMMAND COM" in by_name:
		first.append(b"COMMAND COM")
	elif not a.empty:
		print("warning: no COMMAND.COM - DOS will not start a shell")
	names = first + [n for n in order if n not in first]

	print("writing %s (%u KB):" % (a.out, a.size))
	img, free = build(boot, [by_name[n] for n in names], a.size, a.label,
		0 if a.empty else 2)
	with open(a.out, "wb") as f:
		f.write(img)
	print("%u files, %u bytes free" % (len(names), free))


if __name__ == "__main__":
	main()
