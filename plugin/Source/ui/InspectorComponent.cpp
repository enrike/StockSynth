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
    add ({ &boxesFold, &boxesBadge });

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
    detuneLbl.setText ("Detune");
    detuneSlider.setRange (0.0, DETUNE_MAX_ST * 100.0, 0.0);   // cents
    detuneSlider.setDoubleClickReturnValue (true, 0.0);
    detuneSlider.setTooltip ("Random detune, up to +/- 100 cents around the box's pitch. Loop: a new one every time it starts and at every repetition, which then lasts a little "
                             "more or less. Stutter: it wanders slowly, each box on its own. With the Scale and Harmonic grids, around the note that sounds. Double-click: off");
    detuneSlider.onValueChange = [this] { if (! updating) model.setDetuneSelected ((float) detuneSlider.getValue() / 100.0f); };
    add ({ &detuneLbl, &detuneSlider, &detuneVal });
    lockLbl.setText ("Lock");
    lockLbl.setTooltip ("Lock boxes so that they do not move sideways (PAN) or up and down (PITCH)");
    lockToggle.onChange = [this] (int which, bool on) { model.setLockSelected (which == 0, on); };
    add ({ &lockLbl, &lockToggle });

    // ---------------- MICROPHONE
    add ({ &micFold, &micBadge });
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
    add ({ &soundFold, &soundBadge });
    modeLbl.setText ("Mode");
    modeLbl.setTooltip ("How every box plays its sample (keys 1, 2)");
    modeSeg.onChange = [this] (int i) { if (! updating) setParam ("mode", (float) kOfferedModes[i]); syncParams(); };
    add ({ &modeLbl, &modeSeg });
    initRow (randomRow, "Random start", "Only in Stutter. On: each restart is at a random point of the sound, another one for each box. Off: always at its beginning");
    randomRow.seg.onChange = [this] (bool on) { if (! updating) setParam ("randomStart", on ? 1.0f : 0.0f); syncParams(); };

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

    // ---------------- SESSIONS, SETTINGS (ixi template)
    add ({ &sessionsFold, &settingsFold, &sessionsBadge, &settingsBadge, &resetBtn });
    for (auto [h, c] : { std::pair<FoldHead*, Component*> { &boxesFold, &boxesBadge }, { &micFold, &micBadge }, { &soundFold, &soundBadge }, { &samplingFold, &recBadge },
                         { &samplingFold, &recMeter }, { &sessionsFold, &sessionsBadge }, { &settingsFold, &settingsBadge } })
        h->alsoOn (*c);
    resetBtn.setTooltip ("Back to the default settings, and the panel's cards to their places (keeps the samples and the session list)");
    resetBtn.onConfirm = [this] { model.resetToDefault(); };
    sessionRow.setNewSessionTooltip ("Start again: the boxes back in their grid with no sample, default settings (the samples stay in the library)");
    bgLbl.setText ("Background");
    bgBtn.onClick = [this]
    {
        auto cs = std::make_unique<ColourSelector> (ColourSelector::showColourspace | ColourSelector::showSliders);
        cs->setCurrentColour (model.background, dontSendNotification);
        cs->setSize (240, 260);
        wheelOnlyScrolls (*cs);   // its sliders were not there when the editor was made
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
    initRow (infoRow, "Info tooltip (F)", "Hovering a box shows its sound, pitch, detune, volume and pan");
    infoRow.seg.onChange = [this] (bool on) { if (! updating) { model.tooltipOn = on; model.notifySettings(); } };
    add ({ &sessionRow });
    sessionRow.onSelect = [this] (int i) { const auto msg = model.selectSession (i); model.notifyToast (msg, model.store.messageIsError); };
    sessionRow.onRemove = [this] (int i) { model.notifyToast (model.store.remove (i)); rebuildSessions(); };
    sessionRow.onSave = [this] { if (onSaveSession) onSaveSession(); };
    sessionRow.onImport = [this] { if (onImportSession) onImportSession(); };
    sessionRow.onNew = [this] { model.newSession(); };

    // ---------------- the cards, in the order of the app; the user moves and folds them (ixi guide §3, "Cards that move")
    cardList = {
        { "boxes", foldBoxes, &boxesFold, { &sampleLbl, &sampleBox, &loadBtn, &deleteSampleBtn, &deleteAllBtn, &detuneLbl, &detuneSlider, &detuneVal, &muteRow.name, &muteRow.seg, &lockLbl, &lockToggle } },
        { "microphone", foldMic, &micFold, { &rangeLbl, &rangeSlider, &rangeVal, &autoRow.name, &autoRow.seg, &centreBtn, &pickBtn } },
        { "sound", foldSound, &soundFold, { &modeLbl, &modeSeg, &randomRow.name, &randomRow.seg, &pitchRow.name, &pitchRow.seg, &panRow.name, &panRow.seg, &micPanRow.name, &micPanRow.seg } },
        { "sampling", foldSampling, &samplingFold, { &recSourceLbl, &recSourceBox, &recGainLbl, &recGain, &recGainVal, &recStartLbl, &recThreshold, &recStartVal, &recBtn } },
        { "sessions", foldSessions, &sessionsFold, { &sessionRow } },
        { "settings", foldSettings, &settingsFold, { &pitchLbl, &pitchVal, &pitchRange, &pitchScale, &gridLbl, &gridBox, &scaleBox, &bgLbl, &bgBtn, &guidesBtn,
                                                     &imageLbl, &imageBtn, &imageClearBtn, &amountLbl, &amountSlider, &amountVal, &fitLbl, &fitSeg,
                                                     &limiterRow.name, &limiterRow.seg, &limiterBadge, &infoRow.name, &infoRow.seg, &resetBtn } } };
    int (InspectorContent::* const layOuts[]) (Rectangle<int>) = { &InspectorContent::layOutBoxes, &InspectorContent::layOutMic, &InspectorContent::layOutSound,
                                                                 &InspectorContent::layOutSampling, &InspectorContent::layOutSessions, &InspectorContent::layOutSettings };
    for (size_t i = 0; i < cardList.size(); ++i)
    {
        const auto& c = cardList[i];
        cards.add (c.name, c.body, [this, fn = layOuts[i]] (Rectangle<int> area) { return (this->*fn) (area); });
        c.head->onToggle = [this, fold = c.fold] { toggleCard (fold); };
    }
    cards.onHeight = [this]
    {
        model.cardOrder = shownOrder = cards.getOrder();   // with the app's state, not in the session files
        resized();
        if (onHeightChanged) onHeightChanged();
    };
    cards.onFold = [this] (const String& name) { for (auto& c : cardList) if (name == c.name) { toggleCard (c.fold); return; } };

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

/** The cards as the model says: what is open and their order. */
void InspectorContent::applyFolds()
{
    cards.cancelDrag();
    shownFolded = model.foldedCards;
    for (auto& c : cardList)
    {
        const bool open = isCardOpen (c.fold);
        cards.setOpen (c.name, open);
        c.head->setOpen (open);
        for (auto* b : c.body) b->setVisible (open);   // or a menu of a closed card keeps the keyboard
    }
    limiterBadge.setVisible (isCardOpen (foldSettings) && limiterWorks());
    showImageRows();
    syncFoldBadges();
    shownOrder = model.cardOrder;
    cards.setOrder (model.cardOrder);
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
    soundBadge.set (String (kModeNames[jlimit (0, kNumModes - 1, (int) std::lround (model.param ("mode")))]).toUpperCase(), Badge::Tone::neutral, false);
    soundBadge.setVisible (! isCardOpen (foldSound));
    for (auto* b : { &soundBadge, &sessionsBadge, &settingsBadge })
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
    boxesBadge.setTooltip (all ? "Sample, Detune, Mute and Lock act on every box. Click a box, Shift+click more or drag a frame to act on some only"
                               : "Sample, Detune, Mute and Lock act on the selected boxes. Click on empty space to act on every box");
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
    {
        const float det = model.boxes[(size_t) targets.front()].detune;
        bool same = true;
        for (int i : targets) same &= std::abs (model.boxes[(size_t) i].detune - det) < 1.0e-6f;
        detuneSlider.setValue (det * 100.0f, dontSendNotification);
        detuneVal.setText (! same ? String ("mixed") : det <= 0 ? String ("off") : u8 ("\xc2\xb1") + String (roundToInt (det * 100.0f)) + " ct");
    }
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
    enableMenu (scaleBox, g == (int) PitchGrid::Scale);
    pitchRow.seg.setState (model.flag ("pitchOn"));
    panRow.seg.setState (model.flag ("panOn"));
    micPanRow.seg.setState (model.flag ("panFromMic"));
    randomRow.seg.setState (model.flag ("randomStart"));
    auto enableRow = [] (ToggleRow& r, bool on)
    {
        for (Component* c : std::initializer_list<Component*> { &r.name, &r.seg }) { c->setEnabled (on); c->setAlpha (on ? 1.0f : 0.45f); }
    };
    enableRow (micPanRow, model.flag ("panOn"));
    enableRow (randomRow, mode == (int) Mode::Stutter);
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
    enableMenu (recSourceBox, ! active);   // R switches it off: the shortcuts must go on working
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
    if (model.foldedCards != shownFolded || model.cardOrder != shownOrder) applyFolds();   // a restored plugin state, or reset to default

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
        if (laidOut) { const int bw = micBadge.getIdealWidth(); micBadge.setBounds (micBadge.getRight() - bw, micBadge.getY(), bw, micBadge.getHeight()); }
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
        if (recBadge.getWidth() != bw && laidOut)
            recBadge.setBounds (recBadge.getRight() - bw, recBadge.getY(), bw, recBadge.getHeight());
        // parameters can change from the host (automation): keep the controls in step
        syncParams();
    }
}

