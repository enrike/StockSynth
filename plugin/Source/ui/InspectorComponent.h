// StockSynth — right panel in cards: BOXES, MICROPHONE, SOUND, SAMPLING, SESSIONS, SETTINGS (docs/DESIGN.md §5);
// the last three fold (ixi guide §3, "Cards that fold").
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"
#include "../ixi/look/IxiUiKit.h"
#include "../ixi/session/SessionRow.h"

namespace stocksynth
{

/** The shared look + a two-value slider (pitch range). */
class StockSynthLookAndFeel : public ixi::ui::IxiLookAndFeel
{
public:
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
};

/** N equal segments, one selected (the Mode: Stutter / Gap loop / Loop); the look of ixi::ui::SegmentedToggle. */
class ChoiceToggle : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoiceToggle (juce::StringArray labelsToUse, juce::Colour selectedColour)
        : labels (std::move (labelsToUse)), col (selectedColour)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void setSelected (int i) { if (i != selected) { selected = i; repaint(); } }
    int getSelected() const { return selected; }
    std::function<void (int)> onChange;

    void paint (juce::Graphics& g) override
    {
        using namespace ixi::ui;
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (slate100); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (slate200); g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setFont (mono (10.0f));
        for (int i = 0; i < labels.size(); ++i)
        {
            const auto seg = segment (i).toFloat();
            if (i == selected) { g.setColour (col); g.fillRoundedRectangle (seg, 2.0f); }
            g.setColour (i == selected ? juce::Colours::white : muted);
            g.drawText (labels[i], seg, juce::Justification::centred, false);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < labels.size(); ++i)
            if (segment (i).contains (e.getPosition()) && i != selected)
            {
                selected = i;
                repaint();
                if (onChange) onChange (i);
            }
    }
    juce::Rectangle<int> segment (int i) const
    {
        auto r = getLocalBounds().reduced (2);
        const int n = std::max (1, labels.size());
        const int x0 = r.getX() + r.getWidth() * i / n, x1 = r.getX() + r.getWidth() * (i + 1) / n;
        return r.withX (x0).withWidth (x1 - x0);
    }

private:
    juce::StringArray labels;
    juce::Colour col;
    int selected = 0;
};

/** SAMPLING card meter: the chosen source (one bar if mono) with the Start at level (from Lauki). */
class RecMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    void update (float peakL, float peakR, bool stereo, float thresholdDb, double dtSec);
    void paint (juce::Graphics&) override;
private:
    struct Ch { float disp = -90, hold = -90; double holdUntil = 0; };
    Ch chans[2];
    bool stereo = true;
    float threshold = -61;
    juce::String lastKey;
    float xOf (float db) const;
};

class InspectorContent : public juce::Component, private Model::Listener
{
public:
    InspectorContent (Model&, juce::AudioProcessorValueTreeState&);
    ~InspectorContent() override;
    void tick();                       // ~15 Hz
    void syncFromModel();
    void syncParams();
    int idealHeight() const { return contentHeight; }
    std::function<void()> onToggleGuides, onLoadSamples, onSaveSession, onImportSession, onLoadImage;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    // for the tests
    juce::String scopeText() const { return boxesBadge.getText(); }
    bool scopeIsAll() const { return boxesBadge.isAll(); }
    bool muteMixed() const { return muteRow.seg.isMixed(); }
    bool muteShownOn() const { return muteRow.seg.getState(); }
    ixi::SessionRow sessionRow { "StockSynth" };
    juce::ComboBox sampleBox;
    ChoiceToggle modeSeg { { "Stutter", "Gap loop", "Loop" }, ixi::ui::slate800 };

private:
    void boxesChanged() override { syncFromModel(); }
    void selectionChanged() override { syncFromModel(); }
    void libraryChanged() override { rebuildSampleList(); syncFromModel(); }
    void settingsChanged() override { syncFromModel(); syncParams(); }
    void sessionsChanged() override { rebuildSessions(); }
    void recorderChanged() override { syncRecorder(); }

    void rebuildSampleList();
    void rebuildSessions();
    void syncRecorder();
    void setParam (const char* id, float v) { model.setParam (id, v); }

