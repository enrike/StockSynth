# StockSynth (2004, Macromedia Director) — analysis of the original

Source: `stock6.dir`, Macromedia Director 8.5 movie, "StockSynth. version public beta 0.9 —
www.ixi-software.net". The movie keeps the **Lingo source with the author's comments** in its script members;
it was read with a small RIFX chunk reader written for this analysis (cast members, script text, text members,
bitmaps, score and sound headers). ProjectorRays was not used. The original file is **not** in this repository.

References such as **`blobScript.playme`** mean *script `blobScript`, handler `playme`*. `MOVIE` is the movie
script (`moviScript`, cast member 1). Script names are the cast member names (cast `Internal`).

Movie facts: stage **800 × 600 px**, tempo **15 fps** (every `exitFrame` handler, including the one that
computes the sound, runs at this rate). Casts: `Internal` (scripts, UI bitmaps, fields) and `sounds` (the sample
library: `music_box`, 44.1 kHz 16-bit mono, 9.7 s; the movie also lists `sample 0`, a recording whose sound data
is not in the file). The movie holds one saved snapshot ("set 1", §3.5). The menu offers `.stk` files: a StockSynth
session is the whole movie saved again.

---

## 1. The idea

A field (the stage) with **16 boxes**, each one holding a sound, and **one "microphone"**: a cross with a
circle around it. A box **sounds only while it is inside the microphone's circle**, louder the nearer it is to
the centre. You play by moving the microphone over the boxes (carrying it with the mouse, or letting it wander by
itself) and by moving the boxes around. As in the other ixi apps of the time, **height → pitch** and
**left–right → pan**. Three global **synthesis modes** change how a box plays its sound: retriggered at the frame
rate (a stutter), looped with a gap, or looped seamlessly.

Help text, verbatim (field `shorcutRef`):

> SPACE BAR to switch StockSynth on and off · CNTR + H - Quick help & Shortcut Reference · CNTR + N - New File ·
> CNTR + O - Open File · CNTR + I - Import Sound File · CNTR + S - Save File · CNTR + D - Save File As ·
> General - Arrow Up - Increase general Volume · Arrow Down - Decrease general Volume · "F" Enable / disable the
> Info field. · "P" to toggle panning. · "M" to toggle microtones. · "X" to toggle pitch. · "S" to sample from the
> sound in/mic/etc.. . If Overwrite is selected the selected sound in sound palette will be overwritten, if not it
> will create a new sound on the menu. · 1, 2, 3 keys change the synthesis mode. · Selection - Click and drag to
> make selections. SHIFT + click and drag to add new selection to the previous one. Control + A to select all
> (Apple + A on Mac). · Box - Right Click to mute it. Click + drag to move. · enjoy! · Notice : Please note that
> using the menus (save, save as, open, new ...) will stop the sound. If you are in the middle of a performance you
> may want to use the shortcuts provided instead.

---

## 2. Objects in the 2D space

Two kinds of object: **boxes** (16, fixed) and **the microphone** (one). There are no connections or
collisions; the only relation is the distance from each box to the microphone. Other things on the stage only
serve them: the microphone's circle, the rubber-band selection box and the info tooltip.

### 2.1 Box — properties (`blobScript`)

| Property | Meaning | Values | Source |
|---|---|---|---|
| `loc` | position (centre) on the stage | px, clamped to the stage on mouse-up | `MOVIE.checkOffStage` |
| `mysound` | sample it plays (name of a `sounds` member) | sample name; at start the first sound (`music_box`) | `blobScript.beginSprite`, `updateYrSound` |
| `myvolume` | volume, from the distance to the microphone | see §3.3; can exceed 255 | `blobScript.exitFrame` |
| `myrate` | pitch (Director `rateShift`) from the height | see §3.3 | `MOVIE.dopitch` |
| `myPan` | pan from the horizontal position | −100…100 | `MOVIE.dopan` |
| `mychan` | the Director sound channel the box holds while it sounds | 0 (none), 1–8 | `blobScript.playme` |
| `mypausedFlag` | muted ("pause", right click) | 0/1 | `blobScript.rightmousedown` |
| `blend` | opacity: the volume clamped to 17…100 % | 17 (silent) … 100 | `blobScript.doMyBlend` |
| `bgcolor` | tint from a colour table by height while sounding; white when silent | see §2.2 | `MOVIE.doColor` |
| `forecolor` | selection mark (red) | toggled | `blobScript.doselection` |

