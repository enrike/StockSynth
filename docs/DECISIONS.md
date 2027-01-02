# Decisions

Decisions taken with the owner while building StockSynth. Shared ones go to ixi-juce-guide.
Numbers refer to the questions in `docs/ORIGINAL.md` §7.

## From the analysis of the original (2026-12-14)

- **Port scope**: the boxes, the microphone, the interaction and the sound process are ported; the Director GUI is
  not. The UI follows ixi-juce-guide (top bar, right panel in cards, toasts, sessions…).
- **(1) Material**: only `stock6.dir`; nothing else exists (no screenshots, ReadMe or web version).
- **(2) Boxes**: **16 fixed boxes** in the original 4 × 4 grid, no create / delete (for now).
- **(3) Microphone**: as the original: one microphone; click it to pick it up, it follows the mouse until the next
  click on empty space; **Auto move** (random curves).
- **(4) Distance → volume**: fixed (`ORIGINAL.md` §6.1): full at the centre, 0 at the circle's edge; the master volume
  in dB, applied once at the master.
- **(5) Synthesis modes**: the three of the original, **global**.
- **(6) Pitch**: follows the box while it moves (in every mode), not only when it is released.
- **(7) Pitch unit and range**: semitones; adjustable range (`pitchMin` / `pitchMax`, default −24…+24) and the common
  pitch Grid (Off / Cents / Scale / Harmonic + Scale menu, as SpinDrum, Slicer and Lauki) instead of "Microtones".
- **(8) Per-box settings**: as the original: a box only has its sound (and mute); no per-box volume or region.
- **(9) Look**: 16 px squares filled with the colour of their height (the original's pastel hue ramp, now over the
  whole field) while they sound, faint when silent, selected boxes framed
  apart (blue `#2563eb` + white line, 3 px outside; ixi guide §3, replaces the original's red border); the microphone as a cross with its
  circle; background colour as a setting.
- **(10) Snapshots**: no "sets"; sessions as in the guide (as SpinDrum).
- **(11) On / off**: as Slicer: a **Play / Stop** button in the top bar and **Space**; it starts stopped.
- **(12) Keys**: R = Sampling (guide); 1 / 2 / 3 = modes; M removed (Grid); F = info tooltip; P = pan on / off;
  X = pitch on / off; A = Auto move; arrows move the selection (Shift × 5); Ctrl/Cmd+A = select all; right click =
  mute. Del does nothing while the boxes are fixed.
- **(13) Bugs of the original** (`ORIGINAL.md` §6): all fixed.
- **(14) Plugin type**: as Slicer: **instrument**, MIDI input declared but unused for now; optional audio input only
  for sampling.
- **(15) Demo sample**: `music_box`, extracted from the original movie, goes into the repository (tests,
  screenshots).
- **(16) Repository**: `main` starts with an initial commit holding a short README (as the other apps); the work
  branches go on top of it.

## App structure (2026-12-14)

- **Field**: the whole usable space of the window (no fixed 4:3 stage); positions normalised, distances in units of
  the field's height (600 = the original's stage height), so the circle stays round (`docs/DESIGN.md` §2).

## Reading the original

