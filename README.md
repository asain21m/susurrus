# Susurrus

Guitar multi-effect plugin for Windows (VST3, CLAP and Standalone) built on JUCE and
[Neural Amp Modeler](https://github.com/sdatkinson/NeuralAmpModelerCore).
Amps come from any NAM capture (with a built-in [TONE3000](https://www.tone3000.com) browser);
the 55 pedals are Susurrus's own DSP models, and NAM pedal captures work too. Cabs are IRs.

![Susurrus: the signal chain on top, a stock reverb pedal in the inspector](docs/images/screenshot.png)

**[Download the installer](https://github.com/asain21m/susurrus/releases/latest)** (Windows 10/11 x64).

*Susurrus* is Latin for "whisper". The project started as VibeFX: that name is still used for
the data folders (`Documents/VibeFX`, `%APPDATA%/VibeFX`), the CMake target and the plugin IDs,
so presets, libraries and DAW projects from earlier builds keep working.

## Install

Download `Susurrus-Setup-<version>.exe` from the Releases page and run it. It installs the VST3
into `C:\Program Files\Common Files\VST3`, the CLAP into `C:\Program Files\Common Files\CLAP`
and the standalone app into `C:\Program Files\Susurrus`. Requires Windows 10/11 x64 and a CPU
with AVX2.

## Build

1. Visual Studio 2026 (or 2022) with the **Desktop development with C++** workload, plus CMake.
2. Get the dependencies: `git submodule update --init --recursive`.
3. `./build.ps1` (or `./build.ps1 -Install` from an admin shell to copy the VST3 into
   `C:\Program Files\Common Files\VST3`).

Output: `build/VibeFX_artefacts/Release/VST3/Susurrus.vst3`, `.../CLAP/Susurrus.clap` and
`.../Standalone/Susurrus.exe`.

Installer: `powershell -ExecutionPolicy Bypass -File installer/build-installer.ps1` builds a
static-runtime release in `build-dist/` and writes `dist/Susurrus-Setup-<version>.exe`
(needs [Inno Setup 6](https://jrsoftware.org/isinfo.php)).

Dependencies live in `external/` (JUCE 8.0.18, NeuralAmpModelerCore 0.6.1 with Eigen,
clap-juce-extensions).

## Use

- **Chain**: drag tiles to reorder, `+` adds a block by category, right-click a tile for
  Bypass / Replace with / Duplicate / Insert / Delete; the LED on each tile is bypass.
- **Slots**: every block belongs to a slot (Amp, Cab, Drive, Modulation, Delay, Reverb, EQ, Dynamics).
  A slot holds stock DSP models and/or captures: `.nam` for Amp / Drive / Modulation / Delay / EQ /
  Dynamics, IR `.wav` for Cab / Delay / Reverb. Tiles show the slot, model, a STOCK / NAM / IR badge
  and the bypass LED. Picking a capture for a slot that holds a stock block swaps it in place.
- **Browser** = *Slot: X* with tabs **All | Stock | Saved | TONE3000**, filtered to the selected slot
  (untick *Lock to slot* to browse everything). The inspector has a model dropdown, list and `<` `>`.
- **TONE3000 tab**: search / trending / latest / your favorites, filtered to the slot (gear, format
  and tags; with a search text only gear + format filter, names never hide a result). Sort by Best match /
  Trending / Most downloaded / Newest; *All types* searches everything. Trending and Latest are TONE3000's
  top 10 only - use Search for the full catalog. Each slot keeps its own search text, source and results page. One-time setup: create a
  *publishable* API key at tone3000.com -> Settings -> API, paste it, *Sign in*, confirm on
  tone3000.com/activate. Clicking a tone or model **previews** it right away in the block of its slot:
  the file goes to the preview cache `%APPDATA%/VibeFX/Cache/Preview/` and *not* into your library.
  **Save** (or the star) copies the model to `<library>/TONE3000/<creator>/<tone> [id]/` with
  `tone.json` (slot, title, creator, license, link, description, tags) and `preview.jpg`, and the block
  then points at the library copy. *Save all* saves every model of the tone. Cover pictures are cached
  in `%APPDATA%/VibeFX/Cache/Images/` and shown in the inspector (a coloured badge when there is none).
  A project that uses an unsaved preview depends on the cache: Save the models you keep.
  NAM captures only the static tone of a pedal - no LFO movement or echoes; use IRs for real spaces.
- **Saved (My library)**: everything in the library folder (default `Documents/VibeFX/Library`),
  offline. Star = favorite; right-click for rename, change slot, show in Explorer, move to Recycle Bin.
  Your edits live in `<library>/.vibefx/library.json`; files are never renamed.
  You can also drag `.nam` / `.wav` files onto the window.
- **Loading into slots**: a capture / IR goes into the block of its slot (TONE3000 slot or library
  category): the selected block if it is that slot, else the slot's existing block (a new amp replaces
  the old amp model), else a new block. With *Lock to slot* on, a model for another slot is not
  loaded (you get a hint). Amp + Cab captures bypass the Cab block when unlocked, or show a hint.
  Presets / DAW projects store the model path plus its path inside the library, so moved libraries
  still load; a missing file shows *Missing: name* and is kept in the state.
- **Tempo**: Delay, Tremolo and Phaser have *Sync* + *Note* (1/1 ... 1/32, dotted, triplets). They
  follow the DAW tempo (JUCE AudioPlayHead) live, and lock the LFO to the bar while the DAW plays.
  Without a host tempo (standalone) the header TEMPO field (default 120 BPM) is used.
- **Tuner**: TUNER in the header opens it over the inspector: note, cents needle (green = within
  3 cents), Chromatic / Guitar Standard / Drop D / Bass 4 / Bass 5 with the target string, A4 430-450 Hz,
  *Mute output* (silent tuning). It listens to the plugin input.
- **Pitch** slot: semitones -24..+24 with quick buttons, fine +-50 cents, mix and level; models for
  Eb / D / C# / C / B Standard, octave up / down, doubler, fifth / fourth harmony, detune. Mono,
  splice-based shifter with about 10-20 ms delay on the wet signal (not reported to the host); at 0 st
  the signal passes through clean.
- **Pedal faces**: stock blocks show up as stylised pedals (retro-grunge vector art) in the chain tiles
  and the inspector. Knobs: drag up/down (Shift = fine), wheel, double-click = default; levers: click to
  switch; footswitch / plate: bypass. Parameters that are not on the pedal sit in a row under it.
  Pedal models (Compact Digital Delay, Twin Tape Echo, Grail Verb, Compact Chorus W, Compact Tremolo)
  have hand-made faces in `Source/UI/PedalFace.cpp`; other stock blocks get a generated face.
  These first models use the stock engines for now (see `docs/PEDAL_MODELS.md`).
- **Presets**: saved as `.vfx` in `Documents/VibeFX/Presets`.
- Run the DAW / standalone at the model's sample rate (almost always **48 kHz**);
  the amp block shows a warning when they differ.
- Standalone: pick the guitar input in *Options -> Audio settings*, then *Input Channel* in the header.

## Checking the VST3 like a DAW

`tools/HostCheck` hosts the built VST3 (binary state, VST3 tempo) and checks that a NAM model
really processes audio, survives save / reopen, that a synced Delay follows the host tempo,
that the Pitch block shifts correctly and that the tuner reads E1...A4 within 1.5 cents:

```
cmake -S . -B build -DVIBEFX_BUILD_HOSTCHECK=ON
cmake --build build --config Release --target VibeFXHostCheck
build/VibeFXHostCheck_artefacts/Release/VibeFXHostCheck.exe "<path>/Susurrus.vst3" "<model>.nam"
```

## Blocks

| Slot | Stock models | Captures |
|---|---|---|
| Amp | - | NAM amp / amp+cab |
| Cab | Stock Cab Sim | IR |
| Drive | Tube Drive, Transparent OD, Distortion, Fuzz, Clean / Tight / Hot Boost | NAM pedal |
| Modulation | Analog / Tri-Chorus, Jet / Tape Flanger, 4- / 8-Stage Phaser, Optical / Bias / Harmonic Tremolo, Pitch Vibrato, Rotary | NAM (tone only) |
| Delay | Digital, Analog, Tape, Ping-Pong, Slapback, Ambient | IR, NAM (tone only) |
| Reverb | Hall, Room, Plate, Spring, Shimmer, Ambient | IR |
| EQ | Parametric, Mid Boost, Scoop, Tight & Bright, Graphic, Graphic Smile | NAM |
| Dynamics | Noise / Hard Gate, VCA / Optical / Studio Comp, Squash | NAM |
| Pitch | Transpose, Eb / D / C# / C / B Standard, Octave Up / Down / Doubler, Fifth Up, Fourth Down, Detune Doubler | - |

## License

Susurrus is free software: you can redistribute it and/or modify it under the terms of the
[GNU Affero General Public License v3](LICENSE) as published by the Free Software Foundation.
It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the
implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

JUCE is used under its AGPLv3 option. Other components (NeuralAmpModelerCore, CLAP,
clap-juce-extensions, nlohmann/json, Eigen, the Nunito font) keep their own licences, listed in
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

## Trademarks

Product names, brands and model names mentioned in this project (for example in the
"Based on ..." descriptions of the pedal models) are trademarks of their respective owners.
They are used only to describe which hardware a model was inspired by. Susurrus is not
affiliated with, endorsed or sponsored by any of these companies, and no logos or trade dress
of theirs are used. The models are independent digital approximations, not copies of the
original circuits or products.

## Roadmap

- Resampling so 48 kHz models sound correct at 44.1/96 kHz
- Parallel paths (split / merge), dual IR with blend
- MIDI control
- More effects: wah
