English · [Русская версия](README.md) · [Українська](README_UK.md)

# Utilities

| File | Purpose | Documentation |
|---|---|---|
| [disk/mk_dos_floppy.py](disk/mk_dos_floppy.py) | MS-DOS boot floppy (A:) from distribution floppies or a ready-made image; blank floppy (`--empty`) | [DISKS_EN.md](../docs/DISKS_EN.md#boot-floppy-a) |
| [disk/mk_hdd.py](disk/mk_hdd.py) | blank partitioned and formatted hard disk (C:, D:) | [DISKS_EN.md](../docs/DISKS_EN.md#hard-disks-c-and-d) |
| [disk/EMS.SYS](disk/EMS.SYS) | driver that enables the emulator's EMS (190 bytes) | [DISKS_EN.md](../docs/DISKS_EN.md#configsys-and-autoexecbat) |
| [disk/mk_ems_sys.py](disk/mk_ems_sys.py) | `EMS.SYS` generator: the driver's machine code is assembled byte by byte in the script itself, with comments | — |
| [bench/](bench) | 286 core speed measurement and protected mode test in the MPLAB simulator | [BUILD_EN.md](../docs/BUILD_EN.md#measuring-core-speed-in-the-simulator) |

Board control utility over UART: [firmware/PC_AT.X/Tools/pcat_link.py](../firmware/PC_AT.X/Tools/pcat_link.py),
description: [HOSTLINK_EN.md](../docs/HOSTLINK_EN.md).

All scripts are Python 3.8+, with no third-party modules.
