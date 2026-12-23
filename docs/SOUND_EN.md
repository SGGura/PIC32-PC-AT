English · [Русская версия](SOUND.md) · [Українська](SOUND_UK.md)

# Sound

All sound comes out through pin RD12. The circuit for connecting a speaker
or an amplifier is in [HARDWARE_EN.md](HARDWARE_EN.md).

| Device | Ports | Capabilities |
|---|---|---|
| PC Speaker | 42h, 43h, 61h | square wave from channel 2 of the 8253 timer, or sound via bit 1 of port 61h |
| Sound Blaster 2.0 | 220h–22Fh, DMA 1, IRQ 7 | 8-bit mono digital audio up to 44 kHz, auto-init DMA |
| OPL2 (AdLib) | 388h/389h, 228h/229h | 9 FM channels or 6 + 5 percussion |

## PC Speaker

As on a real PC: sound = output of timer channel 2, if bits 0 and 1 are
set in port 61h.

- The timer tone (modes 2 and 3) is produced by hardware timer 4 at the
  exact frequency, independent of emulation speed. Programs use
  frequencies above ~15 kHz to switch the sound off — they are not played.
- Sound that a program makes by toggling bit 1 of port 61h depends on
  emulation speed. The emulator is faster than an XT, so such sounds are
  higher-pitched and shorter than the original.
- BEL (character 07h) and the post-POST beep are 896 Hz, 0.2 s, as in the
  IBM BIOS.

## Sound Blaster 2.0

Settings are the same as the factory card's:

```
SET BLASTER=A220 I7 D1 T3
```

This line must be added to `AUTOEXEC.BAT`: programs use it to find the card.

### What is supported

- **DSP 2.01:** reset (port 226h), read (22Ah), commands and data (22Ch),
  data-available flag and IRQ acknowledge (22Eh). Commands: direct DAC
  (10h), single-cycle DMA (14h), auto-init DMA (1Ch, 90h, 91h), block size
  (48h), rate via time constant (40h), silence (80h), pause and resume
  (D0h, D4h), speaker (D1h, D3h), exit auto-init (DAh), version (E1h), DMA
  and IRQ tests (E2h, F2h), and other service commands.
- **8237 DMA controller:** all 4 channels of the 8-bit controller —
  addresses, counters, modes (including auto-initialization and address
  decrement), masks, status. Sound takes data from guest memory on
  channel 1.
- **IRQ 7** at the end of each block.

### How output works

- PWM from the OC8 module with a ~490 kHz carrier, 8 bits. The output rate
  is fixed at 22 050 Hz. Audio at other rates is resampled with a phase
  accumulator and linear interpolation between neighbouring samples, so no
  samples are dropped or repeated. SB 2.0 rates are set by a time constant
  (1,000,000 / (256 − TC)) and are almost never exactly 22,050 Hz: "22 kHz"
  means 22,222 or 21,739 Hz.
- Samples are written to the PWM register by the microcontroller's DMA,
  triggered by timer 9. An interrupt arrives every 32 samples and mixes the
  next chunk (digital audio + FM). It decides which half of the buffer to
  fill from the DMA position: the PIC32 "half" flag comes twice per pass. This takes 0.36 % of the CPU.
- Data is moved from guest memory to the ring buffer by the emulator's main
  loop. Interrupts do not access guest memory.
- Audio latency is about 256 samples (12–23 ms). The end-of-block IRQ
  arrives the same amount earlier; programs do not notice this.
- After 0.5 s of silence the PWM is switched off, and the pin belongs to
  the PC Speaker again.

### Limitations

- While DOS reads the SD card, the main loop is stalled and the buffer can
  run dry. This is heard as short clicks, for example at Windows startup
  (about 14 ms of silence over the whole boot). In games there are no
  underruns.
- No Sound Blaster Pro (stereo, mixer) or 16 (16-bit), no recording,
  MIDI port or ADPCM compression.

## OPL2 FM synthesizer (AdLib)

A simplified model of the YM3812:

- 9 two-operator channels, FM and additive modes, feedback;
- 4 waveforms, ADSR envelopes with key scaling of rate (KSR) and of
  level (KSL), tremolo and vibrato;
- percussion mode: bass drum, snare drum, tom, cymbal, hi-hat, with noise
  as in the chip;
- timers 1 and 2 and status flags — programs use them to detect that an
  AdLib is present.

As in the chip, operator output is computed through the log-sin and exp
tables from the YM3812 ROM — without multiplications. To keep synthesis
cheap:

- the synthesis rate is 11 025 Hz instead of 49 716 Hz, with linear
  interpolation to 22 050 Hz at the output;
- envelopes and the LFO are updated once every 16 samples (1.45 ms);
- silent channels are not computed. If all operators are off, or for 2 s
  only inaudible "hanging" notes are playing, synthesis goes to sleep
  until the next register write.

