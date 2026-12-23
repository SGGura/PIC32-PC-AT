[English](BUILD_EN.md) · Русский · [Українська](BUILD_UK.md)

# Сборка и прошивка

## Готовая прошивка

[release/PC_AT_v0.04.hex](../release/PC_AT_v0.04.hex) — собранная
конфигурация `Testing`, та же, с которой сняты все снимки экрана в
документации. Её можно прошить без установки компилятора (раздел
«Прошивка» ниже).

## Что нужно

| Инструмент | Версия | Где взять |
|---|---|---|
| MPLAB X IDE (включает IPE, `make`, пакеты устройств) | 6.20 | microchip.com |
| Компилятор XC32 | 4.21 | microchip.com (бесплатной версии достаточно) |
| Пакет устройства PIC32MZ-EF_DFP | 1.4.168 | ставится из MPLAB X (Tools → Packs) |
| Программатор | PICkit 4, PICkit 5, ICD 4/5 или MPLAB Snap | — |
| Python 3 | 3.8+ | для `pcat_link.py` и генераторов демо-программ |

Проект собирается с `-O3 -funroll-loops -fomit-frame-pointer`. Проверьте,
что ваша лицензия XC32 разрешает -O3: с более слабой оптимизацией прошивка
соберётся, но эмуляция будет заметно медленнее.

Другие версии XC32 не проверялись. В XC32 4.21 найдена ошибка генерации
кода в коротких обработчиках прерываний с атрибутом `IPLnAUTO`. Поэтому
четыре обработчика объявлены как `IPLnSOFT`; подробности — в комментариях
к ним в исходниках и в [INTERNALS.md](INTERNALS.md). Если вы переходите на
другую версию компилятора, проверьте дизассемблер обработчиков: ни один из
них не должен сохранять регистры ниже `sp`.

## Сборка в MPLAB X

1. File → Open Project → `firmware/PC_AT.X`.
2. Если MPLAB X предложит выбрать компилятор или пакет устройства, укажите
   XC32 4.21 и PIC32MZ-EF_DFP.
3. Конфигурация — `Testing` (единственная).
4. Production → Clean and Build Main Project.
5. Результат: `firmware/PC_AT.X/dist/Testing/production/PC_AT.X.production.hex`.

После правки заголовочных файлов делайте **Clean and Build**. У части файлов
в make-файле MPLAB нет зависимостей от заголовков, и простая сборка может
оставить старые объектные файлы.

## Сборка из командной строки

MPLAB X хранит пути к компилятору в `nbproject/Makefile-local-Testing.mk`.
Этот файл зависит от компьютера, поэтому в репозиторий не входит.
Создайте его один раз одним из способов:

- откройте проект в MPLAB X (файл создаётся сам);
- или запустите генератор make-файлов из комплекта MPLAB X:

```powershell
& "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\bin\prjMakefilesGenerator.bat" firmware\PC_AT.X
```

Без этого шага `make` остановится с ошибкой
`No rule to make target '.generated_files/flags/Testing/…'`: генератор
создаёт и эти служебные файлы. Проверено на чистой копии репозитория:
после генератора сборка проходит, и прошивка получается байт в байт как
`release/PC_AT_v0.04.hex`.

Потом соберите проект через `make` из комплекта MPLAB X:

```powershell
cd firmware\PC_AT.X
$env:PATH = "C:\Program Files\Microchip\MPLABX\v6.20\gnuBins\GnuWin32\bin;" + $env:PATH
make -f nbproject/Makefile-Testing.mk CONF=Testing build
```

Из Git Bash то же самое:

```bash
cd firmware/PC_AT.X
export PATH="/c/Program Files/Microchip/MPLABX/v6.20/gnuBins/GnuWin32/bin:$PATH"
make -f nbproject/Makefile-Testing.mk CONF=Testing build
```

## Прошивка

### Через MPLAB IPE (графически)

1. Запустите MPLAB IPE, устройство — PIC32MZ2048EFH100.
2. Выберите программатор, нажмите Connect.
3. Browse → выберите `.hex`, нажмите Program.

### Из командной строки (PICkit 5)

```powershell
& "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\mplab_ipe\ipecmd.exe" -P32MZ2048EFH100 -TPPK5 -F"release\PC_AT_v0.04.hex" -M -OL
```

- `-TPPK5` — PICkit 5 (`-TPPK4` — PICkit 4, `-TPICD4` — ICD 4);
- `-M` — стереть и записать всю память;
- `-OL` — после прошивки отпустить сброс, программа сразу запускается.

Программатор, подключённый к плате, сбрасывает её при каждой прошивке.
Повторная прошивка того же файла — самый надёжный способ перезапустить
плату, если она перестала отвечать.

## Настройки сборки

| Где | Что | По умолчанию |
|---|---|---|
| `Source/AT/sblaster.h` | `SB_FM` — FM-синтезатор OPL2 (0 — выключить, Sound Blaster останется только цифровым) | 1 |
| `Source/AT/pc_at.h` | `AT_INTERNAL_RAM`, `AT_TOTAL_RAM` — сколько основной памяти во внутреннем ОЗУ и всего | 256 КБ, 640 КБ |
| `Source/AT/pc_at.h` | `AT_TRACE` — подробная трассировка INT 13h/21h в UART | выключено |
| `Source/AT/bios_hle.c` | `BOOT_PACE_PCT` — темп имитации POST и загрузки с дискеты (100 — как на настоящем PC) | 42 |
| `Source/AT/opl2.h` | `OPL_RATE`, `OPL_SHIFT` — частота и громкость FM | 11025 Гц, 6 |
| `Source/Board.c` | `POSC_HZ` — частота внешнего генератора, `TURBO_MULT` — множитель PLL для разгона (кнопка СС при включении, см. [USAGE.md](USAGE.md)) | 40 МГц, 300 МГц |