void InspectorContent::paint (Graphics& g)
{
    cards.paint (g);
    g.setColour (muted);
    g.setFont (mono (9.0f));
    if (! pitchScale.isVisible()) return;
    const auto sr = pitchScale.getBounds();
    g.drawText ("-36", sr, Justification::centredLeft);
    g.drawText ("0 st", sr, Justification::centred);
    g.drawText ("+36", sr, Justification::centredRight);
}

// ---------------------------------------------------------------- layout (px: ixi guide §3, "Side panel measures")
static constexpr int kCardPad = 8, kBtnH = 24;

InspectorContent::Flow InspectorContent::begin (Rectangle<int> card, FoldHead& head, int fold, Badge* badge)
{
    Flow f { card, card.getX() + 10, card.getWidth() - 20, card.getY() + FoldHead::kHeight };
    head.setBounds (card.withHeight (isCardOpen (fold) ? FoldHead::kHeight : FoldHead::kClosed));
    if (badge != nullptr) { const int bw = badge->getIdealWidth(); badge->setBounds (f.ix + f.iw - bw, card.getY() + kCardPad - 1, bw, 16); }
    return f;
}

void InspectorContent::separator (Flow& f) { f.y += 6; cards.separator (f.y); f.y += 5; }

void InspectorContent::row (Flow& f, ToggleRow& r)
{
    r.name.setBounds (f.ix, f.y + 2, f.iw - 84, 20);
    r.seg.setBounds (f.ix + f.iw - 76, f.y + 2, 76, 20);
    f.y += 24;
}

