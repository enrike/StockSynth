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
  whole field) while they sound, faint when silent, red border when selected; the microphone as a cross with its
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
