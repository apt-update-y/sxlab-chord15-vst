# Chord15 — VST3 port of SxLab Chord v1.5

![Chord15](docs/chord15-header.png)

Русская версия описания — [README.ru.md](README.ru.md).

A JUCE plugin port of the DSP from the open-source [SxLab Chord v1.5](https://github.com/sx107/sxlab-chord-v15)
firmware by [sx107](https://sxlab.ru). Chord is a credit-card-sized drone synth: six oscillators
that lock to chords, intervals and scales, and six LFOs — one per knob.

The port reimplements the firmware's engines, tables and voice logic in C++, including
the `MODDED_VERSION` engine path. See the hardware differences below for changes in behavior.

## Build (Windows)

1. Install Visual Studio 2022 with the *Desktop development with C++* workload.
2. Double-click `BUILD.bat`. The first run fetches JUCE 8.0.15 through CMake (~200 MB).
3. The build produces `dist\Chord15.exe` (standalone) and `dist\Chord15.vst3`.
   Close any host using Chord15 before building so the script can update the copy in `Common Files\VST3`.
   If the installed copy stays unchanged, check write permissions and whether the host still has it open.

If CMake is missing from PATH, the script looks for it in Visual Studio.

To build directly with CMake:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## Controls

- **FINE** and **COARSE** adjust tuning. **UNISON** detunes the oscillators and controls decay in the arp engines. **SHAPE** morphs the wave from triangle to saw. **CHORD** selects the chord or scale, and **SPREAD** sets the oscillator voicing.
- **CHORD / CHORD ARP / SCALE ARP** are the three engines from v1.5.
- **DRONE** switches between free-running and note-gated sound. New instances start in note-gated mode and wait for MIDI input.
- **LFO 1–6** modulate COARSE, FINE, UNISON, SHAPE, CHORD and SPREAD respectively. **SPD** sets the rate. **WF** is off at the centre, triangle below it, square above it, and sample & hold near the maximum.
- **GAIN** sets the output level from −24 to +6 dB.

MIDI supports notes 21–81, pitch bend, CC1 (mod wheel is mixed into SHAPE), and CC123 (all notes off).

**HARDWARE** opens three independent firmware startup modes. They are off by default, saved with the project and kept when loading a factory preset.

- **M1: Square / PWM shape** adds square and variable pulse width to the upper half of **SHAPE**.
- **M2: Alternate Scale Arp tuning** uses the alternate pitch calculation in **SCALE ARP**.
- **Drone: Fine LFO high-pass** enables the firmware's high-pass filter on the **FINE** LFO.

## Differences from the hardware

- **Panel and LFO controls.** The editor follows the 3×3 hardware layout. **LFO TGT** selects which modulation destination **SPD** and **WF** edit. The selected destination appears below the panel, and the current speed or division appears under the speed knob. All 12 per-LFO parameters remain available for host automation. The six LEDs follow LFO values. The firmware's temporary target blink is absent.
- **Buttons.** **DRONE** toggles drone mode. The hardware uses **M1–M3** to recall presets and uses button combinations to switch engines, save presets, select the MIDI channel, and trigger panic. In Chord15, **M1–M3** directly choose **CHORD**, **CHORD ARP**, and **SCALE ARP**. **SYNC** takes the place of **SAVE**.
- **Presets.** The plugin ships with seven built-in programs. **Hardware M1** uses the original startup settings. The other six are custom sounds for this port. The hardware's M2 and M3 presets and writable EEPROM slots are absent. Open **PRESETS** on the panel or use the host's program menu if available. The host saves the edited parameter values with the project.
- **Tempo sync.** The firmware uses MIDI Clock. The plugin follows the host's musical position during playback when available. When stopped or when position is unavailable, it keeps cycling at the host tempo (120 BPM if no tempo is supplied). **SPD** selects eight divisions from 16 quarter notes to 1/32. The long divisions are labelled 4, 2 and 1 bar in 4/4.
- **Audio and MIDI.** The plugin adds output **GAIN**, a digital DC blocker, and a 4 ms gate fade in **CHORD**. It adapts the device-rate signal to the host sample rate. MIDI events are applied at the start of each processing block. The hardware bootloader is absent.

## Why it sounds lo-fi

The firmware's PWM carrier runs at 46.875 kHz, but the update interrupt fires every `RCR + 1 = 4`
periods, so the DSP really runs at **48000000 / 4096 = 11718.75 Hz**. Everything above 5.86 kHz
folds back — this is the character of the instrument, and the port keeps it. The output always uses 46.875 kHz PWM followed by two Sallen–Key low-pass sections from the schematic (about 10 kHz and Q ≈ 0.706 each), then DC blocking.

The output is 10 bits per sample (`so` in 0..1023, centre 512), exactly like the PWM DAC.

## Measurement (offline render of the core, 48 kHz)

M1–M3 in this table name offline test scenes. The plugin menu includes only Hardware M1 from the original factory settings.

| scene | f0 | peak | rms |
|---|---|---|---|
| cal_A3 (MIDI note 57) | 220.18 Hz | −2.9 dB | −15.5 dB |
| cal_A2 (MIDI note 45) | 109.8 Hz | −2.0 dB | −15.5 dB |
| factory_M1 | 220 + 278 + 335 Hz | −2.5 dB | −13.9 dB |
| factory_M2 | 221 + 448 Hz | −2.3 dB | −14.0 dB |
| factory_M3 | 179 / 287 / 363 Hz | −2.7 dB | −13.7 dB |
| arp_scale | 221 / 262 / 331 Hz | −1.1 dB | −17.4 dB |

LFO tempo sync (measured period of LFO 1, `tests/lfo_sync.cpp`):

| tempo | division | period | expected |
|---|---|---|---|
| 120 BPM | 1/4 | 0.5000 s | 0.500 s |
| 90 BPM | 1/4 | 0.6667 s | 0.667 s |
| 120 BPM | 1/8 | 0.2500 s | 0.250 s |
| 120 BPM | 1 bar | 2.0000 s | 2.000 s |

The firmware table gives 220.06 Hz for MIDI note 57 at 11718.75 Hz. The offline render measures 220.18 Hz, a difference of about 0.05%.

## Layout

```
dsp/chord15_core.h      the engine, plain C++17, no JUCE
dsp/chord15_tables.h    LUTs lifted verbatim from the firmware
tests/render.cpp        offline harness: renders scenes to WAV and measures them
tests/lfo_sync.cpp      tempo-sync check: measured LFO period at 120/90 BPM
Source/                 JUCE wrapper (processor, editor, look and feel)
CMakeLists.txt          JUCE 8.0.15 via FetchContent
BUILD.bat               one-click Windows build
```

The core has no dependency on JUCE or on the STM32 headers, so it can be verified with plain `g++`:

```sh
g++ -O2 -std=c++17 -o tests/render tests/render.cpp -lm && ./tests/render out
```

## Credits and license

The instrument itself, the original firmware, its DSP code and the LUT tables are
© 2026 [sx107](https://github.com/sx107), released under the MIT license — see
[sx107/sxlab-chord-v15](https://github.com/sx107/sxlab-chord-v15). This port reuses that code and
those tables verbatim in several places and is therefore MIT as well.

No firmware binaries, schematics or other assets from the original repository are redistributed
here; only the source is referenced.

The board surface, knobs and screws use renders from the Blender model supplied by sx107.

Port: Pixel & Glitch, 2026.
