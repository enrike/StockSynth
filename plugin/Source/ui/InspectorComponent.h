// StockSynth — right panel in cards: BOXES, MICROPHONE, SOUND, SAMPLING, SESSIONS, SETTINGS (docs/DESIGN.md §5);
// the user moves and folds them (ixi guide §3, "Cards that move").
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"
#include "../ixi/look/IxiUiKit.h"
#include "../ixi/session/SessionRow.h"
#include "../ixi/ui/CardStack.h"

namespace stocksynth
{

/** N equal segments, one selected (the Mode: Stutter / Loop), or none; the look of ixi::ui::SegmentedToggle. */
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

/** Several independent switches in one control (Lock: PAN | PITCH), from Lauki. A line under the text: on in some of the boxes. */
class MultiToggle : public juce::Component, public juce::TooltipClient
{
public:
    enum State { Off, On, Mixed };
    struct Item { juce::String text; juce::Colour colour; juce::String tooltip; };
    explicit MultiToggle (std::vector<Item> i) : items (std::move (i)), st (items.size(), Off)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    void set (std::vector<State> s) { if (st != s) { st = std::move (s); repaint(); } }
    State get (int i) const { return st[(size_t) i]; }
    std::function<void (int index, bool on)> onChange;
    juce::Rectangle<float> part (int i) const;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::String getTooltip() override { return items[(size_t) partAt (getMouseXYRelative().toFloat())].tooltip; }
private:
    int partAt (juce::Point<float>) const;
    std::vector<Item> items;
    std::vector<State> st;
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
    void paintOverChildren (juce::Graphics& g) override { cards.paintOver (g); }
    void resized() override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    bool cancelCardDrag() { return cards.cancelDrag(); }

    // for the tests
    ixi::ui::CardStack& getCards() { return cards; }
    juce::String soundBadgeText() const { return soundBadge.isVisible() ? soundBadge.getText() : juce::String(); }
    juce::String scopeText() const { return boxesBadge.getText(); }
    bool scopeIsAll() const { return boxesAll; }
    bool muteMixed() const { return muteRow.seg.isMixed(); }
    bool randomStartEnabled() const { return randomRow.seg.isEnabled(); }
    bool muteShownOn() const { return muteRow.seg.getState(); }
    ixi::SessionRow sessionRow { "StockSynth" };
    juce::ComboBox sampleBox;
    ChoiceToggle modeSeg { { "Stutter", "Loop" }, ixi::ui::slate800 };   // kOfferedModes
    MultiToggle lockToggle { {
        { "PAN", juce::Colour (0xffbe123c), "Lock the pan: the box only moves up and down. Also in the right-click menu" },
        { "PITCH", juce::Colour (0xffbe123c), "Lock the pitch: the box only moves left and right. Also in the right-click menu" } } };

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
    struct ToggleRow
    {
        Txt name { ixi::ui::sans (11.0f), ixi::ui::slate700 };
        ixi::ui::SegmentedToggle seg;
        explicit ToggleRow (juce::Colour c) : seg ("OFF", "ON", c) {}
    };

    // BOXES
    ixi::ui::Badge boxesBadge;
    Txt sampleLbl, lockLbl { ixi::ui::sans (11.0f), ixi::ui::slate700 };
    Btn loadBtn { "Load Sample(s)", Btn::dark(), 11.0f };
    ixi::ui::ConfirmButton deleteSampleBtn { "delete", Btn::danger(), 10.0f }, deleteAllBtn { "delete all", Btn::danger(), 10.0f };
    ToggleRow muteRow { juce::Colour (0xffbe123c) };
    Txt detuneLbl, detuneVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
public:
    juce::Slider detuneSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };   // in cents
    const juce::String& detuneText() const { return detuneVal.getText(); }
private:

