# StockSynth (JUCE / C++)

**StockSynth** is a sound instrument by [ixi audio](https://www.ixi-audio.net): a field of 16 sound boxes and a
microphone. Every box plays a sample; the microphone listens to the boxes inside its circle, louder the nearer
they are to its centre. Moving the microphone (by hand, or letting it wander by itself) and moving the boxes is
how you play it: the music is what the microphone hears.

![StockSynth: the field with the boxes and the microphone on the left, the boxes, microphone, sound, sampling and session panel on the right](docs/screenshot.png)

It is a new version of an ixi audio classic. StockSynth was first made by ixi software in 2004 as a Macromedia
Director app; this is a native rewrite of its field and sound process in C++ with [JUCE](https://juce.com), with
the user interface of the other ixi audio apps ([Slicer](https://github.com/enrike/slicer),
[Lauki](https://github.com/enrike/Lauki), [SpinDrum](https://github.com/enrike/SpinDrum)). It runs as a standalone
app and as a VST3 / LV2 / AU plugin inside a DAW, on Windows, macOS and Linux.

### How it works

- **Boxes.** 16 boxes, each with a sample. Left / right is the stereo pan, bottom / top the pitch (within the
  Pitch Range, −12…+12 semitones by default); the pitch follows a box while you drag it, and high sounds play without
  aliasing. Click selects, drag moves
  (the selected boxes move together), double-click mutes, right-click opens its menu; dragging a box onto another with the right button
  copies its sound there (with Shift, its detune too). **Detune** (up to ±100 cents) moves the pitch of a box at random: another one at each
  repetition in Loop, wandering slowly in Stutter. **Lock** keeps a box in its pan, in
  its pitch or in both. A red line shows where each box is in its sample.
- **Microphone.** The cross with its circle. Click it to pick it up: it follows the mouse and the boxes listen
  there; click on empty space to put it down. The boxes inside the circle sound, at full volume in the centre and
  fading to nothing at the edge; a box that enters the circle starts its sample from the beginning. **Range** sets
  the radius; **Auto move** (A) lets the microphone wander by itself along random curves, so the field plays alone.
  With **Pan from microphone** on (off by default), the pan is the side of the microphone where each box is, instead of its
  place on the field: the sounds turn around you as the microphone moves.
- **Play / Stop** (Space) in the top bar: StockSynth starts stopped. The first time, every box has the sound that comes with the
  app, `music_box`, from the original StockSynth.
- **Mode**, for every box: **Stutter** restarts the sample 15 times a second, **Loop** loops it seamlessly
  (keys 1, 2). With **Random start** on (off by default), each restart of Stutter is at a random point of the sound, another one
  for each box, and never in a silent part.
- **Pitch Grid.** Off, Cents, Scale or Harmonic, as in Slicer, Lauki and SpinDrum: a dragged box sticks to the
  grid, and with Scale or Harmonic every box plays on it wherever it is.
- **Background image** (SETTINGS, or drop a PNG / JPG on the window): a score, a graphic score, a map or a photo
  behind the field to play over. It is only seen; Amount and Fit (Stretch / Crop) set how. Sessions link it, like the samples.
- **Sessions** store the 16 boxes, the microphone, the settings and the list of samples; you can switch between
  them while playing. **save with sounds** puts a session, its sounds and its image in one `.ixisession` file, to keep it or
  take it to another computer.
- **Presets.** Four sessions inside the app (Calm, Rhythm, Melody, Extreme) that play with your own samples.
- **Sampling** records an audio input, StockSynth's own output or both into a new sample (up to 1 minute), which
  is added to the library and given to the selected boxes (every box when none is selected). **Start at** waits for the sound before recording.
- **Rec WAV** records what you hear to a WAV file. In a DAW, the main settings (Play, Range, Mode, Auto move…)
  are automatable parameters.

Press **Help** in the app for the full description of every control and the shortcuts.

| Platform | Formats |
|----------|---------|
| Windows (x64) | Standalone (.exe), VST3, LV2 |
| macOS 10.13+ | Standalone (.app), VST3, AU, LV2 (universal arm64 + x86_64) |
| Linux (x86_64, glibc 2.35+) | Standalone (ALSA / JACK), VST3, LV2 |

## Download

Tagged versions are published under *Releases* (`StockSynth-vX.Y.Z-<Linux|macOS|Windows>.zip`); test builds are
under *Actions* → run → *Artifacts*. Each package has the folders `Standalone/`, `VST3/`, `LV2/` (and `AU/` on
macOS), plus this README and the license.

## Install

StockSynth is an instrument: put it on an instrument track and rescan plugins in your DAW. It plays by itself (no
MIDI needed): press Play in its window (or automate its Play parameter).

- **Linux:** run `Standalone/StockSynth` (if it does not start after downloading from *Actions*, make it
  executable: `chmod +x Standalone/StockSynth`). Copy `VST3/StockSynth.vst3` to `~/.vst3/` and `LV2/StockSynth.lv2` to
  `~/.lv2/` (or `/usr/lib/vst3/`, `/usr/lib/lv2/` for all users).
- **Windows:** run `Standalone/StockSynth.exe`. Copy `VST3/StockSynth.vst3` to `C:\Program Files\Common Files\VST3\`
  and `LV2/StockSynth.lv2` to `%APPDATA%\LV2\`. The files are not signed: SmartScreen may warn the first time
  (*More info* → *Run anyway*).
- **macOS:** drag `Standalone/StockSynth.app` to `/Applications`, copy `VST3/StockSynth.vst3` to
  `~/Library/Audio/Plug-Ins/VST3/`, `AU/StockSynth.component` to `~/Library/Audio/Plug-Ins/Components/` (Logic,
  GarageBand…) and `LV2/StockSynth.lv2` to `~/Library/Audio/Plug-Ins/LV2/`. The builds are not notarized yet, so
  macOS says it "cannot be opened" or "is damaged", and a DAW may fail to load the plugins (Logic reports the AU
  as failing validation): remove the download quarantine once, in Terminal, then rescan the plugins (in Logic:
  *Plug-in Manager → Reset & Rescan Selection*):
  `xattr -dr com.apple.quarantine /Applications/StockSynth.app ~/Library/Audio/Plug-Ins/VST3/StockSynth.vst3 ~/Library/Audio/Plug-Ins/Components/StockSynth.component ~/Library/Audio/Plug-Ins/LV2/StockSynth.lv2`
  On macOS 15 (Sequoia) and later, right-click → Open is no longer enough for the app: try to open it once, then
  go to *System Settings → Privacy & Security* and click *Open Anyway* (or use the command above).

## Building

Requirements: CMake ≥ 3.22, a C++17 compiler (VS 2022, Xcode 14+, GCC 11+ / Clang 14+).
JUCE 9.0.6 is downloaded automatically. To use your own checkout: `-DJUCE_DIR=/path/to/JUCE`.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

Results end up in `build/StockSynth_artefacts/Release/{Standalone,VST3,AU,LV2}`.
For a universal macOS build add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

On Linux, install first:

```bash
sudo apt install libasound2-dev libjack-jackd2-dev libx11-dev libxext-dev libxinerama-dev libxrandr-dev libxcursor-dev libxcomposite-dev libxrender-dev libxi-dev libfreetype-dev libfontconfig1-dev lv2-dev
```

Tests (engine at 44.1 / 48 / 96 kHz, processor + editor, sessions, plugin state, editor snapshots, and the built
VST3 / LV2 loaded by a test host):

```bash
ctest --test-dir build -C Release
scripts/run-gui-tests.sh ctest --test-dir build   # on a headless Linux box (needs xvfb and openbox)
```

## Building on GitHub (Windows / macOS / Linux)

`.github/workflows/build.yml` (tab **Actions**; the binaries are under **Artifacts** of each run) builds only
when needed: a push to a work branch builds the Linux Standalone; `v*` tags and manual runs ("Run workflow")
build every format on the three platforms and run the tests and pluginval on each. Pushes to
`main`, pull requests and documentation-only changes build nothing.

To publish a **Release** with one zip per platform (Standalone, VST3, LV2 and AU on macOS, plus `LICENSE` and
this README), create a tag `vX.Y.Z` on `main` (equal to the version in `CMakeLists.txt`), either on the web
("Draft a new release") or from a terminal:

```bash
git tag v0.1.0 origin/main
git push origin v0.1.0
```

The binaries are not code-signed: on macOS run `xattr -dr com.apple.quarantine <file>` (or right-click > Open)
the first time (see Install).

## Code structure

| File | Contents |
|------|----------|
| `plugin/Source/dsp/StockEngine.*` | Audio engine (audio thread, no GUI): the 16 boxes, distance to the microphone → gain, the three modes, cubic resampling, pan, Auto move, fades |
| `plugin/Source/ixi/snippets/PitchGrid.h` | Pitch grid (Off / Cents / Scale / Harmonic) and scales, the same file in every ixi app |
| `plugin/Source/Model.*` | State and logic on the message thread: boxes, microphone, selection, sample library, sessions, sampling |
| `plugin/Source/PluginProcessor.*` | Parameters, plugin state, Rec WAV |
| `plugin/Source/SampleRecorder.*` | SAMPLING recorder (into `Music/StockSynth/recordings/rec-NNN.wav`), same as the other ixi apps |
| `plugin/Source/PluginEditor.*` | Layout, keyboard, file dialogs, drag and drop |
| `plugin/Source/ui/FieldComponent.*` | The field: boxes, microphone and circle, pitch guides, selection, tooltips |
| `plugin/Source/ui/InspectorComponent.*` | Right panel: BOXES / MICROPHONE / SOUND / SAMPLING / SESSIONS / SETTINGS, cards that move and fold |
| `plugin/Source/ui/TopBar.*`, `ui/HelpOverlay.*` | Top bar (Play / Stop, sounding boxes, meters, Vol, Rec WAV) and the help |
| `plugin/Source/StandaloneApp.cpp` | Custom standalone app: Options only has the audio settings; JACK on Linux when a server runs |
| `plugin/Source/ixi/` | Shared parts from [ixi-juce-guide](https://github.com/enrike/ixi-juce-guide) (look, sessions, toasts, standalone window) |
| `plugin/tests/` | Engine tests, processor + editor tests, VST3 / LV2 test host; `data/music_box.wav` is the original's demo sample |
| `docs/` | `ORIGINAL.md` (analysis of the Director app), `DESIGN.md`, `DECISIONS.md`, `STATUS.md` (read first), `macos-signing.md` |

## Differences from the original

* The Director app's interface is not ported: the panel, top bar, sessions, sampling and help follow the other
  ixi audio apps. The field looks as in the original: small squares filled with the colour of their height while
  they sound, faint when silent, and the microphone as a cross with its circle.
* The **field** is the whole window, not a fixed 800 × 600 stage: positions are relative to it, and distances are
  measured in units of its height, so the circle stays round at any size.
* **Volume** from the distance: the original's formula made every box inside the circle about equally loud and
  then cut it at the edge; now the volume fades from full in the centre to nothing at the edge. A **master
  volume** in dB.
* **Sound**: everything runs on the audio thread with short fades (no clicks when a box enters or leaves the
  circle, is muted or changes its sample), instead of the 15 frames a second of the Director movie. Stutter keeps
  the original's 15 restarts a second.
* A **limiter** at the output (SETTINGS, on by default): many boxes at once do not distort over 0 dBFS; 3 ms of delay. While it works, the panel says how much it turns down.
* **Pitch** in semitones with an adjustable range and the common pitch Grid; it follows a box while it moves
  (the original changed it only when the box was dropped). Pitch off now plays the sample as it is.
* **Keys**: Space plays / stops (as Slicer), 1 / 2 choose the mode, A Auto move, R = Sampling (as the other
  ixi apps), V / F11 full screen (only the field); M (microtones) and D (delete, which did nothing) are gone.
  Esc goes one step back (a drag, the microphone, the help, full screen, the selection) and never stops the sound.
  The right button opens the box's menu; the original muted with it, now a double-click does.
* Sets ("displays") become sessions (`.json` files). A loaded or recorded sample goes to the selected boxes, or to every box when none is selected.
* Bugs of the original fixed: only 8 of the 16 boxes could sound at the same time; the boxes of a dragged group
  could end outside the stage; a carried microphone fought with Auto move; boxes near the bottom kept a stale
  colour; pitch off played a semitone up; loading a set could stop another box's sound; and the others listed in
  `docs/ORIGINAL.md` §6.
* Runs as a plugin: the boxes sound on the audio thread, also with the editor closed and when rendering offline,
  and the DAW project saves the boxes, the microphone and the sample paths.

Before distributing, review `COMPANY_NAME`, `BUNDLE_ID`, `PLUGIN_MANUFACTURER_CODE` / `PLUGIN_CODE` and `LV2URI`
in `CMakeLists.txt`.

## License

Copyright (C) 2026 ixi audio (www.ixi-audio.net)

StockSynth is free software: you can redistribute it and/or modify it under the terms of the
**GNU General Public License** as published by the Free Software Foundation, either
**version 3** of the License, or (at your option) any later version. See [`LICENSE`](LICENSE).

StockSynth is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without
even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

Third-party code used by the builds keeps its own license:
JUCE 9 (AGPLv3 or commercial JUCE license — the AGPLv3 is compatible with the GPLv3),
the VST3 SDK (MIT), and the LV2 headers (ISC).
