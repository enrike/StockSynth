# StockSynth — app structure (proposal, 2026-12-14)

How the original's boxes, microphone and sound process (`docs/ORIGINAL.md`) fit in the common ixi app template
(ixi-juce-guide), organised as SpinDrum. Decisions already taken are in `docs/DECISIONS.md`.

## 1. Project

- Same skeleton as SpinDrum / Lauki: `CMakeLists.txt` (JUCE 9.0.6 FetchContent, C++17, Standalone + VST3 + LV2, AU
  on macOS, `JUCE_JACK=1` on Linux), `plugin/Source/` (`dsp/`, `ui/`, `ixi/` copied from the guide's templates),
  `plugin/Resources/` (ixi logo), `plugin/tests/`, `packaging/`, `scripts/`, `docs/`,
  `.github/workflows/build.yml` from the guide.
- `PRODUCT_NAME "StockSynth"`, `BUNDLE_ID net.ixi-audio.stocksynth`, `PLUGIN_CODE Stck`,
  `LV2URI https://www.ixi-audio.net/plugins/stocksynth`, `project(StockSynth VERSION 0.1.0)`.
- Plugin type as Slicer (decision 14): **instrument** (`IS_SYNTH TRUE`, AU `aumu`), MIDI input declared and
  ignored for now; optional stereo input bus only for SAMPLING.
- License GPL-3.0-or-later. Demo sample `music_box` (from the original, decision 15) in `plugin/tests/data/` for
  tests and screenshots; the same sound, 6 dB lower, is inside the binary for the first start (guide §4).

## 2. Geometry

- **The field is the whole usable space of the window** (everything but the top bar and the panel; owner,
  2026-12-14): no fixed 4:3 stage, no bands around it.
- Positions (boxes, microphone) are **normalised 0–1** in x and y, so the boxes spread with the window, as in
  SpinDrum.
- **Distances and the radius are in "height units"**: the field's height is always 600 units (the original's stage
  height) and its width is `600 × aspect`, where `aspect` = field width / height. So the circle is always round on
  screen, and the original numbers keep their meaning in height: radius 60–254, default 128; boxes 16 units; Auto
  move 100 units/s. The editor writes the field's aspect to the model when it is resized (saved with the state, so
  the sound is the same with the editor closed; default 4:3 until an editor has opened). Making the window wider
  moves the boxes apart horizontally, so their distance to the microphone (and their volume) changes with it.
- **Pitch from y** (top = `pitchMax`, bottom = `pitchMin`, through the Grid), **pan from x** (−1…+1), as the
  original (fixed formulas, `ORIGINAL.md` §3.3), on the normalised position.

## 3. Engine (`dsp/StockEngine`, no JUCE GUI, audio thread)

Everything that sounds runs on the audio thread (guide §6), so it works with the editor closed and offline.

