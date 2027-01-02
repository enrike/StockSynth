// StockSynth — quick help. SPDX-License-Identifier: GPL-3.0-or-later
#include "HelpOverlay.h"

namespace stocksynth
{
using namespace juce;
using namespace ixi::ui;

const char* const HELP_TEXT = R"(THE IDEA
StockSynth is a field of 16 sound boxes and a microphone. Every box plays a sample; the microphone listens to the boxes inside its circle, louder the nearer they are to its centre, and does not hear the ones outside. Move the microphone, move the boxes, or let the microphone wander by itself (Auto move): the music is what the microphone hears. Where a box is sets how it sounds: bottom <-> top = pitch (from the minimum to the maximum of the Pitch Range, -12 to +12 semitones by default), left <-> right = stereo pan.

GET STARTED
- The first time, every box has the sound that comes with the app, music_box: press Play and it sounds. It is a sample like any other, and delete removes it for good.
- Load your own: Load Sample(s) in the BOXES card, or drop audio files on the window. With boxes selected, they take it; with none selected, every box takes it.
- Press Play (top bar, or Space). StockSynth starts stopped.
- Click the microphone (the cross) to pick it up: it follows the mouse and the boxes listen there. Click on empty space to put it down.

BOXES
- Click selects a box; Shift / Ctrl / Cmd + click adds or removes boxes; drag on empty space to box-select (with those keys it adds). Ctrl / Cmd + A selects all.
- Drag a box to move it (the selected boxes move together, and stop at the edges of the field). Arrow keys move the selection (Shift: faster). With a pitch Grid, a dragged box sticks to it.
- A box that enters the circle starts its sample from the beginning; one that leaves fades out. A sounding box is filled with the colour of its height; a silent one is white and faint. Selected boxes have a blue frame.
- The BOXES card acts on the selected boxes, or on every box when none is selected: its label says which (BOX 3, 3 BOXES, or ALL BOXES in amber).
- Sample (BOXES card): picking a sample gives it to those boxes. Under it: Load Sample(s); delete (click twice) removes the sample shown from the library and the boxes that play it go silent; delete all (click twice) empties the library. The files on disk are never touched.
- Right-click a box for its menu: mute, import sound, sound (the library), lock pan, lock pitch and stop / play. It acts on the selected boxes if that one is among them.
- Drag a box onto another with the right button to copy its sound there; onto a selected box, every selected one gets it. With Shift, copy all: its detune too. The label next to the pointer says which. From a box with no sound it is always copy all, and leaves the other one with no sound. Esc cancels.
- Detune (BOXES card; off at first, up to +/-100 cents, a semitone; double-click: off): moves the pitch of the box at random around its place. In Loop, another detune every time it starts and at every repetition (so each one lasts a little more or less); in Stutter it wanders slowly. Each box goes on its own, so several at the same height sound like a choir. It comes after the Grid, so the notes of a scale leave their place too. It does nothing with Pitch off. mixed: the boxes have different ones. Sessions keep it.
- Mute (or double-click a box): the box stays silent inside the circle; muted boxes show a diagonal.
- Lock: PAN keeps the box from moving sideways, PITCH from moving up and down, with the mouse or the arrow keys. A box with one of them shows the arrow it can still follow; with both, a padlock. A line under PAN or PITCH: it is on in only some of the boxes. Sessions keep it.
- The red line that crosses a sounding box is the playhead: where it is in its sample.
- Hover over a box to see its sound, pitch, detune, volume and pan (F switches this off).

MICROPHONE
- Range: the radius of the circle (60 to 254). In the centre a box plays at full volume; at the edge, at none.
- Auto move (A): the microphone wanders along random curves at a steady speed; it cannot be picked up while it moves. Turning it off leaves it where it is. Centre puts it back in the middle.

SOUND
- Mode, for every box (keys 1, 2): Stutter restarts the sample 15 times a second (a buzz of its first moments); Loop loops the whole sample without a gap. Sessions made with the old Gap loop (a short gap between loops) still sound the same: neither button is lit then.
- Random start, only in Stutter: each restart is at a random point of the sound, another one for each box, instead of always at its beginning. It keeps away from the silent parts.
- The pitch follows a box while you move it (Pitch Range and Grid are in SETTINGS). Pitch (X) off: every sample plays as it is.
- Sounds are clean however high they play (no false tones, or aliasing). For this each sound takes up to twice the memory, and high boxes use more of the processor than low ones.
- Pan (P) off: every box in the centre.
- Pan from microphone: off, the pan is the place of the box on the field (left to right). On, it is where the microphone hears it: a box on its right sounds on the right, and one straight above or below it, in the centre. The sounds turn around you as the microphone moves; with Auto move, by themselves.

SAMPLING
- Records a sound into the library. Source: Input 1, Input 2, Input 1+2 (stereo), StockSynth output (after the master Vol) or Input + StockSynth output. Inputs 1 and 2 make mono samples, the rest stereo.
- The inputs are the ones chosen in Options > Audio/MIDI Settings. In a plugin the host has to give StockSynth an audio input (not every host does it for an instrument); StockSynth output can always be recorded. The input is never heard through StockSynth.
- Gain (-24 to +24 dB, double-click: 0 dB) sets the level of what is recorded; each source keeps its own. The meter and Start at show the sound after it.
- Start at (off when all the way left) waits until the sound reaches that level (the amber mark on the meter).
- Sample (or R) starts, and again stops. Each recording is saved at once as Music/StockSynth/recordings/rec-001.wav, rec-002.wav... (32-bit float), added to the library and given to the selected boxes (or to every box when none is selected). Recordings stop by themselves after 1 minute, and, as Rec WAV, when the sample rate changes: what there was until then is saved.

SESSIONS, SETTINGS, TOP BAR
- The cards of the panel move: drag one by the small bar at its top (Esc lets it go). They all fold: click their title line, or double-click the bar. Closed, the line still says what matters: which boxes, the microphone, the Mode, the meter and the state, the session or the grid. They stay as you leave them (the first time SAMPLING and SESSIONS are closed); reset to default puts them back. R samples with SAMPLING closed too.
- Pitch Range sets the pitch at the bottom and top of the field (-36 to +36 st; double-click: +/-12). Drag between its two thumbs to move the whole range, with its width unchanged.
- Grid sets what a dragged box sticks to (pitch only): Off = free, Cents = the cent marks on the left, Scale = the notes of the chosen scale, Harmonic = the harmonic series of the lowest pitch of the range. With Scale and Harmonic every box also plays on the grid wherever it is (the scale's root is each sample's own pitch).
- Background changes the field colour (the microphone turns light grey on dark colours); Guides (G) shows or hides the pitch lines and the pan centre; Info tooltip (F).
- Limiter (on at first): when many boxes sound at once and the output goes over 0 dB, it turns the volume down for a moment instead of distorting. Under 0 dB the sound is the same. While it works, an amber label next to its name says how much it turns down (-9.8 dB); a lower Vol makes it go. The meters show what comes out after it, so with it on they never go over 0 dB. Everything comes out 3 ms late, with it on or off.
- Image puts a picture of yours behind the field: a score, a graphic score, a map or a photo to play over (PNG or JPG; you can also drop it on the window). It is only seen, it never changes the sound. Amount mixes it with the background colour (35 % at first, double-click to go back); Fit: Stretch keeps each box on the same point of the image when the window changes, Crop keeps its proportions. The x removes it. Sessions link it like the samples (its path; if it moved, it is looked for next to the session file); G hides the guides, not the image.
- Session: Save writes everything to a .json file (stocksynth-<sample>-<date>.json): the settings, the 16 boxes, the microphone and the list of samples. The audio itself is not copied: samples are found by their path or, if they moved, next to the .json file; missing ones are listed and link automatically once you load them.
- save with sounds writes everything in one file, <name>.ixisession: the session, its sounds and the background image, to keep it or take it to another computer. The sounds go as FLAC where nothing is lost, and the message says how big the file is. Import it, or drop it on the window; its sounds are written in Music/StockSynth/sessions.
- Saved and imported sessions go to the menu (kept when you close StockSynth). Pick one to load it; pick the current one again to go back to how it was saved. Switching sessions never starts or stops Play. Import accepts several files (also dropped on the window): the first one is loaded. Sessions of other apps are refused. The x removes the selected session from the menu (the file stays).
- The Session menu comes with four presets: 1 Calm, 2 Rhythm, 3 Melody and 4 Extreme. They have no sounds of their own: they use yours. Each box keeps the sound it has, one without any takes the current one; your background image stays too. With nothing loaded, load a sample to hear them.
- new session (click twice): the boxes back in their grid with no sample, the microphone in the centre, default settings; the samples and the menu are kept. reset to default (click twice): every setting back to default, and the cards of the panel to their places; boxes, samples and sessions are kept.
- The plugin state saved by your DAW includes the boxes, the microphone and the sample paths, which are reloaded automatically.
- Top bar: Play / Stop; boxes sounding; L/R meters in dBFS with peak values (red above 0 dB, click to reset); master Vol; Rec WAV records the master output (24-bit stereo) to Music/StockSynth until you press Stop Rec.
- The panel button (a frame with its right part apart) hides or shows the panel.
- The full screen button (four corners; V or F11) leaves only the field, to play live, project or record video; the sound goes on. Esc, V or F11 come back; move the pointer to the top for "Exit Full Screen". In a plugin the field fills the plugin window.
- Standalone app: Options only has the audio settings; use Session to save and load.

SHORTCUTS
Space ................. Play / stop
1 / 2 ................. Mode: Stutter / Loop
Arrows (+Shift) ....... Move the selected boxes
Ctrl / Cmd + A ........ Select all boxes
Double-click .......... Mute / unmute a box
Right click ........... Menu of the box
Right button + drag ... Copy the sound of a box to another (+Shift: all)
A ..................... Auto move on / off
P / X ................. Pan / pitch on or off
F ..................... Info tooltip on / off
G ..................... Show / hide guides
V / F11 ............... Full screen: only the field (Esc, V or F11: back)
R ..................... Sampling on / off
Esc ................... One step back: cancel a drag, put the microphone down, close this help, leave full screen, select none (it never stops the sound)
H / ? ................. This help

StockSynth was first made by ixi software in 2004 (Macromedia Director); this is its JUCE version, by www.ixi-audio.net.
StockSynth is free software under the GNU GPL v3 or later.)";

