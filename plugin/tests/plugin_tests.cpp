// StockSynth — plugin integration tests (processor + model + editor) without an audio device.
// A JUCE app with a real message loop: the steps advance on a Timer (as Lauki's / SpinDrum's).
// Usage: stocksynth_plugin_tests [screenshot_folder]
// SPDX-License-Identifier: GPL-3.0-or-later
#include <JuceHeader.h>
#include <thread>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;
using namespace stocksynth;

static int failures = 0;
static void check (bool ok, const String& what)
{
    std::cout << (ok ? "  [ok]   " : "  [FAIL] ") << what.toStdString() << std::endl;
    if (! ok) ++failures;
}

static void writeWav (const File& f, const AudioBuffer<float>& b)   // 48 kHz, 16 bits
{
    f.deleteFile();
    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
    auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (b.getNumChannels()).withBitsPerSample (16));
    if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

static File writeSine (const File& dir, const String& name, double sr, double secs, float freq, int channels, float amp = 0.5f)
{
    auto f = dir.getChildFile (name);
    f.deleteFile();
    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
    WavAudioFormat wav;
    auto w = wav.createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (channels).withBitsPerSample (16));
    const int n = (int) (sr * secs);
    AudioBuffer<float> b (channels, n);
    for (int i = 0; i < n; ++i)
        for (int c = 0; c < channels; ++c)
            b.setSample (c, i, amp * std::sin (2.0f * MathConstants<float>::pi * freq * (float) i / (float) sr));
    w->writeFromAudioSampleBuffer (b, 0, n);
    return f;
}

static MouseEvent mouseAt (Component& c, Point<float> p, ModifierKeys mods = {})
{
    auto src = Desktop::getInstance().getMainMouseSource();
    return MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), p, Time::getCurrentTime(), 1, false);
}

struct Runner : private Timer
{
    File dir, shots, musicBox, tone, sessFile;
    std::unique_ptr<StockSynthProcessor> proc, proc2, proc3, proc4;
    File longFile, pluck, loud;
    size_t libBefore = 0;
    File rateFile;
    std::unique_ptr<StockSynthEditor> editor, editor4;
    std::thread hostThread, audioThread;
    std::atomic<int> hostRounds { 0 };
    std::atomic<bool> audioStop { false };
    int hostTicks = 0;
    // a host thread asking proc4 for its state while this one, busy, applies another
    struct Asker : Model::Listener
    {
        std::function<float()> ask;
        float got = 0;
        void sessionsChanged() override { if (got <= 0.0f) got = ask(); }
    } asker;
    static float rangeIn (const MemoryBlock& mb)
    {
        auto xml = AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        const auto root = xml != nullptr ? ValueTree::fromXml (*xml) : ValueTree();
        return (float) root.getChildWithName ("PARAMS").getChildWithProperty ("id", "range")["value"];
    }
    float fromHost() { MemoryBlock mb; std::thread ([&] { proc4->getStateInformation (mb); }).join(); return rangeIn (mb); }
    AudioBuffer<float> buf { 2, 512 };
    MidiBuffer midi;
    int step = 0, waited = 0;
    MemoryBlock state;
    var imageSession;   // a session with a background image
    var savedSession;
    std::function<void()> onDone;
    struct ToastCatcher : Model::Listener { String last; bool error = false; void toast (const String& t, bool e) override { last = t; error = e; } } toasts;

