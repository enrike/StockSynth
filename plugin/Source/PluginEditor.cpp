// StockSynth — editor. SPDX-License-Identifier: GPL-3.0-or-later
#include "PluginEditor.h"
#include "ui/HeldKeys.h"

using namespace juce;
using namespace stocksynth;

// for isKeyReallyDown: X keysyms on Linux (JUCE's codes for this key are its own there)
#if JUCE_LINUX || JUCE_BSD
static constexpr int escapeSym = 0xff1b;
#else
static const int escapeSym = KeyPress::escapeKey;
#endif

StockSynthEditor::StockSynthEditor (StockSynthProcessor& p)
    : AudioProcessorEditor (p), proc (p), topBar (p), field (p.model),
      inspector (p.model, p.apvts)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (topBar);
    addAndMakeVisible (field);
    addAndMakeVisible (inspector);
    addChildComponent (help);
    addChildComponent (toastView);
    toastView.relayout = [this] { toastView.placeIn (field.getBounds()); };

    topBar.onHelp = [this] { help.setVisible (! help.isVisible()); if (help.isVisible()) help.toFront (false); };
    topBar.onToggleInspector = [this] { toggleInspector(); };
    topBar.onFullScreen = [this] { setFullScreenMode (true); };
    exitFullBtn.setTooltip ("Back to the top bar and the panel (Esc, V or F11)");
    exitFullBtn.onClick = [this] { setFullScreenMode (false); };
    addChildComponent (exitFullBtn);
    field.onImportSound = [this] { chooseSamples(); };
    auto& c = inspector.content;
    c.onToggleGuides = [this] { toggleGuides(); };
    c.onLoadSamples = [this] { chooseSamples(); };
    c.onLoadImage = [this] { chooseImage(); };
    c.onSaveSession = [this] { saveSession(); };
    c.onImportSession = [this] { importSession(); };
    c.sessionRow.setSaveWithSounds ([this] { saveWithSounds(); });
    proc.model.addListener (this);

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (820, 560, 4000, 3000);
    // tall enough for the whole right panel without a scroll bar, never bigger than the screen
    int w = 1280, h = 960;
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        w = jmin (w, (int) d->userBounds.getWidth() - 40);
        h = jmin (h, (int) d->userBounds.getHeight() - 60);
    }
    setSize (jmax (820, w), jmax (560, h));
    ixi::ui::wheelOnlyScrolls (*this);
    inspector.keepFocus();
    startTimerHz (15);
}

StockSynthEditor::~StockSynthEditor()
{
    proc.model.removeListener (this);
    proc.model.micCarried = false;
    setLookAndFeel (nullptr);
}

void StockSynthEditor::paint (Graphics& g) { g.fillAll (ixi::ui::panel); }

void StockSynthEditor::paintOverChildren (Graphics& g)
{
    if (! dragging) return;
    g.fillAll (Colour (0xe6e5e7eb));
    g.setColour (ixi::ui::slate900);
    g.setFont (ixi::ui::sans (18.0f));
    g.drawText ("Drop audio files or sessions", getLocalBounds(), Justification::centred);
}

void StockSynthEditor::resized()
{
    auto r = getLocalBounds();
    if (fullScreen)   // only the field (ixi guide §3), with the way out at the top right
    {
        field.setBounds (r);
        exitFullBtn.setBounds (r.getRight() - 140, 10, 130, 26);
        help.setBounds (r);
        if (toastView.isVisible()) toastView.placeIn (field.getBounds());
        return;
    }
    topBar.setBounds (r.removeFromTop (44));
    if (inspectorVisible)
    {
        const int w = jlimit (300, 350, (int) (getWidth() * 0.25));
        inspector.setBounds (r.removeFromRight (w));
        r.removeFromRight (1);
    }
    field.setBounds (r);
    help.setBounds (getLocalBounds());
    if (toastView.isVisible()) toastView.placeIn (field.getBounds());
}

void StockSynthEditor::toggleInspector()
{
    inspectorVisible = ! inspectorVisible;
    inspector.setVisible (inspectorVisible);
    topBar.setInspectorVisible (inspectorVisible);
    resized();
}

void StockSynthEditor::setFullScreenMode (bool on)
{
    if (on == fullScreen) return;
    fullScreen = on;   // not saved: the app always opens with its controls
    inspector.content.cancelCardDrag();
    topBar.setVisible (! on);
    inspector.setVisible (! on && inspectorVisible);
    exitFullBtn.setVisible (false);
    // standalone: the real full screen (ixi guide templates/standalone/FullScreen.h); in a plugin the window belongs
    // to the host: the field only fills it
    ixi::setWindowFullScreen (*this, proc.wrapperType, on);
    resized();
    if (on) toast (ixi::ui::u8 ("Full screen \xc2\xb7 Esc or V: back"));
    grabKeyboardFocus();
}

void StockSynthEditor::toggleGuides()
{
    proc.model.guidesVisible = ! proc.model.guidesVisible;
    proc.model.notifySettings();
}