void InspectorContent::labelled (Flow& f, Txt& lbl, Component& c, Component* value, int lw, int vw, int h)
{
    lbl.setBounds (f.ix, f.y, lw, h);
    if (value != nullptr) value->setBounds (f.ix + f.iw - vw, f.y, vw, h);
    c.setBounds (f.ix + lw + 6, f.y, f.iw - lw - 6 - (value != nullptr ? vw + 6 : 0), h);
    f.y += h;
}

int InspectorContent::layOutBoxes (Rectangle<int> card)
{
    auto f = begin (card, boxesFold, foldBoxes, &boxesBadge);
    labelled (f, sampleLbl, sampleBox, nullptr, 44, 0, 24);
    f.y += 5;
    {
        auto r = Rectangle<int> (f.ix, f.y, f.iw, kBtnH);
        const int small = (f.iw - 12) / 4;
        deleteAllBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        deleteSampleBtn.setBounds (r.removeFromRight (small));
        r.removeFromRight (6);
        loadBtn.setBounds (r);
        f.y += kBtnH;
    }
    separator (f);
    labelled (f, detuneLbl, detuneSlider, &detuneVal, 44, 50, 20);
    separator (f);
    f.y -= 2;
    // Mute | Lock share one line (ixi guide §3): two halves, 18 apart, the label on the left and the switch on the right
    const int half = (f.iw - 18) / 2;
    muteRow.name.setBounds (f.ix, f.y + 2, 40, 20);
    muteRow.seg.setBounds (f.ix + half - 76, f.y + 2, 76, 20);
    lockLbl.setBounds (f.ix + half + 18, f.y + 2, 34, 20);
    lockToggle.setBounds (f.ix + f.iw - 84, f.y + 2, 84, 20);
    return f.y + 24 + kCardPad - 4;
}

int InspectorContent::layOutMic (Rectangle<int> card)
{
    auto f = begin (card, micFold, foldMic, &micBadge);
    labelled (f, rangeLbl, rangeSlider, &rangeVal, 44, 40, 20);
    f.y += 2;
    row (f, autoRow);
    f.y += 2;
    const int half = (f.iw - 6) / 2;
    centreBtn.setBounds (f.ix, f.y, half, kBtnH);
    pickBtn.setBounds (f.ix + f.iw - half, f.y, half, kBtnH);
    return f.y + kBtnH + kCardPad;
}

