// StockSynth — right panel. SPDX-License-Identifier: GPL-3.0-or-later
#include "InspectorComponent.h"

namespace stocksynth
{
using namespace juce;
using namespace ixi::ui;

// ---------------------------------------------------------------- RecMeter (from Lauki)
static constexpr float RM_MIN = -60, RM_MAX = 6, RM_FLOOR = -90, RM_FALL = 22;

float RecMeter::xOf (float db) const
{
    return 1.0f + (jlimit (RM_MIN, RM_MAX, db) - RM_MIN) / (RM_MAX - RM_MIN) * ((float) getWidth() - 2.0f);
}

void RecMeter::update (float pl, float pr, bool st, float thr, double dt)
{
    const double now = Time::getMillisecondCounterHiRes();
    const float lv[2] = { pl > 0 ? 20.0f * std::log10 (pl) : RM_FLOOR, pr > 0 ? 20.0f * std::log10 (pr) : RM_FLOOR };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = chans[i];
        const float v = std::max (RM_FLOOR, lv[i]);
        c.disp = v > c.disp ? v : std::max (RM_FLOOR, c.disp - RM_FALL * (float) dt);
        if (v >= c.hold) { c.hold = v; c.holdUntil = now + 1500; }
        else if (now > c.holdUntil) c.hold = std::max (c.disp, c.hold - RM_FALL * (float) dt);
    }
    stereo = st; threshold = thr;
    String key;
    key << (int) st << roundToInt (xOf (thr)) << "|";
    for (auto& c : chans) key << roundToInt (xOf (c.disp)) << ":" << roundToInt (xOf (c.hold)) << "|";
    if (key != lastKey) { lastKey = key; repaint(); }
}

void RecMeter::paint (Graphics& g)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    g.setColour (Colour (0xff171b22));
    g.fillRoundedRectangle (0, 0, w, h, 2.0f);
    ColourGradient grad (Colour (0xff15803d), xOf (RM_MIN), 0, Colour (0xffb91c1c), xOf (RM_MAX), 0, false);
    const std::pair<float, uint32> stops[] = { { -18.f, 0xff22c55e }, { -9.f, 0xffa3e635 }, { -6.f, 0xfffacc15 }, { -3.f, 0xfffb923c }, { 0.f, 0xffef4444 } };
    for (auto& [db, col] : stops) grad.addColour ((xOf (db) - xOf (RM_MIN)) / (xOf (RM_MAX) - xOf (RM_MIN)), Colour (col));
    const int rows = stereo ? 2 : 1;
    const float gap = 2, bh = (h - 2 - gap * (float) (rows - 1)) / (float) rows;
    for (int i = 0; i < rows; ++i)
    {
        const auto& c = chans[i];
        const float y = 1 + (float) i * (bh + gap);
        if (c.disp > RM_MIN) { g.setGradientFill (grad); g.fillRect (1.0f, y, xOf (c.disp) - 1.0f, bh); }
        if (c.hold > RM_MIN)
        {
            g.setColour (c.hold > 0 ? Colour (0xffef4444) : Colours::white.withAlpha (0.8f));
            g.fillRect (xOf (c.hold) - 1.0f, y, 2.0f, bh);
        }
    }
    g.setColour (Colours::white.withAlpha (0.25f));
    g.fillRect (xOf (0), 1.0f, 1.0f, h - 2);
    if (threshold > kRecThresholdOff + 0.5f)
    {
        g.setColour (Colour (0xfffbbf24));
        g.fillRect (xOf (threshold) - 1.0f, 0.0f, 2.0f, h);
    }
}

// ---------------------------------------------------------------- MultiToggle
Rectangle<float> MultiToggle::part (int index) const
{
    // each part as wide as its text asks for
    std::vector<float> w;
    float sum = 0;
    for (auto& it : items) { w.push_back (textWidth (mono (10.0f), it.text) + 8.0f); sum += w.back(); }
    auto r = getLocalBounds().toFloat().reduced (2.5f);
    const float extra = (r.getWidth() - sum) / (float) items.size();
    for (int i = 0; i < index; ++i) r.removeFromLeft (w[(size_t) i] + extra);
    return r.removeFromLeft (w[(size_t) index] + extra);
}

int MultiToggle::partAt (Point<float> p) const
{
    for (int i = 0; i < (int) items.size(); ++i) if (p.x < part (i).getRight()) return i;
    return (int) items.size() - 1;
}

void MultiToggle::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (slate100); g.fillRoundedRectangle (r, 3.0f);
    g.setColour (slate200); g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setFont (mono (10.0f));
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto c = part (i);
        const auto s = st[(size_t) i];
        const auto& it = items[(size_t) i];
        if (s == On) { g.setColour (it.colour); g.fillRoundedRectangle (c.reduced (0.5f, 0), 2.0f); }
        else if (i > 0 && st[(size_t) i - 1] != On) { g.setColour (slate200); g.fillRect (c.getX() - 0.5f, c.getY() + 3.0f, 1.0f, c.getHeight() - 6.0f); }
        g.setColour (s == On ? Colours::white : muted);
        g.drawText (it.text, c, Justification::centred, false);
        if (s == Mixed) { g.setColour (it.colour); g.fillRect (c.withSizeKeepingCentre (14.0f, 1.0f).withY (c.getBottom() - 2.0f)); }
    }
}

void MultiToggle::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const int i = partAt (e.position);
    if (onChange) onChange (i, st[(size_t) i] != On);
}