Synthesis runs in the lowest-priority interrupt in blocks of 64 samples, so
it delays neither device emulation nor sound output.

### What it costs

Measurements on the board:

| Situation | CPU time |
|---|---|
| Silence | 0 (synthesis asleep) |
| 9 channels, standalone test (`SB FMT`) | 2.7 % |
| Prince of Persia intro, 6–9 channels | 2.1–4.4 %, 3.7 % on average |

While music is playing, emulation is 4.5 % slower: 1.54 million
instructions/s versus 1.61 million without FM.

### Disabling

`#define SB_FM 0` in `Source/AT/sblaster.h` disables FM completely:
`opl2.c` compiles to nothing, and the Sound Blaster is digital only.

### Model on the PC

[demos/SBTEST/opl2_model.py](../demos/SBTEST/opl2_model.py) is the same
synthesis in Python, with the same integer arithmetic. The `SB FMT`
self-test on the board and the model produce the same checksum, i.e. they
match bit for bit. So you can hear the board's sound on a PC:

1. `pcat say "SB LOG 1"` — the board starts logging all OPL2 register
   writes with timestamps (into the top 64 KB of PSRAM: while the log is
   being recorded, do not use the last EMS pages).
2. Run a program with music.
3. `python demos\SBTEST\fmcap.py COM5 60 music.log` — capture the log.
4. `python demos\SBTEST\fmrender.py music.log music.wav` — produce a WAV.

## Testing

[demos/SBTEST](../demos/SBTEST) — `SBTEST.COM` (673 bytes, built by
`sbtest.py`): finds the DSP, checks the IRQ and plays 12 notes via DMA.

![SBTEST](img/20_sbtest.png)

### Debugging the sound output (SNDTEST)

[demos/SNDTEST](../demos/SNDTEST) — `SNDTEST.COM` (2.3 KB, built by
`sndtest.py`): test signals for tuning the filter, amplifier and speaker.
Sound goes through the Sound Blaster (8 bit, 22,222 Hz, auto-init DMA): the
8192-sample buffer holds a whole number of periods, so the tone is
continuous with no click at the seam. A new signal is prepared in a second
buffer while the old one plays, so switching has no gap either.

![SNDTEST](img/22_sndtest.png)

| Key | Signal | What to check |
|---|---|---|
| 1 | sine 1 kHz, 0 dB (samples 2…254) | clipping: the amplifier must not distort at full scale; if it does, reduce the gain or add an input divider |
| 2 | sine 1 kHz, −6 dB | normal level, clean tone |
| 3 | sine 1 kHz, −20 dB | noise and hum on a quiet signal |
| 4 | sine 100 Hz, −6 dB | bass: coupling capacitors and the speaker itself |
| 5 | sine 440 Hz, −6 dB | by ear, compare with test F |
| 6, 7 | sine 5 kHz and 10 kHz, −6 dB | filter cut-off: if 10 kHz is much quieter, the filter is set too low |
| 8 | square 1 kHz, full scale | maximum current and power |
| 9 | silence: DMA running, all samples 128 (PWM 50 %) | idle current and noise without a signal: it must be quiet, with no carrier whine |
| 0 | sweep 100 Hz – 10 kHz in 1/3-octave steps, 0.5 s per step, frequency on screen | frequency response of the whole chain; dips and enclosure resonances |
| P | PC speaker, square 1 kHz (8253 timer channel 2) | the PC speaker path on the same RD12 pin |
| F | AdLib (OPL2), sine 440 Hz | the FM synthesizer path |
| Space | stop | |
| Esc | exit; prints the number of Sound Blaster interrupts | |

The frequencies are exact: 1001, 100.4, 439.5, 4999.5 and 9999 Hz (the
phase step is a multiple of 8 so that the buffer loops). While a test is
playing, `pcat say SB` should show `act 1 auto`, growing `irqs` and `bytes`
(about 22,000 per second) and `underruns` not growing. `pcat say "SB CAP 22"` checks that the digital
stream is clean (in tests 1–5 neighbouring samples differ by at most 18):
a few seconds later `pcat say "SB CAP"` should report 0 jumps. The `pcat shot`
command holds up the emulator while it reads the screen; the sound drops out
for that moment and `underruns` grows — this is not a fault of the program.

The `pcat say SB` command shows the card's state. Example during silence:

```
SB: out off, rate 11111 Hz (tc A6), spk 0, act 0, left 0, irqs 0, bytes 0, ring 0, underruns 0
SB: RD12 high 0/20000 (level 128), output samples 0 in 734 us, DMA1 00:0000 cnt 0000 mode 00 mask F
SB: FM off, ops 0, writes 0, blocks 0, underruns 0, peak 0, CPU 0.00 % of 0 s of output
SB: PWM self-test, duty 25 %: RD12 high 24 %
```

