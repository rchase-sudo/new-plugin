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

## Songs (MultiTracks-style patch changes)

A **song** is a list of **sections**: Intro, Verse, Pre-Chorus, Chorus, Vamp, Bridge... as many as you want, each with a length in bars (and optionally its own tempo) and its own **sound**. Press play and Trinity changes the sound on every section's downbeat (about 25 ms early, so the first note lands on the new sound).

- **Loop** keeps you in the current section (and its sound) until you turn it off. **Jump now / at section end** picks how section taps behave; a queued section starts when the current one finishes.
- **Spillover**: on every sound change, delay and reverb tails from the old sound keep ringing while the new one takes over. Switching amps crossfades instead of cutting.
- **Following MultiTracks Playback**: send MIDI from Playback to the Mac and pick that MIDI input in Options > Audio/MIDI Settings. With *Follow Playback* on (Setup tab), MIDI clock + song position drive the timeline, so Playback's loops and jumps move your sound with them. Program Change 0, 1, 2... jumps to section 1, 2, 3...; CC 16 with value 0, 1, 2... loads song 1, 2, 3 of the setlist. With no clock coming in, Trinity runs on its own clock. In a DAW it follows the host transport.
- Songs are saved in `Documents/Apollo Trinity Songs` (one JSON file per song, `setlist.json` for the order).

## iPad remote

While Trinity runs (standalone or plugin), it serves a touch controller on your network. On the iPad (same Wi-Fi as the computer) open Safari at the address shown in the header (or **... > iPad remote**), e.g. `http://Your-Mac.local:8320`, then Share > **Add to Home Screen** for a full-screen app.

- **LIVE**: song transport, section pads (tap to jump or queue), loop, pedal stomps, "Save sound to section".
- **SONGS**: setlist, create/edit songs and sections, store the current sound into any section.
- **RIG**: every control (amp, cab, pedals, EQ, transpose, gate).
- **PRESETS**: load, save, rename, delete, favourite.

macOS may ask once whether Apollo Trinity can accept incoming network connections: click Allow.

## Install

**Windows:** run `ApolloTrinity-Setup-x.y.z.exe` (from the repo's Releases). It installs the standalone app and the VST3 plugin (`C:\Program Files\Common Files\VST3\`). Rescan plugins in your DAW.

**macOS (11+, Apple Silicon and Intel):** open `ApolloTrinity-x.y.z.pkg`. It installs the app to Applications and the AU + VST3 to `/Library/Audio/Plug-Ins`. The package isn't signed with an Apple Developer ID yet, so the first time macOS blocks it: right-click the .pkg > **Open** > Open (or System Settings > Privacy & Security > **Open Anyway**). Same for the app the first time you launch it. Updates after that install without the warning.

## Updates

The app checks for a new version each time it opens. When one is out, a bar appears at the top: **Install update** downloads the installer, checks it, and runs it (on macOS it asks for your password once, then reopens the app). If a release is marked as required, the app stays locked until it's updated.

Releases are published by pushing to the `release` branch (`git push origin main:release`) after bumping the version in `CMakeLists.txt`. CI builds the installer and force-pushes it with `latest.json` to the `trinity-updates` branch. Set `minimum` in `release.json` to force everyone below that version to update.

## Audio setup (standalone)

1. Click **Options → Audio/MIDI Settings**.
2. Windows: device type **ASIO**, then pick your interface's driver (no ASIO driver? use *Windows Audio (Exclusive Mode)*). macOS: pick your interface under CoreAudio, and allow microphone access when asked.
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

---

# Apollo Nexus

A modular amp-and-effects modeler (standalone + VST3/AU, Windows and macOS 11+) built on the same DSP as Trinity.

- **Signal path:** two rows of eight slots. *Series* runs Row A into Row B; *Parallel* splits the guitar into both rows and blends them (level and pan per row).
- **Blocks:** click an empty slot to add one, click a block to edit it, drag to move, double-click to bypass, right-click for more.
- **Models:** Noise Gate, Compressor, Clean Boost, Green Drive, Gold Drive, Op-Amp Distortion, Silicon Fuzz; amps Riot, Cathedral, Soloist and Ember (voiced after an Orange Rockerverb); Cabinet (5 cabs incl. 4x12 Ember and 2x12 open back, two mics, room); Chorus, Phaser, Flanger, Tremolo, Vibrato, Doubler; Harmony, Octaver; Wah, Graphic EQ, Parametric EQ; Digital, Tape and Analog delay; Hall (with shimmer), Plate, Room and Spring reverb; Volume/Pan.
- **Spillover:** switching presets keeps the old rig's delay and reverb tails ringing.
- **Presets:** banks of eight (1A-1H...), colours, favourites; saved in `Documents/Apollo Nexus Presets`.
- **Four paths:** rows A-D. SERIES runs A > B > C > D, PARALLEL runs every row you use side by side, 2 + 2 runs two rigs side by side (A > B and C > D), each with level and pan.
- **NAM captures:** add a "NAM Capture" block (Amp) and press LOAD CAPTURE, or drop `.nam` files in `Documents/Apollo Nexus Captures` and pick them from the iPad. Captures sound right at the sample rate they were made at (almost always 48 kHz). Your own IRs go in `Documents/Apollo Nexus IRs`.
- **Tuner on the iPad:** TUNER at the top of the remote page (Trinity too).
- **Scenes:** eight per preset (A-H). Each keeps which blocks are on and every knob; switching is instant and delays/reverbs ring out. Right-click a scene to rename it.
- **Amps:** Riot, Cathedral, Soloist, Ember, Fury, Plexus, Chime, Crystal, Titan Bass. **Cabs:** ten built in, or load your own impulse response (LOAD IR on the Cabinet block).
- **Tempo:** TAP in the header (or CC 64, or MIDI clock); delays have a Tempo Sync selector.
- **MIDI:** right-click a block to assign a foot switch, right-click a knob to assign an expression pedal. Program Change picks the preset slot, CC 69 picks the scene, CC 68 the tuner.
- **Looper, Global EQ, CPU meter:** Looper is a block (Utility); Global EQ is in the "..." menu.
- **Songs, iPad remote, tuner, transpose, live updates:** same as Trinity (songs in `Documents/Apollo Nexus Songs`; the iPad page edits the whole signal path).
- Publishing: push to `release-nexus` (version = `NEXUS_VERSION` in CMakeLists.txt, notes in `release-nexus.json`).

## Third-party code

Apollo Nexus plays NAM captures with [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) (MIT, Copyright (c) 2023 Steven Atkinson), which uses [Eigen](https://eigen.tuxfamily.org) (MPL 2.0) and [nlohmann/json](https://github.com/nlohmann/json) (MIT). Both are fetched at build time; to build offline set `NAM_DIR` and `EIGEN_DIR`.