// ---------------------------------------------------------------- InspectorContent
InspectorContent::InspectorContent (Model& m, AudioProcessorValueTreeState& a) : model (m), apvts (a)
{
    auto add = [this] (std::initializer_list<Component*> cs) { for (auto* c : cs) addAndMakeVisible (c); };
    auto initRow = [&] (ToggleRow& r, const String& name, const String& tip)
    {
        r.name.setText (name);
        r.name.setTooltip (tip);
        add ({ &r.name, &r.seg });
    };

    // ---------------- BOXES
    add ({ &boxesHead, &boxesBadge });

    sampleLbl.setText ("Sample");
    sampleBox.setTextWhenNoChoicesAvailable (u8 ("\xe2\x80\x94 Choose or import audio \xe2\x80\x94"));
    sampleBox.setTextWhenNothingSelected (u8 ("\xe2\x80\x94 Choose or import audio \xe2\x80\x94"));
    sampleBox.setTooltip ("The sound of the selected boxes, or of every box when none is selected: pick one to give it to them");
    sampleBox.onChange = [this]
    {
        if (updating) return;
        const int i = sampleBox.getSelectedItemIndex();
        if (i < 0 || i >= (int) model.library.size()) return;
        model.setSampleForSelection (model.library[(size_t) i]->id);
    };
    loadBtn.setTooltip ("Load audio files into the library (or drop them on the window): the first goes to the selected boxes, "
                        "or to every box when none is selected");
    loadBtn.onClick = [this] { if (onLoadSamples) onLoadSamples(); };
    deleteSampleBtn.setTooltip ("Remove the sample shown in the menu from the library (the file stays): the boxes that play it go silent");
    deleteSampleBtn.onConfirm = [this]
    {
        const int i = sampleBox.getSelectedItemIndex();
        if (i >= 0 && i < (int) model.library.size()) model.deleteSample (model.library[(size_t) i]->id);
    };
    deleteAllBtn.setTooltip ("Empty the library (the files stay)");
    deleteAllBtn.onConfirm = [this] { model.deleteAllSamples(); };
    add ({ &sampleLbl, &sampleBox, &loadBtn, &deleteSampleBtn, &deleteAllBtn });
    initRow (muteRow, "Mute", "Muted boxes stay silent inside the circle. Double-click a box: mute / unmute it");
    muteRow.seg.onChange = [this] (bool on) { if (! updating) model.setMuteSelected (on); };
    lockLbl.setText ("Lock");
    lockLbl.setTooltip ("Lock boxes so that they do not move sideways (PAN) or up and down (PITCH)");
    lockToggle.onChange = [this] (int which, bool on) { model.setLockSelected (which == 0, on); };
    add ({ &lockLbl, &lockToggle });

    // ---------------- MICROPHONE
    add ({ &micHead, &micBadge });
    rangeLbl.setText ("Range");
    rangeLbl.setTooltip ("Radius of the circle: the boxes inside it sound, louder the nearer they are to the centre");
    rangeSlider.setRange (MIN_RANGE, MAX_RANGE, 1.0);
    rangeSlider.setDoubleClickReturnValue (true, DEFAULT_RANGE);
    rangeSlider.setTooltip ("Radius of the microphone's circle (60 to 254; double-click: 128)");
    rangeSlider.onValueChange = [this]
    {
        rangeVal.setText (String (roundToInt (rangeSlider.getValue())));
        if (! updating) setParam ("range", (float) rangeSlider.getValue());
    };
    add ({ &rangeLbl, &rangeSlider, &rangeVal });
    initRow (autoRow, "Auto move (A)", "The microphone wanders by itself along random curves, so the field plays by itself");
    autoRow.seg.onChange = [this] (bool on) { if (! updating) model.setAutoMove (on); };
    centreBtn.setTooltip ("Put the microphone back in the middle of the field");
    centreBtn.onClick = [this] { model.centreMic(); };
    pickBtn.setTooltip ("Pick the microphone up (or click it on the field): it follows the mouse and the boxes listen there; "
                        "the next click on empty space puts it down");
    pickBtn.onClick = [this]
    {
        if (model.micCarried) { const auto mp = model.micPosition(); model.putDownMic (mp.x, mp.y); }
        else model.pickUpMic();
    };
    add ({ &centreBtn, &pickBtn });

    // ---------------- SOUND
    add ({ &soundHead });
    modeLbl.setText ("Mode");
    modeLbl.setTooltip ("How every box plays its sample (keys 1, 2)");
    modeSeg.onChange = [this] (int i) { if (! updating) setParam ("mode", (float) kOfferedModes[i]); syncParams(); };
    add ({ &modeLbl, &modeSeg });

    pitchLbl.setText ("Pitch Range");
    pitchLbl.setTooltip ("Pitch at the bottom and top of the field, in semitones (0 = the sample as it is)");
    pitchScale.setFont (mono (9.0f));
    pitchScale.setColour (muted);
    pitchRange.setRange (-36, 36, 1);
    pitchRange.setTooltip ("Bottom = minimum, top = maximum (-36 to +36 st). Drag between the thumbs to move both. Double-click: +/-12");
    pitchRange.onValueChange = [this]
    {
        if (updating) return;
        int lo = (int) pitchRange.getMinValue(), hi = (int) pitchRange.getMaxValue();
        if (hi <= lo) { if (pitchRange.getThumbBeingDragged() == 1) lo = hi - 1; else hi = lo + 1; }
        const bool up = (float) lo > model.param ("pitchMin");   // both moving up: the top first, so that they never cross
        if (up) setParam ("pitchMax", (float) hi);
        setParam ("pitchMin", (float) lo);
        if (! up) setParam ("pitchMax", (float) hi);
        syncParams();
    };
    pitchRange.addMouseListener (this, false);
    add ({ &pitchLbl, &pitchVal, &pitchRange, &pitchScale });

    gridLbl.setText ("Grid");
    for (int i = 0; i < kNumPitchGrids; ++i) gridBox.addItem (kPitchGridNames[i], i + 1);
    gridBox.setTooltip ("What a dragged box sticks to (pitch only). Scale and Harmonic also keep every box's pitch on the grid");
    gridBox.onChange = [this]
    {
        const int g = gridBox.getSelectedItemIndex();
        if (updating || g < 0) return;
        setParam ("pitchGrid", (float) g);
        static const char* msg[] = { "Pitch grid off: boxes move freely.",
                                     "Boxes snap to the cent marks.",
                                     "Every box plays in the scale (root = each sample's own pitch).",
                                     "Every box plays on the harmonic series of the lowest pitch of the range." };
        model.notifyToast (msg[g]);
        syncParams();
    };
    for (int i = 0; i < kNumScales; ++i) scaleBox.addItem (kScales[i].name, i + 1);
    scaleBox.setTooltip ("Scale of the Scale grid. Its root is each sample's own pitch (0 st)");
    scaleBox.onChange = [this]
    {
        const int sc = scaleBox.getSelectedItemIndex();
        if (updating || sc < 0) return;
        setParam ("scale", (float) sc);
        syncParams();
    };
    add ({ &gridLbl, &gridBox, &scaleBox });
    initRow (pitchRow, "Pitch (X)", "On: the height of a box sets its pitch. Off: every sample plays as it is");
    pitchRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("pitchOn", on ? 1.0f : 0.0f); syncParams(); };
    initRow (panRow, "Pan (P)", "On: left / right on the field = stereo pan. Off: every box in the centre");
    panRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("panOn", on ? 1.0f : 0.0f); syncParams(); };
    initRow (micPanRow, "Pan from microphone", "On: the pan is the side of the microphone where the box is, so it changes as the microphone moves. "
                                               "Off: the pan is the place of the box on the field");
    micPanRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("panFromMic", on ? 1.0f : 0.0f); syncParams(); };

    // ---------------- SAMPLING (from Lauki)
    add ({ &samplingFold, &recBadge, &recMeter });
    recMeter.setTooltip ("Level of the chosen source (the amber mark is the Start at level)");
    recSourceLbl.setText ("Source");
    for (int i = 0; i < kNumRecSources; ++i) recSourceBox.addItem (kRecSourceNames[i], i + 1);
    recSourceBox.setTooltip ("What to record: an input of the sound card (in a plugin, of the host), StockSynth's output or both");
    recSourceBox.onChange = [this] { if (! updating) model.setRecSource ((RecSource) recSourceBox.getSelectedItemIndex()); };
    recStartLbl.setText ("Start at");
    recThreshold.setRange (kRecThresholdOff, 0.0, 0.0);   // pixel by pixel (guide §3); shown in whole dB
    recThreshold.setTooltip ("Wait until the sound reaches this level (all the way left = start at once)");
    recThreshold.onValueChange = [this] { if (! updating) model.setRecThresholdDb ((float) recThreshold.getValue()); };
    recBtn.setTooltip ("Start / stop sampling (R): saved to Music/StockSynth/recordings and added to the library");
    recBtn.onClick = [this] { model.toggleRecorder(); };
    recGainLbl.setText ("Gain");
    recGain.setRange (SampleRecorder::kMinGainDb, SampleRecorder::kMaxGainDb, 0.1);
    recGain.setDoubleClickReturnValue (true, 0.0);
    recGain.setTooltip ("Level of what is recorded, for this source (each source keeps its own). The meter and Start at "
                        "show it after the gain. Double-click: 0 dB");
    recGain.onValueChange = [this] { if (! updating) model.setRecGainDb ((float) recGain.getValue()); };
    add ({ &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal, &recStartLbl, &recThreshold, &recStartVal, &recBtn });

    // ---------------- SESSIONS, SETTINGS (ixi template); SAMPLING, SESSIONS and SETTINGS fold
    add ({ &sessionsFold, &settingsFold, &sessionsBadge, &settingsBadge, &resetBtn });
    samplingFold.alsoOn (recBadge);
    samplingFold.alsoOn (recMeter);
    sessionsFold.alsoOn (sessionsBadge);
    settingsFold.alsoOn (settingsBadge);
    resetBtn.setTooltip ("Back to the default settings (keeps the samples and the session list)");
    resetBtn.onConfirm = [this] { model.resetToDefault(); };
    sessionRow.setNewSessionTooltip ("Start again: the boxes back in their grid with no sample, default settings (the samples stay in the library)");
    for (auto [f, h] : { std::pair<int, ixi::ui::FoldHead*> { foldSampling, &samplingFold }, { foldSessions, &sessionsFold },
                         { foldSettings, &settingsFold } })
    {
        const int fold = f;
        h->onToggle = [this, fold] { toggleCard (fold); };
    }
    bgLbl.setText ("Background");
    bgBtn.onClick = [this]
    {
        auto cs = std::make_unique<ColourSelector> (ColourSelector::showColourspace | ColourSelector::showSliders);
        cs->setCurrentColour (model.background, dontSendNotification);
        cs->setSize (240, 260);
        struct L : ChangeListener
        {
            Model& m;
            explicit L (Model& x) : m (x) {}
            void changeListenerCallback (ChangeBroadcaster* b) override
            {
                m.background = static_cast<ColourSelector*> (b)->getCurrentColour().withAlpha (1.0f);
                m.notifySettings();
            }
        };
        static std::unique_ptr<L> listener;
        listener = std::make_unique<L> (model);
        cs->addChangeListener (listener.get());
        CallOutBox::launchAsynchronously (std::move (cs), bgBtn.getScreenBounds(), nullptr);
    };
    guidesBtn.setTooltip ("Show or hide the pitch lines, the pan centre and their labels (G)");
    guidesBtn.onClick = [this] { if (onToggleGuides) onToggleGuides(); };
    add ({ &bgLbl, &bgBtn, &guidesBtn });
    imageLbl.setText ("Image");
    imageBtn.setTooltip ("Your picture behind the field: a score, a graphic score, a map or a photo to play over (PNG or JPG; "
                         "or drop it on the window). It is only seen: it never changes the sound");
    imageBtn.onClick = [this] { if (onLoadImage) onLoadImage(); };
    imageClearBtn.setTooltip ("Remove the image");
    imageClearBtn.onClick = [this] { model.clearBackgroundImage(); };
    amountLbl.setText ("Amount");
    amountSlider.setRange (0, 100, 0.0);              // pixel by pixel (guide §3); shown in whole %
    amountSlider.setDoubleClickReturnValue (true, ixi::BackImage::kDefaultAmount * 100.0);
    amountSlider.setTooltip ("How much of the image is seen over the background colour. Double-click: 35 %");
    amountSlider.onValueChange = [this] { if (! updating) model.setImageAmount ((float) amountSlider.getValue() / 100.0f); };
    fitLbl.setText ("Fit");
    fitSeg.setTooltip ("Stretch: the image takes the shape of the field, so each box stays on the same point of it. "
                       "Crop: it keeps its proportions and fills the field");
    fitSeg.onChange = [this] (int i) { if (! updating) model.setImageCrop (i == 1); };
    add ({ &imageLbl, &imageBtn, &imageClearBtn, &amountLbl, &amountSlider, &amountVal, &fitLbl, &fitSeg });
    initRow (limiterRow, "Limiter", "On: when the output goes over 0 dB it is turned down for a moment, so it does not distort. Under 0 dB it changes nothing");
    addChildComponent (limiterBadge);
    if (model.takeLimiterDb != nullptr) model.takeLimiterDb();   // what it did before the window was open says nothing
    limiterBadge.setTooltip ("The limiter is working: this is how much it turns the output down. Lower Vol, or take boxes away from the microphone, and it goes");
    limiterRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("limiter", on ? 1.0f : 0.0f); syncParams(); };
    initRow (infoRow, "Info tooltip (F)", "Hovering a box shows its sound, pitch, volume and pan");
    infoRow.seg.onChange = [this] (bool on) { if (! updating) { model.tooltipOn = on; model.notifySettings(); } };
    add ({ &sessionRow });
    sessionRow.onSelect = [this] (int i) { const auto msg = model.selectSession (i); model.notifyToast (msg, model.store.messageIsError); };
    sessionRow.onRemove = [this] (int i) { model.notifyToast (model.store.remove (i)); rebuildSessions(); };
    sessionRow.onSave = [this] { if (onSaveSession) onSaveSession(); };
    sessionRow.onImport = [this] { if (onImportSession) onImportSession(); };
    sessionRow.onNew = [this] { model.newSession(); };

    model.addListener (this);
    applyFolds();
    rebuildSampleList();
    rebuildSessions();
    syncRecorder();
    setSize (300, 900);
    syncFromModel();
    syncParams();
}

