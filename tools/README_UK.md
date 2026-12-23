[English](README_EN.md) · [Русская версия](README.md) · Українська

# Утиліти

| Файл | Призначення | Документація |
|---|---|---|
| [disk/mk_dos_floppy.py](disk/mk_dos_floppy.py) | завантажувальна дискета MS-DOS (A:) з дистрибутивних дискет або готового образу; порожня дискета (`--empty`) | [DISKS_UK.md](../docs/DISKS_UK.md#завантажувальна-дискета-a) |
| [disk/mk_hdd.py](disk/mk_hdd.py) | порожній розмічений і відформатований жорсткий диск (C:, D:) | [DISKS_UK.md](../docs/DISKS_UK.md#жорсткі-диски-c-і-d) |
| [disk/EMS.SYS](disk/EMS.SYS) | драйвер, що вмикає EMS емулятора (190 байтів) | [DISKS_UK.md](../docs/DISKS_UK.md#configsys-і-autoexecbat) |
| [disk/mk_ems_sys.py](disk/mk_ems_sys.py) | генератор `EMS.SYS`: машинний код драйвера збирається байтами в самому скрипті, з коментарями | — |
| [bench/](bench) | вимірювання швидкості ядра 286 і тест захищеного режиму в симуляторі MPLAB | [BUILD_UK.md](../docs/BUILD_UK.md#вимірювання-швидкості-ядра-в-симуляторі) |

Утиліта керування платою через UART — [firmware/PC_AT.X/Tools/pcat_link.py](../firmware/PC_AT.X/Tools/pcat_link.py),
опис — [HOSTLINK_UK.md](../docs/HOSTLINK_UK.md).

Усі скрипти — Python 3.8+, без сторонніх модулів.