    float render (int blocks, StockSynthProcessor& p)
    {
        double sum = 0; int n = 0;
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            p.processBlock (buf, midi);
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                sum += buf.getSample (0, i) * buf.getSample (0, i) + buf.getSample (1, i) * buf.getSample (1, i);
                ++n;
            }
        }
        return (float) std::sqrt (sum / std::max (1, n));
    }

    void start()
    {
        dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("stocksynth_plugin_tests_" + Uuid().toString());   // its own: two builds may be tested at once
        dir.deleteRecursively();
        dir.createDirectory();
        musicBox = File (STOCKSYNTH_TEST_DATA).getChildFile ("music_box.wav");
        check (musicBox.existsAsFile(), "test sample music_box.wav is there");
        tone = writeSine (dir, "tone.wav", 48000, 0.3, 440, 1);
        proc = std::make_unique<StockSynthProcessor>();
        proc->prepareToPlay (48000, 512);
        proc->model.recordingsDir = dir.getChildFile ("recordings");
        proc->recordDir = dir.getChildFile ("rec");
        builtInSound();
        proc->model.deleteAllSamples();   // the tests bring their own
        proc->model.addListener (&toasts);
        editor.reset (static_cast<StockSynthEditor*> (proc->createEditor()));
        editor->setSize (1280, 960);
        proc->model.importAudioFiles ({ tone, musicBox });
        startTimer (20);
    }

    /** The sound inside the app (ixi guide §4, SYNC row 26). */
    void builtInSound()
    {
        auto& m = proc->model;
        auto everyBox = [] (Model& mm, int id) { return std::all_of (mm.boxes.begin(), mm.boxes.end(), [id] (auto& b) { return b.sampleId == id && ! b.pending; }); };
        auto has = [] (Model& mm) { return std::any_of (mm.library.begin(), mm.library.end(), [] (auto& s) { return Model::isBuiltIn (s->path); }); };
        check (m.library.size() == 1 && m.library[0]->name == "music_box" && Model::isBuiltIn (m.library[0]->path) && everyBox (m, m.library[0]->id)
               && m.currentSampleId == m.library[0]->id, "first start: the sound inside the app, in every box");
        check (! m.isPlaying() && render (20, *proc) < 1.0e-9f, "stopped, as always");
        m.setPlaying (true);
        float peak = 0;
        for (int k = 0; k < 900; ++k) { render (1, *proc); peak = std::max ({ peak, buf.getMagnitude (0, 512), }); }
        check (peak > 0.1f && peak < 0.5f, "Play: it sounds, at a moderate level (" + String (Decibels::gainToDecibels (peak), 1) + " dB)");
        m.setPlaying (false);
        render (20, *proc);
        const var session = JSON::parse (JSON::toString (m.toSessionJson()));
        check (session["samples"][0]["path"].toString() == "builtin:music_box" && session["samples"][0]["name"].toString() == "music_box", "a session writes it as built in");
        MemoryBlock with, without;
        proc->getStateInformation (with);
        m.deleteAllSamples();
        check (! has (m), "it can be deleted");
        proc->getStateInformation (without);
        m.setPlaying (true);
        render (4, *proc);
        m.setPlaying (false);
        check (! has (m), "and it does not come back");
        {
            StockSynthProcessor other;
            other.setStateInformation (without.getData(), (int) without.getSize());
            check (! has (other.model) && other.model.library.empty() && everyBox (other.model, 0), "opened again after deleting it, or with a state from before it: not there");
            other.setStateInformation (with.getData(), (int) with.getSize());
            check (other.model.library.size() == 1 && has (other.model) && everyBox (other.model, other.model.library[0]->id), "a state with it: found in the app, with no file");
        }
        check (m.applySessionJson (session, {}) && has (m) && everyBox (m, m.library[0]->id) && ! m.isLoading(), "a session with it: found in the app");
        {
            // an older version, or another app, sees a path that is no file: like this one, that is not known here either
            StockSynthProcessor other;
            const var odd = JSON::parse (JSON::toString (session).replace ("builtin:music_box", "builtin:another"));
            other.model.deleteAllSamples();
            check (other.model.applySessionJson (odd, {}) && other.model.library.empty() && other.model.boxes[0].pending.has_value(), "one that it does not know: missing, and it does not fail");
        }
    }

    bool waitFor (bool cond, const String& what)
    {
        if (cond) { waited = 0; return true; }
        if (++waited > 300) { check (false, "timeout: " + what); waited = 0; return true; }
        return false;
    }

    void snapshot (const String& name, float scale = 1.0f)
    {
        if (shots == File()) return;
        auto img = editor->createComponentSnapshot (editor->getLocalBounds(), true, scale);
        auto f = shots.getChildFile (name);
        f.deleteFile();
        FileOutputStream os (f);
        PNGImageFormat().writeImageToStream (img, os);
    }

    void finish()
    {
        if (proc != nullptr) proc->model.removeListener (&toasts);
        editor.reset();
        proc2.reset();
        proc.reset();
        dir.deleteRecursively();
        stopTimer();
        if (onDone) onDone();
    }

    int soundingBoxes (Model& m) const
    {
        int n = 0;
        for (int b = 0; b < NUM_BOXES; ++b) n += m.levelOf (b) > 0.001f;
        return n;
    }

    std::unique_ptr<StockSynthProcessor> other;   // "another computer"
    StringArray told;
    bool toldBad = false;
    static int packageIndex (Model& mm)
    {
        const auto names = mm.store.displayNames();
        for (int i = 0; i < names.size(); ++i) if (names[i].startsWith ("live 1.2")) return i;
        return -1;
    }

    /** The cards of the panel move, and all of them fold (ixi guide §3). */
    void cardsThatMove (InspectorContent& ic)
    {
        auto& m = proc->model;
        auto& cards = ic.getCards();
        auto shown = [&cards] { return cards.getShown().joinIntoString (" "); };
        auto event = [] (Component& g, float y, int clicks)
        {
            const auto now = Time::getCurrentTime();
            return MouseEvent (Desktop::getInstance().getMainMouseSource(), { 36.0f, y }, ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &g, &g, now, { 36.0f, 9.0f }, now, clicks, clicks == 1);
        };
        int pointer = 0;
        cards.pointerY = [&pointer] { return pointer; };
        auto take = [&] (const char* name, int y) { auto& g = *cards.getGrip (name); pointer = y; g.mouseDown (event (g, 9.0f, 1)); g.mouseDrag (event (g, 40.0f, 1)); };
        auto drop = [&] (const char* name) { auto& g = *cards.getGrip (name); g.mouseUp (event (g, 40.0f, 1)); };
        auto fold = [&] (const char* name) { auto& g = *cards.getGrip (name); g.mouseDoubleClick (event (g, 9.0f, 2)); };
        const String original = "boxes microphone sound sampling sessions settings", moved = "settings boxes microphone sound sampling sessions";
        m.resetToDefault();
        ic.tick();
        const int tall = ic.idealHeight();
        check (shown() == original && m.cardOrder.isEmpty(), "cards: the order of the app");
        m.selectOnly (2);
        take ("settings", 2);
        snapshot ("panel_drag@2x.png", 2.0f);
        editor->keyPressed (KeyPress (KeyPress::escapeKey));
        editor->keyStateChanged (false);
        drop ("settings");
        check (shown() == original && m.selected.size() == 1, "cards: Esc lets it go, and the selection stays");
        take ("settings", 2);
        drop ("settings");
        check (shown() == moved && m.cardOrder.joinIntoString (" ") == moved && cards.getBounds ("settings").getY() == 6, "cards: SETTINGS dragged to the top");
        ic.tick();
        ic.syncFromModel();
        check (shown() == moved, "cards: and it stays there");
        fold ("boxes");
        fold ("sound");
        check (! cards.isOpen ("boxes") && ! ic.sampleBox.isVisible() && ic.idealHeight() < tall && ic.scopeText() == "BOX 3", "cards: a double-click on BOXES' bar closes it, and its title says which box");
        check (! ic.modeSeg.isVisible() && ic.soundBadgeText() == "LOOP", "cards: SOUND closed says the Mode (" + ic.soundBadgeText() + ")");
        ic.toggleCard (16);
        check (! cards.isOpen ("microphone"), "cards: MICROPHONE folds too");
        snapshot ("panel_moved@2x.png", 2.0f);
        ic.toggleCard (16);
        check (! JSON::toString (m.toSessionJson()).contains ("microphone"), "cards: nothing of them in a session");
        {
            MemoryBlock st;
            proc->getStateInformation (st);
            StockSynthProcessor again;
            again.prepareToPlay (48000, 512);
            again.setStateInformation (st.getData(), (int) st.getSize());
            check (again.model.cardOrder == m.cardOrder && again.model.foldedCards == m.foldedCards, "cards: the order and what is open come back with the state");
            std::unique_ptr<StockSynthEditor> window (static_cast<StockSynthEditor*> (again.createEditor()));
            auto& oc = window->getInspector().content;
            check (oc.getCards().getShown() == cards.getShown() && ! oc.sampleBox.isVisible(), "cards: and a window opened then shows them so");
        }
        take ("settings", 2000);
        editor->setFullScreenMode (true);
        editor->setFullScreenMode (false);
        drop ("settings");
        check (shown() == moved, "cards: full screen lets the card go");
        m.newSession();
        ic.tick();
        check (shown() == moved && ! cards.isOpen ("boxes"), "cards: new session leaves the panel as it is");
        m.resetToDefault();
        ic.tick();
        check (shown() == original && cards.isOpen ("boxes") && ic.sampleBox.isVisible() && ! cards.isOpen ("sampling") && ic.idealHeight() == tall, "cards: reset to default brings back the order and what is open");
        cards.pointerY = nullptr;
    }

    void timerCallback() override
    {
        auto& m = proc->model;
        auto& field = editor->getField();
        switch (step)
        {
            case 0:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "sample load")) return;
                check (m.library[0]->name == "music_box", "two samples loaded, natural order (music_box first)");
                check (m.library[0]->data->len == 425984 || m.library[0]->duration > 9.6, "music_box: 9.66 s ("
                       + String (m.library[0]->duration, 2) + ")");
                check (m.library[0]->data->slower.count() > 0, "the copies for the clean reading are made when a sound is loaded");
                check (m.currentSampleId == m.library[0]->id, "the first one loaded is the current sound");
                bool all = true;
                for (auto& b : m.boxes) all &= b.sampleId == m.library[0]->id;
                check (all, "nothing selected: every box takes it");
                check (! m.isPlaying(), "starts stopped");
                check (render (20, *proc) < 1.0e-9f, "stopped: silence");
                check (std::abs (m.aspect.load() - (float) field.getWidth() / (float) field.getHeight()) < 1e-4f,
                       "the field tells the model its aspect");
                m.setPlaying (true);
                const float rms = render (40, *proc);
                check (rms > 0.005f, "Play: the boxes near the microphone sound (rms " + String (rms, 3) + ")");
                const int n = m.sounding();
                int heads = 0;
                for (int i = 0; i < NUM_BOXES; ++i) heads += m.phaseOf (i) >= 0;
                check (heads == n, "a playhead in each box that sounds (" + String (heads) + ")");
                check (n >= 1 && n < NUM_BOXES, "some boxes sound, not all (" + String (n) + ")");
                // the same count as the boxes inside the circle
                int inside = 0;
                for (auto& b : m.boxes) inside += m.gainOf (b) > 0;
                check (inside == n, "sounding = boxes inside the circle (" + String (inside) + ")");
                ++step; return;
            }
            case 1:
            {
                // ---- what the BOXES card acts on (ixi guide §3): the selection, or every box
                {
                    auto& c = editor->getInspector().content;
                    m.clearSelection();
                    check (c.scopeText() == "ALL BOXES" && c.scopeIsAll(), "none selected: ALL BOXES (amber)");
                    m.toggleMute (3);
                    c.repaint();
                    snapshot ("all_boxes.png");
                    check (c.muteMixed(), "some muted, some not: Mute lights neither side");
                    m.setMuteSelected (true);
                    int mutedN = 0;
                    for (auto& b : m.boxes) mutedN += b.mute ? 1 : 0;
                    check (mutedN == NUM_BOXES && ! c.muteMixed() && c.muteShownOn(), "Mute with none selected: every box");
                    m.setMuteSelected (false);
                    m.setSelection ({ 1, 2 });
                    check (c.scopeText() == "2 BOXES" && ! c.scopeIsAll(), "two selected: 2 BOXES");
                    m.setSampleForSelection (m.library[1]->id);
                    check (m.boxes[1].sampleId == m.library[1]->id && m.boxes[0].sampleId == m.library[0]->id,
                           "Sample menu: only the selected boxes");
                    m.selectOnly (4);
                    check (c.scopeText() == "BOX 5", "one selected: BOX 5");
                    m.clearSelection();
                    check (c.sampleBox.getSelectedId() == 0, "different samples, none selected: the menu shows none");
                    m.setSampleForSelection (m.library[0]->id);
                    bool same = true;
                    for (auto& b : m.boxes) same &= b.sampleId == m.library[0]->id;
                    check (same && c.sampleBox.getSelectedItemIndex() == 0, "Sample menu with none selected: every box");
                    m.selectAll();
                    check (c.scopeText() == "ALL BOXES" && c.scopeIsAll(), "all selected: ALL BOXES");
                    m.clearSelection();
                }
                // a box away from the grid, a muted one, a selection, for the screenshot
                m.moveBoxes ({ { 15, { 0.52f, 0.45f } }, { 5, { 0.45f, 0.62f } } });
                m.toggleMute (6);
                m.setSelection ({ 0, 5 });
                m.setParam ("range", 180.0f);
                render (40, *proc);
                step = 100; return;
            }
            case 100:
            {
                // let the editor's timers catch up (top bar, panel) before the screenshot
                render (2, *proc);
                if (++waited < 25) return;
                waited = 0;
                field.repaint();
                snapshot ("editor.png");
                snapshot ("editor@2x.png", 2.0f);
                {
                    const auto was = m.selected;   // playheads and locks together
                    m.boxes[5].lockPan = m.boxes[10].lockPitch = m.boxes[9].lockPan = m.boxes[9].lockPitch = true;
                    m.setSelection ({ 5, 9 });
                    snapshot ("playheads_locks@2x.png", 2.0f);
                    m.boxes[5].lockPan = m.boxes[10].lockPitch = m.boxes[9].lockPan = m.boxes[9].lockPitch = false;
                    m.setSelection (was);
                }
                check (m.boxes[6].mute && m.levelOf (6) < 1.0e-6f, "a muted box is silent");
                step = 2; return;
            }
            case 2:
            {
                // ---- keys
                editor->keyPressed (KeyPress (KeyPress::spaceKey, {}, ' '));
                check (! m.isPlaying(), "Space stops");
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress (KeyPress::spaceKey, {}, ' '));
                check (m.isPlaying() || ! editor->keyStateChanged (false), "Space plays again");
                m.setPlaying (true);
                editor->keyPressed (KeyPress ('1', {}, '1'));
                check ((int) m.param ("mode") == 0, "1: Stutter");
                editor->keyPressed (KeyPress ('2', {}, '2'));
                check ((int) m.param ("mode") == (int) Mode::Loop, "2: Loop");
                editor->keyPressed (KeyPress ('3', {}, '3'));
                check ((int) m.param ("mode") == (int) Mode::Loop, "3: nothing");
                {
                    // ---- Gap loop is not offered any more, but what was made with it stays as it was
                    auto& c = editor->getInspector().content;
                    auto old = JSON::parse (JSON::toString (m.toSessionJson()));
                    old["settings"].getDynamicObject()->setProperty ("mode", "gap");
                    check (m.applySessionJson (old, {}) && m.engineParams().mode == Mode::GapLoop, "an older session with Gap loop keeps it");
                    c.syncParams();
                    check (c.modeSeg.getSelected() < 0 && c.modeSeg.getTooltip().contains ("Gap loop"), "Gap loop: neither mode is lit, the tooltip says it");
                    c.repaint();
                    snapshot ("mode_gap.png");
                    check (m.toSessionJson()["settings"]["mode"].toString() == "gap", "and it is saved again as it was");
                    c.modeSeg.mouseDown (mouseAt (c.modeSeg, c.modeSeg.segment (1).getCentre().toFloat()));
                    check (m.engineParams().mode == Mode::Loop && c.modeSeg.getSelected() == 1, "Mode: the second one is Loop");
                    c.modeSeg.mouseDown (mouseAt (c.modeSeg, c.modeSeg.segment (0).getCentre().toFloat()));
                    check (m.engineParams().mode == Mode::Stutter, "Mode: the first one is Stutter");
                    m.setParam ("mode", (float) kDefaultMode);
                    m.setPlaying (true);
                }
                m.selectOnly (0);
                const float x0 = m.boxes[0].x, y0 = m.boxes[0].y;
                editor->keyPressed (KeyPress (KeyPress::rightKey));
                editor->keyPressed (KeyPress (KeyPress::upKey, ModifierKeys::shiftModifier, 0));
                check (m.boxes[0].x > x0 && m.boxes[0].y > y0, "arrows move the selection");
                editor->keyPressed (KeyPress ('a', ModifierKeys::ctrlModifier, 'a'));
                check ((int) m.selected.size() == NUM_BOXES, "Ctrl+A selects all");
                editor->keyPressed (KeyPress ('p', {}, 'p'));
                check (! m.flag ("panOn"), "P: pan off");
                editor->keyPressed (KeyPress ('p', {}, 'p'));
                {
                    // ---- the pan from the microphone: off at first, in the session, and off in one that does not say it
                    check (! m.flag ("panFromMic"), "Pan from microphone: off at first");
                    const auto older = m.toSessionJson();
                    older["settings"].getDynamicObject()->removeProperty ("panFromMic");
                    m.setParam ("panFromMic", 1.0f);
                    const auto with = m.toSessionJson();
                    const bool guides = m.guidesVisible;
                    m.guidesVisible = true;
                    m.setMic (0.42f, 0.55f);
                    m.notifySettings();
                    editor->getInspector().content.syncParams();
                    render (4, *proc);
                    field.repaint();
                    snapshot ("pan_from_mic@2x.png", 2.0f);
                    m.guidesVisible = guides;
                    m.centreMic();
                    m.applySessionJson (older, {});
                    check (! m.flag ("panFromMic"), "a session without it: off");
                    m.applySessionJson (with, {});
                    check (m.flag ("panFromMic"), "it comes back with the session");
                    m.setParam ("panFromMic", 0.0f);
                    m.setPlaying (true);
                    m.notifySettings();
                }
                {
                    // ---- Random start: off at first, only with Stutter, in the session, and off in one that does not say it
                    auto& c = editor->getInspector().content;
                    check (! m.flag ("randomStart") && ! c.randomStartEnabled(), "Random start: off at first, greyed out in Loop");
                    const auto older = m.toSessionJson();
                    older["settings"].getDynamicObject()->removeProperty ("randomStart");
                    m.setParam ("mode", (float) Mode::Stutter);
                    m.setParam ("randomStart", 1.0f);
                    c.syncParams();
                    check (c.randomStartEnabled() && m.engineParams().randomStart, "Random start: enabled in Stutter");
                    const auto with = m.toSessionJson();
                    render (40, *proc);
                    field.repaint();
                    snapshot ("random_start@2x.png", 2.0f);
                    m.applySessionJson (older, {});
                    check (! m.flag ("randomStart"), "a session without Random start: off");
                    m.applySessionJson (with, {});
                    check (m.flag ("randomStart"), "Random start comes back with the session");
                    m.setParam ("randomStart", 0.0f);
                    m.setParam ("mode", (float) kDefaultMode);
                    m.setPlaying (true);
                    m.notifySettings();
                }
                editor->keyPressed (KeyPress ('x', {}, 'x'));
                check (! m.flag ("pitchOn"), "X: pitch off");
                editor->keyPressed (KeyPress ('x', {}, 'x'));
                editor->keyPressed (KeyPress ('f', {}, 'f'));
                check (! m.tooltipOn, "F: tooltip off");
                editor->keyPressed (KeyPress ('f', {}, 'f'));
                editor->keyPressed (KeyPress ('g', {}, 'g'));
                check (m.guidesVisible, "G: guides");
                snapshot ("editor_guides.png");
                // numbered pitch references in narrow ranges and other grids (ixi guide §3)
                {
                    auto shot = [&] (float lo, float hi, int grid, const String& name)
                    {
                        m.setParam ("pitchMin", lo); m.setParam ("pitchMax", hi); m.setParam ("pitchGrid", (float) grid);
                        m.notifySettings();
                        render (2, *proc);
                        editor->getField().repaint();
                        snapshot (name);
                    };
                    shot (4, 5, 1, "guides_4to5_cents.png");
                    shot (1, 8, 0, "guides_1to8_off.png");
                    shot (-12, 12, 2, "guides_12_scale.png");
                    shot (-12, 12, 3, "guides_12_harmonic.png");
                    shot (-12, 12, 0, "guides_12_off.png");
                }
                // ---- scales with notes between semitones (Pelog): the line, the dragged box and the pitch agree
                {
                    const char* ids[] = { "chromatic", "major", "minor", "dorian", "lydian", "penta", "minpenta", "hirajoshi", "whole",
                                          "phrygian", "spanish", "harmminor", "pelog", "iwato", "bhairav", "diminished" };
                    bool scaleOrder = kNumScales == 16, back = true;
                    for (int i = 0; scaleOrder && i < kNumScales; ++i) scaleOrder = String (kScales[i].id) == ids[i];
                    check (scaleOrder, "the scales keep their ids and order, the new ones at the end");
                    const float y0b = m.boxes[0].y;
                    m.setParam ("pitchGrid", (float) PitchGrid::Scale);
                    for (int i = 0; scaleOrder && i < kNumScales; ++i)
                    {
                        m.setParam ("scale", (float) i);
                        MemoryBlock mb;
                        proc->getStateInformation (mb);
                        auto other = std::make_unique<StockSynthProcessor>();
                        other->setStateInformation (mb.getData(), (int) mb.getSize());
                        back = back && other->model.engineParams().scale == i;
                    }
                    check (back, "every scale comes back with the plugin state");
                    m.setParam ("scale", 12.0f);
                    check (m.toSessionJson()["settings"]["scale"].toString() == "pelog", "the session says pelog");
                    const float at = 18.4f / 24.0f;   // +6.4 st in -12..+12
                    check (std::abs (m.snapY (at) - 18.7f / 24.0f) < 1e-5f, "Pelog: a box dragged near +6.4 lands on +6.7");
                    m.moveBoxes ({ { 0, { m.boxes[0].x, at } } });
                    check (std::abs (m.pitchOf (m.boxes[0]) - 6.7) < 1e-6, "Pelog: and it plays +6.7");
                    m.notifySettings();
                    field.repaint();
                    const auto img = field.createComponentSnapshot (field.getLocalBounds());
                    const float H = (float) field.getHeight();
                    const int col = 100;   // no box, no text there
                    auto isLine = [&] (double st)
                    {
                        const int row = (int) std::round (H * (float) (1.0 - (st + 12.0) / 24.0));
                        return img.getPixelAt (col, row) != img.getPixelAt (col, row - 3) && img.getPixelAt (col, row) != img.getPixelAt (col, row + 3);
                    };
                    check (isLine (6.7) && isLine (1.2) && isLine (2.7) && isLine (7.85) && isLine (-5.3) && isLine (0.0), "Pelog: a line on each of its notes");
                    check (! isLine (7.0) && ! isLine (1.0) && ! isLine (3.0) && ! isLine (5.0), "Pelog: no line on the semitones beside them");
                    snapshot ("guides_pelog.png", 2.0f);
                    m.moveBoxes ({ { 0, { m.boxes[0].x, y0b } } });
                    m.setParam ("scale", (float) kDefaultScale);
                    m.setParam ("pitchGrid", 0.0f);
                    m.notifySettings();
                }
                // ---- full screen (ixi guide §3): only the field; Esc leaves without stopping the sound
                {
                    m.setPlaying (true);
                    editor->keyPressed (KeyPress ('v', {}, 'v'));
                    check (editor->isFullScreenMode() && ! editor->getTopBar().isVisible() && ! editor->getInspector().isVisible()
                           && field.getBounds() == editor->getLocalBounds(), "V: full screen, only the field");
                    check (editor->getToast().isVisible(), "full screen: a toast says how to leave");
                    snapshot ("full_screen.png");
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    check (! editor->isFullScreenMode() && editor->getTopBar().isVisible() && editor->getInspector().isVisible(),
                           "Esc leaves full screen");
                    check (m.isPlaying(), "Esc leaving full screen does not stop the sound");
                    editor->keyPressed (KeyPress (KeyPress::F11Key));
                    check (editor->isFullScreenMode(), "F11: full screen");
                    editor->keyPressed (KeyPress (KeyPress::F11Key));
                    check (! editor->isFullScreenMode() && field.getY() == 44, "F11 again: back, field under the top bar");
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));
                    check (m.isPlaying(), "Esc outside full screen does not stop the sound either");
                    MemoryBlock st;
                    proc->getStateInformation (st);
                    const auto stx = AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
                    check (stx != nullptr && stx->toString().contains ("foldedCards") && ! stx->toString().contains ("fullScreen"),
                           "full screen is not saved");
                }
                // ---- cards that fold (ixi guide §3)
                {
                    auto& c = editor->getInspector().content;
                    check (! c.isCardOpen (1) && ! c.isCardOpen (2) && c.isCardOpen (4),
                           "first time: SAMPLING and SESSIONS closed, SETTINGS open");
                    check (! c.sessionRow.isVisible(), "SESSIONS closed: its rows are hidden");
                    const int h0 = c.idealHeight();
                    c.toggleCard (2);
                    check (c.sessionRow.isVisible() && c.idealHeight() > h0, "a click on the title opens SESSIONS");
                    c.toggleCard (1);
                    c.toggleCard (4);
                    editor->getInspector().resized();
                    snapshot ("folds_mixed.png");
                    m.toggleRecorder();
                    check (c.isCardOpen (1), "R does not change the cards");
                    m.toggleRecorder();
                    c.toggleCard (1); c.toggleCard (2); c.toggleCard (4);
                    check (m.foldedCards == (1 | 2), "back to the first state");
                    check (! JSON::toString (m.toSessionJson()).contains ("folded"), "the folds are not in the session files");
                }
                {
                    // ---- Pitch Range: dragging between the thumbs moves both (ixi guide, SYNC row 34)
                    auto& content = editor->getInspector().content;
                    ixi::ui::RangeSlider* rs = nullptr;
                    for (auto* c : content.getChildren()) if (auto* s = dynamic_cast<ixi::ui::RangeSlider*> (c)) rs = s;
                    const float lo = m.param ("pitchMin"), hi = m.param ("pitchMax");
                    m.setParam ("pitchMin", -12.0f);
                    m.setParam ("pitchMax", 12.0f);
                    content.syncParams();
                    auto drag = [&] (float from, float semitones)
                    {
                        const float semi = rs->getPositionOfValue (1) - rs->getPositionOfValue (0), y = (float) rs->getHeight() * 0.5f;
                        const Point<float> a (rs->getPositionOfValue (from), y);
                        const auto now = Time::getCurrentTime();
                        auto ev = [&] (float dx) { return MouseEvent (Desktop::getInstance().getMainMouseSource(), a.translated (dx, 0), ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0,
                                                                      rs, rs, now, a, now, 1, true); };
                        rs->mouseDown (ev (0));
                        for (int i = 1; i <= 10; ++i) rs->mouseDrag (ev (semi * semitones * (float) i / 10.0f));
                        rs->mouseUp (ev (semi * semitones));
                    };
                    auto is = [&] (float a, float b) { return std::abs (m.param ("pitchMin") - a) < 0.01f && std::abs (m.param ("pitchMax") - b) < 0.01f; };
                    check (rs != nullptr, "Pitch Range is the guide's slider");
                    if (rs != nullptr)
                    {
                        drag (3, 5);
                        check (is (-7, 17), "dragged between the thumbs: both move, the same width (" + String (m.param ("pitchMin")) + " to " + String (m.param ("pitchMax")) + ")");
                        drag (3, -80);
                        check (is (-36, -12), "it stops whole at the end");
                        drag (-12, 4);
                        check (std::abs (rs->getMinValue() + 36) < 0.01 && std::abs (rs->getMaxValue() + 8) < 0.01, "a thumb moves alone");   // JUCE tells it later (async)
                    }
                    m.setParam ("pitchMin", lo);
                    m.setParam ("pitchMax", hi);
                    content.syncParams();
                }
                // ---- the panel: icons in the bar, the wheel, and who gets the keyboard (ixi guide §3, §10)
                {
                    int sliders = 0, wheel = 0, takers = 0, menus = 0;
                    String who;
                    std::function<void (Component&, bool)> walk = [&] (Component& c, bool inPanel)
                    {
                        if (auto* sl = dynamic_cast<Slider*> (&c)) { ++sliders; wheel += sl->isScrollWheelEnabled() ? 1 : 0; }
                        const bool menu = dynamic_cast<ComboBox*> (&c) != nullptr;
                        if (inPanel) { menus += menu ? 1 : 0; if (! menu && ! c.getWantsKeyboardFocus() && c.getMouseClickGrabsKeyboardFocus()) { ++takers; who << " " << typeid (c).name(); } }
                        if (! menu) for (auto* ch : c.getChildren()) walk (*ch, inPanel || &c == &editor->getInspector());
                    };
                    walk (*editor, false);
                    check (sliders >= 6 && wheel == 0, "the mouse wheel moves none of the " + String (sliders) + " sliders");
                    check (menus >= 4 && takers == 0, "a click on the panel gives the keyboard to no menu (" + String (menus) + " menus;" + who + ")");
                    {
                        // turned over a slider in the panel, with the window too low for all of it: it scrolls, the value stays
                        const auto was = editor->getBounds();
                        editor->setSize (was.getWidth(), 560);
                        auto& c = editor->getInspector().content;
                        auto* view = c.findParentComponentOfClass<Viewport>();
                        int turned = 0, moved = 0, changed = 0;
                        std::function<void (Component&)> over = [&] (Component& comp)
                        {
                            if (auto* sl = dynamic_cast<Slider*> (&comp); sl != nullptr)
                            {
                                view->setViewPosition (0, 0);
                                const bool two = sl->getSliderStyle() == Slider::TwoValueHorizontal;
                                const double before = two ? sl->getMinValue() + sl->getMaxValue() * 1000 : sl->getValue();
                                MouseWheelDetails w;
                                w.deltaX = 0.0f; w.deltaY = -0.5f; w.isReversed = w.isSmooth = w.isInertial = false;
                                sl->mouseWheelMove (mouseAt (*sl, sl->getLocalBounds().getCentre().toFloat()), w);
                                ++turned;
                                moved += view->getViewPositionY() > 0 ? 1 : 0;
                                changed += std::abs ((two ? sl->getMinValue() + sl->getMaxValue() * 1000 : sl->getValue()) - before) > 1.0e-9 ? 1 : 0;
                            }
                            for (auto* ch : comp.getChildren()) if (ch->isVisible()) over (*ch);
                        };
                        over (c);
                        check (view->getViewHeight() < c.getHeight() && turned >= 2 && moved == turned && changed == 0,
                               "the wheel over each of the panel's " + String (turned) + " sliders scrolls it (" + String (moved) + "), no value changes (" + String (changed) + ")");
                        view->setViewPosition (0, 0);
                        editor->setBounds (was);
                    }
                    int icons = 0;
                    for (auto* ch : editor->getTopBar().getChildren())
                        if (auto* b = dynamic_cast<ixi::ui::StyledButton*> (ch))
                            if (b->getTitle() == "Hide Panel" || b->getTitle() == "Full Screen")
                                icons += b->isVisible() && b->getButtonText().isEmpty() && b->getWidth() == 32 && b->getTooltip().isNotEmpty() ? 1 : 0;
                    check (icons == 2, "Panel and Full Screen: only the icon, with a tooltip");
                }
                // ---- SAMPLING Gain, one value per source (ixi guide §6)
                {
                    const auto before = m.recSource();
                    m.setRecSource (RecSource::Output);
                    check (std::abs (m.recGainDb()) < 1e-6f, "Gain: StockSynth output defaults to 0 dB (its own loss)");
                    m.setRecGainDb (6.04f);
                    m.setRecSource (RecSource::Input1);
                    m.setRecGainDb (-3.0f);
                    m.setRecSource (RecSource::Output);
                    check (std::abs (m.recGainDb() - 6.0f) < 1e-4f, "Gain: each source keeps its own (0.1 dB steps)");
                    // what the meter sees is after the gain: +6 dB on a known output
                    float l = 0, r = 0;
                    m.recorder.takePeaks (l, r);
                    std::vector<float> ones (256, 0.25f);
                    m.recorder.process (ones.data(), ones.data(), 256);
                    m.recorder.process (ones.data(), ones.data(), 256);
                    m.recorder.takePeaks (l, r);
                    check (std::abs (l - 0.25f * Decibels::decibelsToGain (6.0f)) < 0.01f,
                           "Gain is applied before the meter (" + String (l, 3) + ")");
                    m.setRecGainDb (0.0f);
                    m.setRecSource (before);
                }
                editor->keyPressed (KeyPress ('g', {}, 'g'));
                editor->keyPressed (KeyPress ('h', {}, 'h'));
                check (editor->getHelp().isVisible(), "H opens the help");
                snapshot ("help.png");
                editor->keyStateChanged (false);   // the last Esc was released
                editor->keyPressed (KeyPress (KeyPress::escapeKey));
                check (! editor->getHelp().isVisible() && m.isPlaying(), "Esc closes it (and only that)");
                {
                    // Esc never stops the sound: one press, one step back (ixi guide §3)
                    auto esc = [&] { editor->keyStateChanged (false); editor->keyPressed (KeyPress (KeyPress::escapeKey)); };
                    m.setSelection ({ 1, 2 });
                    m.pickUpMic();
                    esc();
                    check (! m.micCarried && m.selected.size() == 2, "Esc puts a carried microphone down, and only that");
                    editor->keyPressed (KeyPress (KeyPress::escapeKey));   // auto-repeat of the held key
                    check (m.selected.size() == 2, "held down it does not go on to the next step");
                    const auto from = m.boxes[1];
                    const auto at = field.toPx (from.x, from.y);
                    field.mouseDown (mouseAt (field, at));
                    esc();
                    check (m.selected.size() == 2 && ! field.cancelDrag(), "Esc cancels a drag and keeps the selection");
                    esc();
                    check (m.selected.empty(), "Esc again: none selected");
                    for (int k = 0; k < 4; ++k) esc();
                    check (m.isPlaying(), "and again: the sound goes on");
                    editor->keyStateChanged (false);
                }
                m.setPlaying (false);
                render (4, *proc);
                const float rms = render (4, *proc);
                check (rms < 1.0e-6f, "stopped: silence after the 30 ms fade (rms " + String (rms, 7) + ")");
                m.setPlaying (true);
                step = 200; return;
            }
            // ---- background image (ixi guide §3): linked like the samples, loaded in the background
            case 200:
            {
                Image big (Image::RGB, 2400, 1200, true);
                { Graphics gi (big); gi.fillAll (Colour (0xffff0000)); gi.setColour (Colours::blue); gi.fillRect (1200, 0, 1200, 1200); }
                const File png = dir.getChildFile ("score.png");
                { png.deleteFile(); FileOutputStream os (png); PNGImageFormat().writeImageToStream (big, os); }
                dir.getChildFile ("broken.jpg").replaceWithText ("not an image");
                m.loadBackgroundImage (png);
                ++step; return;
            }
            case 201:
            {
                if (! waitFor (! m.isImageLoading(), "image load")) return;
                check (m.bgImage.isValid() && m.bgImage.name == "score.png", "a PNG becomes the background image");
                check (m.bgImage.image.getWidth() <= 2400 && m.bgImage.data.isEmpty(), "kept in memory, no copy of its data");
                check (std::abs (m.bgImage.amount - 0.35f) < 1e-6f && ! m.bgImage.crop, "Amount 35 %, Fit Stretch");
                m.loadBackgroundImage (dir.getChildFile ("broken.jpg"));
                ++step; return;
            }
            case 202:
            {
                if (! waitFor (! m.isImageLoading(), "broken image")) return;
                check (m.bgImage.isValid() && m.bgImage.name == "score.png", "an unreadable file: the image there stays");
                check (toasts.error && toasts.last.contains ("broken.jpg") && editor->getToast().isError(), "and a red toast says so: " + toasts.last);
                snapshot ("toast_error.png", 2.0f);
                m.guidesVisible = false;
                m.setImageAmount (1.0f);
                auto shot = field.createComponentSnapshot (field.getLocalBounds());
                const auto left = shot.getPixelAt (4, field.getHeight() - 4), right = shot.getPixelAt (field.getWidth() - 4, field.getHeight() - 4);
                check (left.getRed() > 200 && left.getBlue() < 60 && right.getBlue() > 200 && right.getRed() < 60,
                       "the field shows the image, stretched (left red, right blue)");
                m.setImageAmount (0.35f);
                const var sj = m.toSessionJson();
                const var im = sj["settings"]["image"];
                check (im["path"].toString() == dir.getChildFile ("score.png").getFullPathName() && im["data"].isVoid()
                       && im["fit"].toString() == "stretch", "the session links it: { path, name, amount, fit }, no data");
                imageSession = sj;
                // not found: the plain colour, the link stays
                auto lost = JSON::parse (JSON::toString (sj));
                lost["settings"]["image"].getDynamicObject()->setProperty ("path", dir.getChildFile ("gone/score-old.png").getFullPathName());
                lost["settings"]["image"].getDynamicObject()->setProperty ("name", "score-old.png");
                m.applySessionJson (lost, {});
                check (! m.bgImage.isValid() && m.bgImage.name == "score-old.png"
                       && m.toSessionJson()["settings"]["image"]["name"].toString() == "score-old.png",
                       "not found: no image, the link stays in the session");
                // an old session with a copy inside still opens, and keeps it
                Image small (Image::RGB, 8, 8, true);
                { Graphics gs (small); gs.fillAll (Colours::green); }
                MemoryOutputStream mo;
                PNGImageFormat().writeImageToStream (small, mo);
                auto old = JSON::parse (JSON::toString (sj));
                auto* oi = old["settings"]["image"].getDynamicObject();
                oi->removeProperty ("path");
                oi->setProperty ("name", "old.png");
                oi->setProperty ("data", "data:image/png;base64," + Base64::toBase64 (mo.getData(), mo.getDataSize()));
                m.applySessionJson (old, {});
                step = 204; return;
            }
            case 204:
            {
                if (! waitFor (! m.isImageLoading(), "image inside a session")) return;
                const var sj = imageSession;
                check (m.bgImage.isValid() && m.toSessionJson()["settings"]["image"]["data"].toString().startsWith ("data:image/png"),
                       "an old session with the image inside opens and keeps it");
                m.resetToDefault();
                check (! m.bgImage.hasLink(), "reset to default removes it");
                m.applySessionJson (sj, {});
                step = 203; return;
            }
            case 203:
            {
                if (! waitFor (! m.isImageLoading() && m.bgImage.isValid(), "session image")) return;
                check (m.bgImage.name == "score.png", "a session brings its image back");
                field.repaint();
                snapshot ("background_image.png");
                step = 3; return;
            }
            case 3:
            {
                // ---- Auto move: the microphone wanders; it cannot be picked up meanwhile
                const auto before = m.micPosition();
                editor->keyPressed (KeyPress ('a', {}, 'a'));
                check (m.flag ("autoMove"), "A: auto move on");
                render (200, *proc);   // ~2 s
                const auto after = m.micPosition();
                check (after.getDistanceFrom (before) > 0.05f, "the microphone moved by itself");
                const auto mp = field.toPx (after.x, after.y);
                field.mouseDown (mouseAt (field, mp));
                field.mouseUp (mouseAt (field, mp));
                check (! m.micCarried, "it cannot be picked up while it moves");
                editor->keyPressed (KeyPress ('a', {}, 'a'));
                render (2, *proc);
                check (! m.flag ("autoMove"), "A again: off");
                const auto stay = m.micPosition();
                render (50, *proc);
                check (m.micPosition().getDistanceFrom (stay) < 1.0e-6f, "off: it stays where it wandered to");
                ++step; return;
            }
            case 4:
            {
                // ---- mouse: carry the microphone
                m.centreMic();
                m.clearSelection();
                const auto c = field.toPx (0.5f, 0.5f);
                // nothing at the very centre? (the boxes are around it)
                check (field.boxAt (c) < 0 && field.isOnMic (c), "the microphone is at the centre");
                field.mouseDown (mouseAt (field, c));
                field.mouseUp (mouseAt (field, c));
                check (m.micCarried, "click on the microphone picks it up");
                field.mouseMove (mouseAt (field, field.toPx (0.1f, 0.9f)));
                check (m.micPosition().getDistanceFrom ({ 0.1f, 0.9f }) < 0.01f, "carried: it follows the mouse");
                m.setParam ("range", MIN_RANGE);
                render (40, *proc);
                check (m.sounding() == 0, "far from the boxes: nothing sounds");
                m.setParam ("range", 180.0f);
                snapshot ("editor_carry.png");
                // auto move while carried: put down first (fixes ORIGINAL.md §6.14)
                m.setAutoMove (true);
                check (! m.micCarried, "Auto move puts a carried microphone down");
                m.setAutoMove (false);
                m.pickUpMic();
                field.mouseMove (mouseAt (field, field.toPx (0.3f, 0.3f)));
                field.mouseDown (mouseAt (field, field.toPx (0.3f, 0.3f)));
                field.mouseUp (mouseAt (field, field.toPx (0.3f, 0.3f)));
                check (! m.micCarried && m.micPosition().getDistanceFrom ({ 0.3f, 0.3f }) < 0.01f, "click on empty space puts it down there");
                m.centreMic();

                // ---- boxes: click selects, drag moves the group (clamped), double-click mutes, right click opens the menu
                const auto b3 = field.toPx (m.boxes[3].x, m.boxes[3].y);
                field.mouseDown (mouseAt (field, b3));
                field.mouseUp (mouseAt (field, b3));
                check (m.selected == std::set<int> { 3 }, "click selects a box");
                check (m.order.back() == 3, "the clicked box goes on top");
                m.setSelection ({ 3, 4 });
                const float x4 = m.boxes[4].x;
                field.mouseDown (mouseAt (field, b3));
                const auto pos = field.draggedPositions ({ 5000.0f, 0.0f });   // far to the right
                field.mouseUp (mouseAt (field, b3));
                bool clamped = pos.size() == 2;
                for (auto& [i, p] : pos) clamped &= p.x <= 1.0f;
                float x4n = x4;
                for (auto& [i, p] : pos) if (i == 4) x4n = p.x;
                float x3n = 0;
                for (auto& [i, p] : pos) if (i == 3) x3n = p.x;
                check (clamped && std::abs ((x3n - m.boxes[3].x) - (x4n - x4)) < 1e-5f, "a dragged group stops at the edge, together");
                const auto b2 = field.toPx (m.boxes[2].x, m.boxes[2].y);
                field.mouseDoubleClick (mouseAt (field, b2));
                check (m.boxes[2].mute, "double-click mutes");
                field.mouseDoubleClick (mouseAt (field, b2));
                check (! m.boxes[2].mute, "double-click again unmutes");
                {
                    // ---- the right button opens the box's menu, at mouse up (ixi guide §3)
                    const auto right = ModifierKeys (ModifierKeys::rightButtonModifier);
                    field.mouseDown (mouseAt (field, b2, right));
                    check (! m.boxes[2].mute && m.selected.count (2) == 0, "right button down: nothing yet");
                    field.mouseUp (mouseAt (field, b2, right));
                    check (m.selected == std::set<int> { 2 } && PopupMenu::dismissAllActiveMenus(), "right click: the menu, on that box");
                    StringArray texts;
                    const auto menu = field.boxMenu (2);
                    for (PopupMenu::MenuItemIterator it (menu); it.next();) if (! it.getItem().isSeparator) texts.add (it.getItem().text);
                    check (texts.joinIntoString ("|") == String (CharPointer_UTF8 ("Box 3|mute|import sound\xe2\x80\xa6|sound|lock pan|lock pitch|stop")), "its items: " + texts.joinIntoString ("|"));
                    m.setSelection ({ 2, 3 });
                    using F = FieldComponent;
                    field.boxMenuChosen (2, F::itemMute, true);
                    check (m.boxes[2].mute && m.boxes[3].mute && ! m.boxes[1].mute, "menu: mute acts on the selected boxes");
                    field.boxMenuChosen (2, F::itemMute, true);
                    const int old2 = m.boxes[2].sampleId, old3 = m.boxes[3].sampleId;
                    field.boxMenuChosen (2, F::itemSound + 1, true);
                    check (m.boxes[2].sampleId == m.library[1]->id && m.boxes[3].sampleId == m.library[1]->id && ! m.boxes[2].mute, "menu: sound");
                    m.boxes[2].sampleId = old2; m.boxes[3].sampleId = old3;
                    m.pushAll();
                    field.boxMenuChosen (2, F::itemPlay, false);
                    check (m.isPlaying(), "menu: stop / play only if the state is the one it showed");
                    field.boxMenuChosen (2, F::itemPlay, true);
                    check (! m.isPlaying(), "menu: stop");
                    m.setPlaying (true);
                }
                {
                    // ---- lock pan / pitch, as Lauki
                    using F = FieldComponent;
                    using MT = MultiToggle;
                    auto& lock = editor->getInspector().content.lockToggle;
                    auto press = [&] (int i) { lock.mouseDown (mouseAt (lock, lock.part (i).getCentre())); };
                    auto ticks = [&]
                    {
                        String t;
                        const auto menu = field.boxMenu (2);
                        for (PopupMenu::MenuItemIterator it (menu); it.next();)
                            if (it.getItem().text.startsWith ("lock")) t << (it.getItem().isTicked ? "1" : "0");
                        return t;
                    };
                    const auto was2 = m.boxes[2], was3 = m.boxes[3];
                    auto same = [] (float a, float b) { return std::abs (a - b) < 1.0e-6f; };
                    m.setSelection ({ 2, 3 });
                    check (lock.get (0) == MT::Off && lock.get (1) == MT::Off && ticks() == "00", "lock: off at first");
                    m.boxes[2].lockPan = true;
                    m.notifySelection();
                    check (lock.get (0) == MT::Mixed && lock.get (1) == MT::Off && ticks() == "00", "lock: on in some of the boxes");
                    field.boxMenuChosen (2, F::itemLockPan, true);
                    check (m.boxes[2].lockPan && m.boxes[3].lockPan && ! m.boxes[1].lockPan && ! m.boxes[2].lockPitch && lock.get (0) == MT::On && ticks() == "10",
                           "menu: lock pan, on the selected boxes");
                    m.nudgeSelected (0.05f, 0.05f);
                    check (same (m.boxes[2].x, was2.x) && same (m.boxes[3].x, was3.x) && m.boxes[2].y > was2.y && m.boxes[3].y > was3.y, "lock pan: the arrows only move them up and down");
                    m.moveBoxes ({ { 2, { was2.x, was2.y } }, { 3, { was3.x, was3.y } } });
                    press (0);
                    check (! m.boxes[2].lockPan && ! m.boxes[3].lockPan, "panel: PAN off");
                    press (1);
                    check (m.boxes[2].lockPitch && m.boxes[3].lockPitch && ! m.boxes[2].lockPan, "panel: PITCH on");
                    m.setParam ("pitchGrid", (float) PitchGrid::Scale);
                    m.boxes[3].lockPitch = false;
                    const auto from = field.toPx (was2.x, was2.y);
                    field.mouseDown (mouseAt (field, from));
                    const auto pos2 = field.draggedPositions ({ 30.0f, 5000.0f });   // far down: only box 4 gets there
                    field.mouseUp (mouseAt (field, from));
                    bool good = pos2.size() == 2;
                    for (auto& [i, at] : pos2) good &= i == 2 ? same (at.y, was2.y) && at.x > was2.x : at.y < 0.001f && at.x > was3.x;
                    check (good, "lock pitch: dragged only sideways (not to the grid either), and it does not stop the others");
                    m.setParam ("pitchGrid", 0.0f);
                    m.setSelection ({ 2, 3 });
                    m.setLockSelected (true, true);
                    m.setLockSelected (false, true);
                    m.nudgeSelected (0.05f, 0.05f);
                    check (same (m.boxes[2].x, was2.x) && same (m.boxes[2].y, was2.y), "both locked: it does not move");
                    m.boxes[3].lockPan = false;
                    m.boxes[1].lockPan = true;
                    m.notifyBoxes(); m.notifySelection();
                    const auto saved = m.toSessionJson();
                    field.repaint();
                    snapshot ("lock.png");
                    snapshot ("lock@2x.png", 2.0f);
                    m.clearSelection();
                    m.setLockSelected (true, false);
                    m.setLockSelected (false, false);
                    bool none = true;
                    for (auto& b : m.boxes) none &= ! b.lockPan && ! b.lockPitch;
                    check (none, "Lock with none selected: every box");
                    check (m.applySessionJson (saved, {}) && m.boxes[2].locked() && ! m.boxes[3].lockPan && m.boxes[3].lockPitch
                           && m.boxes[1].lockPan && ! m.boxes[1].lockPitch && ! m.boxes[4].lockPan, "the session keeps the locks");
                    m.clearSelection();
                    m.setLockSelected (true, false);
                    m.setLockSelected (false, false);
                    m.setPlaying (true);
                }
                {
                    // ---- Detune, of the selected boxes or of every box
                    auto& content = editor->getInspector().content;
                    auto& slider = content.detuneSlider;
                    auto near = [] (float x, float y) { return std::abs (x - y) < 1.0e-3f; };
                    m.clearSelection();
                    check (content.detuneText() == "off" && slider.getValue() <= 0, "detune: off at first");
                    m.setSelection ({ 2, 3 });
                    slider.setValue (30.0, sendNotificationSync);
                    check (near (m.boxes[2].detune, 0.3f) && near (m.boxes[3].detune, 0.3f) && m.boxes[1].detune <= 0
                           && near (proc->engine.boxes.detune[2].load(), 0.3f) && content.detuneText() == String::fromUTF8 ("\xc2\xb1") + "30 ct", "detune: of the selected boxes (" + content.detuneText() + ")");
                    snapshot ("detune@2x.png", 2.0f);
                    field.mouseMove (mouseAt (field, field.toPx (m.boxes[2].x, m.boxes[2].y)));
                    check (field.getTooltip().contains ("detune"), "detune: in the info tooltip");
                    m.clearSelection();
                    check (content.detuneText() == "mixed", "detune: different in some of the boxes");
                    const auto saved = m.toSessionJson();
                    check (near ((float) saved["boxes"][2]["detune"], 0.3f) && ! saved["boxes"][4].hasProperty ("detune"), "detune: in the session, in semitones as the other apps");
                    slider.setValue (100.0, sendNotificationSync);
                    bool every = true;
                    for (auto& x : m.boxes) every &= near (x.detune, 1.0f);
                    check (every, "detune: none selected, every box");
                    check (m.applySessionJson (saved, {}) && near (m.boxes[2].detune, 0.3f) && m.boxes[4].detune <= 0 && proc->engine.boxes.detune[4].load() <= 0, "the session keeps the detune, and a box without it has none");
                    m.clearSelection();
                    m.setDetuneSelected (0);
                    check (content.detuneText() == "off" && ! JSON::toString (m.toSessionJson()).contains ("detune"), "detune: off is not written");
                    m.setPlaying (true);
                }
                {
                    // ---- the right button dragged: the sound of a box goes to another one (ixi guide §3)
                    const auto right = ModifierKeys (ModifierKeys::rightButtonModifier);
                    auto at = [&] (int i) { return field.toPx (m.boxes[(size_t) i].x, m.boxes[(size_t) i].y); };
                    const int a = m.library[0]->id, b = m.library[1]->id;
                    for (auto& x : m.boxes) { x.sampleId = a; x.pending.reset(); }
                    m.boxes[2].sampleId = b;
                    m.pushAll();
                    m.setSelection ({ 8 });
                    const auto place = m.boxes[4];
                    // dragSound: mouseDrag asks the real mouse for its buttons, and here there is none
                    auto dragTo = [&] (int from, Point<float> to, bool release)
                    {
                        field.mouseDown (mouseAt (field, at (from), right));
                        field.dragSound (to);
                        if (release) field.mouseUp (mouseAt (field, to, right));
                    };
                    dragTo (2, at (4), false);
                    check (field.isDraggingSound() && m.selected == std::set<int> { 8 }, "right drag: it is a sound drag, and selects nothing");
                    field.repaint();
                    snapshot ("copy_sound.png");
                    snapshot ("copy_sound@2x.png", 2.0f);
                    check (field.cancelDrag() && ! field.isDraggingSound(), "Esc cancels it");
                    field.mouseUp (mouseAt (field, at (4), right));
                    check (m.boxes[4].sampleId == a, "cancelled: nothing copied");
                    const int windows = Desktop::getInstance().getNumComponents();   // the menu of the test before may still be closing
                    dragTo (2, at (4), true);
                    check (m.boxes[4].sampleId == b && m.boxes[8].sampleId == a && m.selected == std::set<int> { 8 }
                           && std::abs (m.boxes[4].x - place.x) + std::abs (m.boxes[4].y - place.y) < 1.0e-6f, "right drag to another box: only that one gets the sound, and stays in its place");
                    check (Desktop::getInstance().getNumComponents() == windows, "a drag opens no menu");
                    m.setSelection ({ 2, 7, 8, 9 });
                    dragTo (2, at (8), true);
                    check (m.boxes[7].sampleId == b && m.boxes[8].sampleId == b && m.boxes[9].sampleId == b && m.boxes[1].sampleId == a, "to a selected box: every selected one gets it");
                    dragTo (0, { 3.0f, 3.0f }, true);
                    dragTo (0, at (0) + Point<float> (6.0f, 0.0f), true);
                    int bs = 0;
                    for (auto& x : m.boxes) bs += x.sampleId == b ? 1 : 0;
                    check (bs == 5, "to empty space or to itself: nothing");
                    m.boxes[0].sampleId = 0;
                    m.boxChanged (m.boxes[0]);
                    // with Shift, copy all: its detune too
                    m.clearSelection();
                    m.boxes[2].detune = 0.25f;
                    m.boxes[2].mute = m.boxes[2].lockPan = true;
                    dragTo (2, at (5), true);
                    check (m.boxes[5].sampleId == b && m.boxes[5].detune <= 0, "right drag: only the sound, not the detune");
                    m.boxes[6].mute = false;
                    field.mouseDown (mouseAt (field, at (2), right));
                    field.dragSound (at (6), true);
                    field.repaint();
                    snapshot ("copy_all@2x.png", 2.0f);
                    field.mouseUp (mouseAt (field, at (6), right));
                    check (m.boxes[6].sampleId == b && std::abs (m.boxes[6].detune - 0.25f) < 1.0e-6f && ! m.boxes[6].mute && ! m.boxes[6].lockPan, "with Shift: the sound and the detune, not the mute or the locks");
                    field.mouseDown (mouseAt (field, at (2), right));
                    field.dragSound (at (7), true);
                    field.dragSound (at (7), false);
                    field.mouseUp (mouseAt (field, at (7), right));
                    check (m.boxes[7].detune <= 0, "Shift released before the button: copy sound, as the label says");
                    m.boxes[2].mute = m.boxes[2].lockPan = false;
                    for (auto& x : m.boxes) x.detune = 0;
                    dragTo (0, at (1), true);
                    check (m.boxes[1].sampleId == 0, "from a box with no sound: copy all, so the other one has none either (ixi guide)");
                    for (auto& x : m.boxes) x.sampleId = a;
                    m.pushAll();
                    m.clearSelection();
                }
                field.mouseMove (mouseAt (field, b2));
                check (field.getTooltip().contains ("Box 3") && field.getTooltip().contains ("music_box"), "tooltip: box and sound");
                ++step; return;
            }
            case 5:
            {
                // ---- session round trip
                m.selectOnly (7);
                m.boxes[7].sampleId = m.library[1]->id;   // tone on box 8
                m.boxChanged (m.boxes[7]);
                m.toggleMute (9);
                m.setMic (0.4f, 0.6f);
                m.setParam ("mode", 0.0f);
                render (10, *proc);
                savedSession = m.toSessionJson();
                std::vector<Point<float>> pos;
                for (auto& b : m.boxes) pos.push_back ({ b.x, b.y });
                m.newSession();
                render (2, *proc);
                bool grid = true, empty = true;
                for (auto& b : m.boxes)
                {
                    const auto g = gridPosition (b.index, m.aspect.load());
                    grid &= std::abs (b.x - g.x) < 1e-5f && std::abs (b.y - g.y) < 1e-5f;
                    empty &= b.sampleId == 0;
                }
                check (grid && empty && m.library.size() == 2, "new session: boxes in the grid, no samples on them, library kept");
                check (m.micPosition().getDistanceFrom ({ 0.5f, 0.5f }) < 1.0e-6f && (int) m.param ("mode") == kDefaultMode, "new session: mic centred, defaults");
                check (m.isPlaying(), "new session does not stop play");
                check (m.applySessionJson (savedSession, {}), "session applies");
                bool same = true;
                for (auto& b : m.boxes) same &= std::abs (b.x - pos[(size_t) b.index].x) < 1e-3f;
                check (same, "the boxes at the same places");
                check (m.boxes[7].sampleId == m.library[1]->id && m.boxes[0].sampleId == m.library[0]->id, "each box its sample");
                check (m.boxes[9].mute && ! m.boxes[8].mute, "mute restored");
                check (m.micPosition().getDistanceFrom ({ 0.4f, 0.6f }) < 1e-3f, "microphone restored");
                check ((int) m.param ("mode") == 0, "mode restored");
                check (m.selected == std::set<int> { 7 }, "selection restored");
                // another app's session is refused
                auto* other = new DynamicObject();
                other->setProperty ("app", "SpinDrum");
                other->setProperty ("boxes", Array<var>());
                check (! m.store.isSessionObject (var (other)), "a SpinDrum session is refused");
                // a session file next to its sample (moved) + openFiles
                auto moved = dir.getChildFile ("moved");
                moved.createDirectory();
                tone.copyFileTo (moved.getChildFile ("tone.wav"));
                auto obj = JSON::parse (JSON::toString (savedSession));
                if (auto* arr = obj["samples"].getArray())
                    for (auto& s : *arr)
                        if (s["name"].toString() == "tone.wav") s.getDynamicObject()->setProperty ("path", "/nowhere/tone.wav");
                sessFile = moved.getChildFile ("stocksynth-test.json");
                sessFile.replaceWithText (JSON::toString (obj));
                m.deleteAllSamples();
                editor->openFiles ({ sessFile });
                ++step; return;
            }
            case 6:
            {
                render (1, *proc);
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "session samples load")) return;
                check (m.store.sessions.count ("stocksynth-test.json") == 1 && m.store.selected == "stocksynth-test.json",
                       "dropped session in the menu and selected");
                bool linked = true;
                for (auto& b : m.boxes) linked &= b.sampleId > 0 && ! b.pending;
                check (linked, "every box linked to its sample");
                bool movedFound = false;
                for (auto& it : m.library)
                {
                    const File f (it->path);
                    movedFound |= f.getFileName() == "tone.wav" && f.getParentDirectory().getFileName() == "moved";
                }
                check (movedFound, "a sample that moved is found next to the session file");
                // ---- plugin state round trip
                m.setParam ("range", 200.0f);
                m.background = Colour (0xff334455);
                m.foldedCards = 4;
                m.recorder.gainDb[(size_t) RecSource::InputPlusOutput] = -4.5f;
                {
                    // two sessions of the list with the same image: the state keeps it once
                    const ScopedLock sl (m.store.lock);
                    m.store.sessions["img-a.json"] = { File(), JSON::parse (JSON::toString (imageSession)) };
                    m.store.sessions["img-b.json"] = { File(), JSON::parse (JSON::toString (imageSession)) };
                }
                m.bgImage.path = dir.getChildFile ("score.png").getFullPathName();   // the link is what the state keeps
                m.bgImage.name = "score.png";
                proc->getStateInformation (state);
                {
                    const auto stXml = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
                    const String st = stXml != nullptr ? stXml->toString() : String();
                    check (st.contains ("score.png") && ! st.contains ("data:image"), "the plugin state links the image, no data");
                }
                m.foldedCards = 1 | 2;
                proc2 = std::make_unique<StockSynthProcessor>();
                proc2->prepareToPlay (44100, 256);
                proc2->setStateInformation (state.getData(), (int) state.getSize());
                ++step; return;
            }
            case 7:
            {
                auto& m2 = proc2->model;
                if (! waitFor (m2.library.size() == 2 && ! m2.isLoading(), "state samples load")) return;
                check (std::abs (m2.param ("range") - 200.0f) < 0.01f, "state: range");
                check (m2.isPlaying(), "state: play");
                check (m2.background == Colour (0xff334455), "state: background");
                check (m2.foldedCards == 4, "state: the folded cards");
                check (std::abs (m2.recorder.gainDb[(size_t) RecSource::InputPlusOutput].load() + 4.5f) < 1e-4f, "state: SAMPLING Gain per source");
                check (m2.store.sessions.count ("stocksynth-test.json") == 1, "state: the session menu");
                check (m2.bgImage.name == "score.png" && m2.bgImage.path == dir.getChildFile ("score.png").getFullPathName(),
                       "state: the background image (linked)");
                check (m2.store.sessions.count ("img-b.json") == 1
                       && m2.store.sessions["img-b.json"].data["settings"]["image"]["name"].toString() == "score.png",
                       "state: the sessions of the list keep their link");
                check (m2.micPosition().getDistanceFrom (m.micPosition()) < 1e-3f, "state: microphone");
                bool samples = true;
                for (int i = 0; i < NUM_BOXES; ++i)
                {
                    const auto* a = m.getSample (m.boxes[(size_t) i].sampleId);
                    const auto* b = m2.getSample (m2.boxes[(size_t) i].sampleId);
                    samples &= a != nullptr && b != nullptr && a->name == b->name
                               && std::abs (m.boxes[(size_t) i].x - m2.boxes[(size_t) i].x) < 1e-3f;
                }
                check (samples, "state: each box's place and sample");
                AudioBuffer<float> b2 (2, 256);
                double sum = 0;
                for (int k = 0; k < 200; ++k) { b2.clear(); proc2->processBlock (b2, midi); for (int i = 0; i < 256; ++i) sum += std::abs (b2.getSample (0, i)); }
                check (sum > 1.0, "state: the restored boxes play");
                proc2.reset();
                step = 70; return;
            }
            // ---- the state from a host thread (TimedMessageLock.h)
            case 70:
            {
                proc4 = std::make_unique<StockSynthProcessor>();
                proc4->prepareToPlay (48000, 512);
                auto& m4 = proc4->model;
                std::thread ([&] { proc4->setStateInformation (state.getData(), (int) state.getSize()); }).join();   // this thread is busy: it waits
                check (std::abs (m4.param ("range") - 200.0f) > 1.0f && std::abs (fromHost() - 200.0f) < 0.01f,
                       "state from a host thread, not applied yet: getState already gives it");
                // a host that asks while it is being applied
                asker.ask = [this] { return fromHost(); };
                m4.addListener (&asker);
                step = 700; return;
            }
            case 700:
            {
                if (! waitFor (asker.got > 0, "the state is applied")) return;
                auto& m4 = proc4->model;
                const float during = asker.got;
                m4.removeListener (&asker);
                check (std::abs (during - 200.0f) < 0.01f, "and while it is being applied (range " + String (during) + ")");
                check (std::abs (m4.param ("range") - 200.0f) < 0.01f && std::abs (fromHost() - 200.0f) < 0.01f, "applied: the same");
                m4.setParam ("range", 90.0f);
                Thread::sleep (1);
                MemoryBlock now;
                proc4->getStateInformation (now);
                check (std::abs (rangeIn (now) - 90.0f) < 0.01f, "after that, getState gives the changes made since");
                // the same with the state given on the message thread (SYNC row 32)
                proc4->setStateInformation (now.getData(), (int) now.getSize());   // so that the cache says 90
                asker.got = 0;
                m4.addListener (&asker);
                proc4->setStateInformation (state.getData(), (int) state.getSize());
                m4.removeListener (&asker);
                check (std::abs (asker.got - 200.0f) < 0.01f, "given on the message thread: also while it is being applied (range " + String (asker.got) + ")");
                m4.setParam ("range", 90.0f);
                // set / get many times from a thread, the sound on another, the editor on this one
                editor4.reset (static_cast<StockSynthEditor*> (proc4->createEditor()));
                editor4->setSize (1000, 700);
                editor4->addToDesktop (0);
                editor4->setVisible (true);
                hostRounds = 0;
                audioStop = false;
                hostThread = std::thread ([this]
                {
                    for (int i = 0; i < 300; ++i)
                    {
                        MemoryBlock mb;
                        if (i % 3 == 0) proc4->setStateInformation (state.getData(), (int) state.getSize());
                        else proc4->getStateInformation (mb);
                        ++hostRounds;
                    }
                });
                audioThread = std::thread ([this]
                {
                    AudioBuffer<float> b (2, 512);
                    MidiBuffer noMidi;
                    while (! audioStop) { b.clear(); proc4->processBlock (b, noMidi); Thread::sleep (2); }
                });
                step = 71; return;
            }
            case 71:
            {
                if (hostRounds < 300 && ++hostTicks < 3000) return;
                check (hostRounds == 300, "300 states set and read from a host thread with the editor open (" + String (hostTicks * 20) + " ms)");
                hostThread.join();
                audioStop = true;
                audioThread.join();
                editor4.reset();
                proc4.reset();
                ++step; return;
            }
            // ---- the limiter at the output (ixi guide §6)
            case 72:
            {
                const auto before = m.toSessionJson();
                const int id = m.library[0]->id;
                m.setPlaying (true);
                m.setParam ("masterVolume", 6.0f);
                m.centreMic();
                for (auto& b : m.boxes) { b.sampleId = id; b.mute = false; m.boxChanged (b); }
                std::vector<std::pair<int, Point<float>>> to;
                for (int i = 0; i < NUM_BOXES; ++i) to.push_back ({ i, { 0.5f, 0.5f } });
                m.moveBoxes (to);
                auto peakOf = [&] { float pk = 0; for (int k = 0; k < 60; ++k) { render (1, *proc); pk = std::max (pk, buf.getMagnitude (0, 512)); } return pk; };
                check (m.flag ("limiter") && proc->getLatencySamples() == ixi::Limiter::latency (48000), "the limiter is on by default, 3 ms late");
                m.setParam ("limiter", 0.0f);
                peakOf();
                const float off = peakOf();
                check (off > 1.5f && proc->getLatencySamples() == ixi::Limiter::latency (48000), "off: 16 boxes together go over 0 dBFS (" + String (off, 2) + ")");
                check (! (bool) m.toSessionJson()["settings"]["limiter"], "the session says off");
                MemoryBlock offState;
                proc->getStateInformation (offState);
                m.setParam ("limiter", 1.0f);
                peakOf();
                float l = 0, r = 0;
                m.takePeaks (l, r);
                File out;
                String err;
                proc->startRecording (out, err);
                const float on = peakOf();
                proc->stopRecording();
                m.takePeaks (l, r);
                check (on <= 1.0001f && on > 0.5f, "on: the output stays at 0 dBFS (" + String (on, 4) + ")");
                check (std::abs (std::max (l, r) - on) < 1e-6f, "the meters show what comes out");
                {
                    // ---- how much it turns down, next to its name
                    auto& content = editor->getInspector().content;
                    auto reading = [&]() -> String
                    {
                        content.tick();
                        for (auto* c : content.getChildren())
                            if (auto* b = dynamic_cast<ixi::ui::Badge*> (c); b != nullptr && b->isVisible() && b->getTooltip().startsWith ("The limiter is working")) return b->getText();
                        return {};
                    };
                    const String said = reading(), wanted = String (-Decibels::gainToDecibels (off), 1) + " dB";
                    check (said.isNotEmpty() && std::abs (said.getFloatValue() - wanted.getFloatValue()) < 1.0f, "the panel says how much the limiter takes off: " + said + " (" + wanted + ")");
                    snapshot ("limiter@2x.png", 2.0f);
                    m.setParam ("limiter", 0.0f);
                    render (300, *proc);                      // ~1 s: it gives the volume back
                    content.tick();
                    Thread::sleep (1050);
                    peakOf();
                    check (reading().isEmpty(), "limiter off: nothing next to its name");
                    m.setParam ("limiter", 1.0f);
                    peakOf();                                 // loud, with the limiter at work
                    content.tick();
                    const float vol = m.param ("masterVolume");
                    m.setParam ("masterVolume", -30.0f);
                    peakOf();                                 // the last loud moments
                    content.tick();
                    Thread::sleep (1050);
                    render (4, *proc);
                    const float early = reading().getFloatValue();
                    render (2500, *proc);                     // ~27 s: it comes back slowly, and the label says so
                    content.tick();
                    Thread::sleep (1050);
                    check (early < -1.0f && early > said.getFloatValue(), "after the loud part it comes back slowly, and it is seen (" + String (early, 1) + " dB)");
                    check (reading().isEmpty(), "under 0 dB: nothing either");
                    m.setParam ("masterVolume", vol);
                    peakOf();
                }
                {
                    std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (out.createInputStream().release(), true));
                    AudioBuffer<float> w (2, 60 * 512);
                    const bool read = rd != nullptr && rd->read (&w, 0, w.getNumSamples(), 0, true, true);
                    check (read && std::abs (w.getMagnitude (0, w.getNumSamples()) - on) < 1e-3f, "Rec WAV records after the limiter");
                }
                // off comes back with the state; a state or a session from before it: on
                proc->setStateInformation (offState.getData(), (int) offState.getSize());
                check (! m.flag ("limiter"), "off comes back with the plugin state");
                {
                    auto root = ValueTree::fromXml (*AudioProcessor::getXmlFromBinary (offState.getData(), (int) offState.getSize()));
                    auto ps = root.getChildWithName ("PARAMS");
                    ps.removeChild (ps.getChildWithProperty ("id", "limiter"), nullptr);
                    MemoryBlock old;
                    AudioProcessor::copyXmlToBinary (*root.createXml(), old);
                    proc->setStateInformation (old.getData(), (int) old.getSize());
                    check (m.flag ("limiter"), "a state from before the limiter: on");
                }
                m.setParam ("limiter", 0.0f);
                auto oldSession = JSON::parse (JSON::toString (before));
                oldSession["settings"].getDynamicObject()->removeProperty ("limiter");
                m.applySessionJson (oldSession, {});
                check (m.flag ("limiter"), "a session from before the limiter: on");
                step = 80; return;
            }
            // ---- presets (guide §5): four sessions inside the app, without samples
            case 80:
            {
                proc4 = std::make_unique<StockSynthProcessor>();
                proc4->prepareToPlay (48000, 512);
                auto& m4 = proc4->model;
                m4.deleteAllSamples();   // nothing loaded
                m4.addListener (&toasts);
                check (m4.store.displayNames() == StringArray { "1 Calm", "2 Rhythm", "3 Melody", "4 Extreme" } && m4.store.selectedIndex() < 0,
                       "a new app: the four presets, none selected");
                bool clean = true, exact = true;
                for (int i = 0; i < 4; ++i)
                {
                    const var d = std::next (m4.store.sessions.begin(), i)->second.data;
                    const auto text = JSON::toString (d);
                    clean = clean && ! text.containsIgnoreCase ("\"sample") && ! text.contains ("\"activeSample\"") && ! text.contains ("\"path\"") && ! text.contains ("\"image\"");
                    m4.selectSession (i);
                    // saved again it says the same: nothing in the files is out of range or misspelt
                    const var now = m4.toSessionJson();
                    now["settings"].getDynamicObject()->removeProperty ("aspect");   // of the window, not of the preset
                    for (auto& p : now["settings"].getDynamicObject()->getProperties())
                    {
                        const bool same = p.value.isDouble() || p.value.isInt() ? std::abs ((double) p.value - (double) d["settings"][p.name]) < 1e-6
                                                                                : p.value == d["settings"][p.name];
                        if (! same) { exact = false; std::cout << "  differs: " << p.name.toString() << std::endl; }
                    }
                    exact = exact && now["settings"].getDynamicObject()->getProperties().size() == d["settings"].getDynamicObject()->getProperties().size()
                            && (bool) now["mic"]["autoMove"] == (bool) d["mic"]["autoMove"] && now["boxes"].size() == NUM_BOXES && d["boxes"].size() == NUM_BOXES;
                    m4.setParam ("autoMove", 0.0f);   // with it on the engine says where the microphone is
                    exact = exact && m4.micPosition().getDistanceFrom ({ (float) d["mic"]["x"], (float) d["mic"]["y"] }) < 1e-3f;
                    for (int k = 0; k < NUM_BOXES; ++k)
                    {
                        for (auto* key : { "x", "y", "mute" }) exact = exact && std::abs ((double) now["boxes"][k][key] - (double) d["boxes"][k][key]) < 1.0e-4;
                        // on the lines of its grid: what is seen is what sounds
                        const auto p = m4.engineParams();
                        const float y = m4.boxes[(size_t) k].y;
                        exact = exact && std::abs (m4.pitchOf (m4.boxes[(size_t) k]) - (p.pitchMin + (double) y * (p.pitchMax - p.pitchMin))) < 0.02;
                    }
                }
                check (clean, "the presets carry no samples, paths nor image");
                check (exact, "the presets apply exactly as written, each box on its grid");
                m4.selectSession (3);
                const auto msg = m4.selectSession (0);
                bool silent = true;
                for (auto& b : m4.boxes) silent = silent && b.sampleId == 0;
                check (silent && msg == "Preset \"1 Calm\" loaded. Load a sample to hear it." && ! m4.store.messageIsError, "nothing loaded: silent, and it says so: " + msg);
                check (! m4.isPlaying(), "a preset does not press Play");
                m4.selectOnly (2);   // even with a box selected, the first sound goes to all
                m4.importAudioFiles ({ musicBox });
                step = 81; return;
            }
            case 81:
            {
                auto& m4 = proc4->model;
                if (! waitFor (m4.library.size() == 1 && ! m4.isLoading(), "sample for the preset")) return;
                bool all = true;
                for (auto& b : m4.boxes) all = all && b.sampleId == m4.library[0]->id;
                check (all && toasts.last.contains ("on every box") && ! toasts.error, "the first sound goes to every box of the preset: " + toasts.last);
                pluck = dir.getChildFile ("pluck.wav");
                {
                    // half a second, percussive, full scale
                    AudioBuffer<float> b (1, 24000);
                    for (int i = 0; i < 24000; ++i)
                        b.setSample (0, i, std::exp (-(float) i / 5000.0f) * std::cos (MathConstants<float>::twoPi * 440.0f * (float) i / 48000.0f));
                    writeWav (pluck, b);
                }
                loud = writeSine (dir, "loud.wav", 48000, 1.0, 440, 1, 1.0f);
                m4.selected.clear();
                m4.importAudioFiles ({ loud, pluck });
                step = 82; return;
            }
            case 82:
            {
                auto& m4 = proc4->model;
                if (! waitFor (m4.library.size() == 3 && ! m4.isLoading(), "more samples")) return;
                auto idOf = [&] (const File& f) { for (auto& s : m4.library) if (s->path == f.getFullPathName()) return s->id; return 0; };
                const int music = idOf (musicBox), sine = idOf (loud), pl = idOf (pluck);
                m4.newSession();
                for (auto& b : m4.boxes) b.sampleId = b.index == 0 ? sine : b.index < 8 ? pl : 0;
                m4.pushAll();
                m4.setSampleForSelection (music);   // the current sound, to all...
                for (auto& b : m4.boxes) b.sampleId = b.index == 0 ? sine : b.index < 8 ? pl : 0;
                m4.pushAll();
                m4.bgImage.name = "mine.png"; m4.bgImage.path = "/nowhere/mine.png"; m4.bgImage.amount = 0.6f; m4.bgImage.crop = true;
                const auto msg = m4.selectSession (2);
                bool kept = true;
                for (auto& b : m4.boxes) kept = kept && b.sampleId == (b.index == 0 ? sine : b.index < 8 ? pl : music);
                check (kept && m4.library.size() == 3 && msg == "Preset \"3 Melody\" loaded.",
                       "a preset keeps the samples and the sound of each box; one without any takes the current one: " + msg);
                check (m4.bgImage.name == "mine.png" && std::abs (m4.bgImage.amount - 0.6f) < 0.001f && m4.bgImage.crop, "and the user's background image");
                {
                    // a normal session without them empties both, as before
                    auto own = JSON::parse (JSON::toString (m4.toSessionJson()));
                    own["settings"].getDynamicObject()->removeProperty ("image");
                    own.getDynamicObject()->setProperty ("samples", Array<var>());
                    m4.applySessionJson (own, {});
                    bool empty = ! m4.bgImage.hasLink();
                    for (auto& b : m4.boxes) empty = empty && b.sampleId == 0;
                    check (empty, "a saved session with no samples empties the boxes, as before");
                }
                m4.setPlaying (true);
                m4.selectSession (1);
                check (m4.isPlaying(), "a preset does not stop the sound");
                // the level, without the limiter: a sine at full scale, a short pluck and the music box, 20 s each
                for (int id : { sine, pl, music })
                    for (int i = 0; i < 4; ++i)
                    {
                        m4.setPlaying (false);
                        render (8, *proc4);
                        m4.selectSession (i);
                        check (m4.flag ("limiter"), "the limiter is on in a preset");
                        m4.setParam ("limiter", 0.0f);
                        for (auto& b : m4.boxes) b.sampleId = id;
                        m4.pushAll();
                        m4.setPlaying (true);
                        AudioBuffer<float> out (2, 48000 * 20);
                        int quiet = 0, blocks = 0;
                        for (int at = 0; at + 512 <= out.getNumSamples(); at += 512, ++blocks)
                        {
                            AudioBuffer<float> block (out.getArrayOfWritePointers(), 2, at, 512);
                            block.clear();
                            proc4->processBlock (block, midi);
                            quiet += block.getMagnitude (0, 512) < 0.003f ? 1 : 0;
                        }
                        const float peak = out.getMagnitude (0, out.getNumSamples());
                        const float rms = 0.5f * (out.getRMSLevel (0, 0, out.getNumSamples()) + out.getRMSLevel (1, 0, out.getNumSamples()));
                        const auto name = m4.store.displayNames()[i];
                        const String with = id == sine ? "sine" : id == pl ? "pluck" : "music_box";
                        check (peak > 0.02f && peak < 1.0f, "\"" + name + "\" with " + with + ": peak " + String (Decibels::gainToDecibels (peak), 1)
                                   + " dBFS, average " + String (Decibels::gainToDecibels (rms), 1) + ", silent " + String (100 * quiet / blocks) + " %");
                        if (shots != File()) writeWav (shots.getChildFile (name + " (" + with + ").wav"), out);
                    }
                // the menu in the plugin state: a removed one stays removed, and states from before the presets show them
                m4.store.remove (1);
                MemoryBlock mb;
                proc4->getStateInformation (mb);
                {
                    auto other = std::make_unique<StockSynthProcessor>();
                    other->setStateInformation (mb.getData(), (int) mb.getSize());
                    check (other->model.store.displayNames() == StringArray { "1 Calm", "3 Melody", "4 Extreme" }, "a removed preset stays removed");
                    auto old = m4.toValueTree();
                    old.removeProperty ("removedPresets", nullptr);
                    check (! old["sessions"].toString().contains ("Calm"), "the state does not carry the presets");
                    other->model.fromValueTree (old);
                    check (other->model.store.displayNames().size() == 4, "a state from before the presets shows the four");
                }
                if (shots != File())
                {
                    const auto mine = m.toSessionJson();
                    const bool playing = m.isPlaying();
                    m.setPlaying (true);
                    m.clearBackgroundImage();
                    for (int i = 0; i < 4; ++i)
                    {
                        m.selectSession (i);
                        render (150, *proc);
                        editor->getToast().setVisible (false);
                        snapshot ("preset_" + String (i + 1) + ".png");
                    }
                    m.applySessionJson (mine, {});
                    m.store.selected = {};
                    m.setPlaying (playing);
                }
                m4.removeListener (&toasts);
                proc4.reset();
                step = 8; return;
            }
            case 8:
            {
                // ---- delete a sample: its boxes go silent
                const int rid = m.library[0]->id;
                int users = 0;
                for (auto& b : m.boxes) users += b.sampleId == rid;
                m.deleteSample (rid);
                int still = 0;
                for (auto& b : m.boxes) still += b.sampleId == rid;
                check (users > 0 && still == 0 && m.library.size() == 1, "delete: removed, its boxes empty");
                render (20, *proc);
                // ---- the Sample menu gives a sample to the selection
                m.setSelection ({ 0, 1 });
                m.setSampleForSelection (m.library[0]->id);
                check (m.boxes[0].sampleId == m.library[0]->id && m.boxes[1].sampleId == m.library[0]->id, "Sample menu: to the selected boxes");
                ++step; return;
            }
            case 9:
            {
                // ---- SAMPLING the output: the recording goes to the selected box
                render (20, *proc);
                m.centreMic();
                for (auto& b : m.boxes) { b.sampleId = m.library[0]->id; m.boxChanged (b); }
                m.setRecSource (RecSource::Output);
                m.selectOnly (0);
                m.startRecorder();
                check (m.isRecorderActive(), "sampling starts");
                render (100, *proc);
                m.stopRecorder();
                ++step; return;
            }
            case 10:
            {
                if (! waitFor (m.library.size() == 2, "recording loaded")) return;
                check (m.library.back()->name == "rec-001", "recording rec-001 in the library");
                check (m.getSample (m.boxes[0].sampleId) != nullptr && m.getSample (m.boxes[0].sampleId)->name == "rec-001",
                       "and on the selected box");
                check (m.library.back()->duration > 0.9, "about 1 s long (" + String (m.library.back()->duration, 2) + ")");
                // ---- Rec WAV
                File out;
                String err;
                check (proc->startRecording (out, err), "Rec WAV starts " + err);
                render (40, *proc);
                check (proc->stopRecording(), "Rec WAV stop: something recorded");
                {
                    std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (out.createInputStream().release(), true));
                    check (rd != nullptr && rd->numChannels == 2 && rd->bitsPerSample == 24,
                           "Rec WAV: 24-bit stereo");
                    check (rd != nullptr && rd->lengthInSamples == 40 * 512 && proc->recordedFrames() == 40 * 512,
                           "Rec WAV: every frame written (" + String (proc->recordedFrames()) + ")");
                }
                // nothing processed between start and stop (engine suspended): no file, "Nothing was recorded."
                File empty;
                check (proc->startRecording (empty, err), "Rec WAV starts again");
                check (! proc->stopRecording() && ! empty.existsAsFile(), "Rec WAV with 0 frames: the file is deleted");
                // ---- layout: the whole panel fits at the default size
                const int need = editor->getInspector().content.idealHeight();
                check (need <= 960 - 44, "the panel fits without scrolling at 1280x960 (" + String (need) + " px)");
                // ---- a dark background: the microphone turns light grey
                m.background = Colour (0xff202020);
                m.notifySettings();
                snapshot ("editor_dark.png");
                m.background = DEFAULT_BACKGROUND;
                m.notifySettings();
                m.deleteAllSamples();
                render (4, *proc);
                ++step; return;
            }
            case 11:
            {
                // ---- drop a wav on the window with boxes playing, delete everything while it sounds
                render (4, *proc);
                m.newSession();
                editor->filesDropped ({ musicBox.getFullPathName() }, 300, 300);
                ++step; return;
            }
            case 12:
            {
                if (! waitFor (m.library.size() == 1 && ! m.isLoading(), "dropped sample load")) return;
                render (30, *proc);
                check (m.sounding() > 0, "dropped wav: the boxes play it");
                m.deleteAllSamples();
                render (30, *proc);
                (void) field.getTooltip();
                field.repaint();
                check (m.sounding() == 0, "deleted while sounding: silent, no crash");
                ++step; return;
            }
            case 13:
            {
                // ---- Robustness (Slicer's code review, ixi guide §6)
                // host bypass = silence, also with an input on the buffer
                for (int c = 0; c < buf.getNumChannels(); ++c)
                    for (int i = 0; i < buf.getNumSamples(); ++i) buf.setSample (c, i, 0.5f);
                proc->processBlockBypassed (buf, midi);
                check (buf.getMagnitude (0, buf.getNumSamples()) < 1.0e-9f, "bypass: silence (the input is not passed on)");
                // the SAMPLING recorder before prepare(): returns at once
                {
                    SampleRecorder r;
                    std::vector<float> x (256, 0.1f);
                    r.process (x.data(), x.data(), 256);
                    check (true, "SampleRecorder::process before prepare returns");
                }
                {
                    // stopping in the block in which it starts by itself: it stays stopped (ixi guide §6, SYNC row 29)
                    SampleRecorder r;
                    r.prepare (48000, 256);
                    r.source = (int) RecSource::Output;
                    r.thresholdDb = -20.0f;
                    std::atomic<bool> done { false };
                    std::atomic<int> blocks { 0 };
                    std::thread audio ([&]
                    {
                        std::vector<float> x (256, 0.5f);
                        while (! done) { r.process (x.data(), x.data(), 256); ++blocks; }
                    });
                    int stuck = 0;
                    Random rnd (1);
                    const File f = dir.getChildFile ("race.wav");
                    for (int i = 0; i < 1500; ++i)
                    {
                        String e;
                        r.start (f, e);
                        for (int k = rnd.nextInt (400); --k >= 0;) std::atomic_signal_fence (std::memory_order_seq_cst);
                        r.stop();
                        const int b0 = blocks;
                        while (blocks < b0 + 2) Thread::yield();
                        stuck += r.getState() != SampleRecorder::State::Idle ? 1 : 0;
                    }
                    done = true;
                    audio.join();
                    check (stuck == 0, "SAMPLING stopped while it starts by itself: stays stopped (" + String (stuck) + " of 1500)");
                }
                // R held: once
                m.recorder.thresholdDb = 0.0f;
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                check (m.isRecorderActive(), "R held down starts sampling once");
                editor->keyStateChanged (false);
                editor->keyPressed (KeyPress ('r', {}, 'r'));
                check (! m.isRecorderActive(), "R again stops it");
                m.recorder.thresholdDb = kRecThresholdOff;
                // mono output with a stereo input: channel 0 gets the downmix
                proc3 = std::make_unique<StockSynthProcessor>();
                AudioProcessor::BusesLayout lay;
                lay.inputBuses.add (AudioChannelSet::stereo());
                lay.outputBuses.add (AudioChannelSet::mono());
                check (proc3->setBusesLayout (lay), "stereo in, mono out accepted");
                proc3->prepareToPlay (48000, 512);
                proc3->model.deleteAllSamples();
                proc3->model.selectOnly (0);
                proc3->model.importAudioFiles ({ tone });
                // a file claiming more than 30 minutes is refused with a toast (1 kHz, 31 min: a small file)
                longFile = writeSine (dir, "long.wav", 1000, 31 * 60, 50, 1);
                libBefore = m.library.size();
                toasts.last = {};
                m.importAudioFiles ({ longFile });
                ++step; return;
            }
            case 14:
            {
                if (! waitFor (! m.isLoading() && ! proc3->model.isLoading() && proc3->model.library.size() == 1, "robustness loads")) return;
                check (m.library.size() == libBefore && toasts.error && toasts.last.contains ("longer than 30 minutes"),
                       "a file over 30 minutes is refused (" + toasts.last + ")");
                auto& m3 = proc3->model;
                m3.moveBoxes ({ { 0, { 1.0f, 0.5f } } });   // hard right: nothing on the left channel
                m3.setMic (0.92f, 0.5f);
                m3.setParam ("play", 1.0f);
                AudioBuffer<float> b3 (2, 512);
                double out0 = 0;
                bool inputLeaked = false;
                for (int k = 0; k < 40; ++k)
                {
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 512; ++i) b3.setSample (c, i, 0.25f);   // a constant input
                    proc3->processBlock (b3, midi);
                    if (k >= 20) out0 += b3.getRMSLevel (0, 0, 512);
                    for (int i = 0; i < 512 && ! inputLeaked; ++i) inputLeaked = std::abs (b3.getSample (1, i) - 0.25f) < 1.0e-6f;
                }
                check (out0 / 20 > 1.0e-3, "mono out: a hard-right box is heard on channel 0 (rms " + String (out0 / 20, 4) + ")");
                check (! inputLeaked, "the input is not left on the buffer");
                proc3.reset();
                longFile.deleteFile();
                ++step; return;
            }
            case 15:
            {
                // ---- the sample rate changes while recording: both files end there (ixi guide §6, SYNC row 32)
                m.recorder.source = (int) RecSource::Output;
                String err;
                check (proc->startRecording (rateFile, err), "Rec WAV on " + err);
                m.startRecorder();
                render (20, *proc);
                libBefore = m.library.size();
                proc->prepareToPlay (48000, 512);     // prepared again at the same rate: they go on
                render (20, *proc);
                check (proc->isRecording() && ! m.recorder.rateChanged(), "prepared again at the same rate: the recordings go on");
                proc->prepareToPlay (44100, 512);
                render (20, *proc);                   // before anybody is told
                toasts = {};
                ++step; return;
            }
            case 16:
            {
                if (! waitFor (! proc->isRecording() && m.library.size() == libBefore + 1 && ! m.isLoading(), "the rate changed: the recordings end")) return;
                check (! m.isRecorderActive(), "the sample rate changed: SAMPLING and Rec WAV end");
                check (toasts.error && toasts.last.contains ("sample rate changed"), "and it is told in red (" + toasts.last + ")");
                std::unique_ptr<AudioFormatReader> rd (WavAudioFormat().createReaderFor (rateFile.createInputStream().release(), true));
                check (rd != nullptr && (int) rd->sampleRate == 48000 && rd->lengthInSamples == 40 * 512, "Rec WAV: only what was played at its rate");
                rd.reset (WavAudioFormat().createReaderFor (File (m.library.back()->path).createInputStream().release(), true));
                check (rd != nullptr && (int) rd->sampleRate == 48000 && rd->lengthInSamples == 40 * 512, "SAMPLING: the same");
                // waiting for the threshold: nothing to save, and it ends too
                m.recorder.thresholdDb = 0.0f;
                m.startRecorder();
                render (4, *proc);
                proc->prepareToPlay (48000, 512);
                ++step; return;
            }
            case 17:
            {
                if (! waitFor (! m.isRecorderActive(), "the rate changed while waiting")) return;
                check (toasts.error && toasts.last.contains ("sample rate changed"), "also while waiting for Start at");
                m.recorder.thresholdDb = kRecThresholdOff;
                // ---- three things that made NaN in another app's engine (Clinamen): 0 Hz, a parameter that is NaN, a sample with huge values
                auto finite = [&] { for (int k = 0; k < 60; ++k) { render (1, *proc); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) if (! std::isfinite (buf.getSample (c, i))) return false; } return true; };
                m.deleteAllSamples();
                m.newSession();
                m.importAudioFiles ({ tone });
                proc->prepareToPlay (0, 512);
                check (finite(), "0 Hz: the output is finite");
                proc->prepareToPlay (48000, 512);
                for (const auto& d : PARAMS)
                {
                    auto* p = proc->apvts.getParameter (d.id);
                    p->setValueNotifyingHost (std::numeric_limits<float>::quiet_NaN());
                    const bool ok = finite();
                    p->setValueNotifyingHost (p->getDefaultValue());
                    if (! ok || ! finite()) check (false, String (d.id) + " NaN: the output is not finite");
                }
                {
                    const File f = dir.getChildFile ("huge.wav");
                    std::unique_ptr<OutputStream> os = std::make_unique<FileOutputStream> (f);
                    auto w = WavAudioFormat().createWriterFor (os, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (1).withBitsPerSample (32)
                                                                       .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint));
                    AudioBuffer<float> b (1, 24000);
                    for (int i = 0; i < 24000; ++i) b.setSample (0, i, (i / 50) % 2 == 0 ? 1.0e30f : -1.0e30f);
                    w->writeFromAudioSampleBuffer (b, 0, 24000);
                    w.reset();
                    m.importAudioFiles ({ f });
                }
                ++step; return;
            }
            case 18:
            {
                if (! waitFor (m.library.size() == 2 && ! m.isLoading(), "the loads of the NaN tests")) return;
                m.setPlaying (true);
                bool ok = true;
                float peak = 0;
                auto play = [&] (int blocks) { peak = 0; for (int k = 0; k < blocks; ++k) { render (1, *proc); for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) ok = ok && std::isfinite (buf.getSample (c, i)); peak = std::max (peak, buf.getMagnitude (0, 512)); } };
                play (100);
                check (ok, "a sample with values of 1e30: the output is finite (peak " + String (peak) + ")");
                m.deleteSample (m.library.back()->id);
                m.selectAll();
                m.setSampleForSelection (m.library.front()->id);
                play (400);                           // the change of sample, and the limiter begins to come back
                play (4000);
                check (ok && peak > 0.05f && peak <= 1.0001f, "and then a normal one sounds again (peak " + String (peak) + ")");
                m.setPlaying (false);
                cardsThatMove (editor->getInspector().content);
                step = 30; return;
            }
            // ---- a session in one file with its sounds (ixi guide §5)
            case 30:
            {
                const auto here = dir.getChildFile ("here");
                here.createDirectory();
                tone.copyFileTo (here.getChildFile ("rec-001.wav"));
                dir.getChildFile ("score.png").copyFileTo (here.getChildFile ("score.png"));
                m.deleteAllSamples();
                m.newSession();
                m.applySessionJson (JSON::parse (R"({ "app": "StockSynth", "samples": [{ "path": "builtin:music_box", "name": "music_box" }], "boxes": [{ "sample": 0 }, { "x": 0.3, "y": 0.4 }] })"), {});
                m.selectOnly (1);
                m.importAudioFiles ({ here.getChildFile ("rec-001.wav") });
                m.loadBackgroundImage (here.getChildFile ("score.png"));
                ++step; return;
            }
            case 31:
            {
                if (! waitFor (! m.isLoading() && ! m.isImageLoading() && m.library.size() == 2, "the sounds and the image of the session")) return;
                m.store.saveWithSounds (dir.getChildFile ("live 1.2"), [this] (const String& t) { told.add (t); toldBad = proc->model.store.messageIsError; });
                ++step; return;
            }
            case 32:
            {
                if (! waitFor (told.size() == 2, "save with sounds ends")) return;
                const auto here = dir.getChildFile ("here"), package = dir.getChildFile ("live 1.2.ixisession");
                check (! toldBad && package.existsAsFile(), "save with sounds: one file, its name whole (" + told.joinIntoString (" | ") + ")");
                check (m.library[0]->path.startsWith ("builtin:") && m.library[1]->path == here.getChildFile ("rec-001.wav").getFullPathName(), "the session in use keeps its own files");
                // another computer: those files are not there, but it has another rec-001 in its library
                here.deleteRecursively();
                other = std::make_unique<StockSynthProcessor>();
                other->prepareToPlay (48000, 512);
                auto& o = other->model;
                o.store.unpackedFolder = dir.getChildFile ("sessions");
                const auto theirs = dir.getChildFile ("theirs");
                theirs.createDirectory();
                pluck.copyFileTo (theirs.getChildFile ("rec-001.wav"));
                o.importAudioFiles ({ theirs.getChildFile ("rec-001.wav") });
                ++step; return;
            }
            case 33:
            {
                auto& o = other->model;
                if (! waitFor (! o.isLoading() && o.library.size() == 2, "the other computer's own sound")) return;
                int index = -1;
                const auto msg = o.store.importFiles ({ dir.getChildFile ("live 1.2.ixisession") }, index);
                check (index >= 0 && ! o.store.messageIsError, "the .ixisession is imported (" + msg + ")");
                o.selectSession (index);
                check (! o.store.messageIsError, "and nothing is missing");
                ++step; return;
            }
            case 34:
            case 36:
            {
                auto& o = other->model;
                if (! waitFor (! o.isLoading() && ! o.isImageLoading() && o.getSample (o.boxes[1].sampleId) != nullptr && o.bgImage.isValid(), "the sounds of the .ixisession load")) return;
                const auto* b = o.getSample (o.boxes[1].sampleId);
                const auto* mine = m.getSample (m.boxes[1].sampleId);
                float worst = 1;
                if (mine != nullptr && b->data->len == mine->data->len)
                {
                    worst = 0;
                    for (int i = 0; i < b->data->len; ++i) worst = std::max (worst, std::abs (b->data->c0[(size_t) i] - mine->data->c0[(size_t) i]));
                }
                check (File (b->path).isAChildOf (dir.getChildFile ("sessions")) && worst < 1.0e-6f, "the box has its own sound, not the rec-001 that was there (worst " + String (worst, 8) + ")");
                const auto* first = o.getSample (o.boxes[0].sampleId);
                check (first != nullptr && Model::isBuiltIn (first->path) && std::abs (o.boxes[1].x - 0.3f) < 1e-3f, "the sound inside the app, and the boxes");
                check (o.bgImage.name == "score.png", "the background image, with its name");
                if (step == 36) { ++step; return; }
                // its files deleted: picking it again writes them again
                dir.getChildFile ("sessions").deleteRecursively();
                o.deleteAllSamples();
                o.newSession();
                ++step; return;
            }
            case 35:
            {
                auto& o = other->model;
                if (! waitFor (o.library.empty(), "the library is empty")) return;
                o.selectSession (packageIndex (o));
                ++step; return;
            }
            case 37:
            {
                // ---- a sound that is not there is told, and the rest goes in
                told.clear();
                m.store.saveWithSounds (dir.getChildFile ("incomplete.ixisession"), [this] (const String& t) { told.add (t); toldBad = proc->model.store.messageIsError; });
                ++step; return;
            }
            case 38:
            {
                if (! waitFor (told.size() == 2, "save with a sound missing ends")) return;
                check (toldBad && told[1].contains ("rec-001.wav") && dir.getChildFile ("incomplete.ixisession").existsAsFile(), "a missing sound is told in red (" + told[1] + ")");
                // ---- the window: the button, and the file dropped on it
                auto& ic = editor->getInspector().content;
                const auto f = dir.getChildFile ("live 1.2.ixisession");
                bool button = false;
                for (auto* c : ic.sessionRow.getChildren()) if (auto* bt = dynamic_cast<Button*> (c)) button = button || (bt->getButtonText() == "save with sounds" && bt->isVisible());
                check (button && editor->isInterestedInFileDrag ({ f.getFullPathName() }), "the button is in SESSIONS, and the file can be dropped");
                m.store.unpackedFolder = dir.getChildFile ("sessions");
                editor->filesDropped ({ f.getFullPathName() }, 100, 300);
                ic.toggleCard (2);
                ++step; return;
            }
            case 39:
            {
                if (! waitFor (! m.isLoading() && m.getSample (m.boxes[1].sampleId) != nullptr && File (m.getSample (m.boxes[1].sampleId)->path).existsAsFile(), "the dropped .ixisession loads")) return;
                check (m.store.displayNames()[m.store.selectedIndex()] == "live 1.2 (sounds)", "dropped: it is in the menu and selected");
                snapshot ("sessions_sounds@2x.png", 2.0f);
                editor->getInspector().content.toggleCard (2);
                // ---- names with a dot are two files, and a folder that cannot be written is said
                for (const char* n : { "take 1.2", "take 1.3" }) m.store.saveTo (dir.getChildFile (n));
                check (dir.getChildFile ("take 1.2.json").existsAsFile() && dir.getChildFile ("take 1.3.json").existsAsFile(), "two sessions whose names have a dot are two files");
                const auto msg = m.store.saveTo (dir.getChildFile ("not there").getChildFile ("x"));
                check (m.store.messageIsError && msg.startsWith ("Could not write"), "a session that cannot be written is told (" + msg + ")");
                other.reset();
                step = 19; return;
            }
            case 19:
                render (4, *proc);
                if (! waitFor (true, "")) return;
                finish();
                return;
            default: return;
        }
    }
};

class TestApp : public JUCEApplication
{
public:
    const String getApplicationName() override { return "stocksynth_plugin_tests"; }
    const String getApplicationVersion() override { return "1"; }
    void initialise (const String& cmd) override
    {
        runner.shots = cmd.trim().isNotEmpty() ? File (cmd.trim().unquoted()) : File();
        if (runner.shots != File()) runner.shots.createDirectory();
        runner.onDone = [this]
        {
            std::cout << (failures == 0 ? String ("ALL OK") : String (failures) + " FAILURES").toStdString() << std::endl;
            setApplicationReturnValue (failures == 0 ? 0 : 1);
            quit();
        };
        std::cout << "StockSynth plugin tests" << std::endl;
        runner.start();
    }
    void shutdown() override {}
private:
    Runner runner;
};

START_JUCE_APPLICATION (TestApp)