InspectorContent::~InspectorContent() { model.removeListener (this); }

void InspectorContent::rebuildSampleList()
{
    const ScopedValueSetter<bool> svs (updating, true);
    sampleBox.clear (dontSendNotification);
    for (size_t i = 0; i < model.library.size(); ++i) sampleBox.addItem (model.library[i]->name, (int) i + 1);
    deleteAllBtn.setEnabled (! model.library.empty());
}

void InspectorContent::rebuildSessions()
{
    const ScopedLock sl (model.store.lock);
    sessionRow.setSessions (model.store.displayNames(), model.store.selectedIndex());
    syncFoldBadges();
}

void InspectorContent::toggleCard (int fold)
{
    model.foldedCards ^= fold;   // kept with the plugin state, not in the session files
    applyFolds();
}

void InspectorContent::applyFolds()
{
    shownFolded = model.foldedCards;
    const bool sampling = isCardOpen (foldSampling), sessions = isCardOpen (foldSessions), settings = isCardOpen (foldSettings);
    for (auto* c : std::initializer_list<Component*> { &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal,
                                                       &recStartLbl, &recThreshold, &recStartVal, &recBtn })
        c->setVisible (sampling);
    sessionRow.setVisible (sessions);
    for (auto* c : std::initializer_list<Component*> { &pitchLbl, &pitchVal, &pitchRange, &pitchScale, &gridLbl, &gridBox, &scaleBox,
                                                       &bgLbl, &bgBtn, &guidesBtn, &limiterRow.name, &limiterRow.seg, &infoRow.name, &infoRow.seg, &resetBtn,
                                                       &imageLbl, &imageBtn })
        c->setVisible (settings);
    limiterBadge.setVisible (settings && limiterWorks());
    showImageRows();
    samplingFold.setOpen (sampling); sessionsFold.setOpen (sessions); settingsFold.setOpen (settings);
    syncFoldBadges();
    resized();
    if (onHeightChanged) onHeightChanged();
}

