[English](BUILD_EN.md) · [Русская версия](BUILD.md) · Українська

# Збирання та прошивка

## Готова прошивка

[release/PC_AT_v0.04.hex](../release/PC_AT_v0.04.hex) — зібрана
конфігурація `Testing`, та сама, з якою знято всі знімки екрана в
документації. Її можна прошити без встановлення компілятора (розділ
«Прошивка» нижче).

## Що потрібно

| Інструмент | Версія | Де взяти |
|---|---|---|
| MPLAB X IDE (містить IPE, `make`, пакети пристроїв) | 6.20 | microchip.com |
| Компілятор XC32 | 4.21 | microchip.com (безкоштовної версії достатньо) |
| Пакет пристрою PIC32MZ-EF_DFP | 1.4.168 | ставиться з MPLAB X (Tools → Packs) |
| Програматор | PICkit 4, PICkit 5, ICD 4/5 або MPLAB Snap | — |
| Python 3 | 3.8+ | для `pcat_link.py` і генераторів демо-програм |

Проєкт збирається з `-O3 -funroll-loops -fomit-frame-pointer`. Перевірте,
що ваша ліцензія XC32 дозволяє -O3: зі слабшою оптимізацією прошивка
збереться, але емуляція буде помітно повільнішою.

Інші версії XC32 не перевірялися. У XC32 4.21 знайдено помилку генерації
коду в коротких обробниках переривань з атрибутом `IPLnAUTO`. Тому
чотири обробники оголошено як `IPLnSOFT`; подробиці — у коментарях
до них у вихідних кодах і в [INTERNALS_UK.md](INTERNALS_UK.md). Якщо ви переходите на
іншу версію компілятора, перевірте дизасемблер обробників: жоден з
них не повинен зберігати регістри нижче `sp`.

## Збирання в MPLAB X

1. File → Open Project → `firmware/PC_AT.X`.
2. Якщо MPLAB X запропонує вибрати компілятор або пакет пристрою, вкажіть
   XC32 4.21 і PIC32MZ-EF_DFP.
3. Конфігурація — `Testing` (єдина).
4. Production → Clean and Build Main Project.
5. Результат: `firmware/PC_AT.X/dist/Testing/production/PC_AT.X.production.hex`.

Після правки заголовкових файлів робіть **Clean and Build**. У частини файлів
у make-файлі MPLAB немає залежностей від заголовків, і просте збирання може
залишити старі об'єктні файли.

## Збирання з командного рядка

MPLAB X зберігає шляхи до компілятора в `nbproject/Makefile-local-Testing.mk`.
Цей файл залежить від комп'ютера, тому до репозиторію не входить.
Створіть його один раз одним зі способів:

- відкрийте проєкт у MPLAB X (файл створюється сам);
- або запустіть генератор make-файлів з комплекту MPLAB X:

```powershell
& "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\bin\prjMakefilesGenerator.bat" firmware\PC_AT.X
```

Без цього кроку `make` зупиниться з помилкою
`No rule to make target '.generated_files/flags/Testing/…'`: генератор
створює і ці службові файли. Перевірено на чистій копії репозиторію:
після генератора збирання проходить, і прошивка виходить байт у байт як
`release/PC_AT_v0.04.hex`.

Потім зберіть проєкт через `make` з комплекту MPLAB X:

```powershell
cd firmware\PC_AT.X
$env:PATH = "C:\Program Files\Microchip\MPLABX\v6.20\gnuBins\GnuWin32\bin;" + $env:PATH
make -f nbproject/Makefile-Testing.mk CONF=Testing build
```

З Git Bash те саме:

```bash
cd firmware/PC_AT.X
export PATH="/c/Program Files/Microchip/MPLABX/v6.20/gnuBins/GnuWin32/bin:$PATH"
make -f nbproject/Makefile-Testing.mk CONF=Testing build
```

## Прошивка

### Через MPLAB IPE (графічно)

1. Запустіть MPLAB IPE, пристрій — PIC32MZ2048EFH100.
2. Виберіть програматор, натисніть Connect.
3. Browse → виберіть `.hex`, натисніть Program.

### З командного рядка (PICkit 5)

```powershell
& "C:\Program Files\Microchip\MPLABX\v6.20\mplab_platform\mplab_ipe\ipecmd.exe" -P32MZ2048EFH100 -TPPK5 -F"release\PC_AT_v0.04.hex" -M -OL
```

- `-TPPK5` — PICkit 5 (`-TPPK4` — PICkit 4, `-TPICD4` — ICD 4);
- `-M` — стерти й записати всю пам'ять;
- `-OL` — після прошивки відпустити скидання, програма одразу запускається.

Програматор, підключений до плати, скидає її під час кожної прошивки.
Повторна прошивка того самого файлу — найнадійніший спосіб перезапустити
плату, якщо вона перестала відповідати.

## Налаштування збирання

| Де | Що | За замовчуванням |
|---|---|---|
| `Source/AT/sblaster.h` | `SB_FM` — FM-синтезатор OPL2 (0 — вимкнути, Sound Blaster залишиться тільки цифровим) | 1 |
| `Source/AT/pc_at.h` | `AT_INTERNAL_RAM`, `AT_TOTAL_RAM` — скільки основної пам'яті у внутрішньому ОЗП і всього | 256 КБ, 640 КБ |
| `Source/AT/pc_at.h` | `AT_TRACE` — докладне трасування INT 13h/21h в UART | вимкнено |
| `Source/AT/bios_hle.c` | `BOOT_PACE_PCT` — темп імітації POST і завантаження з дискети (100 — як на справжньому PC) | 42 |
| `Source/AT/opl2.h` | `OPL_RATE`, `OPL_SHIFT` — частота й гучність FM | 11025 Гц, 6 |
| `Source/Board.c` | `POSC_HZ` — частота зовнішнього генератора, `TURBO_MULT` — множник PLL для розгону (кнопка СС під час увімкнення, див. [USAGE_UK.md](USAGE_UK.md)) | 40 МГц, 300 МГц |