- **Box table**: 16 fixed slots, written by the message thread as atomics (as SpinDrum's spin table): x, y, sample
  id, mute, and the pitch already computed from y and the Grid. Sample hand-over through the guide's spin-lock +
  graveyard.
- **Microphone**: position (x, y) written by the message thread (where it is, or the mouse while carried); with
  **Auto move** the engine moves it along random cubic Bézier paths (the original's behaviour: 100 units/s,
  "loopiness" 10, a new random destination inside the field at the end of each path), with its own seeded
  random generator; the UI reads the position back to draw it.
- **Gain from distance** (decision 4): `g = 1 − d / range` for d < range, 0 outside (linear in amplitude, as the
  original's shape), smoothed per sample (20 ms) so moving the microphone or a box never clicks. One **voice per
  box** (16), so every box inside the circle sounds (fixes §6.11).
- **Start / stop**: a box that enters the circle starts its sample from the beginning (as the original); its
  gain is 0 at the edge, so it fades in by itself. When it leaves (gain back to 0) the voice is reset. A jump
  (microphone dropped far away, session loaded) fades out in 20 ms.
- **Modes** (global, decision 5), `mode` parameter:
  - **Stutter** (key 1, the original's mode 0): the sample restarts every 1/15 s (the original frame rate), with
    a 3 ms crossfade between grains. `randomStart` (off by default): each grain begins at a random point, each box its own
    (`grainStart`), among the 5 ms pieces less than 40 dB under the loudest one and not about to end (`SampleData::loud`, found when the sound is loaded).
  - **Gap loop** (mode 1): plays the whole sample, waits 33 ms (the original's average gap), again. Not offered since Dec 2026
    (DECISIONS.md): only for what was made with it.
  - **Loop** (key 2, mode 2, default): seamless loop of the whole sample (5 ms crossfade at the loop point).
- **Pitch** follows the box while it moves, in every mode (decision 6): resampling at
  `2^(semitones/12) · fileRate / outputRate` with cubic Hermite (as Lauki / SpinDrum) up to the speed of the recording and, over it, without
  aliasing (`CleanReader.h` of the guide, from `HalfSpeedCopies.h` more than an octave up); the rate smoothed to avoid zipper noise. Pitch off → 0 semitones (fixes §6.2). Pan off → centre. Equal-power pan as Lauki.
- **Detune** of a box (0 to ±100 cents, after the grid; nothing with Pitch off): in Loop and Gap loop drawn at every start and every pass, at once (the pass that fades out keeps
  its own); in Stutter it wanders: a new target every 0.5 to 2 s, reached with a time constant of 0.4 s.
- **Mute** (double-click): 20 ms fade to silence; unmute restarts the box like an entering one.
- **Play / Stop** (`play` parameter, decision 11): stop fades every voice out in 30 ms (guide §6) and resets them;
  play starts the boxes inside the circle.
- **Master**: master volume in dB (−60…+6, as the other apps), L/R peak meters, Rec WAV, number of sounding boxes
  for the top bar's badge.

## 4. Model (`Model`, message thread)

As SpinDrum's `Model`: the state and the logic, owned by the processor (survives closing the editor).

- Boxes: position, sample, mute; selection (click, Shift, box selection, Ctrl/Cmd+A), z-order (the clicked box on
  top), group drag, every dragged box clamped to the field (fixes §6.9).
- Microphone: position, carried / not carried; while Auto move is on it cannot be picked up (original); switching
  Auto move on while it is carried puts it down first (fixes §6.14).
- Current sample and sample library (loading on a thread pool, graveyard); picking a sample in the menu makes it
  current and gives it to the selected boxes; a loaded or recorded sample becomes current and goes to the selected
  boxes (fixes §6.6). With none selected, both act on every box (ixi guide §3, Dec 2026). Library delete / delete all as the guide (boxes that played a deleted sample become silent).
- SAMPLING (`SampleRecorder` from Lauki / SpinDrum), sessions (`SessionStore` template), toasts.
- Parameters (APVTS, automatable): play, master volume, range, mode, pitchMin, pitchMax, pitchGrid, scale, pan
  on / off, pitch on / off, auto move. Box and microphone positions are state, not parameters (guide §6).

## 5. UI

- **Top bar** (template): StockSynth + version + the ixi logo as the site link (`LogoLink`, no text link);
  **Play / Stop** (Space, as Slicer; shared `playIcon` / `stopIcon`); master box (sounding-boxes badge, L/R meters,
  Vol); Rec WAV; Help; Panel and Full Screen (icons only, 32 px, ixi guide §3).
- **Field** (`ui/FieldComponent`): background colour (setting); optional pitch guide lines (G); the 16 boxes as
  16-unit squares, `#666666` border, filled with the colour of their height (the original's pastel hue ramp,
  stretched over the whole height, §6.3) while they sound, white and faint (17 %) when silent or muted, and
  when selected framed apart (blue `#2563eb` 1 px, 3 px outside, white 1 px line inside; ixi guide §3), drawn
  on top; a red playhead in each sounding box; the lock mark at its top right (a double arrow along the free axis, or a padlock);
  the microphone as a 15-unit cross with its circle (30 % line), black or light grey depending on
  the background; hover tooltip (sound, pitch, volume in dB, pan; F switches it off). While carried, the
  microphone follows the mouse and the pointer is a cross. Redraw 15 fps, 60 while dragging or carrying.
- **Right panel cards**:
  - **BOXES**: what it acts on (`BOX 3`, `3 BOXES`, or `ALL BOXES`, solid amber, when none or all are selected);
    Sample menu + `Load Sample(s) | delete | delete all`; Detune (off, ±1 to ±100 ct); Mute (mixed: neither side lit) and Lock (PAN | PITCH) in one line.
  - **MICROPHONE**: Range (radius); Auto move on / off; "Centre" (put it back in the middle).
  - **SOUND**: Mode (Stutter | Loop); Random start on / off (only in Stutter); Pitch on / off; Pan on / off; Pan from microphone on / off.
  - **SAMPLING** (guide, R), **SESSIONS** (the Session rows), **SETTINGS** (guide order: Pitch Range (min / max,
    default -12 to +12 st) + Grid + Scale; Background (colour swatch, hex in its tooltip) | Hide Guides;
    Limiter on / off, with how much it turns down while it works; Info tooltip on / off; Image + Amount + Fit (background image, guide §3); reset to default). 
  - The cards move (the bar at the top) and all fold (guide §3, `CardStack.h`): a click on the title line, or a double-click on the bar. Closed, BOXES says which
    ones, MICROPHONE and SOUND their state and Mode, SAMPLING its meter and state, SESSIONS the session's name, SETTINGS the grid or scale. First time SAMPLING and
    SESSIONS closed; then as left (`foldedCards`, `cardOrder` in the plugin state, not in the session files).
- **Mouse** (original): click a box = select (Shift adds), drag = move (the group if several are selected); drag on
  empty space = box selection; double-click a box = mute; right click = its menu (mute, import sound…, sound ▸, lock pan, lock pitch, stop / play);
  drag it with the right button onto another box = copy its sound there; click the microphone = pick it up, next click on empty
  space = put it down there.
- **Keys** (decision 12): Space play / stop · 1 / 2 modes · arrows move the selection (Shift × 5) ·
  Ctrl/Cmd+A select all · A auto move · P pan · X pitch · F tooltip · G guides · R sampling · H / ? help ·
  Esc one step back, never stops the sound (ixi guide §3).

## 6. Sessions

- Presets: `presets/*.json`, inside the binary (`SessionStore::addPreset`); sessions without the `samples` key (DECISIONS.md "Presets").
Guide §5: JSON with `"app": "StockSynth"`, schema version, settings, samples (path + name), the 16 boxes (position,
sample, mute, `lockPan` / `lockPitch` when on, `detune` in semitones when it has any) and the microphone (position, auto move). Name `stocksynth-<sample>-<date>.json`. Switching never
starts or stops play; the boxes are moved and their sounds follow (a box whose sample changes restarts).
`new session` puts the boxes back in the 4 × 4 grid with no sample and the microphone in the centre (keeps the
library); `reset to default` resets the settings, and the panel's cards.
`save with sounds`: the same session and its files in one `<name>.ixisession` (guide §5, `SessionPackage.h`).

## 7. Tests (as SpinDrum / Lauki)

- Engine at 44.1 / 48 / 96 kHz: gain law (full at the centre, half at range / 2, silence at and beyond the edge),
  start from the beginning on entering, no click on entering / leaving, Stutter period (1/15 s), Gap loop period
  (sample + 33 ms), seamless Loop, pitch from y (a box an octave up plays twice as fast), pan law, mute / stop fades,
  16 boxes sounding at once, Auto move stays inside the field and is repeatable with the same seed, same output
  whatever the block size.
- Plugin: processor + editor, sessions round trip, state save / restore, keys and mouse (pick up / put down the
  microphone, group drag clamped), editor snapshot.
- Host: VST3 and LV2 binaries in a JUCE host (guide template). pluginval in CI.

## 8. Order of work (v0.1.0, branch `first-version`)

1. Skeleton from the templates (CMake, CI, standalone, look, toast, sessions, scripts) + empty editor; build here.
2. Engine + tests (boxes, microphone, modes, voices).
3. Model + field (boxes and microphone drawn and played, mouse and keys).
4. Panel cards, sessions, sampling, help.
5. Screenshot, README (Slicer's shape), STATUS; the owner tries the Linux build ("sube").