void InspectorContent::syncFoldBadges()
{
    // closed, the title line still tells what matters (ixi guide §3); open, the controls say it
    String name = model.store.selectedIndex() >= 0 ? model.store.displayNames()[model.store.selectedIndex()]
                                                    : String (model.store.displayNames().isEmpty() ? "No sessions" : "None selected");
    if (name.length() > 22) name = name.substring (0, 21) + u8 ("\xe2\x80\xa6");
    sessionsBadge.set (name, Badge::Tone::neutral, false);
    sessionsBadge.setVisible (! isCardOpen (foldSessions));
    const int g = (int) std::lround (model.param ("pitchGrid"));
    const auto grid = pitchGridFromIndex (g);
    const String gs = grid == PitchGrid::Off ? String() : grid == PitchGrid::Scale ? String (kScales[clampScale ((int) std::lround (model.param ("scale")))].name)
                                                                                : String (kPitchGridNames[g]);
    settingsBadge.set (gs, Badge::Tone::neutral, false);
    settingsBadge.setVisible (! isCardOpen (foldSettings) && gs.isNotEmpty());
    for (auto* b : { &sessionsBadge, &settingsBadge })
        if (b->getRight() > 0) { const int bw = b->getIdealWidth(); b->setBounds (b->getRight() - bw, b->getY(), bw, b->getHeight()); }
}

