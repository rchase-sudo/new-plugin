# Apollo Trinity

Guitar amp suite by Apollo Development LLC. Windows standalone app + VST3 plugin.

**Signal chain:** Input → Gate → Multi Voicer → Compressor → Green Drive → Gold Drive → Amp → Cabinet → 9-band EQ → Chorus → Delay → Reverb → Output (safety limiter)

| Section | What it is |
|---|---|
| Python | High-gain American head: four cascaded triode stages with a cold clipper, Mesa-value tone stack, 6L6 power stage without negative feedback |
| Lyre | 1x12 EL84 combo voicing: two stages into a Fender-value tone stack, third stage, soft power stage with sag |
| Helios | British master-volume head: 2203 topology (cold clipper, 470k/470pF divider), Marshall-value tone stack, EL34 power stage with presence |
| Green Drive | Mid-hump overdrive, diodes in the op-amp feedback loop. Drive low + Level high tightens the Recto |
| Gold Drive | Transparent overdrive: clean path blended with a germanium-clipped path |
| Multi Voicer | Two harmony voices, -24 to +24 semitones each. Tracks best on single notes and simple intervals |
| Cabinet | Three built-in cabs plus **Load IR** for your own impulse responses (WAV/AIFF) |

## Using it

- **RIG** (home screen): all three heads, the cabinet and every pedal at once. Click a head to make it the active amp. Click a pedal's plate to stomp it on or off.
- **AMP / PEDALS / CAB / EQ / FX** tabs: detail pages with every control.
- **Knobs**: drag up/down, double-click to reset, hover to see the value.
- **... menu** (next to the preset): save or load presets, and Settings (guitar input, oversampling, noise gate).

## Install

1. Unzip.
2. **Standalone:** run `Apollo Trinity.exe`.
3. **Plugin:** copy the `Apollo Trinity.vst3` folder to `C:\Program Files\Common Files\VST3\` and rescan in your DAW.

## Audio setup (standalone)

1. Click **Options → Audio/MIDI Settings**.
2. Device type: **ASIO**, then pick your interface's driver. (No ASIO driver? Use *Windows Audio (Exclusive Mode)*.)
3. Buffer size 64 or 128 samples, 48 kHz.
4. Untick **Mute audio input** (it is muted on first launch to prevent feedback).
5. Bottom-left **INPUT** picks which interface input the guitar is on.

Set **INPUT** so hard strums peak in the yellow, never red. The plugin itself adds about 0.1 ms of latency.

## Building from source

Needs CMake 3.22+ and Visual Studio 2022 (Desktop C++). JUCE 8.0.12 is fetched automatically.

    cmake -B build -A x64
    cmake --build build --config Release

Offline DSP tests: configure with `-DAPOLLO_BUILD_TESTS=ON`, then see `tools/chain_test.py` and `tools/quality_test.py`.

## Licensing notes

Interface fonts: Inter and Cinzel (SIL Open Font License, see Resources/fonts). Built on JUCE (AGPLv3 or commercial licence) with the bundled Steinberg ASIO SDK (GPLv3 or Steinberg agreement). Selling closed-source builds needs a JUCE licence and a Steinberg ASIO agreement. The amp models are original code; no third-party amp captures or IRs are included.
