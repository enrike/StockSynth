# Status (handoff between Claude sessions)

Guide: 0d4a90c (ixi-juce-guide `main`).

Updated at the end of each session. Read it after CLAUDE.md, docs/DECISIONS.md and docs/ORIGINAL.md.

## Now (2027-01-02)

- v0.3.0 released (tag on `main`, cc160f7, [pull request 9](https://github.com/enrike/StockSynth/pull/9)): the three packages and the notes, with the warning about the
  automation of `Scale`, are in the Release.
- `next-version-8` merged into `main` (2 Jan, [pull request 10](https://github.com/enrike/StockSynth/pull/10)): part A of StockSynth's turn (the guide session's list, confirmed by the owner, 2 Jan 2027): SYNC rows 36 to 41, 46 and 47
  (cards that move and fold, `save with sounds`, names with a dot and full disks, the limiter, `enableMenu`, `CLAUDE.md`). All the tests pass here; Linux build to try: run 53277254351
  (passed). ASan + UBSan and TSan: clean (8fa1ce7, 2 Jan). The guide session knows that it
  is pushed; and merged. The owner tried the Linux build: all right (2 Jan).
  To check by the owner: the cards (drag, fold, Esc, order kept after closing the app), `save with sounds` and opening the file, the keys after choosing Source in its menu and `R`.
- Then part B, the sound engine, with the session's effort on high (the owner changes it), and not before they say so: row 42, `CleanReader.h` (measure the CPU with every box at its
  highest pitch, and tell the owner before going on if it is a lot); and a Detune per box, which the owner has not decided: bring a proposal, above all for Stutter.

- **`Random start`** (DECISIONS.md): branch `stutter-random-start`, tried by the owner (2 Jan 2027: all right) and merged into `main`. Tests, ASan + UBSan and TSan clean.
- **Part B started**: branch `clean-reading` (local, from `main`): `CleanReader.h` in `StockEngine::readHead`. Engine tests pass at the three rates; the plugin tests are not run
  yet, and a test of the aliasing is missing. What does not fit goes from 0 dB to -70 dB or less (a 15 kHz tone at +12, 8 kHz at +24, 5 kHz at +36).
  CPU, one core of a 2.3 GHz Xeon, 16 boxes sounding at the top, sound and device at 48 kHz: 1 % before; now 8 % at +12 st, 15 % at +24, 28 % at +36 (55 % with both at 96 kHz).
  Boxes in their first places with Pitch Range +/-12: 1 % (Range 128) and 4 % (Range 254).
  Tried apart, not in the repo: copies of each sound at half, a quarter... of the speed, made when it is loaded, and `CleanReader` only from 1 to 2 times: never over 9 % (17 % at 96 kHz),
  as clean; the sounds take twice the memory. **The owner has to choose** before going on. If it is the copies, the code belongs in the guide: propose it to its session.
- Then: the proposal of a Detune per box.

## Where things are (2026-12-14)

- Port of StockSynth (ixi software, Macromedia Director 8.5, 2004) to JUCE following
  https://github.com/enrike/ixi-juce-guide, organised as SpinDrum (enrike/SpinDrum).
- `main`: initial commit with a short README (decision 16).
- Branch `original-analysis` (local, on `main`): `docs/ORIGINAL.md` (analysis of `stock6.dir`, read with a small RIFX
  reader: Lingo source, score, bitmaps, texts, sound headers), working rules (`CLAUDE.md`).
- The original file (`stock6.dir`) is not in the repo.
- The owner answered the questions (`docs/DECISIONS.md`) and approved `docs/DESIGN.md`.
- Branch `first-version` (local, on `original-analysis`): v0.1.0, the whole app as DESIGN.md says:
  engine (`dsp/StockEngine`), model, field, panel cards, top bar with Play / Stop, sessions, sampling, Rec WAV,
  help, plugin state, README, `docs/screenshot.png`. Merged into `main` (the owner asked for merge and release
  v0.1.0; the owner creates the `v0.1.0` tag on `main`, which builds the three platforms and makes the Release).
- Tests pass here: engine at 44.1 / 48 / 96 kHz, plugin tests (processor + model + editor, snapshots), host test
  (the built VST3 and LV2 loaded like a DAW): `scripts/run-gui-tests.sh ctest --test-dir build`. Also built and run
  with AddressSanitizer + UBSan (`build-asan`, Debug): all pass; UBSan's only reports are in JUCE's LV2 *host*
  (`juce_LV2PluginFormat.cpp:549`, an uninitialised `bool` while the test host builds the LV2 editor), not in
  StockSynth.

- v0.1.0 released (tag on `main`, Release with the three packages).
- `next-version` merged into `main` (PR #2). Branch `next-version-2`: version 0.2.0 in CMakeLists.txt for the
  v0.2.0 release (owner's request); the owner tags `v0.2.0` on `main` after the merge.
- Merged (PR #4): : the release job appends the unsigned-macOS notes to every Release (owner's request;
  also in the guide's template, branch `release-macos-notes`).
- v0.2.0 released. Merged (PR #5), released as v0.2.1 (branch `next-version-5`: version 0.2.1): numbered pitch references always in view (SpinDrum session, shared
  rule, ixi guide §3, owner's OK): at least 3 labels in any Pitch Range (`pitchLabelStepCents` in
  `dsp/PitchGrid.h`: 12, 6, 3, 1, 0.5 or 0.1 st), a full line with Grid Off / Cents, a short tick at the left with
  Scale / Harmonic; the harmonics' names moved to the right. To compare with the guide's `templates/snippets/PitchGrid.h`
  once it is on GitHub.
- Branch `next-version` (local, on `main`): the selection mark of the ixi guide (§3, branch `selection-mark` there,
  from the Circles session, owner asked for it): selected boxes keep their grey border and get a separate frame
  (blue `#2563eb` 1 px, 3 px outside, white 1 px line inside), drawn and hit on top of the rest.

- Also on `next-version`: the shared look decided by the owner (GrainBox session, guide branch `look-decisions`,
  merged into the guide's main): SETTINGS & SESSIONS in the guide's order (Session rows, Pitch Range + Grid moved from SOUND,
  Background | Guides, Info tooltip), Pitch Range default -12..+12 st, empty Sample menu "— Choose or import
  audio —", no hex label next to the Background swatch (hex in its tooltip). Top bar with the guide's new `IxiUiKit.h`
  (copied from ixi-juce-guide main): the ixi logo is the site link (`LogoLink`, the text link removed), Hide Panel
  with `panelIcon` + text (104 px), Play / Stop with the shared `playIcon` / `stopIcon`.

- Also on `next-version`: the fixes of Slicer's code review (Slicer v0.4.1, ixi guide §6), owner's OK: host bypass
  = silence (`processBlockBypassed`); output channels from the output bus (mono out + stereo in: the downmix on
  channel 0); Rec WAV counts its frames and deletes a file with none ("Nothing was recorded."); sample loading
  refuses files over 30 minutes (toast), catches `std::bad_alloc`, reads in 1M-frame chunks and stops when the
  processor goes away; `SampleRecorder::process` returns before `prepare()`; master gain smoothed only while it
  moves; `IxiUiKit.h` from the guide again (buttons repaint only on a real change). Tests: a Robustness part in
  `plugin_tests` (Rec WAV format and frames, 0 frames, bypass, mono out, a file over 30 min, recorder before
  prepare). `scripts/asan-build.sh` (guide template) added. ASan + UBSan (`scripts/asan-build.sh`) and TSan
  (`scripts/tsan-build.sh . build-tsan stocksynth_plugin_tests_artefacts/RelWithDebInfo/stocksynth_plugin_tests`):
  all tests pass, 0 reports.

- v0.2.1 released. Branch `next-version-6`: full screen (Circles session, shared rule, ixi guide §3, owner's OK):
  "Full Screen" button after Hide Panel (hidden when the bar has no room), V and F11; only the field; a toast on
  entering; "Exit Full Screen" at the top right while the pointer is within 60 px of the top; Esc first puts a
  carried microphone down, then leaves, never stops the sound there; not saved. Standalone:
  the guide's `templates/standalone/FullScreen.*` (from Slicer: _NET_WM_STATE_FULLSCREEN on Linux, then JUCE's kiosk
  mode; the window leaves full screen before it is closed), `MaximiseButton.h` and `StandaloneApp.cpp` updated; V held
  does not toggle again. `scripts/full-screen-check.sh` passes with openbox and KWin (fake panel hidden in full
  screen, sizes back, the saved position the normal one); not tried on macOS, Windows or several displays. Plugin: the
  field fills the editor. Tests in `plugin_tests`.

- Also on `next-version-6`: what the BOXES card acts on (Circles session, ixi guide §3, owner's OK): the selected
  boxes or every box (`ALL BOXES`, amber badge, the card stays white); mixed Mute; a sample with none selected goes to every box (the owner
  changed the old "boxes without a sample" rule).

- Also on `next-version-6`: cards that fold (Circles session, guide §3 / §5, owner's OK): SESSIONS and SETTINGS
  are two cards; SAMPLING, SESSIONS, SETTINGS fold (first time the first two closed), kept in the plugin state;
  `reset to default` is the last row of SETTINGS.

- Also on `next-version-6`: background image (guide §3, owner's OK): SETTINGS Image / Amount / Fit, dropped PNG /
  JPG, linked in the sessions like the samples (old sessions with a copy still open). Tests in `plugin_tests`.

- **Where it stands (26 Dec 2026):** `next-version-6` (not merged) is in line with guide 820db02 and pushed (eff6e42) for the owner to try: seven more
  scales; red errors; icon-only Panel / Full Screen; the wheel only scrolls; `BackImage.h`; `FoldHead`, mixed toggle and amber badge from
  `IxiUiKit.h`; the panel gives the keyboard to no menu; Esc never stops the sound; right button = the box's menu, double-click = mute;
  limiter at the output (row 30, StockSynth is the first: how it sounds is to be told to the guide session); plugin state from host threads
  (row 27); SAMPLING's start and `R` held (row 29); full build before the tag (row 31). Release tests, ASan + UBSan and TSan clean (eff6e42).
  `session-presets` (on top of it, local): the four presets, tests pass in the fast build. The owner listens before the merge.
  Next: the notes below, one by one with the owner. To agree with the owner: the sound inside the app (row 26: `music_box`? may it be
  distributed?), `reverse sound` in the menu (the engine does not play backwards).

## Owner's notes of 25 Dec 2026: done

Playhead, text under Mode, Lock, Select all / none and Gap loop, and copying a sound with a right-button drag: on branch `box-lock-playhead` (on `session-presets`), see DECISIONS.md. The
owner is trying it (the playhead: seen in Loop, it hardly moves in Stutter). The sound card (it opened the laptop's one, not the USB one):
the owner chose the USB one and it stays; the cause is fixed on `next-version-7` with the guide's `SystemSoundCard.h`.

## The owner tried part 1 (26 Dec 2026, told by the guide session)

- All right: presets, box menu, double-click, Esc, R, scales, icons. The limiter pumped a little: `Limiter.h` of guide ecd9ad7 (two speeds of recovery) is on
  `box-lock-playhead`, for the owner to listen to; if it still pumps, tell the guide session with which sounds and Vol.
- 27 Dec: `pan-from-mic` is on GitHub. The owner could not tell whether the limiter pumps: branch `limiter-reading` (on it, local) shows how much it turns down, with the guide's
  `Limiter.h` (b979edd), which also gives the volume back at once when it is switched off. On it too: Pitch Range moves whole by dragging between its thumbs (row 34).
  The owner listened to the limiter with the label: all right.
- The wheel over a slider was not tried: `plugin_tests` now turns it over the sliders of the panel, and it works with a real mouse.
- Sampling the output again and again comes back lower: the owner leaves it as it is (DECISIONS.md).

## Ideas of the owner

- An ambisonics mode, "or something like that" (26 Dec 2026). The field is already a listener (the microphone) with sounds around it. Today the pan is the
  box's place on the field, not its direction from the microphone. Steps talked about: the pan heard from the microphone, in stereo; then binaural for headphones;
  then a first-order output (AmbiX, 4 channels) for a DAW. The first one is done: "Pan from microphone" in SOUND, off at first, on branch
  `pan-from-mic` (on `box-lock-playhead`). The owner tried it and it stays (27 Dec 2026). The other two: nothing decided.

## How to build and test here

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DJUCE_DIR=/home/user/deps/JUCE
cmake --build build
scripts/run-gui-tests.sh ctest --test-dir build --output-on-failure
scripts/run-gui-tests.sh build/stocksynth_plugin_tests_artefacts/Release/stocksynth_plugin_tests <shots-dir>
```

A fresh session needs `apt install` of the JUCE Linux packages (README) plus `libxi-dev`, `openbox`, `xvfb`.

## Pending

- v0.1.0's Release notes are empty: the owner adds the macOS (unsigned) text of guide §8 on the web.