void InspectorContent::syncFromModel()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const int nsel = (int) model.selected.size();
    // what the card acts on (ixi guide §3): the selected boxes, or every box when none is selected
    const bool all = model.actsOnAll();
    const auto targets = model.targetBoxes();
    boxesBadge.set (all ? String ("ALL BOXES") : nsel == 1 ? "BOX " + String (*model.selected.begin() + 1) : String (nsel) + " BOXES", all ? Badge::Tone::all : Badge::Tone::info);
    boxesAll = all;
    boxesBadge.setTooltip (all ? "Sample, Mute and Lock act on every box. Click a box, Shift+click more or drag a frame to act on some only"
                               : "Sample, Mute and Lock act on the selected boxes. Click on empty space to act on every box");
    {
        const int bw = boxesBadge.getIdealWidth();
        if (boxesBadge.getWidth() != bw && boxesBadge.getRight() > 0)
            boxesBadge.setBounds (boxesBadge.getRight() - bw, boxesBadge.getY(), bw, boxesBadge.getHeight());
    }
    int muted = 0, pan = 0, pitch = 0;
    for (int i : targets)
    {
        const auto& b = model.boxes[(size_t) i];
        muted += b.mute ? 1 : 0;
        pan += b.lockPan ? 1 : 0;
        pitch += b.lockPitch ? 1 : 0;
    }
    auto state = [&] (int n) { return n == 0 ? MultiToggle::Off : n == (int) targets.size() ? MultiToggle::On : MultiToggle::Mixed; };
    lockToggle.set ({ state (pan), state (pitch) });
    if (muted > 0 && muted < (int) targets.size()) muteRow.seg.setMixed();
    else muteRow.seg.setState (muted > 0);

    // the menu shows the sample of the target boxes if they share one; different ones: no sample, so any choice applies
    int shownId = 0;
    bool sameSample = false;
    String missing;
    {
        std::set<int> ids;
        for (int i : targets) ids.insert (model.boxes[(size_t) i].sampleId);
        sameSample = ids.size() == 1;
        if (sameSample) shownId = *ids.begin();
        if (sameSample && shownId == 0)
            if (const auto& b = model.boxes[(size_t) targets.front()]; b.pending) missing = b.pending->name + " (missing)";
    }
    int sampleIdx = -1;
    for (size_t i = 0; i < model.library.size(); ++i) if (model.library[i]->id == shownId) sampleIdx = (int) i;
    if (sampleIdx >= 0) sampleBox.setSelectedItemIndex (sampleIdx, dontSendNotification);
    else sampleBox.setSelectedId (0, dontSendNotification);
    if (sampleIdx < 0 && missing.isNotEmpty()) sampleBox.setText (missing, dontSendNotification);
    else if (sampleIdx < 0 && sameSample && shownId == 0 && ! model.library.empty()) sampleBox.setText ("(none)", dontSendNotification);
    deleteSampleBtn.setEnabled (sampleIdx >= 0);
    deleteAllBtn.setEnabled (! model.library.empty());

    bgBtn.setStyle ({ model.background, model.background.brighter (0.1f), line, slate700 });
    bgBtn.setTooltip ("Field colour #" + model.background.toDisplayString (false).toLowerCase() + ". Click to change it");
    guidesBtn.setButtonText (model.guidesVisible ? "Hide Guides (G)" : "Show Guides (G)");
    infoRow.seg.setState (model.tooltipOn);

    // background image
    const auto& bi = model.bgImage;
    String nm = bi.hasLink() ? bi.name : String ("Load Image");
    if (nm.length() > 26) nm = nm.substring (0, 25) + u8 ("\xe2\x80\xa6");
    imageBtn.setButtonText (nm);
    amountSlider.setValue (bi.amount * 100.0f, dontSendNotification);
    amountVal.setText (String (roundToInt (bi.amount * 100.0f)) + " %");
    fitSeg.setSelected (bi.crop ? 1 : 0);
    if (bi.hasLink() != shownImage)
    {
        shownImage = bi.hasLink();
        showImageRows();
        resized();
        if (onHeightChanged) onHeightChanged();
    }
}