void StockSynthEditor::timerCallback()
{
    topBar.tick();
    inspector.content.tick();
    if (! fullScreen) maximise.remember (*this);
    else
    {
        // "Exit Full Screen" only while the pointer is near the top and nothing is dragged
        const auto mp = getMouseXYRelative();
        const bool show = getLocalBounds().contains (mp) && mp.y < 60 && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown();
        if (show != exitFullBtn.isVisible()) { exitFullBtn.setVisible (show); if (show) exitFullBtn.toFront (false); }
    }
    keyStateChanged (false);
    // an Esc that something else took (it closed a menu): its auto-repeat must not come here as a new press
    if (escDown || ! isKeyReallyDown (escapeSym)) escTicks = 0;
    else if (++escTicks >= 2) escDown = true;
    if (! focusedOnce && isShowing())   // once: the keys work without clicking first
    {
        focusedOnce = true;
        grabKeyboardFocus();
    }
}

// ---------------------------------------------------------------- keys
bool StockSynthEditor::keyStateChanged (bool)
{
    if (spaceDown && ! isKeyReallyDown (' ')) spaceDown = false;
    if (vDown && ! isKeyReallyDown ('v')) vDown = false;
    if (rDown && ! isKeyReallyDown ('r')) rDown = false;
    if (escDown && ! isKeyReallyDown (escapeSym)) escDown = false;
    return false;
}

bool StockSynthEditor::keyPressed (const KeyPress& k)
{
    auto& model = proc.model;
    const auto mods = k.getModifiers();
    if (k == KeyPress::escapeKey)
    {
        // guide §3 "Esc never stops the sound": each press does one thing, the first that applies
        if (escDown) return true;                // held down: it does not go on to the next one
        escDown = true;
        if (field.cancelDrag() || inspector.content.cancelCardDrag()) return true;
        if (Desktop::getInstance().getMainMouseSource().isDragging()) return true;   // a slider in use: the boxes it acts on stay
        if (model.micCarried) { const auto m = model.micPosition(); model.putDownMic (m.x, m.y); return true; }
        if (help.isVisible()) { help.setVisible (false); return true; }
        const bool inTextBox = dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr;
        grabKeyboardFocus();   // out of a menu or a text box; with no focus at all the keys would not get here (guide §10)
        if (inTextBox) return true;
        if (fullScreen) { setFullScreenMode (false); return true; }
        model.clearSelection();
        return true;
    }
    if (dynamic_cast<TextEditor*> (Component::getCurrentlyFocusedComponent()) != nullptr && ! help.isVisible()) return false;
    if (k.isKeyCode (KeyPress::F11Key)) { setFullScreenMode (! fullScreen); return true; }
    const juce_wchar ch = CharacterFunctions::toLowerCase (k.getTextCharacter());
    if (help.isVisible())
    {
        if (ch == 'h' || ch == '?') { help.setVisible (false); return true; }
        return false;
    }
    if ((mods.isCommandDown() || mods.isCtrlDown()) && CharacterFunctions::toUpperCase ((juce_wchar) k.getKeyCode()) == 'A') { model.selectAll(); return true; }
    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown()) return false;

    const float step = (mods.isShiftDown() ? 5.0f : 1.0f);
    const float fw = (float) std::max (1, field.getWidth()), fh = (float) std::max (1, field.getHeight());
    if (k.isKeyCode (KeyPress::leftKey))  { model.nudgeSelected (-step / fw, 0); return true; }
    if (k.isKeyCode (KeyPress::rightKey)) { model.nudgeSelected (step / fw, 0); return true; }
    if (k.isKeyCode (KeyPress::upKey))    { model.nudgeSelected (0, step / fh); return true; }
    if (k.isKeyCode (KeyPress::downKey))  { model.nudgeSelected (0, -step / fh); return true; }
    if (k.getKeyCode() == KeyPress::spaceKey)
    {
        if (! spaceDown) { spaceDown = true; model.togglePlay(); topBar.tick(); }   // auto-repeat does not toggle again
        return true;
    }
    auto toggled = [&] (const char* id, const String& on, const String& off)
    {
        model.toggleParam (id);
        model.notifyToast (model.flag (id) ? on : off);
        inspector.content.syncParams();
        field.invalidateGuides();
    };
    switch (ch)
    {
        case 'h': case '?': help.setVisible (true); help.toFront (false); return true;
        case 'v':
            if (vDown) return true;   // held down: the key repeat does not toggle again
            vDown = true;
            setFullScreenMode (! fullScreen);
            return true;
        case '1': case '2':
        {
            const int m = (int) stocksynth::kOfferedModes[ch - '1'];
            model.setParam ("mode", (float) m);
            model.notifyToast (String ("Mode: ") + stocksynth::kModeNames[m] + ".");
            inspector.content.syncParams();
            return true;
        }
        case 'a':
            model.setAutoMove (! model.flag ("autoMove"));
            model.notifyToast (model.flag ("autoMove") ? "Auto move on: the microphone wanders by itself." : "Auto move off.");
            inspector.content.syncParams();
            return true;
        case 'p': toggled ("panOn", "Pan on.", "Pan off: every box in the centre."); return true;
        case 'x': toggled ("pitchOn", "Pitch on.", "Pitch off: every sample plays as it is."); return true;
        case 'f':
            model.tooltipOn = ! model.tooltipOn;
            model.notifySettings();
            model.notifyToast (model.tooltipOn ? "Info tooltip on." : "Info tooltip off.");
            return true;
        case 'g': toggleGuides(); return true;
        case 'r':
            if (rDown) return true;   // held down: starts or stops once
            rDown = true;
            model.toggleRecorder();
            return true;
        default: break;
    }
    return false;
}

