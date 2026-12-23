#!/usr/bin/env python3
"""Create an empty hard disk image for the emulator: MBR + one FAT16 partition
that MS-DOS 3.30 accepts (type 04, last sector <= 65535, OEM "IBM  3.3").

  python mk_hdd.py HDD.IMG              C: ~40 MB, CHS 820/6/17 (32 MB usable)
  python mk_hdd.py HDD2.IMG --chs 65/16/63 --inactive
                                        D: 32 MB, CHS 65/16/63
Both layouts are byte for byte those of the images the emulator was tested
with (only the volume label in the boot sector differs).

The firmware (Source/AT/disk_at.c) takes the geometry from the image size:
80000..90000 sectors -> 820/6/17, any other size -> 16 heads x 63 sectors.
So use 820/6/17 or ?/16/63 here, or DOS will see a different layout.

Copy the image to the SD card root (HDD.IMG = C:, HDD2.IMG = D:), boot DOS
from A: and use the drive (FORMAT is not needed, the file system is empty
and ready). MS-DOS 3.30 cannot boot from it: the emulator boots from A:.
"""
import argparse
import struct

BPS = 512


def chs_encode(lba, nh, spt):
    c = lba // (nh * spt)
    r = lba % (nh * spt)
    h = r // spt
    s = (r % spt) + 1
    if c > 1023:
        c, h, s = 1023, nh - 1, spt
    return h, ((c >> 2) & 0xC0) | (s & 0x3F), c & 0xFF


def fat16_format(img, part_lba, part_sects, nh, spt, label):
    spc = 4                     # 2 KB clusters
    reserved, nfats, root_ents = 1, 2, 512
    root_sects = (root_ents * 32 + BPS - 1) // BPS
    fat_sects = 1
    for _ in range(8):          # FAT size and cluster count settle quickly
        data = part_sects - reserved - nfats * fat_sects - root_sects
        if data < 0:
            raise SystemExit("partition too small")
        fat_sects = ((data // spc) * 2 + BPS - 1) // BPS
    ncl = (part_sects - reserved - nfats * fat_sects - root_sects) // spc
    if not 4085 <= ncl < 65525:
        raise SystemExit("%u clusters: not a FAT16 size" % ncl)

    vbr = bytearray(BPS)
    vbr[0:3] = b"\xEB\x3C\x90"
    # MS-DOS 3.30 trusts the BPB only for OEM names "IBM  2.0" / "IBM  3.1+"
    vbr[3:11] = b"IBM  3.3"
    struct.pack_into("<HBHBHHBHHHI", vbr, 0x0B, BPS, spc, reserved, nfats,
                     root_ents, part_sects, 0xF8, fat_sects, spt, nh, part_lba)
    vbr[0x24] = 0x80
    vbr[0x26] = 0x29
    struct.pack_into("<I", vbr, 0x27, 0x12345678)
    vbr[0x2B:0x36] = label.ljust(11)[:11].encode("ascii")
    vbr[0x36:0x3E] = b"FAT16   "
    vbr[0x3E:0x42] = b"\xFA\xF4\xEB\xFC"     # not bootable: cli; hlt; jmp $-2
    vbr[0x1FE:0x200] = b"\x55\xAA"

    off = part_lba * BPS
    img[off:off + BPS] = vbr
    fat = bytearray(fat_sects * BPS)
    fat[0:4] = b"\xF8\xFF\xFF\xFF"
    for n in range(nfats):
        o = off + (reserved + n * fat_sects) * BPS
        img[o:o + len(fat)] = fat
    print("FAT16: %u clusters of %u bytes, FAT %u sectors"
          % (ncl, spc * BPS, fat_sects))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("out", help="image file to create, e.g. HDD.IMG")
    ap.add_argument("--chs", default="820/6/17",
                    help="cylinders/heads/sectors (default 820/6/17)")
    ap.add_argument("--label", default="PCAT_HDD", help="volume label in the boot sector")
    ap.add_argument("--inactive", action="store_true",
                    help="partition not marked active (second disk, D:)")
    a = ap.parse_args()
    cyl, nh, spt = (int(v) for v in a.chs.split("/"))
    total = cyl * nh * spt
    part_lba = spt                          # cylinder 0, head 1, sector 1
    part_sects = min(total - part_lba, 0x10000 - part_lba)

    img = bytearray(total * BPS)
    mbr = bytearray(BPS)
    mbr[0:3] = b"\xEB\xFE\x90"              # jmp $: the emulator boots from A:
    h0, s0, c0 = chs_encode(part_lba, nh, spt)
    h1, s1, c1 = chs_encode(part_lba + part_sects - 1, nh, spt)
    # type 04 = FAT16 < 32 MB: MS-DOS 3.30 does not know type 06
    mbr[0x1BE:0x1C6] = bytes([0x00 if a.inactive else 0x80, h0, s0, c0, 0x04, h1, s1, c1])
    struct.pack_into("<II", mbr, 0x1C6, part_lba, part_sects)
    mbr[0x1FE:0x200] = b"\x55\xAA"
    img[0:BPS] = mbr
    fat16_format(img, part_lba, part_sects, nh, spt, a.label)
    with open(a.out, "wb") as f:
        f.write(img)
    print("%s: %u sectors, CHS %u/%u/%u, partition %u sectors (%.1f MB)"
          % (a.out, total, cyl, nh, spt, part_sects, part_sects * BPS / 1048576.0))


if __name__ == "__main__":
    main()