HelpOverlay::HelpOverlay()
{
    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setScrollbarsShown (true);
    body.setCaretVisible (false);
    body.setFont (sans (12.5f));
    body.setColour (TextEditor::backgroundColourId, Colours::white);
    body.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::focusedOutlineColourId, Colours::transparentBlack);
    body.setColour (TextEditor::textColourId, slate700);
    body.setText (String::fromUTF8 (HELP_TEXT), false);
    body.setWantsKeyboardFocus (false);
    addAndMakeVisible (body);
    closeBtn.onClick = [this] { setVisible (false); };
    addAndMakeVisible (closeBtn);
}

void HelpOverlay::paint (Graphics& g)
{
    g.fillAll (slate900.withAlpha (0.45f));
    g.setColour (Colours::white); g.fillRoundedRectangle (panelArea.toFloat(), 8.0f);
    g.setColour (slate800); g.drawRoundedRectangle (panelArea.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (slate900); g.setFont (sans (15.0f, true));
    g.drawText ("StockSynth", panelArea.getX() + 16, panelArea.getY() + 10, 100, 22, Justification::centredLeft);
    g.setColour (muted); g.setFont (sans (11.0f));
    g.drawText ("quick help", panelArea.getX() + 114, panelArea.getY() + 10, 100, 22, Justification::centredLeft);
    g.setFont (mono (9.0f));
    g.drawText ("Esc to close", panelArea.getRight() - 116, panelArea.getY() + 10, 100, 22, Justification::centredRight);
    g.setColour (slate200);
    g.fillRect (panelArea.getX(), panelArea.getY() + 40, panelArea.getWidth(), 1);
    g.fillRect (panelArea.getX(), panelArea.getBottom() - 48, panelArea.getWidth(), 1);
}

void HelpOverlay::resized()
{
    panelArea = getLocalBounds().reduced (16).withSizeKeepingCentre (std::min (680, getWidth() - 32), std::min (760, (int) (getHeight() * 0.88)));
    body.setBounds (panelArea.getX() + 12, panelArea.getY() + 44, panelArea.getWidth() - 24, panelArea.getHeight() - 96);
    closeBtn.setBounds (panelArea.getRight() - 16 - 70, panelArea.getBottom() - 38, 70, 28);
}

} // namespace stocksynth