## Проверка после прошивки

1. Подключите терминал к UART4 (921600 8N1). При старте в журнале видно
   инициализацию узлов, тест PSRAM, самотесты процессора 286 и EGA, POST
   и найденные образы дисков.
2. На экране появляется заставка POST с таблицей конфигурации, затем
   загрузка с A:.
3. Если что-то не так, команда `STATUS` в терминале (или
   `python pcat_link.py -p COMx info`) покажет состояние эмулятора и SD-карты.

## Структура исходников

Все пути — относительно `firmware/PC_AT.X/Source/`.

| Файл | Строк | Что делает |
|---|---|---|
| `PC_AT.c` | 205 | `main`: инициализация и главный цикл (блок команд 286, строка экрана, клавиатура, мышь, SD, HostLink) |
| `Board.c`, `Config_Bits.c` | 243 | частоты, PLL, разгон, биты конфигурации |
| `286/i286.c` | 2661 | интерпретатор 80286: декодер, АЛУ, строковые команды, быстрый доступ к памяти и PSRAM |
| `286/i286_pm.c` | 1300 | защищённый режим: дескрипторы, шлюзы, кольца, TSS, исключения, перезапуск команд |
| `AT/bios_hle.c` | 2132 | BIOS: POST, INT 10h/13h/15h/16h/19h/1Ah, загрузка |
| `AT/pc_at.c` | 1036 | порты AT: 8259, 8253, 8042, CMOS, порт 92h, сброс CPU, порт 61h |
| `AT/ega.c` | 1114 | EGA: плоскости, защёлки, режимы записи/чтения, палитра, вывод на TFT |
| `AT/cga.c` | 374 | CGA и текстовые режимы, вывод на TFT |
| `AT/disk_at.c` | 463 | образы дисков: поиск на карте, геометрия, чтение и запись секторов |
| `AT/ems.c` | 908 | EMS 4.0 (INT 67h) в PSRAM |
| `AT/mouse.c` | 1049 | INT 33h, Microsoft Serial Mouse на COM1, жесты сенсорного экрана |
| `AT/sblaster.c` | 955 | Sound Blaster 2.0, контроллер DMA 8237, ШИМ-вывод |
| `AT/opl2.c`, `opl2_tab.h` | 460 | FM-синтезатор OPL2 |
| `AT/cpu_selftest.c` | 392 | самотест интерпретатора при старте |
| `AT/font_cp437_8x8.inc`, `font_cp437_8x14.inc` | — | шрифты ПЗУ |
| `PSRAM/aps6404l.c` | 867 | драйвер APS6404L и кеш PSRAM 64 КБ |
| `KeyBoard.c` | 811 | PS/2 (клавиатура и мышь), матрица «Микро-80» |
| `Touch/` | 263 | FT6336U по I2C |
| `Sound.c` | 172 | PC Speaker |
| `UART.c` | 310 | UART4, журнал, приём команд |
| `HostLink.c` | 1175 | протокол управления и доступа к SD-карте |
| `EBI/`, `Graphics/` | ~1040 | шина EBI, драйвер TFT, графические примитивы |
| `fatfs/` | — | FatFs R0.13c (ChaN), драйвер SD по SPI |

Всего около 20 000 строк своего кода на C и 22 000 строк FatFs.

## Если сборка не удалась

| Сообщение | Причина | Что делать |
|---|---|---|
| `No rule to make target '.generated_files/…'` | не создан `Makefile-local-Testing.mk` и служебные файлы | запустите `prjMakefilesGenerator.bat` или откройте проект в MPLAB X |
| `xc32-gcc: not found`, неверный путь к компилятору | в `Makefile-local-Testing.mk` путь от другого компьютера | перегенерируйте файл на своём компьютере |
| `Device pack not found` | нет пакета PIC32MZ-EF_DFP | MPLAB X → Tools → Packs, установите 1.4.168 (или новее — проект соберётся, но не проверялся) |
| предупреждения `IPLnSOFT … consider IPLnSRS` | — | ожидаемые, на результат не влияют (см. выше) |
| компоновщик: `region … overflowed` | не хватает ОЗУ: вы увеличили буферы | верните размеры; свободно только ~18 КБ |
| `-O3 is not supported in Free mode` (или похожее) | лицензия XC32 не разрешает -O3 | соберите с `-O2` (медленнее) или получите лицензию |
| прошивка собралась, но плата ведёт себя странно после правки заголовка | у части файлов нет зависимостей от заголовков | Clean and Build |

## Замер скорости ядра в симуляторе

[tools/bench/run_bench.ps1](../tools/bench/run_bench.ps1) собирает ядро 286
отдельно от платы и гоняет набор команд x86 в симуляторе MPLAB.
Результат — такты CP0 на тест, в том числе с PSRAM: модель SPI-микросхемы
лежит в `psram_sim.c`. [tools/bench/run_pmtest.ps1](../tools/bench/run_pmtest.ps1)
так же проверяет защищённый режим: перезапуск команд после #NP, коды
ошибок, смену колец, XMS. Путь к XC32 задаётся переменной `XC32_BIN`.

```powershell
$env:XC32_BIN = "C:\Program Files\Microchip\xc32\v4.21\bin"
powershell -ExecutionPolicy Bypass -File tools\bench\run_pmtest.ps1
```
