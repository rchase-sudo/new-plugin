# Apollo Trinity

Guitar amp suite by Apollo Development LLC. Windows standalone app + VST3 plugin.

**Signal chain:** Input → Gate → Multi Voicer → Compressor → Green Drive → Gold Drive → Amp → Cabinet → 9-band EQ → Chorus → Delay → Reverb → Output (safety limiter)

| Section | What it is |
|---|---|
| Riot | High-gain American head: four cascaded triode stages with a cold clipper, Mesa-value tone stack, 6L6 power stage without negative feedback |
| Soloist | 1x12 EL84 combo voicing: two stages into a Fender-value tone stack, third stage, soft power stage with sag |
| Cathedral | British master-volume head: 2203 topology (cold clipper, 470k/470pF divider), Marshall-value tone stack, EL34 power stage with presence |
| Green Drive | Mid-hump overdrive, diodes in the op-amp feedback loop. Drive low + Level high tightens the Recto |
| Gold Drive | Transparent overdrive: clean path blended with a germanium-clipped path |
| Multi Voicer | Two harmony voices, -24 to +24 semitones each. Tracks best on single notes and simple intervals |
| Cabinet | Three built-in cabs plus **Load IR** for your own impulse responses (WAV/AIFF) |

## Using it

- **Transpose** (header, left of the preset): drop or raise your tuning up to 12 semitones; click the number to reset. About 20 ms of delay when dropping, 7 ms when raising. Settings > Smooth transpose trades a little tightness for smoother held chords.
- **Tuner** (header, right of the preset): mutes the output while open (optional); A4 reference 420 to 460 Hz.

- **RIG** (home screen): all three heads, the cabinet and every pedal at once. Click a head to make it the active amp. Click a pedal's plate to stomp it on or off.
- **AMP / PEDALS / CAB / EQ / FX** tabs: detail pages with every control.
- **Knobs**: drag up/down, double-click to reset, hover to see the value.
- **... menu** (next to the preset): save or load presets, and Settings (guitar input, oversampling, noise gate).

## Install

Run `ApolloTrinity-Setup-x.y.z.exe` (from the repo's Releases). It installs the standalone app and the VST3 plugin (`C:\Program Files\Common Files\VST3\`). Rescan plugins in your DAW.

## Updates

The app checks for a new version each time it opens. When one is out, a bar appears at the top: **Install update** downloads the installer, checks it, and runs it. If a release is marked as required, the app stays locked until it's updated.

Releases are published by pushing to the `release` branch (`git push origin main:release`) after bumping the version in `CMakeLists.txt`. CI builds the installer and force-pushes it with `latest.json` to the `trinity-updates` branch. Set `minimum` in `release.json` to force everyone below that version to update.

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

Interface fonts: Inter, Cinzel and Great Vibes (SIL Open Font License, see Resources/fonts). Built on JUCE (AGPLv3 or commercial licence) with the bundled Steinberg ASIO SDK (GPLv3 or Steinberg agreement). Selling closed-source builds needs a JUCE licence and a Steinberg ASIO agreement. The amp models are original code; no third-party amp captures or IRs are included.
