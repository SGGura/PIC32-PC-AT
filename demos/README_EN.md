English · [Русская версия](README.md) · [Українська](README_UK.md)

# Demo and test programs for DOS

The project's own programs. Each is a ready-made `.COM` plus a Python
generator that builds it with the built-in mini-assembler `asm16.py`
(a subset of 8086/80186, Intel syntax). No third-party assembler is needed:

```powershell
cd demos\EGADEMO
python egademo.py        # rebuilds EGADEMO.COM
```

| Program | Size | What it does |
|---|---|---|
| [EGADEMO](EGADEMO) | 2.7 KB | 4 EGA 640×350×16 scenes with palette cycling: plasma, tunnel, zone plate, line fan. Any key — next scene, Esc — exit |
| [3DTEST](3DTEST) | 4.8 KB | rotating cube, octahedron and icosahedron with flat lighting-based face shading, two EGA video pages, frame counter |
| [SBTEST](SBTEST) | 0.7 KB | Sound Blaster test: DSP reset, version, IRQ 7 (command F2h), 12 notes via DMA |
| [SNDTEST](SNDTEST) | 2.3 KB | test signals for debugging the sound output (filter, amplifier, speaker): sines from 100 Hz to 10 kHz at 0, −6 and −20 dB, a square wave, silence with DMA running, a 1/3-octave sweep, PC speaker, OPL2. Details: [SOUND_EN.md](../docs/SOUND_EN.md#debugging-the-sound-output-sndtest) |

`screens.png` in the folders are frames computed by the generators on a PC; screenshots
of the same programs taken from the board are in [docs/SCREENSHOTS_EN.md](../docs/SCREENSHOTS_EN.md).

## FM synthesis tools (SBTEST)

| File | Purpose |
|---|---|
| `opl2_model.py` | Python model of the OPL2 synthesizer, bit-exact with the firmware |
| `fmcap.py` | capture a log of OPL2 register writes from the board: `python fmcap.py COM5 60 out.log` |
| `fmrender.py` | render a WAV from the log: `python fmrender.py out.log out.wav` |
| `szdd.py` | unpacker for Microsoft SZDD files (`*.DR_`, `*.EX_` from Windows floppies) when `EXPAND` is not at hand |

More details: [docs/SOUND_EN.md](../docs/SOUND_EN.md).