- The `.dir` was read with a small RIFX chunk reader written in the session (Python, not in the repo): cast table,
  script members (Director keeps the **Lingo source with comments** in each script member's info), text members
  (`STXT`), bitmaps (`BITD`, RLE), the score (`VWSC`: sprite positions and the behaviours attached to each sprite),
  config (`DRCF`: stage size, tempo) and sound headers (`sndH`). ProjectorRays (used for SpinDrum) could not be
  fetched and built from this session (the action was refused); it was not needed because the source text is in
  the movie. Note for the guide: try the source text in the script members first; ProjectorRays only when the movie
  was saved without it (protected / `.dxr`).

## First version (2026-12-14)

- **A loaded sample with no box selected** goes to every box that has no sample (the original started with every
  box playing the first sound); with boxes selected, to the selected boxes (decision 8 / ORIGINAL.md §6.6). The
  toast says which. Confirmed by the owner.
  **Changed in Dec 2026** (ixi guide §3, "What the item cards act on", owner): with none selected, a loaded, recorded
  or menu-picked sample goes to every box, replacing the samples they had.
- **Box colours**: the original's `colorTable` (1 × 480 px) sampled every 24 px and interpolated, stretched over
  the whole height of the field (fixes §6.3).
- **Opacity** of a sounding box: 17 % + 1.5 × its gain (so a box well inside the circle is opaque, as the
  original's > 100 % blend), white and 17 % when silent; a muted box also shows a diagonal (the original only made
  it faint, which looks the same as a box outside the circle).
- **Mode** is a three-segment toggle (`ChoiceToggle` in `ui/InspectorComponent.h`, the look of the template's
  two-segment `SegmentedToggle`). Note for the guide: a multi-segment toggle could join `IxiUiKit.h`.
- **Esc** puts a carried microphone down and stops (Play off), as Space. Del does nothing (decision 12).
- **Guides** start hidden (the original had none); G or the panel shows them.

## Robustness (2026-12-21, from Slicer's code review)

- Long files: refused over 30 minutes (as Slicer), instead of v0.1.0's silent cut at 10 minutes at 192 kHz.
- Not applied: host gestures left open by a cancelled drag (§10): StockSynth opens and closes each gesture in the
  same call (`Model::setParam`), so no drag keeps one open.

## Full screen (2026-12-24)

- As the guide (§3). Esc order in full screen: close Help, put a carried microphone down, leave full screen; the
  sound is never stopped there. The window side is the guide's `FullScreen.h/.cpp` (Slicer, guide #38): JUCE's kiosk
  mode alone only resized the window on Linux (a first version here missed it: the check had no desktop panel).

## What the BOXES card acts on (2026-12-24)

- As the guide (§3): the selected boxes, or every box when none (or all) is selected; badge `BOX n` / `n BOXES` /
  `ALL BOXES` (solid amber badge; the card stays white, guide #37). Mute shows neither side when mixed (`MixedToggle`, a subclass of the
  template's `SegmentedToggle`: note for the guide, a mixed state could join `IxiUiKit.h`). The Sample menu shows
  no sample when the boxes have different ones. delete / delete all are library actions and do not change.

## Cards that fold (2026-12-24)

- As the guide (§3 "Cards that fold", §5): SETTINGS & SESSIONS becomes SESSIONS + SETTINGS; SAMPLING, SESSIONS and
  SETTINGS fold. Notes for the guide: `templates/session/SessionRow.h` still draws `reset to default` in row 2;
  StockSynth's copy adds `setResetShown (false)` and SETTINGS has its own button. A fold helper (title line with the
  triangle, `FoldHead` in `InspectorComponent.h`) could join `IxiUiKit.h`.

## Background image (2026-12-24)

- As the guide (§3, SETTINGS 4; owner's request relayed by the Circles session, confirmed): Image / Amount / Fit,
  PNG or JPG dropped on the window, a reduced copy (data URL) in `settings.image` of the session, drawn into the
  field's cached guides layer, removed by reset to default and new session. The plugin state keeps each image once
  (`MODEL.images`, by id; the sessions in it lose `data`), done in `Model::toValueTree / fromValueTree` because
  `templates/session/SessionStore.h` writes every session whole: note for the guide. The cached layer has the
  field's size in logical pixels (as the guides were), not the display scale.

## SAMPLING Gain and sliders pixel by pixel (2026-12-24, guide 83406f6)

- Gain per source as the guide (§6), plugin state (`recGain_<source>`), ramped over a block. Every default is 0 dB:
  StockSynth's own loss is 0 dB (a box in the microphone's centre plays at gain 1, master 0 dB, the centre pan
  leaves a stereo sample as it is). A mono sample loses 3 dB at the centre pan, but an Output recording is stereo,
  so sampling the output again and again keeps its level.
- Sliders pixel by pixel (§3): Start at and Amount are continuous (shown in whole dB / %), Gain 0.1 dB as the
  guide; Range keeps steps of 1 (60..254 over ~210 px), Pitch Range whole semitones (natural step). Gain and Start
  at are the only sliders in a row: 1 px apart.
- Background image linked, not copied (guide §3, row 14): `settings.image: { path, name, amount, fit }` in the
  session and the plugin state, found with `SessionStore::resolveFile`, loaded and scaled on the loader thread (no
  larger than the biggest display). Not found: the colour alone, a toast, the link kept. Sessions saved with
  `data` still open and keep it.

## In line with the guide 820db02 (2026-12-26)

- **Scales**: the seven new ones are at the end, so sessions and states keep theirs. Host automation of Scale recorded in a DAW
  before this points elsewhere: a choice parameter is automated as a fraction of its list (the same in every ixi app).
- **Right button = the box's menu** (guide §3): mute / unmute, import sound…, sound ▸, stop / play. Mute: double-click. Changes
  decision 12 and the original. Not there yet: `reverse sound` (the engine does not play backwards: a new feature, to agree with
  the owner).
- **Esc never stops the sound** (guide §3; changes "Esc puts a carried microphone down and stops"). Order: a drag, a carried
  microphone, the help, a text box, full screen, the selection.
- **Background image**: the guide's `BackImage.h`; the picture inside old sessions is read on the loader thread too.
- **Limiter** (guide §6; StockSynth is the first app with it): `limiter` parameter, on by default, the last in the list, in the session
  and the plugin state; without it in an old one: on. After the mono downmix, before the meters, SAMPLING and Rec WAV. 3 ms of latency.
  Guide ecd9ad7: it recovers at two speeds, because the owner heard the first version pump. Listened to again with it: all right (27 Dec).
- **Plugin state**: a parameter that a state does not have yet takes its default. (JUCE 9.0.6 does so by itself, tried by the guide session; our lines stay, no harm.)
- **Guide 3bba800** (SYNC rows 32 and 33): when the sample rate changes, SAMPLING and Rec WAV end, what there was is saved, and it is told in red; a state given on the
  message thread is pending too while it is applied; the AU is signed on macOS.
- **Values that are not numbers** (a host can send NaN; one of the guide's tests found it): one in Vol left the app silent until it was opened again. Now Vol, Range and Pitch Range
  take their default while it lasts. A sound with values of 1e30 does not leave it silent either.
- The local two-thumb slider, mixed toggle, amber badge and `FoldHead` are gone: they are in `IxiUiKit.h`.

## Presets (2026-12-26, branch `session-presets`)

- Guide §5: `presets/1 Calm.json`, `2 Rhythm`, `3 Melody`, `4 Extreme`, written by `scripts/make-presets.py`, inside the binary (`addPreset`).
  A session without the `samples` key keeps each box's sound (also one still missing) and the user's image; a box without any takes the
  current sound. The sessions the app saves always have the key, so they behave as before.
- Nothing loaded: silent, and the toast says so; the first sound goes to every box without one, also with some selected (`soundForSilentBoxes`).
- What they are: 1, seven low boxes far apart in the minor pentatonic (nine muted, to be woken up), the microphone wandering. 2, loops 2, 3,
  4, 5 and 6 times the lowest pitch (harmonic grid) round a still microphone; the ones at the sides wait for it. 3, sixteen notes of Hirajoshi
  and a small circle wandering. 4, Stutter over six octaves with the widest circle, wandering. None uses Gap loop (the owner doubts it).
- Level: Vol of each is set so that a sound at full scale in every box, all in phase, stays under 0 dBFS wherever the microphone goes, without the limiter.
- Stutter only plays the first 66 ms, so 4 is quiet with a sound that starts slowly.

## The owner's notes on the panel and the boxes (2026-12-26, branch `box-lock-playhead`)

- **Playhead** in every sounding box, red as Lauki, from left to right. In Stutter it hardly moves: only the first 66 ms play.
- **The text under Mode is gone** (it was also cut off); it is in the Mode tooltip and in Help.
- **Lock PAN | PITCH** as Lauki (its `MultiToggle`), in one line with Mute (guide §3), also in the box menu. A locked box does not
  hold back a dragged group at the edges of the field. A preset or a new session puts the boxes in place whatever their locks, and leaves them off.
- **Copying a sound** by dragging with the right button (guide §3, SYNC row 24; the owner missed it). Only "copy sound": a box has nothing else that
  "copy all" would take (it leaves out place, mute and locks), so Shift changes nothing. No `copy sound to` in the menu: the field shows no number on the boxes.
- **Select all / Select none are gone**: Ctrl/Cmd + A and a click on empty space (or Esc) stay.
- **Gap loop is not offered any more** (panel, keys: 1 Stutter, 2 Loop; changes decisions 5 and 12). The engine keeps it, and so does the
  host's `mode` parameter: taking it out of the list would move Loop in the automation of existing projects. A session with it sounds
  the same and is saved the same; the panel then lights neither mode.

## Sampling the output again and again (2026-12-26): stays as it is

- Difference from the guide (§6, SAMPLING, Gain: four times in a row within 1 dB), the owner's choice. The recording goes to a box that plays it at the
  gain of its distance to the microphone, so it comes back lower. Measured with one box: 0 dB each time at the microphone, ~5 in its first place with Range 180,
  ~8 with Range 128. The limiter takes nothing off there. With every box at once it goes up until the limiter holds it.
- A fixed default Gain only fits one distance. Raising the recording by what its boxes lose at that moment kept it within ~1 dB (measured, not built);
  offered to the owner, who left it as it is. The Gain slider is there to do it by hand.

## Pan from the microphone (2026-12-26; the owner tried it: it stays, 2026-12-27)

- The owner's idea of an ambisonics mode, first step; optional, as they asked: `panFromMic` parameter, off by default, the last in the list, in the session and in the
  plugin state; without it in an old one: off. So nothing made before sounds different.
- The pan is the sine of the angle at which the microphone hears the box: dx / sqrt (distance^2 + h^2). In stereo, in front and behind are the same. h, 0.2 of Range, is
  as if it listened from a little above the field: a box that passes under it goes from one side to the other with no jump.
- With the guides on, the centre line and L / R go with the microphone. Pan off (P) still puts every box in the centre.

## How much the limiter turns down (owner, 2026-12-27)

- With the limiter on the meters never go over 0 dB, so the owner could not tell whether it was working. While it is, an amber label next to **Limiter** says how much it takes
  off, "-9.8 dB", the most of the last second. In the guide since b979edd (§6), for every app: `takeReductionDb()`, what it really turns down, so the slow recovery is seen too.
- Switched off, it took up to 8 s to give the volume back (the owner noticed): fixed in the common `Limiter.h`, about half a second now.

## Pitch Range moves whole (guide b979edd, SYNC row 34; owner's idea, 2026-12-27)

- Dragging between the two thumbs moves both, with the width unchanged: `ixi::ui::RangeSlider`.

## A sound inside the app (guide §4, SYNC row 26; 2026-12-27)

- `music_box`, the original's demo sample: chosen by the owner, who confirmed that it may be distributed. `plugin/Resources/music_box.flac`, 9.66 s, mono, 334 KB.
- 6 dB lower than the original file (peak at -6 dBFS): with it in every box, the first Play stays at about -10 dBFS. No seam to prepare: Loop crossfades by itself.
- As in Lauki: only at the first start (a state without it does not get it); in the sessions its path is `builtin:music_box`; deleted, it does not come back.
  An older StockSynth says that it is missing.

## The sound card on Linux (guide 60355c8, SYNC row 35; found by the owner, 2026-12-27)

- The card of the first start was saved as if the user had chosen it. Now the app follows the system's default one at every start, until the user chooses another in
  Audio/MIDI Settings. An install of before keeps the card that it has saved.
- The input is the default microphone, and none if there is no microphone: never what the computer plays. Code: `ixi/standalone/SystemSoundCard.h`.

## In line with the guide 0d4a90c (SYNC rows 36 to 41, 46 and 47; 2027-01-02)

- **Cards that move and fold** (guide §3, `CardStack.h`): all six, in the plugin state. `foldedCards` keeps its bits and gets three more, so an older state opens as it was.
  SOUND closed says the Mode; BOXES and MICROPHONE keep their badges.
- **`save with sounds`** (guide §5). `Model::findSample`: by the name only when the file at that path is not there, or a `rec-001.wav` of another computer would play this one's.
- **`enableMenu`** for Source and for the scale menu.
- Not yet: a Detune per box, to be agreed with the owner (the reading without aliasing, row 42: below). Mirror (row 45) does not apply: no Reverse.

## Random start in Stutter (owner, 2027-01-02, branch `stutter-random-start`)

- `randomStart` parameter, the last in the list, off by default; in the session and the plugin state, and off in the ones without it: what was made before sounds the same.
  A switch of its own and not a third mode, which would move the automation of `mode`. In SOUND under Mode, greyed out in Loop.
- At each restart every box begins at a random point, each box its own. The clock (15 a second, the same for all), the 66 ms and the 3 ms crossfade do not change.
- Away from the silence: only where the sound is less than 40 dB under its loudest moment and goes on for a while. The whole piece fits before the end of the sound;
  a sound shorter than the piece begins at its start, as without it.
- The random numbers are not the ones of Auto move, so its paths do not change.

## Reading without aliasing (guide §6, SYNC row 42; 2027-01-02, branch `clean-reading`)

- `CleanReader.h` of the guide, as it is. On its own, 16 boxes at +36 st took 28 % of a core (1 % before). The owner chose to go on with copies of each sound:
  `dsp/HalfSpeedCopies.h`, half the speed, a quarter..., made on the loader thread, so that the cost stops growing one octave up. To be proposed for the guide.
- One core of a 2.3 GHz Xeon, 16 boxes at the top, sound and device at 48 kHz: 8 % at +12 st, 9 % at +24 and +36 (17 to 21 % with both at 96 kHz). In their first
  places, Pitch Range +/-12: 1 to 4 %.
- The price: the sounds take up to twice the memory, and about 4 ms more to load for each second of sound (some 7 s for one of 30 minutes). With no memory for the copies the
  sound is loaded without them, and sounds the same.
- From one copy to the next, a third of a semitone with both (14 % there). Under 18 kHz what comes out is the same as without copies to within 62 dB.
- What was made before sounds a little different when the pitch goes up: to be said in the notes of the Release.

## Detune per box (owner, 2027-01-02, branch `box-detune`)

- As Lauki, SHELL and Clinamen (guide §6): up to ±100 cents, 0 at first, after the grid, `detune` in the session in semitones and only when there is any. In Loop another one at every
  start and every pass, at once. What was made before sounds the same. Not in the host's list, as Mute and the place of the boxes.
- **Stutter: it wanders slowly** (owner, after a proposal with a recording that compared it with another detune at each of the 15 restarts a second). Slower than Clinamen's
  (a target every 0.3 to 1.2 s, 0.15 s to get there): 0.5 to 2 s and 0.4 s, which is what the owner heard and chose.
- It is drawn also with the detune at 0, so that moving the slider is heard at once, not at the next pass.
- **Copy all**: a box has now something else to copy, so the right-button drag with Shift is as in the guide (§3): the sound and the detune. Without Shift, as before. From a box with no
  sound it is always "copy all", and leaves the other one without sound (before, it did nothing).

## Notes for the guide (brought to ixi-juce-guide, branch `field-whole-window`)

- `templates/ci/build.yml` lags the guide's own text: `actions/checkout@v4`, `upload-artifact@v4`,
  `download-artifact@v4` (the guide says v6 / v7) and the GUI tests without openbox / `scripts/run-gui-tests.sh`.
  This repo uses SpinDrum's workflow, which has both.
- JUCE 9 on Linux needs `libxi-dev` (`X11/extensions/XInput2.h`); the guide's list of packages for a fresh session
  should include it (the CI list already does).
- ProjectorRays: see "Reading the original" above.