    Model& model;
    juce::AudioProcessorValueTreeState& apvts;
    bool updating = false;

    using Btn = ixi::ui::StyledButton;
    using Txt = ixi::ui::TextItem;
    /** OFF / ON switch that can also show "mixed" (some boxes on, some off): neither side lit; a click sets all. */
    class MixedToggle : public ixi::ui::SegmentedToggle
    {
    public:
        using SegmentedToggle::SegmentedToggle;
        void setMixed (bool m) { if (m != mixed) { mixed = m; repaint(); } }
        bool isMixed() const { return mixed; }
        void paint (juce::Graphics& g) override
        {
            if (! mixed) { SegmentedToggle::paint (g); return; }
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (ixi::ui::slate100); g.fillRoundedRectangle (r, 3.0f);
            g.setColour (ixi::ui::slate200); g.drawRoundedRectangle (r, 3.0f, 1.0f);
            g.setColour (ixi::ui::muted);
            g.setFont (ixi::ui::mono (10.0f));
            g.drawText ("OFF", getLocalBounds().withWidth (getWidth() / 2), juce::Justification::centred, false);
            g.drawText ("ON", getLocalBounds().withTrimmedLeft (getWidth() / 2), juce::Justification::centred, false);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! mixed) { SegmentedToggle::mouseDown (e); return; }
            mixed = false;
            const bool on = e.x >= getWidth() / 2;
            setState (on);
            repaint();
            if (onChange) onChange (on);
        }
    private:
        bool mixed = false;
    };

    /** The BOXES card's scope: "BOX 3", "3 BOXES", or a solid amber "ALL BOXES" (ixi guide §3). */
    class ScopeBadge : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        void set (const juce::String& t, bool all)
        {
            if (t == text && all == allBoxes) return;
            text = t; allBoxes = all; repaint();
        }
        const juce::String& getText() const { return text; }
        bool isAll() const { return allBoxes; }
        int getIdealWidth() const { return (int) std::ceil (ixi::ui::textWidth (ixi::ui::mono (9.0f), text)) + 16; }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const auto bg = allBoxes ? ixi::ui::amber : juce::Colour (0xffdbeafe);
            g.setColour (bg); g.fillRoundedRectangle (r, r.getHeight() / 2);
            g.setColour (allBoxes ? ixi::ui::amber : juce::Colour (0xff93c5fd)); g.drawRoundedRectangle (r, r.getHeight() / 2, 1.0f);
            g.setColour (allBoxes ? juce::Colours::white : juce::Colour (0xff1e40af));
            g.setFont (ixi::ui::mono (9.0f));
            g.drawText (text, getLocalBounds(), juce::Justification::centred, false);
        }
    private:
        juce::String text;
        bool allBoxes = false;
    };

    struct ToggleRow
    {
        Txt name { ixi::ui::sans (11.0f), ixi::ui::slate700 };
        MixedToggle seg;
        explicit ToggleRow (juce::Colour c) : seg ("OFF", "ON", c) {}
    };

    // BOXES
    ixi::ui::Heading boxesHead { "Boxes" };
    ScopeBadge boxesBadge;
    Btn selectAllBtn { "Select all", Btn::normal(), 11.0f }, selectNoneBtn { "Select none", Btn::normal(), 11.0f };
    Txt sampleLbl;
    Btn loadBtn { "Load Sample(s)", Btn::dark(), 11.0f };
    ixi::ui::ConfirmButton deleteSampleBtn { "delete", Btn::danger(), 10.0f }, deleteAllBtn { "delete all", Btn::danger(), 10.0f };
    ToggleRow muteRow { juce::Colour (0xffbe123c) };

    // MICROPHONE
    ixi::ui::Heading micHead { "Microphone" };
    ixi::ui::Badge micBadge;
    Txt rangeLbl, rangeVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::Slider rangeSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ToggleRow autoRow { juce::Colour (0xff2563eb) };
    Btn centreBtn { "Centre", Btn::normal(), 11.0f }, pickBtn { "Pick up", Btn::normal(), 11.0f };

    // SOUND
    ixi::ui::Heading soundHead { "Sound" };
    Txt modeLbl, modeHelp { ixi::ui::sans (10.0f), ixi::ui::muted };
    Txt pitchLbl, pitchVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight }, pitchScale;
    juce::Slider pitchRange { juce::Slider::TwoValueHorizontal, juce::Slider::NoTextBox };
    Txt gridLbl;
    juce::ComboBox gridBox, scaleBox;
    ToggleRow pitchRow { juce::Colour (0xff059669) }, panRow { juce::Colour (0xff059669) };

    // SAMPLING
    ixi::ui::Heading samplingHead { "Sampling" };
    ixi::ui::Badge recBadge;
    RecMeter recMeter;
    Txt recSourceLbl, recStartLbl, recStartVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    Txt recGainLbl, recGainVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::Slider recGain { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::ComboBox recSourceBox;
    juce::Slider recThreshold { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    Btn recBtn { {}, Btn::danger(), 12.0f };
    double lastRecTick = 0;
    bool recBlink = false;

    // SESSIONS, SETTINGS
    ixi::ui::Heading sessionsHead { "Sessions" }, settingsHead { "Settings" };
    ixi::ui::Badge sessionsBadge, settingsBadge;   // shown while the card is closed
    ixi::ui::ConfirmButton resetBtn { "reset to default", Btn::danger(), 10.0f };
    // Background image (ixi guide §3): Image [Load Image | name][x]; with an image, Amount and Fit
    Txt imageLbl, amountLbl, amountVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight }, fitLbl;
    Btn imageBtn { "Load Image", Btn::normal(), 10.0f }, imageClearBtn { ixi::ui::u8 (IXI_TIMES), Btn::danger(), 12.0f };
    juce::Slider amountSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ChoiceToggle fitSeg { { "Stretch", "Crop" }, ixi::ui::slate800 };
    bool shownImage = false;
    void showImageRows();

    /** The title line of a card that folds: a click anywhere on it opens or closes the card; draws the triangle. */
    class FoldHead : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        std::function<void()> onClick;
        bool open = true;
        void paint (juce::Graphics& g) override
        {
            juce::Path p;
            const float cx = 14.0f, cy = 15.0f;   // inside the card padding, on the title's line
            if (open) p.addTriangle (cx - 4, cy - 2, cx + 4, cy - 2, cx, cy + 3);
            else      p.addTriangle (cx - 2, cy - 4, cx - 2, cy + 4, cx + 3, cy);
            g.setColour (ixi::ui::muted);
            g.fillPath (p);
        }
        void mouseUp (const juce::MouseEvent& e) override { if (e.mouseWasClicked() && onClick) onClick(); }
    };
    enum Fold { foldSampling = 1, foldSessions = 2, foldSettings = 4 };
    FoldHead samplingFold, sessionsFold, settingsFold;
    int shownFolded = -1;
    void applyFolds();
    void syncFoldBadges();
public:
    std::function<void()> onHeightChanged;
    bool isCardOpen (int fold) const { return (model.foldedCards & fold) == 0; }
    void toggleCard (int fold);
private:
    Txt bgLbl;
    Btn bgBtn { {}, Btn::normal(), 10.0f }, guidesBtn { "Show Guides (G)", Btn::normal(), 11.0f };
    ToggleRow infoRow { juce::Colour (0xff2563eb) };

    std::vector<juce::Rectangle<int>> cards;
    std::vector<std::pair<int, int>> separators;   // card index, y
    int contentHeight = 900;
    bool shownAuto = false, shownCarried = false;
};

class InspectorComponent : public juce::Component
{
public:
    InspectorComponent (Model& m, juce::AudioProcessorValueTreeState& a) : content (m, a)
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);
        content.onHeightChanged = [this] { resized(); };   // a card opened or closed
    }
    void paint (juce::Graphics& g) override { g.fillAll (ixi::ui::panel); }
    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        content.setSize (getWidth() - (getHeight() < content.idealHeight() ? 8 : 0), content.idealHeight());
    }
    InspectorContent content;
private:
    juce::Viewport viewport;
};

} // namespace stocksynth