There is **no per-box speed, region, volume or shape**: a box is a sound at a place. The volume is not a property
you set; it comes from the microphone.

**The 16 boxes always exist** (sprites 10–25). There is no create or delete: the score places them in a 4 × 4 grid
at x = 235, 345, 455, 565 and y = 137, 247, 357, 467. A box you do not want is simply left (or dragged) far from the
microphone; the saved snapshot even has two boxes parked outside the stage (x ≈ −390).

### 2.2 Box — look (reference only)

- Bitmap `blob`: a **16 × 16 px square**, 1 px border `#666666`, white inside. Drawn with Copy ink: the white
  takes the sprite's `bgcolor`, so a sounding box is filled with **the colour of its height** (`MOVIE.doColor`
  reads pixel (0, y) of the bitmap `colorTable`, 1 × 480 px: a pastel hue ramp from pink-magenta at the top through
  orange, yellow-green, green, cyan, blue to violet at y = 480; below 480 the read fails and the colour is kept).
  Pastel values around `(225, 156, 156)`–`(156, 225, 156)`–`(156, 156, 225)`.
- Opacity = volume clamped to 17…100 %: boxes out of the circle are faint (17 %), boxes inside are practically
  opaque (the volume inside the circle is > 100 with the defaults).
- Silent boxes go back to white (`bgcolor` white) and 17 % opacity.
- Muted: 17 % opacity and silent.
- Selected: the sprite's forecolor turns red (index 6), i.e. the border is tinted red. The clicked box goes on top.
- Hover: a text tooltip at +15, −32 px from the box: `Sound: <name> / Tone: <rate> / Vol: <volume>` (values from
  the last frame; key **F** switches the tooltip off) (`blobScript.doInfoField`).
- Cursor: open hand over a box, closed hand while dragging.

### 2.3 The microphone (`crossScript`, `gotheframe`, `MOVIE.drawCircle`)

- Bitmap `mic`: a 15 × 15 px **crosshair** (four 4 px arms and a centre dot, black), always on top. Starts at the
  centre of the stage (400, 300).
- Around it a **circle of radius `gRange`** (default 128 px), 1 px line in the microphone's colour at 30 % blend,
  drawn into a stage-sized bitmap that follows the microphone.
- The microphone and its circle are black on light backgrounds and light grey `(200,200,200)` when the
  background is dark (R+G+B < 300) (`backgColor.updateBoxesColor`).
- **Carrying it** (`gotheframe.mouseDown`): a click on the microphone picks it up: the cross is hidden, the mouse
  pointer becomes the cross and the circle follows the mouse every frame; the boxes now listen to **the mouse
  position**. The next click on empty stage puts it down there. (Clicks on boxes are taken by the boxes, so you
  can select and drag boxes while carrying it.)