## Перевірка після прошивки

1. Підключіть термінал до UART4 (921600 8N1). Під час старту в журналі видно
   ініціалізацію вузлів, тест PSRAM, самотести процесора 286 і EGA, POST
   і знайдені образи дисків.
2. На екрані з'являється заставка POST з таблицею конфігурації, потім
   завантаження з A:.
3. Якщо щось не так, команда `STATUS` у терміналі (або
   `python pcat_link.py -p COMx info`) покаже стан емулятора й SD-карти.

## Структура вихідних кодів

Усі шляхи — відносно `firmware/PC_AT.X/Source/`.

| Файл | Рядків | Що робить |
|---|---|---|
| `PC_AT.c` | 205 | `main`: ініціалізація та головний цикл (блок команд 286, рядок екрана, клавіатура, миша, SD, HostLink) |
| `Board.c`, `Config_Bits.c` | 243 | частоти, PLL, розгін, біти конфігурації |
| `286/i286.c` | 2661 | інтерпретатор 80286: декодер, АЛП, рядкові команди, швидкий доступ до пам'яті та PSRAM |
| `286/i286_pm.c` | 1300 | захищений режим: дескриптори, шлюзи, кільця, TSS, винятки, перезапуск команд |
| `AT/bios_hle.c` | 2132 | BIOS: POST, INT 10h/13h/15h/16h/19h/1Ah, завантаження |
| `AT/pc_at.c` | 1036 | порти AT: 8259, 8253, 8042, CMOS, порт 92h, скидання CPU, порт 61h |
| `AT/ega.c` | 1114 | EGA: площини, засувки, режими запису/читання, палітра, виведення на TFT |
| `AT/cga.c` | 374 | CGA і текстові режими, виведення на TFT |
| `AT/disk_at.c` | 463 | образи дисків: пошук на карті, геометрія, читання й запис секторів |
| `AT/ems.c` | 908 | EMS 4.0 (INT 67h) у PSRAM |
| `AT/mouse.c` | 1049 | INT 33h, Microsoft Serial Mouse на COM1, жести сенсорного екрана |
| `AT/sblaster.c` | 955 | Sound Blaster 2.0, контролер DMA 8237, ШІМ-виведення |
| `AT/opl2.c`, `opl2_tab.h` | 460 | FM-синтезатор OPL2 |
| `AT/cpu_selftest.c` | 392 | самотест інтерпретатора під час старту |
| `AT/font_cp437_8x8.inc`, `font_cp437_8x14.inc` | — | шрифти ПЗП |
| `PSRAM/aps6404l.c` | 867 | драйвер APS6404L і кеш PSRAM 64 КБ |
| `KeyBoard.c` | 811 | PS/2 (клавіатура й миша), матриця «Мікро-80» |
| `Touch/` | 263 | FT6336U по I2C |
| `Sound.c` | 172 | PC Speaker |
| `UART.c` | 310 | UART4, журнал, прийом команд |
| `HostLink.c` | 1175 | протокол керування й доступу до SD-карти |
| `EBI/`, `Graphics/` | ~1040 | шина EBI, драйвер TFT, графічні примітиви |
| `fatfs/` | — | FatFs R0.13c (ChaN), драйвер SD по SPI |

Загалом близько 20 000 рядків власного коду на C і 22 000 рядків FatFs.

## Якщо збирання не вдалося

| Повідомлення | Причина | Що робити |
|---|---|---|
| `No rule to make target '.generated_files/…'` | не створено `Makefile-local-Testing.mk` і службові файли | запустіть `prjMakefilesGenerator.bat` або відкрийте проєкт у MPLAB X |
| `xc32-gcc: not found`, неправильний шлях до компілятора | у `Makefile-local-Testing.mk` шлях з іншого комп'ютера | перегенеруйте файл на своєму комп'ютері |
| `Device pack not found` | немає пакета PIC32MZ-EF_DFP | MPLAB X → Tools → Packs, встановіть 1.4.168 (або новіший — проєкт збереться, але не перевірявся) |
| попередження `IPLnSOFT … consider IPLnSRS` | — | очікувані, на результат не впливають (див. вище) |
| компонувальник: `region … overflowed` | бракує ОЗП: ви збільшили буфери | поверніть розміри; вільно лише ~18 КБ |
| `-O3 is not supported in Free mode` (або схоже) | ліцензія XC32 не дозволяє -O3 | зберіть з `-O2` (повільніше) або отримайте ліцензію |
| прошивка зібралася, але плата поводиться дивно після правки заголовка | у частини файлів немає залежностей від заголовків | Clean and Build |

## Вимірювання швидкості ядра в симуляторі

[tools/bench/run_bench.ps1](../tools/bench/run_bench.ps1) збирає ядро 286
окремо від плати й ганяє набір команд x86 у симуляторі MPLAB.
Результат — такти CP0 на тест, зокрема з PSRAM: модель SPI-мікросхеми
лежить у `psram_sim.c`. [tools/bench/run_pmtest.ps1](../tools/bench/run_pmtest.ps1)
так само перевіряє захищений режим: перезапуск команд після #NP, коди
помилок, зміну кілець, XMS. Шлях до XC32 задається змінною `XC32_BIN`.

```powershell
$env:XC32_BIN = "C:\Program Files\Microchip\xc32\v4.21\bin"
powershell -ExecutionPolicy Bypass -File tools\bench\run_pmtest.ps1
```