void InspectorContent::showImageRows()
{
    const bool on = isCardOpen (foldSettings) && model.bgImage.hasLink();
    for (auto* c : std::initializer_list<Component*> { &imageClearBtn, &amountLbl, &amountSlider, &amountVal, &fitLbl, &fitSeg })
        c->setVisible (on);
}

void InspectorContent::syncParams()
{
    const ScopedValueSetter<bool> svs (updating, true);
    syncFoldBadges();
    rangeSlider.setValue (model.param ("range"), dontSendNotification);
    rangeVal.setText (String (roundToInt (model.param ("range"))));
    autoRow.seg.setState (model.flag ("autoMove"));
    const int mode = jlimit (0, kNumModes - 1, (int) std::lround (model.param ("mode")));
    int offered = -1;   // none lit: Gap loop, from an older session or the host
    for (int i = 0; i < (int) std::size (kOfferedModes); ++i) if ((int) kOfferedModes[i] == mode) offered = i;
    modeSeg.setSelected (offered);
    modeSeg.setTooltip (String (offered < 0 ? "Now: Gap loop, from an older version (the whole sample, a short gap, and again). " : "")
                        + "Stutter (1): restarts the sample 15 times a second. Loop (2): loops the whole sample without a gap");

    const int lo = (int) std::lround (model.param ("pitchMin")), hi = (int) std::lround (model.param ("pitchMax"));
    pitchRange.setMinAndMaxValues (lo, std::max (hi, lo + 1), dontSendNotification);
    pitchVal.setText ((lo > 0 ? "+" : "") + String (lo) + " to " + (hi > 0 ? "+" : "") + String (hi) + " st");
    const int g = (int) std::lround (model.param ("pitchGrid"));
    gridBox.setSelectedItemIndex (g, dontSendNotification);
    scaleBox.setSelectedItemIndex ((int) std::lround (model.param ("scale")), dontSendNotification);
    scaleBox.setEnabled (g == (int) PitchGrid::Scale);
    pitchRow.seg.setState (model.flag ("pitchOn"));
    panRow.seg.setState (model.flag ("panOn"));
    micPanRow.seg.setState (model.flag ("panFromMic"));
    for (Component* c : std::initializer_list<Component*> { &micPanRow.name, &micPanRow.seg }) { c->setEnabled (model.flag ("panOn")); c->setAlpha (c->isEnabled() ? 1.0f : 0.45f); }
    limiterRow.seg.setState (model.flag ("limiter"));
}

void InspectorContent::mouseDoubleClick (const MouseEvent& e)
{
    if (e.eventComponent == &pitchRange)
    {
        setParam ("pitchMin", -12.0f);
        setParam ("pitchMax", 12.0f);
        syncParams();
    }
}

void InspectorContent::syncRecorder()
{
    const ScopedValueSetter<bool> svs (updating, true);
    const bool active = model.isRecorderActive();
    recSourceBox.setSelectedItemIndex ((int) model.recSource(), dontSendNotification);
    recSourceBox.setEnabled (! active);
    const float thr = model.recThresholdDb();
    recThreshold.setValue (thr, dontSendNotification);
    recStartVal.setText (thr <= kRecThresholdOff + 0.5f ? String ("off") : String (roundToInt (thr)) + " dB");
    const float gdb = model.recGainDb();
    recGain.setValue (gdb, dontSendNotification);
    recGainVal.setText ((gdb > 0.04f ? "+" : "") + String (gdb, 1) + " dB");
    lastRecTick = 0;
    tick();
}

