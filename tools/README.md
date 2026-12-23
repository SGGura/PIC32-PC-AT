[English](README_EN.md) · Русский · [Українська](README_UK.md)

# Утилиты

| Файл | Назначение | Документация |
|---|---|---|
| [disk/mk_dos_floppy.py](disk/mk_dos_floppy.py) | загрузочная дискета MS-DOS (A:) из дистрибутивных дискет или готового образа; пустая дискета (`--empty`) | [DISKS.md](../docs/DISKS.md#загрузочная-дискета-a) |
| [disk/mk_hdd.py](disk/mk_hdd.py) | пустой размеченный и отформатированный жёсткий диск (C:, D:) | [DISKS.md](../docs/DISKS.md#жёсткие-диски-c-и-d) |
| [disk/EMS.SYS](disk/EMS.SYS) | драйвер, включающий EMS эмулятора (190 байт) | [DISKS.md](../docs/DISKS.md#configsys-и-autoexecbat) |
| [disk/mk_ems_sys.py](disk/mk_ems_sys.py) | генератор `EMS.SYS`: машинный код драйвера собирается байтами в самом скрипте, с комментариями | — |
| [bench/](bench) | замер скорости ядра 286 и тест защищённого режима в симуляторе MPLAB | [BUILD.md](../docs/BUILD.md#замер-скорости-ядра-в-симуляторе) |

Утилита управления платой по UART — [firmware/PC_AT.X/Tools/pcat_link.py](../firmware/PC_AT.X/Tools/pcat_link.py),
описание — [HOSTLINK.md](../docs/HOSTLINK.md).

Все скрипты — Python 3.8+, без сторонних модулей.
