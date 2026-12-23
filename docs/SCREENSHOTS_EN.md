English · [Русская версия](SCREENSHOTS.md) · [Українська](SCREENSHOTS_UK.md)

# Screenshots

All screenshots were taken on 22 December 2026 from a running board (firmware 0.04)
with the command

```powershell
python firmware\PC_AT.X\Tools\pcat_link.py -p COM5 shot name.png
```

The command reads the emulator's video memory over the UART and saves it as a PNG at
the video mode's resolution. Text modes are rendered with the EGA 8×14 font from
the firmware, graphics modes from the four EGA planes with the current palette.
The board's TFT screen shows the same image, but scaled down to 480×320.
Screenshots of the 320×200 mode are enlarged 2× without smoothing.

## Video

[Video of the board](video/demo.mp4) (3 min, 9 MB), shot with a phone:
the same things as in the screenshots below, but on the board's screen and
with sound.

[![Video: the board running](video/demo_poster.jpg)](video/demo.mp4)

## Boot

![POST](img/01_post.png)

POST of the emulator's own BIOS: 640 KB, XMS 4 MB, EMS 3 MB, EGA 256 KB.
The configuration table shows the drives with the names of the images on the SD card and
the hard disk geometry. The bottom line lists the image files found on the card.

![Volkov Commander](img/02_vc.png)

Volkov Commander after boot: C: on the left, D: on the right.

## Tests

![Norton SI](img/21_si45.png)

Norton SI 4.5: 80286 processor, EGA 256 KB, 4 MB extended and 3 MB expanded
memory, performance index 14.7 relative to the IBM XT.

![SYSINFO 6: CPU speed](img/23_sysinfo6_cpu.png)

SYSINFO from Norton Utilities 6, Benchmarks → CPU speed: Computing Index 7.5
against 4.4 for an IBM AT 286/8 MHz, so the emulator is 1.7 times faster
than a real AT. SYSINFO estimates the clock at 25–26 MHz. SI 4.5 and
SYSINFO 6 compute their indexes differently, so 14.7 and 7.5 do not
contradict each other.

![SBTEST](img/20_sbtest.png)

[SBTEST](../demos/SBTEST): Sound Blaster found at address 220h, DSP version
2.01, IRQ 7 fires, 12 notes played via DMA (13 interrupts).

![SNDTEST](img/22_sndtest.png)

[SNDTEST](../demos/SNDTEST): the menu of test signals for debugging the sound
output, playing a 1 kHz sine at −6 dB ([SOUND_EN.md](SOUND_EN.md#debugging-the-sound-output-sndtest)).

## EGA graphics

[EGADEMO](../demos/EGADEMO) — four 640×350×16 scenes with palette
cycling:

| | |
|---|---|
| ![Plasma](img/10_egademo_1.png) | ![Tunnel](img/10_egademo_2.png) |
| 1. Plasma | 2. Tunnel of rectangles |
| ![Zone plate](img/10_egademo_3.png) | ![Line fan](img/10_egademo_4.png) |
| 3. Zone plate (r² rings) | 4. Line fan, moiré |

[3DTEST](../demos/3DTEST) — rotating polyhedra with shaded faces, 18 frames per
second:

| | | |
|---|---|---|
| ![Cube](img/11_3dtest_1.png) | ![Octahedron](img/11_3dtest_2.png) | ![Icosahedron](img/11_3dtest_3.png) |
| Cube | Octahedron | Icosahedron |

## Windows 3.1

![Program Manager](img/40_win31_progman.png)

Windows 3.1 in 286 standard mode, EGA driver.

![Minesweeper](img/41_win31_minesweeper.png)

Minesweeper.

![Setup: copying files](img/42_win31_setup_copy.png)

Installing Windows 3.1 on the board: the graphical part of SETUP copies files.

![Sound Blaster Setup](img/43_win31_sb_setup.png)

Control Panel → Drivers → Add → Sound Blaster 1.5: Windows
asks for the port and interrupt (220 and 7 are needed).

![End of setup](img/44_win31_setup_done.png)

End of setup. The Reboot button restarts the PC.

## Prince of Persia 1.3

| | |
|---|---|
| ![Title screen](img/30_prince_title.png) | ![Palace](img/31_prince_palace.png) |
| Title screen | Palace scene |
| ![Gameplay](img/32_prince_game.png) | |
| First level | |

EGA 320×200 mode. Sound effects go through the Sound Blaster digital channel, music
through the OPL2 FM synthesizer.

---

MS-DOS, Windows, Volkov Commander, Norton SI and Prince of Persia belong
to their respective copyright holders. The screenshots are shown only to demonstrate
the emulator in operation.