int InspectorContent::layOutSound (Rectangle<int> card)   // closed, the Mode
{
    auto f = begin (card, soundFold, foldSound, &soundBadge);
    labelled (f, modeLbl, modeSeg, nullptr, 44, 0, 22);
    separator (f);
    f.y -= 2;
    row (f, randomRow);
    cards.separator (f.y);
    row (f, pitchRow);
    cards.separator (f.y);
    row (f, panRow);
    cards.separator (f.y);
    row (f, micPanRow);
    return f.y + kCardPad - 4;
}

int InspectorContent::layOutSampling (Rectangle<int> card)   // closed, the meter and the state stay
{
    auto f = begin (card, samplingFold, foldSampling, &recBadge);
    const int titleW = samplingFold.getTextEnd() - 10 + 4;
    const int slotW = (int) std::ceil (textWidth (mono (9.0f), u8 ("\xe2\x97\x8f REC 0:00.0"))) + 14;
    recMeter.setBounds (f.ix + titleW, card.getY() + kCardPad + 2, f.iw - titleW - slotW - 8, 10);
    labelled (f, recSourceLbl, recSourceBox, nullptr, 52, 0, 22);
    f.y += 6;
    labelled (f, recGainLbl, recGain, &recGainVal, 52, 50, 20);
    f.y += 1;   // sliders in a row: 1 px apart (guide §3)
    labelled (f, recStartLbl, recThreshold, &recStartVal, 52, 50, 20);
    f.y += 6;
    recBtn.setBounds (f.ix, f.y, f.iw, 26);
    return f.y + 26 + kCardPad;
}

int InspectorContent::layOutSessions (Rectangle<int> card)   // closed, the session's name
{
    auto f = begin (card, sessionsFold, foldSessions, &sessionsBadge);
    sessionRow.setBounds (f.ix, f.y, f.iw, ixi::SessionRow::idealHeight);
    return f.y + ixi::SessionRow::idealHeight + kCardPad;
}

/** Closed, the scale or the grid. Guide order: Pitch Range + Grid, Background | Guides, the app's own switches, reset to default. */
int InspectorContent::layOutSettings (Rectangle<int> card)
{
    auto f = begin (card, settingsFold, foldSettings, &settingsBadge);
    pitchLbl.setBounds (f.ix, f.y, f.iw - 100, 16);
    pitchVal.setBounds (f.ix + f.iw - 100, f.y, 100, 16);
    f.y += 16;
    pitchRange.setBounds (f.ix - 5, f.y, f.iw + 10, 22);
    f.y += 21;
    pitchScale.setBounds (f.ix, f.y, f.iw, 12);
    f.y += 12 + 4;
    {
        auto r = Rectangle<int> (f.ix, f.y, f.iw, 22);
        gridLbl.setBounds (r.removeFromLeft (38));
        r.removeFromLeft (6);
        gridBox.setBounds (r.removeFromLeft (92));
        r.removeFromLeft (6);
        scaleBox.setBounds (r);
        f.y += 22;
    }
    separator (f);
    {
        const int half = (f.iw - 6) / 2;
        bgLbl.setBounds (f.ix, f.y, 66, kBtnH);
        bgBtn.setBounds (f.ix + 68, f.y + 2, 26, kBtnH - 4);
        guidesBtn.setBounds (f.ix + f.iw - half, f.y, half, kBtnH);
        f.y += kBtnH + 2;
    }
    {
        auto r = Rectangle<int> (f.ix, f.y, f.iw, 22);
        imageLbl.setBounds (r.removeFromLeft (66));
        if (model.bgImage.hasLink()) { imageClearBtn.setBounds (r.removeFromRight (22)); r.removeFromRight (6); }
        imageBtn.setBounds (r);
        f.y += 22 + 4;
    }
    if (model.bgImage.hasLink())
    {
        labelled (f, amountLbl, amountSlider, &amountVal, 60, 40, 20);
        f.y += 4;
        labelled (f, fitLbl, fitSeg, nullptr, 60, 0, 22);
        f.y += 2;
    }
    limiterBadge.setBounds (f.ix + 50, f.y + 4, 58, 16);
    row (f, limiterRow);
    row (f, infoRow);
    separator (f);
    resetBtn.setBounds (f.ix + f.iw - 104, f.y, 104, 20);
    return f.y + 20 + kCardPad;
}

void InspectorContent::resized()
{
    contentHeight = cards.layOut (8, 6, getWidth() - 16);
    laidOut = true;
    shownAuto = ! model.flag ("autoMove");   // refresh the microphone badge at its new place
    tick();
    repaint();
}

} // namespace stocksynth
