// StockSynth — the field: background, guides (pitch lines, pan centre), the 16 boxes, the microphone with its
// circle, selection and the mouse (docs/DESIGN.md §5). The whole field is the stage: positions are normalised and
// distances are in height units (the field is FIELD_H units high), so the circle is round at any window size.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>
#include "../Model.h"

namespace stocksynth
{

class FieldComponent : public juce::Component,
                       public juce::TooltipClient,
                       private Model::Listener,
                       private juce::Timer
{
public:
    explicit FieldComponent (Model&);
    ~FieldComponent() override;

    void invalidateGuides() { guides = {}; repaint(); }

    // geometry (also used by the tests)
    float unitPx() const { return (float) std::max (1, getHeight()) / FIELD_H; }   // pixels per unit
    float boxPx() const { return std::max (10.0f, BOX_UNITS * unitPx()); }
    juce::Point<float> toPx (float x, float y) const { return { x * (float) getWidth(), (1.0f - y) * (float) getHeight() }; }
    juce::Point<float> toNorm (juce::Point<float> px) const;
    int boxAt (juce::Point<float> px) const;               // index, -1 = none (the top one)
    bool isOnMic (juce::Point<float> px) const;
    int pitchStepCents() const;   // Cents grid: 10 when the marks are 2 px apart or more, else 50 (as Lauki)
    std::vector<std::pair<int, juce::Point<float>>> draggedPositions (juce::Point<float> delta) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;   // mutes the box
    bool isDraggingSound() const { return drag == Drag::Sound && moved; }   // the right button, from one box to another
    void dragSound (juce::Point<float> pointer, bool shift = false);   // with Shift, copy all
    /** Esc: a drag goes back to where it began. False if there was none. */
    bool cancelDrag();
    std::function<void()> onImportSound;   // the box menu
    /** The right button's menu (ixi guide §3): it acts on the selected boxes, this one among them. */
    juce::PopupMenu boxMenu (int index) const;
    enum MenuItem { itemMute = 1, itemImport, itemPlay, itemLockPan, itemLockPitch, itemSound = 100 };
    void boxMenuChosen (int index, int item, bool wasPlaying);
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hoverIndex = -1; }
    juce::String getTooltip() override;

private:
    void timerCallback() override;
    void boxesChanged() override { repaint(); }
    void selectionChanged() override { repaint(); }
    void micChanged() override { updateCursor(); repaint(); }
    void settingsChanged() override { invalidateGuides(); }
    void libraryChanged() override { repaint(); }

    void paintGuides (juce::Graphics&);
    void paintBox (juce::Graphics&, const Box&);
    void paintMic (juce::Graphics&);
    void paintSoundDrag (juce::Graphics&);
    bool updateCopyAll (bool shift);   // true: the label changes
    void endDrag();
    void updateCursor();
    void setRate (int hz);
    juce::Colour ink() const;     // the microphone: black on light backgrounds, light grey on dark ones (original)

    Model& model;
    juce::Image guides;
    ixi::BackImage::Scaled scaledImage;   // the user's image at the field's size
    juce::String guidesKey;

    enum class Drag { None, Boxes, Box, Sound } drag = Drag::None;
    int grabbedIndex = -1, hoverIndex = -1, soundTarget = -1;   // soundTarget: the box under a sound being dragged
    juce::Point<float> dragStart, soundPointer;            // px
    std::vector<std::pair<int, juce::Point<float>>> dragFrom;   // index -> normalised position at mouse down
    juce::Rectangle<float> box;
    bool copyAll = false;          // what the label of the right-button drag says, and what the release does
    bool boxAdds = false, moved = false, clickedInGroup = false;
    std::set<int> boxBase, boxFrom;   // the selection a box selection adds to, and the one there was
    int buttonsUpTicks = 0;
    juce::Point<float> lastMouse { -1.0f, -1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FieldComponent)
};

} // namespace stocksynth