| Field | Meaning |
|---|---|
| `out off` / `out on` | PWM output is off (the pin belongs to the PC Speaker) or running |
| `rate`, `tc` | digital audio rate and the time constant set by the program |
| `spk` | DSP speaker enabled with command D1h |
| `irqs`, `bytes` | number of end-of-block interrupts and sound bytes so far |
| `ring`, `underruns` | ring buffer fill level and how many times it ran dry (clicks) |
| `RD12 high …` | fraction of time the pin is at 1 (a check that PWM is actually running) |
| `DMA1 …` | DMA controller channel 1 registers: address, counter, mode, mask |
| `FM …` | synthesizer: `ops` — sounding operators, `writes` — register writes, `CPU` — share of CPU time |
| `PWM self-test` | if the pin is currently off, PWM is briefly switched on at 25 % duty and measured: the result should be 24–25 % |

## Configuring programs

Programs find the Sound Blaster through an environment variable:

```
SET BLASTER=A220 I7 D1 T3
```

`A220` is the port, `I7` the interrupt, `D1` the DMA channel, `T3` the card
type (SB 2.0). Add the line to `A:\AUTOEXEC.BAT` (the
`mk_dos_floppy.py` script adds it automatically).

| Program | What to select |
|---|---|
| Prince of Persia 1.3 | `SETUP` → Sound Blaster, port 220h (sound and music) |
| Windows 3.1 | Control Panel → Drivers → Add → Creative Labs Sound Blaster 1.5, port 220, interrupt 7 (step by step — below). Works in Standard mode, VSBD.386 is not needed |
| Games with an AdLib option | AdLib (port 388h) or Sound Blaster |

Windows installs the AdLib driver (`MSADLIB.DRV`) together with the Sound
Blaster; MIDI file playback through it has not been tested on the board.

### Windows 3.1 step by step

Tested on the board. You need the Windows 3.1 distribution on C: (for
example, `C:\WIN31SET`, as used for installation — [DISKS_EN.md](DISKS_EN.md#windows-31)).

1. In Program Manager: File → Run → `CONTROL`, Enter. Control Panel
   opens.
2. Double-click **Drivers** (or use the arrow keys to reach the icon and press Enter).
3. **Add…** (Alt+A). Select **Creative Labs Sound Blaster
   1.5** in the list, OK.
4. Windows asks for "Microsoft Windows 3.1 Disk #3" with the file
   `sndblst2.drv`. Instead of `A:\`, enter the path to the distribution:
   `C:\WIN31SET`, Enter.
5. The **Sound Blaster Setup** window: Windows does not detect the card by
   itself, no button is selected. Select **Port 220** and **Interrupt 7**
   with the mouse, OK.

   ![Sound Blaster Setup](img/43_win31_sb_setup.png)
6. "System Setting Change" — **Restart Now**. Windows restarts and
   plays TADA.

Together with the Sound Blaster, Windows itself installs the **Ad Lib**
driver (MIDI music via OPL2) and MIDI Mapper. In Control Panel → Sound you
can assign sounds to events and check them with the Test button.

The same thing manually, without Control Panel:

1. Unpack the driver:

   ```
   C:\WINDOWS>C:\WIN31SET\EXPAND C:\WIN31SET\SNDBLST2.DR_ C:\WINDOWS\SYSTEM\SNDBLST2.DRV
   ```

   (on a PC, [demos/SBTEST/szdd.py](../demos/SBTEST/szdd.py) does the same).
2. In `C:\WINDOWS\SYSTEM.INI`, add the line `Wave=sndblst2.drv` to the
   `[drivers]` section, and add this section at the end of the file:

   ```
   [sndblst.drv]
   port=220
   int=7
   ```

**What it sounds like.** TADA at Windows startup plays with short
dropouts: at the same time Windows is reading its files from the SD card,
and the sound buffer runs dry (`underruns` in `pcat say SB` grows by
200–250 per startup). Event sounds in an already loaded Windows (the Test
button, message boxes) play without dropouts.

## If there is no sound

| Symptom | Check |
|---|---|
| No sound at all, not even the beep at boot | RD12 is connected to the amplifier; the amplifier is powered; `pcat say SB` — `PWM self-test` should show 24–25 % |
| PC Speaker works, Sound Blaster does not | the program is configured for Sound Blaster with port 220h, IRQ 7, DMA 1; `AUTOEXEC.BAT` contains `SET BLASTER`; `pcat say SB` during playback shows `out on` and a growing `bytes` |
| Digital audio works, no music | the program is configured for AdLib or Sound Blaster (not "PC Speaker" for music); in `pcat say SB`, `writes` in the `FM` line grows |
| Loud squeal or whistle | no RC filter before the amplifier, the PWM carrier gets into the amplifier (see [HARDWARE_EN.md](HARDWARE_EN.md#sound-output)) |
| Clicks | the sound buffer runs dry while DOS reads the SD card (`underruns` grows); this should not happen in games |
| Sound is quiet | 3.3 V PWM into a piezo is quiet; an amplifier is needed |