void InspectorContent::tick()
{
    const double now = Time::getMillisecondCounterHiRes();
    // the limiter: how much it takes off, the most of the last second, so that it can be read
    const float reduction = model.takeLimiterDb != nullptr ? model.takeLimiterDb() : 0.0f;
    if (reduction <= shownReduction || now - shownReductionAt > 1000.0)
    {
        shownReduction = reduction;
        shownReductionAt = now;
        limiterBadge.setVisible (limiterWorks() && isCardOpen (foldSettings));
        if (limiterWorks()) limiterBadge.set (String (reduction, 1) + " dB", Badge::Tone::warn);
    }
    float l = 0, r = 0;
    model.recorder.takePeaks (l, r);
    recMeter.update (l, r, model.recorder.sourceIsStereo (model.recSource()), model.recThresholdDb(), 1.0 / 15.0);
    if (model.foldedCards != shownFolded) applyFolds();   // a restored plugin state

    // the microphone card: Auto move and carried can change by key, by host automation or on the field
    const bool autoOn = model.flag ("autoMove");
    if (autoOn != shownAuto || model.micCarried != shownCarried)
    {
        shownAuto = autoOn;
        shownCarried = model.micCarried;
        micBadge.set (autoOn ? "AUTO MOVE" : model.micCarried ? "CARRIED" : "STILL",
                      autoOn ? Badge::Tone::ok : model.micCarried ? Badge::Tone::warn : Badge::Tone::neutral);
        micBadge.setTooltip (autoOn ? "It wanders by itself (A stops it)" : model.micCarried ? "It follows the mouse: click on empty space to put it down"
                                                                           : "Click it on the field to pick it up");
        pickBtn.setButtonText (model.micCarried ? "Put down" : "Pick up");
        pickBtn.setEnabled (! autoOn);
        const ScopedValueSetter<bool> svs (updating, true);
        autoRow.seg.setState (autoOn);
        if (! cards.empty()) { const int bw = micBadge.getIdealWidth(); micBadge.setBounds (micBadge.getRight() - bw, micBadge.getY(), bw, micBadge.getHeight()); }
    }

    if (now - lastRecTick >= 250)
    {
        lastRecTick = now;
        const auto st = model.recorder.getState();
        const double secs = model.recorder.recordedSeconds();
        const String t = String ((int) secs / 60) + ":" + String (std::fmod (secs, 60.0), 1).paddedLeft ('0', 4);
        recBlink = ! recBlink;
        if (st == SampleRecorder::State::Recording)
        {
            recBadge.set (u8 ("\xe2\x97\x8f REC ") + t, Badge::Tone::bad);
            recBtn.setStyle (Btn::rec());
            recBtn.setButtonText (u8 (recBlink ? "\xe2\x96\xa0 " : "   ") + "Stop (R)");
        }
        else if (st == SampleRecorder::State::Waiting)
        {
            recBadge.set ("WAITING", Badge::Tone::warn);
            recBtn.setStyle (Btn::active());
            recBtn.setButtonText (u8 ("Waiting\xe2\x80\xa6 (R to cancel)"));
        }
        else
        {
            recBadge.set ("READY", Badge::Tone::neutral);
            recBtn.setStyle (Btn::danger());
            recBtn.setButtonText (u8 ("\xe2\x97\x8f Sample (R)"));
        }
        const int bw = recBadge.getIdealWidth();
        if (recBadge.getWidth() != bw && ! cards.empty())
            recBadge.setBounds (recBadge.getRight() - bw, recBadge.getY(), bw, recBadge.getHeight());
        // parameters can change from the host (automation): keep the controls in step
        syncParams();
    }
}

void InspectorContent::paint (Graphics& g)
{
    for (auto& c : cards) paintCard (g, c);
    for (auto& [ci, y] : separators) if (ci < (int) cards.size()) paintSeparator (g, cards[(size_t) ci], y);
    g.setColour (muted);
    g.setFont (mono (9.0f));
    if (! pitchScale.isVisible()) return;
    const auto sr = pitchScale.getBounds();
    g.drawText ("-36", sr, Justification::centredLeft);
    g.drawText ("0 st", sr, Justification::centred);
    g.drawText ("+36", sr, Justification::centredRight);
}