- **Auto move** (button `autoMove`, `crossScript.mUpdate`): the microphone wanders by itself along random Bézier
  curves inside the stage (Director's library behaviour "Random Movement and Rotation", rotation disabled):
  **100 px/s**, "loopiness" 10, a new random destination at the end of each curve. While it moves it cannot be
  picked up. The boxes follow the moving microphone, so the field plays by itself.

### 2.4 Automatic behaviour

Nothing moves by itself except the microphone in Auto move. Every frame (15 fps), while the synth is **on**,
each box measures its distance to the microphone (or to the mouse while carrying it) and plays or stops
(§3.1). The whole synth starts **off**: Space (or the On/Off button) switches it on.

### 2.5 What the user does (mouse)

| Action | Result | Source |
|---|---|---|
| Click on empty stage | clear the selection (unless Shift); put the microphone down there if it was being carried; start a **rubber-band box** | `gotheframe.mouseDown`, `selectionScrpt` |
| Drag the box, release | select the boxes it touches; with Shift, add them | `selectionScrpt.checkIntersect` |
| Click a box | select only it (Shift: add it); it goes on top | `blobScript.mouseDown` |
| Drag a box | move it; with several selected, the group moves with it (offsets kept); volume and pan follow every frame | `blobScript.prepareDrag`, `exitFrame` |
| Release a box | clamp it to the stage, **restart its sound** (new pitch) | `blobScript.mouseUp` |
| Right click a box | mute / unmute ("pause") | `blobScript.rightmousedown` |
| Click the microphone | pick it up (it follows the mouse); next click on empty stage puts it down | `gotheframe.mouseDown`, `exitframe` |
| Hover a box | info tooltip | `blobScript.mouseEnter` |

### 2.6 What the user does (keyboard)

Mac key codes in the original; the meaning is what matters (`MOVIE.keyDown`, menu `fileMenu`).

| Key | Action |
|---|---|
| Space | synth on / off (off stops every sound) |
| 1 / 2 / 3 | synthesis mode 0 / 1 / 2 (§3.2) |
| ← → ↑ ↓ (with selection) | move the selected boxes 1 px (Shift: 5 px); in mode 2 they restart (new pitch) |
| ↑ / ↓ (no selection) | master volume ±1 (0–255) |
| Cmd/Ctrl + A | select all |
| P / M / X | toggle panning / microtones / pitch (global) |
| F | info tooltip on / off |
| S | start / stop sampling |
| D | delete the current sound (does nothing, §6) |
| Ctrl + N / O / I / S / D / Q | menu: new, open, import sound, save, save as, quit; G / B / T show the General / Object / Settings palettes; H help |

### 2.7 Palette controls (behaviour only; the GUI is not ported)

- **General palette**: On/Off (`stateSwitch`); **Pitch range** two-handle slider (`sliderBarPitch`,
  `handlerScr`, `sliderBack`; double click resets to −100…100; the bar can be dragged as a whole; clicking the
  track moves the nearer handle); **Volume** slider (`volume`: master 0–255, default 200); **Range** slider
  (`rangeScript`: the circle radius, 60–254 px, default 128; redraws the circle); check boxes **Pitch**, **Pan**,
  **Microtones**, **Auto move**; the three **mode** buttons (`synthmode`, the current one in red); **Help**;
  **background colour**: a colour table and a grey slider (`colorpicker`, `backgColor`, `greyScaleScript`).
- **Object palette**: **sound menu** (`pullDown` → `soundMenuScr`): picking a sound makes it the current one and
  gives it to the selected boxes; the name field (`dispMenu`) is editable: a click lets you rename the current
  sound (≤ 11 characters); **Import** (WAV/AIFF, `MOVIE.importSoundFile`; names cut to 10 characters); **Delete**
  (`deleteSoundBut`); **Sample** (`recButton`) + **Overwrite** check box.
- **Settings palette**: the snapshot list ("sets", §3.5): menu, Save, Load, Delete, Overwrite.

---

## 3. Sound process

### 3.1 When a box sounds

Every frame (15 fps), for each box (`blobScript.exitFrame`), if the synth is on:

```
d      = distance(box, microphone)            (or box ↔ mouse while carrying the microphone)
volume = (masterVolume − d) × masterVolume / range
if d ≥ range:  stop the box's sound, free its channel, white + faint        (resetSounds)
else:          playme                                                       (below)
```

`playme` (unless muted):

```
if the box holds no channel: take a free one of the 8 Director channels (MOVIE.findSoundChan);
                             none free → the box stays silent this frame
tint = colour of its height; opacity = clamp(volume, 17, 100)
rate = dopitch(y); pan = dopan(x)
mode 0: sound(ch).play(member, rateShift = rate)            every frame → restarts the sample 15 times a second
mode 1: if the channel is idle: play(member, rate)          plays the whole sample, restarts on the next frame
mode 2: only when it just took the channel: play(member, rate)   the member loops (member.loop = 1)
sound(ch).pan = pan; sound(ch).volume = volume              every frame, in every mode
```

- **One sound per box**: a box holds at most one channel; with 16 boxes and 8 channels, at most 8 boxes sound
  (the first ones to ask, in sprite order).
- Volume and pan follow the position **every frame** (steps at 15 fps). The pitch is taken when the sound
  (re)starts: every frame in mode 0, on every pass of the sample in mode 1, **only once in mode 2** (a box dragged
  in mode 2 keeps its pitch until it is released or moved with the arrows, which restart it).
- Leaving the circle stops the sound at once (hard cut); entering starts it from the beginning.
- **Synth off** (Space) stops every channel and freezes the boxes (faint).
- **Mute** stops the box's channel and keeps it silent; unmute restarts it.
- Changing the mode switches the loop flag of every sound and restarts every box (`MOVIE.changeMode`).

### 3.2 The three synthesis modes (`gSynthMode`, keys 1, 2, 3; default 2)

| Mode | Key | Original comment | What it sounds like |
|---|---|---|---|
| 0 | 1 | "trigger all the time" | the first ~66 ms of the sample repeated 15 times a second: a buzzing, granular stutter whose pitch follows the box while it moves |
| 1 | 2 | "manually looped (gap)" | the whole sample, then a gap of up to one frame (≤ 66 ms), again; the pitch is renewed on each pass |
| 2 | 3 | "looped" | Director's seamless loop of the whole sample; pitch fixed while it loops |

### 3.3 Parameters and formulas

Stage height `H` = 600, width `W` = 800, `y` from the top.

- **Distance**: Euclidean, in px (`MOVIE.howNear`).
- **Volume** (`blobScript.exitFrame`): `volume = (master − d) × master / range`. With the defaults (master 200,
  range 128): **312 at the centre**, 200 at d = 72, **114 at the edge**, then **0 outside** (a jump). Director's
  channel volume is 0–255, so the inner part is clipped. With master < range the volume reaches 0 (negative)
  before the edge. See §6.1.
- **Pitch** (`MOVIE.dopitch`): `rate = scope / H × (H − y) + low`: linear from `low` at the bottom to
  `low + scope` at the top. Default `low = −100, scope = 200` (−100…+100). With **Microtones** off the value is
  rounded to an integer. With **Pitch** off (X) the value is constant `1`. The range slider gives `low` and
  `high` = 2 × the handles' offsets from the bar's centre, so −100…+100 at most, at least 24 apart. Saved set
  example: −44…+42. Unit: Director's `rateShift`, in **semitones** (pitch and speed together, like a tape).
- **Pan** (`MOVIE.dopan`): `pan = 200 / W × x − 100` → −100 (left) … +100 (right). Panning off (P): 0.
- **Master volume**: 0–255, default 200 (slider, or ↑/↓ with no selection). It enters the volume formula twice.
- **Range**: circle radius 60–254 px, default 128.
- **Colour**: `colorTable` pixel at the box's y (§2.2).

### 3.4 Sampling

`S` / Sample button (`recButton`, `MOVIE.recSound`, `MOVIE.stopRec`): records the sound input with RecSndXtra at
44.1 kHz / 16 bit / stereo (`StartRecording(20000)`, presumably a 20 s buffer), until the button is pressed again
(the button blinks red). The recording becomes a new sound `sample N` (N = 0, 1…) at the end of the `sounds` cast;
with **Overwrite** on it replaces the current sound instead, so every box that uses it plays the new recording.
The recording is **not** made the current sound and not given to any box (§6). An 11 s timer script (`recTimer`)
exists but is never started.

### 3.5 Snapshots ("sets", Settings palette) and files

- **Sets** (`saveDisplayScr`, `loadDisplay`, `deleteDisplay`, `displaySet`, `dispMenu`): named snapshots, kept as
  a Lingo list in the text field `displaysDataBase` inside the movie. Each holds: name (`set N`; with Overwrite
  on it replaces the set shown), Panning and Microtones flags, pitch range (+ slider handles), range, master
  volume, synthesis mode, and per box: position, sound, volume, channel, pan, rate, mute, z-order. Not stored: the
  microphone position, the Pitch on/off flag, Auto move, the background colour. Loading moves the boxes and
  restarts the ones that were sounding. The movie ships with one set:
  `set 1` (pan on, microtones on, pitch −44…42, range 191, master 255, mode 2; 14 boxes around the left half,
  two parked off-stage with a sound `pipe` that is no longer in the movie).
- **Sessions** (`MOVIE.saveFile`, `saveFileAs`, `openFile`, `doNewFile`): the whole movie is saved as `*.stk`
  (`saveMovie`), sounds, boxes and sets included; "New" reopens the original movie. The menus stop the sound.
- **Background colour**: stage colour from the colour table / grey slider; it also chooses the microphone colour.

---

## 4. Handler index

| Topic | Handlers |
|---|---|
| Globals, defaults | `MOVIE.preparemovie` |
| Box sound | `blobScript.exitFrame`, `blobScript.playme`, `blobScript.resetSounds`, `blobScript.updatesound`, `blobScript.stopMe`, `MOVIE.findSoundChan`, `MOVIE.howNear` |
| Modes | `MOVIE.changeMode`, `MOVIE.toggleLoop`, `synthmode`, `MOVIE.keyDown` (1/2/3) |
| Position → sound | `MOVIE.dopitch`, `MOVIE.dopan`, `MOVIE.doColor`, `sliderBarPitch.setValueRange`, `handlerScr`, `sliderBack` |
| Volume / range | `volume` (master), `rangeScript` (radius), `blobScript.doMyBlend`, `MOVIE.drawCircle` |
| Microphone | `gotheframe.mouseDown`, `gotheframe.exitframe`, `crossScript` (`mUpdate`, `mMove`, `mNewPath`, `toogleAuto`), `autoMove`, `micPass` |
| Boxes (mouse) | `blobScript.mouseDown`, `prepareDrag`, `mouseUp`, `rightmousedown`, `zOrder`, `MOVIE.checkOffStage` |
| Selection | `selectionScrpt`, `gotheframe.deselectAll`, `blobScript.doselection`, `MOVIE.keyDown` (Cmd+A) |
| Keys | `MOVIE.keyDown` |
| On / off, flags | `stateSwitch`, `pitchScript`, `panScript`, `microtonesScript` |
| Sound library | `pullDown`, `soundMenuScr`, `dispMenu` (rename), `import`, `MOVIE.importSoundFile`, `deleteSoundBut`, `pulldownField` (not attached to any sprite) |
| Sampling | `recButton`, `MOVIE.recSound`, `MOVIE.stopRec`, `overWrite2Scr`, `recTimer` (unused) |
| Sets | `saveDisplayScr`, `loadDisplay`, `deleteDisplay`, `displaySet`, `OverwriteDisplay`, `pulldown2` |
| Files | `MOVIE.saveFile`, `saveFileAs`, `openFile`, `doNewFile`, `MOVIE.importSoundFile` |
| Tooltip | `blobScript.doInfoField`, `mouseEnter`, `mouseleave` |
| GUI only (not ported) | `windowHandler`, `minimiseScr`, `closewinScr`, `pullBarSc`, `helpScr`, `helpCloseScript`, `colorpicker`, `backgColor`, `greyScaleScript`, `nothing`, `sliderBarLoop` (unused copy) |

---

## 5. Director limitations and a modern equivalent

| In 2004 | Why | Proposal |
|---|---|---|
| Sound computed in `exitFrame` at 15 fps: volume and pan in 66 ms steps, hard start / stop at the circle's edge | no audio-rate control in Lingo | everything on the **audio thread** (guide §6): distance → gain smoothed per sample, short fades in / out at the edge, so it works with the editor closed and offline |
| 8 sound channels, one per box, first come first served | Director's mixer | one voice per box (16, or more if boxes can be added): every box in the circle sounds |
| Mode 0 retriggers at the frame rate (15 Hz) | the frame was the only clock | a retrigger rate in Hz (default 15, so it sounds like the original), with a short crossfade between grains |
| Mode 1 gap = up to one frame | same | a gap in ms (default ~33 ms, the average of the original), or no gap with the pitch renewed on each pass |
| Mode 2 pitch fixed while it loops | `rateShift` is set only at `play()` | pitch follows the box while it moves (glide), with an option to keep the original behaviour |
| `rateShift` (semitones, tape style) | Director sound | resampling with cubic Hermite interpolation (as Lauki), same semitone meaning |
| volume 0–255 with clipping, pan −100…100 | Director channel | gain curve 0…1 (or dB) from the distance, equal-power pan (as Lauki) |
| Pixels of an 800 × 600 stage, radius in px | fixed stage | normalised coordinates (0–1) so the field can resize; radius as a fraction of the field |
| 16 fixed sprites (10–25), parked off-stage when not wanted | fixed score channels | boxes created and deleted by the user (with a limit), or keep 16 |
| Random Bézier motion behaviour from Director's library | library behaviour | the same idea in code (random cubic Bézier paths, speed in px/s), on the audio thread or the model timer |
| Sets in a text field inside the movie; sessions = the whole movie saved (`.stk`) with the sounds inside | Director | JSON session of the guide (samples by path); sets either dropped or kept inside the session |
| RecSndXtra, Overwrite option | Xtra | SAMPLING card of the guide (R, 1 min, files in ~/Music/StockSynth/recordings) |
| FileXtra4 dialogs, Director menus that stop the sound | Xtra / Director | `juce::FileChooser`; nothing stops the sound (guide §5) |
| Sample names ≤ 10 characters, renamed in a field | field size | no limit; the name is the file name |
| Mac key codes | Lingo | `KeyPress` |

---

## 6. Bugs or oddities in the original (to decide: copy or fix)

1. **Volume formula**: `(master − d) × master / range` instead of `(range − d) × master / range`: the volume does
   not reach 0 at the circle's edge (114 with the defaults) and then drops to 0 at once; inside it goes above 255
   (clipped); with master < range it reaches 0 before the edge; the master volume acts twice (squared).
2. **Pitch off gives rateShift 1**, not 0 (same as SpinDrum): with pitch off every box plays a semitone up.
3. **Colour table is 480 px high** but the stage is 600: boxes below y = 480 keep the last colour they had.
4. **Delete sound does nothing**: `deleteSoundBut` (and key D) sends `#deletesound` to sprite 53, which is empty;
   the handler lives in `pulldownField`, a script that is not on any sprite.
5. **Renaming a sound breaks the boxes that use it**: they keep the old name and no longer find the member.
6. **A recording is not made the current sound** (only its name is shown in the menu), and its loop flag is not
   set for mode 2, so in mode 2 a recorded sample plays once instead of looping. `stopRec` also sends `#playme` to
   sprites 11–18 (left over from another app).
7. **Select all (Cmd+A) toggles** the red mark instead of setting it: boxes already selected lose their mark while
   still in the selection. The same toggle can desynchronise the mark and the selection list elsewhere.
8. **Loading a set** does not apply the synthesis mode (the loop flags stay as they were), does not update the
   check boxes, and restores each box's **saved channel number**, so it may stop a channel now used by another box.
9. **Only the dragged box is clamped to the stage**; the other boxes of a dragged group can end outside.
10. **Releasing a box plays it even outside the circle** (`mouseUp` → `playme`) until the next frame stops it.
11. **The 16 boxes compete for 8 channels**: boxes after the 8th in the circle stay silent, whatever their volume.
12. Panning toggled (P) sends `#updatepan`, which boxes do not have (harmless: pan is set every frame anyway).
13. The arrows with no selection change the master volume but the Volume slider does not follow.
14. Auto move toggled while the microphone is being carried: the hidden microphone keeps moving and fights the
    mouse for the circle.

---

## 7. Questions for the owner

1. **Material**: I have `stock6.dir` only (the "6" suggests earlier versions). Anything else: screenshots of the
   2004 app, the ReadMe the help mentions, a web version, an `.stk` session with more sounds?
2. **Boxes**: keep **16 fixed boxes** in a 4 × 4 grid as the original (no create / delete; parking a box far away
   silences it), or let the user **create and delete** boxes (e.g. click with a key held, Delete key) with a limit
   (16? 32?)?
3. **Microphone**: keep the original handling: **click to pick it up, it follows the mouse until the next click
   on empty space**, plus **Auto move**? Or simply drag it? Only one microphone (original), or allow several?
4. **Distance → volume**: fix the formula (§6.1) so the volume fades from full at the centre to 0 at the edge.
   Linear in amplitude, or a softer curve (e.g. equal-power / in dB)? Master volume in dB (−60…+6, as the other
   apps) applied once, at the master.
5. **Synthesis modes**: keep the three (Retrigger / Loop with gap / Loop). Proposal: names "Stutter", "Gap loop",
   "Loop"; **global** as the original (or per box?). Stutter rate fixed at 15 Hz (the original) or adjustable
   (e.g. 2–60 Hz)? Gap fixed (~33 ms) or adjustable?
6. **Pitch while moving**: in mode 2 the original keeps the pitch of a dragged box until it is released. Glide the
   pitch while the box moves (proposal), or keep the original? (Moving the microphone never changes the pitch.)
7. **Pitch unit and range**: semitones; the default −100…+100 is far too wide. Proposal, as SpinDrum: default
   −24…+24, adjustable range (`pitchMin` / `pitchMax`), and the common pitch **Grid** (Off / Cents / Scale /
   Harmonic + Scale menu) replacing "Microtones". OK?
8. **Per-box settings**: the original box has only a sound. Add a per-box **volume** (trim) and a **region**
   (start–end of the sample), as the other apps, or keep it minimal?
9. **Look**: 16 px squares filled with the colour of their height (the pastel hue ramp, all the way down the
   field) while they sound, faint when silent, red border when selected; the microphone as a cross with its circle.
   Keep the hue-by-height colours, or the guide's palette? Background colour as a setting (as SpinDrum)?
10. **Snapshots ("sets")**: drop them and use the guide's sessions (as SpinDrum), or keep a list of sets inside the
    session to recall live (box positions, microphone, mode…)?
11. **On / off**: the original starts **off** and Space switches the synth on. Keep Space = on / off (it matches
    the guide's "Space = play/stop")? Start on or off when the app opens?
12. **Keys** (clashes with the guide): R = Sampling (the original used S); 1 / 2 / 3 = modes (keep); D (delete
    sound) → the guide's Del deletes the selection (boxes, if they can be deleted); M (microtones) goes away with
    the Grid; F (tooltip), P (pan), X (pitch), arrows (move, Shift ×5), Cmd/Ctrl+A, right click = mute (guide
    convention, same as the original). Free: S, and a key for Auto move (e.g. A)? OK?
13. **Bugs in §6**: fix all of them (my proposal), or keep any on purpose (e.g. the hard cut at the edge, or the
    8-channel limit)?
14. **MIDI**: none (as SpinDrum for now), or e.g. MIDI notes to switch boxes / move the microphone? Instrument
    plugin (makes sound by itself, optional input only for sampling), as SpinDrum?
15. **Demo sample**: `music_box` (9.7 s, mono) is in the movie. Extract it as a demo / test sound for the repo?
    (Only with your OK.)
16. **Repository**: `enrike/StockSynth` is empty, so there is no `main` yet. Should I push an initial `main`
    (README + LICENSE only) when you say "sube", or do you prefer to create it on GitHub?