    // MICROPHONE
    ixi::ui::Badge micBadge;
    Txt rangeLbl, rangeVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight };
    juce::Slider rangeSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ToggleRow autoRow { juce::Colour (0xff2563eb) };
    Btn centreBtn { "Centre", Btn::normal(), 11.0f }, pickBtn { "Pick up", Btn::normal(), 11.0f };

    // SOUND
    ixi::ui::Badge soundBadge;         // the Mode, shown while the card is closed
    Txt modeLbl;
    Txt pitchLbl, pitchVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight }, pitchScale;
    ixi::ui::RangeSlider pitchRange;
    Txt gridLbl;
    juce::ComboBox gridBox, scaleBox;
    ToggleRow randomRow { juce::Colour (0xff059669) };
    ToggleRow pitchRow { juce::Colour (0xff059669) }, panRow { juce::Colour (0xff059669) }, micPanRow { juce::Colour (0xff059669) };

    // SAMPLING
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
    ixi::ui::Badge sessionsBadge, settingsBadge;   // shown while the card is closed
    ixi::ui::ConfirmButton resetBtn { "reset to default", Btn::danger(), 10.0f };
    // Background image (ixi guide §3): Image [Load Image | name][x]; with an image, Amount and Fit
    Txt imageLbl, amountLbl, amountVal { ixi::ui::mono (10.0f), ixi::ui::slate700, juce::Justification::centredRight }, fitLbl;
    Btn imageBtn { "Load Image", Btn::normal(), 10.0f }, imageClearBtn { ixi::ui::u8 (IXI_TIMES), Btn::danger(), 12.0f };
    juce::Slider amountSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    ChoiceToggle fitSeg { { "Stretch", "Crop" }, ixi::ui::slate800 };
    bool shownImage = false;
    void showImageRows();

    enum Fold { foldSampling = 1, foldSessions = 2, foldSettings = 4, foldBoxes = 8, foldMic = 16, foldSound = 32 };
    ixi::ui::FoldHead boxesFold { "Boxes" }, micFold { "Microphone" }, soundFold { "Sound" }, samplingFold { "Sampling" }, sessionsFold { "Sessions" }, settingsFold { "Settings" };
    bool boxesAll = true;
    int shownFolded = -1;
    juce::StringArray shownOrder;
    void applyFolds();
    void syncFoldBadges();
public:
    std::function<void()> onHeightChanged;
    bool isCardOpen (int fold) const { return (model.foldedCards & fold) == 0; }
    void toggleCard (int fold);
private:
    Txt bgLbl;
    Btn bgBtn { {}, Btn::normal(), 10.0f }, guidesBtn { "Show Guides (G)", Btn::normal(), 11.0f };
    ToggleRow limiterRow { juce::Colour (0xff059669) };   // it is about the sound, as Pitch and Pan
    ixi::ui::Badge limiterBadge;       // how much it turns down, while it does
    bool limiterWorks() const { return shownReduction <= -0.1f; }
    float shownReduction = 0;          // dB, 0 or less
    double shownReductionAt = 0;
    ToggleRow infoRow { juce::Colour (0xff2563eb) };

    /** What a card's layout goes down with: its inner left edge and width, and how far it is. */
    struct Flow { juce::Rectangle<int> card; int ix, iw, y; };
    Flow begin (juce::Rectangle<int> card, ixi::ui::FoldHead&, int fold, ixi::ui::Badge*);
    void separator (Flow&);
    void row (Flow&, ToggleRow&);
    void labelled (Flow&, Txt&, juce::Component&, juce::Component* value, int labelW, int valueW, int h);
    int layOutBoxes (juce::Rectangle<int>);
    int layOutMic (juce::Rectangle<int>);
    int layOutSound (juce::Rectangle<int>);
    int layOutSampling (juce::Rectangle<int>);
    int layOutSessions (juce::Rectangle<int>);
    int layOutSettings (juce::Rectangle<int>);

    struct CardInfo { const char* name; int fold; ixi::ui::FoldHead* head; std::vector<juce::Component*> body; };   // the name is in the saved order: it never changes
    std::vector<CardInfo> cardList;
    ixi::ui::CardStack cards { *this };
    bool laidOut = false;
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
    /** A click on an empty part, a label or a button gives the keyboard to no menu (ixi guide §10). Once, with everything built. */
    void keepFocus() { keepFocusOf (*this); }
    InspectorContent content;
private:
    static void keepFocusOf (juce::Component& c)
    {
        if (dynamic_cast<juce::ComboBox*> (&c) != nullptr) return;   // the menus still take it when clicked
        if (! c.getWantsKeyboardFocus() || dynamic_cast<juce::Viewport*> (&c) != nullptr) c.setMouseClickGrabsKeyboardFocus (false);
        for (auto* child : c.getChildren()) keepFocusOf (*child);
    }
    juce::Viewport viewport;
};

} // namespace stocksynth