void InspectorContent::resized()
{
    const int W = getWidth();
    cards.clear();
    separators.clear();
    constexpr int cardGap = 6, cardPad = 8, btnH = 24, btnGap = 5, rowH = 24;
    int y = cardGap;
    const int x0 = 8, cw = W - 16, ix = x0 + 10, iw = cw - 20;
    auto sep = [&] { y += 6; separators.push_back ({ (int) cards.size(), y }); y += 5; };
    auto head = [&] (Heading& h, Badge* b)
    {
        h.setBounds (ix, y, h.getIdealWidth(), 14);
        if (b != nullptr) { const int bw = b->getIdealWidth(); b->setBounds (ix + iw - bw, y - 1, bw, 16); }
        y += 14 + 6;
    };
    auto row = [&] (ToggleRow& r)
    {
        r.name.setBounds (ix, y + 2, iw - 84, 20);
        r.seg.setBounds (ix + iw - 76, y + 2, 76, 20);
        y += rowH;
    };
    auto two = [&] (Component& a, Component& b)
    {
        const int w2 = (iw - 6) / 2;
        a.setBounds (ix, y, w2, btnH);
        b.setBounds (ix + iw - w2, y, w2, btnH);
        y += btnH + btnGap;
    };
    auto labelled = [&] (Txt& lbl, Component& c, Component* value, int lw, int vw, int h)
    {
        lbl.setBounds (ix, y, lw, h);
        if (value != nullptr) value->setBounds (ix + iw - vw, y, vw, h);
        c.setBounds (ix + lw + 6, y, iw - lw - 6 - (value != nullptr ? vw + 6 : 0), h);
        y += h;
    };

    // ---- BOXES
    int top = y;
    y += cardPad;
    {
        const int bw = boxesBadge.getIdealWidth();
        boxesBadge.setBounds (ix + iw - bw, y - 1, bw, 16);
    }
    head (boxesHead, nullptr);
    labelled (sampleLbl, sampleBox, nullptr, 44, 0, 24);
    y += 5;
    {
        auto r = Rectangle<int> (ix, y, iw, btnH);
        const int small = (iw - 12) / 4;
        deleteAllBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        deleteSampleBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        loadBtn.setBounds (r);
        y += btnH;
    }
    sep();
    y -= 2;
    {
        // Mute | Lock share one line (ixi guide §3): two halves, 18 apart, the label on the left and the switch on the right
        const int half = (iw - 18) / 2;
        muteRow.name.setBounds (ix, y + 2, 40, 20);
        muteRow.seg.setBounds (ix + half - 76, y + 2, 76, 20);
        lockLbl.setBounds (ix + half + 18, y + 2, 34, 20);
        lockToggle.setBounds (ix + iw - 84, y + 2, 84, 20);
        y += rowH;
    }
    y += cardPad - 4;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- MICROPHONE
    top = y;
    y += cardPad;
    head (micHead, &micBadge);
    labelled (rangeLbl, rangeSlider, &rangeVal, 44, 40, 20);
    y += 2;
    row (autoRow);
    y += 2;
    two (centreBtn, pickBtn);
    y += cardPad - btnGap;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // ---- SOUND
    top = y;
    y += cardPad;
    head (soundHead, nullptr);
    labelled (modeLbl, modeSeg, nullptr, 44, 0, 22);
    sep();
    y -= 2;
    row (pitchRow);
    separators.push_back ({ (int) cards.size(), y });
    row (panRow);
    separators.push_back ({ (int) cards.size(), y });
    row (micPanRow);
    y += cardPad - 4;
    cards.push_back ({ x0, top, cw, y - top });
    y += cardGap;

    // the title line of a card that folds: triangle, title, then what it shows on the right
    auto foldHead = [&] (FoldHead& f, int fold)
    {
        f.setBounds (x0, y - cardPad, cw, isCardOpen (fold) ? FoldHead::kHeight : FoldHead::kClosed);
    };
    auto endCard = [&] (int top2) { cards.push_back ({ x0, top2, cw, y - top2 }); y += cardGap; };

    // ---- SAMPLING (folds; closed, the meter and the state stay)
    top = y;
    y += cardPad;
    {
        foldHead (samplingFold, foldSampling);
        const int bw = recBadge.getIdealWidth();
        recBadge.setBounds (ix + iw - bw, y - 1, bw, 16);
        const int titleW = samplingFold.getTextEnd() - 10 + 4;
        const int slotW = (int) std::ceil (textWidth (mono (9.0f), u8 ("\xe2\x97\x8f REC 0:00.0"))) + 14;
        recMeter.setBounds (ix + titleW, y + 2, iw - titleW - slotW - 8, 10);
        y += 14;
    }
    if (isCardOpen (foldSampling))
    {
        y += 6;
        labelled (recSourceLbl, recSourceBox, nullptr, 52, 0, 22);
        y += 6;
        labelled (recGainLbl, recGain, &recGainVal, 52, 50, 20);
        y += 1;   // sliders in a row: 1 px apart (guide §3)
        labelled (recStartLbl, recThreshold, &recStartVal, 52, 50, 20);
        y += 6;
        recBtn.setBounds (ix, y, iw, 26);
        y += 26;
    }
    y += cardPad;
    endCard (top);

    // ---- SESSIONS (folds; closed, the session's name)
    top = y;
    y += cardPad;
    foldHead (sessionsFold, foldSessions);
    { const int bw = sessionsBadge.getIdealWidth(); sessionsBadge.setBounds (ix + iw - bw, y - 1, bw, 16); }
    y += 14;
    if (isCardOpen (foldSessions))
    {
        y += 6;
        sessionRow.setBounds (ix, y, iw, ixi::SessionRow::idealHeight);
        y += ixi::SessionRow::idealHeight;
    }
    y += cardPad;
    endCard (top);

    // ---- SETTINGS (folds; closed, the scale or the grid). Guide order: Pitch Range + Grid, Background | Guides,
    // the app's own switches, reset to default
    top = y;
    y += cardPad;
    foldHead (settingsFold, foldSettings);
    { const int bw = settingsBadge.getIdealWidth(); settingsBadge.setBounds (ix + iw - bw, y - 1, bw, 16); }
    y += 14;
    if (isCardOpen (foldSettings))
    {
        y += 6;
        pitchLbl.setBounds (ix, y, iw - 100, 16);
        pitchVal.setBounds (ix + iw - 100, y, 100, 16);
        y += 16;
        pitchRange.setBounds (ix - 5, y, iw + 10, 22);
        y += 21;
        pitchScale.setBounds (ix, y, iw, 12);
        y += 12 + 4;
        {
            auto r = Rectangle<int> (ix, y, iw, 22);
            gridLbl.setBounds (r.removeFromLeft (38));
            r.removeFromLeft (6);
            gridBox.setBounds (r.removeFromLeft (92));
            r.removeFromLeft (6);
            scaleBox.setBounds (r);
            y += 22;
        }
        sep();
        {
            const int half = (iw - 6) / 2;
            bgLbl.setBounds (ix, y, 66, btnH);
            bgBtn.setBounds (ix + 68, y + 2, 26, btnH - 4);
            guidesBtn.setBounds (ix + iw - half, y, half, btnH);
            y += btnH + 2;
        }
        {
            auto r = Rectangle<int> (ix, y, iw, 22);
            imageLbl.setBounds (r.removeFromLeft (66));
            if (model.bgImage.hasLink()) { imageClearBtn.setBounds (r.removeFromRight (22)); r.removeFromRight (6); }
            imageBtn.setBounds (r);
            y += 22 + 4;
        }
        if (model.bgImage.hasLink())
        {
            labelled (amountLbl, amountSlider, &amountVal, 60, 40, 20);
            y += 4;
            labelled (fitLbl, fitSeg, nullptr, 60, 0, 22);
            y += 2;
        }
        limiterBadge.setBounds (ix + 50, y + 4, 58, 16);
        row (limiterRow);
        row (infoRow);
        sep();
        resetBtn.setBounds (ix + iw - 104, y, 104, 20);
        y += 20;
    }
    y += cardPad;
    endCard (top);
    contentHeight = y;
    ignoreUnused (btnGap);
    shownAuto = ! model.flag ("autoMove");   // refresh the microphone badge at its new place
    tick();
    repaint();
}

} // namespace stocksynth