// ---------------------------------------------------------------- files
bool StockSynthEditor::isInterestedInFileDrag (const StringArray& files)
{
    for (auto& f : files)
        if (File (f).hasFileExtension ("json;ixisession;wav;mp3;ogg;flac;aiff;aif;m4a;aac;opus;webm;png;jpg;jpeg") || File (f).isDirectory()) return true;
    return false;
}

void StockSynthEditor::filesDropped (const StringArray& paths, int, int)
{
    dragging = false;
    repaint();
    Array<File> files;
    for (auto& p : paths)
    {
        const File f (p);
        if (! f.isDirectory()) { files.add (f); continue; }
        for (auto& inside : f.findChildFiles (File::findFiles, false))   // sample folders often bring a cover: not a background
            if (! inside.hasFileExtension (ixi::BackImage::kExtensions)) files.add (inside);
    }
    openFiles (files);
}

/** After the dialog or a drop: opens the first session added and says both things. */
void StockSynthEditor::sessionsImported (int index, const String& msg)
{
    auto& m = proc.model;
    String text = msg;
    bool isError = m.store.messageIsError;   // of the import; selecting sets it again
    if (index >= 0)
    {
        text = m.selectSession (index) + " " + msg;
        isError = isError || m.store.messageIsError;
    }
    m.notifySessions();
    m.notifyToast (text, isError);
}

void StockSynthEditor::openFiles (const Array<File>& files)
{
    auto& model = proc.model;
    Array<File> audio, sessions;
    File image;
    for (auto& f : files)
    {
        if (f.hasFileExtension (ixi::BackImage::kExtensions)) { if (image == File()) image = f; }   // the background image
        else (ixi::SessionStore::isSessionFile (f) ? sessions : audio).add (f);
    }
    if (! sessions.isEmpty())
    {
        int index = -1;
        const auto msg = model.store.importFiles (sessions, index);
        sessionsImported (index, msg);
    }
    if (! audio.isEmpty()) model.importAudioFiles (audio);
    if (image != File()) model.loadBackgroundImage (image);
}

void StockSynthEditor::chooseImage()
{
    chooser = std::make_unique<FileChooser> ("Background image", File::getSpecialLocation (File::userPicturesDirectory),
                                             ixi::BackImage::kPatterns);
    SafePointer<StockSynthEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe != nullptr && fc.getResult() != File()) safe->proc.model.loadBackgroundImage (fc.getResult());
                          });
}

void StockSynthEditor::chooseSamples()
{
    chooser = std::make_unique<FileChooser> ("Load Sample(s)", File::getSpecialLocation (File::userMusicDirectory),
                                             // both cases: zenity / kdialog (Linux) match the patterns case-sensitively
                                             "*.wav;*.mp3;*.ogg;*.flac;*.aiff;*.aif;*.m4a;*.aac;"
                                             "*.WAV;*.MP3;*.OGG;*.FLAC;*.AIFF;*.AIF;*.M4A;*.AAC");
    SafePointer<StockSynthEditor> safe (this);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [safe] (const FileChooser& fc)
                          {
                              if (safe != nullptr && ! fc.getResults().isEmpty()) safe->proc.model.importAudioFiles (fc.getResults());
                          });
}

void StockSynthEditor::saveSession()
{
    SafePointer<StockSynthEditor> safe (this);
    proc.model.store.saveWithDialog (chooser, lastSessionDir, proc.model.currentSampleName(), [safe] (const String& msg)
    {
        if (safe == nullptr) return;
        safe->proc.model.notifySessions();
        safe->proc.model.notifyToast (msg, safe->proc.model.store.messageIsError);
    });
}

void StockSynthEditor::saveWithSounds()
{
    SafePointer<StockSynthEditor> safe (this);
    auto& model = proc.model;   // the store is in it: it outlives the window
    model.store.saveWithSoundsDialog (chooser, lastSessionDir, model.currentSampleName(), [safe, &model] (const String& msg)   // twice: as it begins and as it ends
    {
        model.notifySessions();
        if (safe != nullptr) model.notifyToast (msg, model.store.messageIsError);
    });
}

void StockSynthEditor::importSession()
{
    SafePointer<StockSynthEditor> safe (this);
    proc.model.store.importWithDialog (chooser, lastSessionDir, [safe] (int index, const String& msg)
    {
        if (safe != nullptr) safe->sessionsImported (index, msg);
    });
}
