// StockSynth — the field. SPDX-License-Identifier: GPL-3.0-or-later
#include "FieldComponent.h"
#include "../ixi/look/IxiUiKit.h"

namespace stocksynth
{
using namespace juce;
using namespace ixi::ui;

static constexpr float MIC_UNITS = 15.0f;       // the cross (original: 15 x 15 px)
static constexpr float FAINT = 0.17f;           // silent / muted boxes (original: blend 17)
static const Colour BORDER { 0xff666666 };      // box border (original)
static constexpr float SOUND_DRAG_PX = 4.0f;    // right button: less is a click (ixi guide §3)
static const Colour PLAYHEAD { 0xffdc2626 };    // as Lauki
static const Colour SELECTION { 0xff2563eb };   // selection mark (ixi guide §3), separate from the border

FieldComponent::FieldComponent (Model& m) : model (m)
{
    model.addListener (this);
    setOpaque (true);
    setRepaintsOnMouseActivity (false);
    setRate (15);
}

FieldComponent::~FieldComponent() { model.removeListener (this); }

// ---------------------------------------------------------------- geometry
void FieldComponent::resized()
{
    if (getWidth() > 0 && getHeight() > 0)
    {
        model.aspect.store ((float) getWidth() / (float) getHeight());
        model.notifyMic();   // the circle and the gains of the tooltips
    }
    invalidateGuides();
}

Point<float> FieldComponent::toNorm (Point<float> px) const
{
    return { jlimit (0.0f, 1.0f, px.x / std::max (1.0f, (float) getWidth())),
             jlimit (0.0f, 1.0f, 1.0f - px.y / std::max (1.0f, (float) getHeight())) };
}

int FieldComponent::boxAt (Point<float> px) const
{
    const float half = boxPx() * 0.5f + 2.0f;   // a little margin: the boxes are small
    // the selected boxes are drawn on top, so they are hit first
    for (const bool selectedPass : { true, false })
        for (auto it = model.order.rbegin(); it != model.order.rend(); ++it)
        {
            const auto& b = model.boxes[(size_t) *it];
            if ((model.selected.count (b.index) > 0) != selectedPass) continue;
            const auto c = toPx (b.x, b.y);
            if (std::abs (px.x - c.x) <= half && std::abs (px.y - c.y) <= half) return b.index;
        }
    return -1;
}

bool FieldComponent::isOnMic (Point<float> px) const
{
    const auto m = model.micPosition();
    return toPx (m.x, m.y).getDistanceFrom (px) <= std::max (8.0f, MIC_UNITS * unitPx() * 0.6f);
}

Colour FieldComponent::ink() const
{
    // the original: light grey (200, 200, 200) when R + G + B < 300; with an image, of what is seen of both
    const auto c = model.background;
    const auto& bi = model.bgImage;
    const float k = bi.isValid() ? bi.amount * bi.cover : 0.0f;
    const float light = (float) (c.getRed() + c.getGreen() + c.getBlue()) * (1.0f - k) + 765.0f * bi.brightness * k;
    return light < 300.0f ? Colour (0xffc8c8c8) : Colours::black;
}

/** Only when it changes: every startTimer begins the wait again, and from mouseMove it would stop the field. */
void FieldComponent::setRate (int hz)
{
    if (getTimerInterval() != 1000 / hz) startTimer (1000 / hz);
}

// ---------------------------------------------------------------- timer
void FieldComponent::timerCallback()
{
    // a drag whose mouse-up was lost (focus change...) must not stay on
    // (a few ticks: the mouse-up of a normal click may still be on its way)
    if (drag == Drag::None || ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) buttonsUpTicks = 0;
    else if (++buttonsUpTicks >= 3) endDrag();
    if (drag == Drag::Sound) updateCopyAll (ModifierKeys::getCurrentModifiersRealtime().isShiftDown());   // Shift, with the pointer still
    repaint();
}

void FieldComponent::updateCursor()
{
    if (model.micCarried) { setMouseCursor (MouseCursor::CrosshairCursor); setRate (60); return; }
    if (drag == Drag::None) setRate (15);
    if (drag == Drag::Boxes) setMouseCursor (MouseCursor::DraggingHandCursor);
    else if (hoverIndex >= 0) setMouseCursor (MouseCursor::DraggingHandCursor);
    else if (lastMouse.x >= 0 && ! model.flag ("autoMove") && isOnMic (lastMouse)) setMouseCursor (MouseCursor::PointingHandCursor);
    else setMouseCursor (MouseCursor::NormalCursor);
}

// ---------------------------------------------------------------- painting
int FieldComponent::pitchStepCents() const
{
    const auto p = model.engineParams();
    const float pxPerSt = (float) getHeight() / std::max (1.0f, (float) (p.pitchMax - p.pitchMin));
    return pxPerSt / 10.0f >= 2.0f ? 10 : 50;
}

void FieldComponent::paintGuides (Graphics& g)
{
    const auto p = model.engineParams();
    const String key = String (getWidth()) + "x" + String (getHeight()) + "|" + model.background.toString() + "|"
                     + String ((int) model.guidesVisible) + String ((int) p.pitchOn) + String ((int) p.panOn) + String ((int) p.panFromMic) + "|"
                     + String (p.pitchMin) + ":" + String (p.pitchMax) + ":" + String ((int) p.pitchGrid) + ":" + String (p.scale)
                     + "|" + model.bgImage.id + ":" + String (model.bgImage.amount, 3) + ":" + String ((int) model.bgImage.crop);
    if (guides.isValid() && key == guidesKey) { g.drawImageAt (guides, 0, 0); return; }
    guidesKey = key;
    guides = Image (Image::RGB, std::max (1, getWidth()), std::max (1, getHeight()), false);
    Graphics gg (guides);
    gg.fillAll (model.background);
    // the user's background image, mixed with the colour by Amount (ixi guide §3): drawn once into this cached layer
    if (const auto& bi = model.bgImage; bi.isValid())
        ixi::BackImage::draw (gg, getLocalBounds().toFloat(), bi.image, bi.amount, bi.crop, scaledImage);
    else scaledImage = {};
    if (! model.guidesVisible) { g.drawImageAt (guides, 0, 0); return; }

    const float W = (float) getWidth(), H = (float) getHeight();
    const Colour line = ink() == Colours::black ? Colours::black : Colours::white;
    auto yOf = [&] (double st) { return (float) (H * (1.0 - (st - p.pitchMin) / (p.pitchMax - p.pitchMin))); };
    gg.setFont (mono (9.0f));

    if (p.pitchOn)
    {
        const double lo = p.pitchMin, hi = p.pitchMax;
        auto hline = [&] (double st, float alpha, const String& label)
        {
            const float y = yOf (st);
            gg.setColour (line.withAlpha (alpha));
            gg.fillRect (0.0f, std::round (y), W, 1.0f);
            if (label.isNotEmpty())
            {
                gg.setColour (line.withAlpha (0.45f));
                gg.drawText (label, Rectangle<float> (4, y - 12, 60, 11), Justification::bottomLeft);
            }
        };
        const float semitonePx = H / (float) (hi - lo);
        if (p.pitchGrid == PitchGrid::Cents)
        {
            const int tick = pitchStepCents();
            for (int k = (int) std::ceil (lo * 100.0 / tick) * tick; k <= (int) std::floor (hi * 100.0); k += tick)
            {
                const bool semi = k % 100 == 0, half = k % 50 == 0;
                const float tw = semi ? 11.0f : half ? 7.0f : 4.0f, th = semi ? 1.5f : 1.0f;
                gg.setColour (line.withAlpha (semi ? 0.35f : 0.22f));
                gg.fillRect (0.0f, std::round (yOf (k / 100.0)) - th / 2, tw, th);
            }
        }
        if (p.pitchGrid == PitchGrid::Harmonic)
        {
            // the harmonics' names on the right: the numbered pitch references take the left
            const int count = harmonicCount (lo, hi);
            for (int h = 1; h <= count; ++h)
            {
                const double st = harmonicSemitones (lo, h);
                hline (st, h == 1 || (h & (h - 1)) == 0 ? 0.16f : 0.08f, {});
                if (semitonePx * 12.0f * (float) (std::log2 (h + 1.0) - std::log2 ((double) h)) > 11.0f || (h & (h - 1)) == 0)
                {
                    gg.setColour (line.withAlpha (0.45f));
                    gg.drawText ("h" + String (h), Rectangle<float> (W - 64, yOf (st) - 12, 60, 11), Justification::bottomRight);
                }
            }
        }
        else
        {
            auto note = [&] (double st, bool octave)
            {
                if (octave || semitonePx >= 4.0f) hline (st, octave ? (std::abs (st) < 0.5 ? 0.22f : 0.15f) : 0.06f, {});
            };
            if (p.pitchGrid == PitchGrid::Scale) forEachScaleNote (p.scale, lo, hi, note);   // may lie between semitones (Pelog)
            else for (int st = (int) std::ceil (lo); st <= (int) std::floor (hi); ++st) note (st, st % 12 == 0);
        }
        // numbered references, always at least 3 in view whatever the range (ixi guide §3): a full line with Off /
        // Cents, a short tick at the left with Scale / Harmonic (their full lines are the grid's own notes)
        const double margin = 16.0 / std::max (1.0e-3, (double) semitonePx);
        const int step = pitchLabelStepCents (lo, hi, margin);
        const bool fullLine = p.pitchGrid == PitchGrid::Off || p.pitchGrid == PitchGrid::Cents;
        for (auto k = (long long) std::ceil ((lo + margin) * 100.0 / step); k <= (long long) std::floor ((hi - margin) * 100.0 / step); ++k)
        {
            const long long cents = k * step;
            const double st = (double) cents / 100.0;
            const float y = yOf (st);
            gg.setColour (line.withAlpha (0.15f));
            if (! fullLine) gg.fillRect (0.0f, std::round (y), 14.0f, 1.0f);
            else if (cents % 1200 != 0) gg.fillRect (0.0f, std::round (y), W, 1.0f);   // octaves are drawn above
            const String num = cents % 100 == 0 ? String (cents / 100) : String (st, 1);
            gg.setColour (line.withAlpha (0.45f));
            gg.drawText ((cents > 0 ? "+" : "") + num + " st", Rectangle<float> (4, y - 12, 80, 11), Justification::bottomLeft);
        }
    }
    else
    {
        gg.setColour (line.withAlpha (0.45f));
        gg.drawText ("Pitch off (X)", Rectangle<float> (4, 4, 120, 12), Justification::topLeft);
    }
    gg.setColour (line.withAlpha (p.panOn ? 0.16f : 0.08f));
    if (! (p.panOn && p.panFromMic))   // else the centre goes with the microphone: paintMic
        for (float y = 0; y < H; y += 6) gg.fillRect (std::round (W * 0.5f), y, 1.0f, 3.0f);
    gg.setColour (line.withAlpha (0.45f));
    if (p.panOn && p.panFromMic) {}
    else if (p.panOn)
    {
        gg.drawText ("L", Rectangle<float> (4, H - 14, 20, 11), Justification::bottomLeft);
        gg.drawText ("R", Rectangle<float> (W - 24, H - 14, 20, 11), Justification::bottomRight);
    }
    else gg.drawText ("Pan off (P)", Rectangle<float> (W - 104, H - 14, 100, 11), Justification::bottomRight);
    g.drawImageAt (guides, 0, 0);
}

void FieldComponent::paintBox (Graphics& g, const Box& b)
{
    const auto c = toPx (b.x, b.y);
    const float s = boxPx();
    const auto r = Rectangle<float> (s, s).withCentre (c).toNearestInt().toFloat();
    // sounding: filled with the colour of its height, opacity = its gain (17..100 %); silent: white and faint
    const float level = b.mute ? 0.0f : model.levelOf (b.index);
    const bool sounding = level > 0.001f;
    const float alpha = sounding ? jlimit (FAINT, 1.0f, FAINT + level * 1.5f) : FAINT;
    g.setColour ((sounding ? heightColour (b.y) : Colours::white).withAlpha (alpha));
    g.fillRect (r);
    g.setColour (BORDER.withAlpha (std::max (alpha, 0.45f)));
    g.drawRect (r, 1.0f);
    if (b.mute)
    {
        // a muted box: a small diagonal, so it reads as muted and not only as far away
        g.setColour (BORDER.withAlpha (0.6f));
        g.drawLine (r.getX() + 2, r.getBottom() - 2, r.getRight() - 2, r.getY() + 2, 1.0f);
    }
    // the playhead: a line that crosses the box from left to right while it sounds, on a whole pixel
    if (const float phase = model.phaseOf (b.index); sounding && phase >= 0)
    {
        g.setColour (PLAYHEAD.withAlpha (std::max (alpha, 0.5f)));
        g.fillRect (r.getX() + 1 + std::floor (phase * std::max (0.0f, r.getWidth() - 3)), r.getY() + 1, 1.0f, r.getHeight() - 2);
    }
    // lock (as Lauki), at the top right: a padlock, or with one axis locked a double arrow along the one that still moves
    if (b.locked())
    {
        const float lx = r.getRight() - 8, ly = r.getY() + 2;
        g.setColour (rose);
        g.fillRect (lx, ly + 3.5f, 6.0f, 4.5f);
        Path shackle;
        shackle.addCentredArc (lx + 3, ly + 3.5f, 2, 2.2f, 0, -MathConstants<float>::halfPi, MathConstants<float>::halfPi, true);
        g.strokePath (shackle, PathStrokeType (1.1f));
    }
    else if (b.lockPan || b.lockPitch)
    {
        const Point<float> at (r.getRight() - 5.5f, r.getY() + 5.5f), d = b.lockPan ? Point<float> (0, 4) : Point<float> (4, 0);
        g.setColour (rose);
        g.drawArrow ({ at, at + d }, 1.0f, 4.5f, 2.5f);
        g.drawArrow ({ at, at - d }, 1.0f, 4.5f, 2.5f);
    }
    if (model.selected.count (b.index) > 0)
    {
        // selection: a separate frame 3 px outside the box, white line just inside it (ixi guide §3)
        g.setColour (SELECTION);
        g.drawRect (r.expanded (3.0f), 1.0f);
        g.setColour (Colours::white);
        g.drawRect (r.expanded (2.0f), 1.0f);
    }
}

void FieldComponent::paintMic (Graphics& g)
{
    const auto m = model.micPosition();
    const auto c = toPx (m.x, m.y);
    const float u = unitPx();
    const Colour col = ink();
    // the circle (30 %)
    const float rad = model.param ("range") * u;
    g.setColour (col.withAlpha (0.30f));
    g.drawEllipse (c.x - rad, c.y - rad, 2 * rad, 2 * rad, 1.0f);
    if (model.guidesVisible && model.flag ("panOn") && model.flag ("panFromMic"))
    {
        // the centre of the pan, and its sides, go with the microphone
        for (float y = c.y - rad; y < c.y + rad; y += 6) g.fillRect (std::round (c.x), y, 1.0f, 3.0f);
        g.setFont (mono (9.0f));
        g.drawText ("L", Rectangle<float> (c.x - rad + 4, c.y - 6, 12, 11), Justification::centredLeft);
        g.drawText ("R", Rectangle<float> (c.x + rad - 16, c.y - 6, 12, 11), Justification::centredRight);
    }
    if (model.micCarried) return;   // the pointer is the cross while it is carried (original)
    // the cross: four arms and a centre dot (original: 15 x 15 px)
    const float half = std::max (6.0f, MIC_UNITS * 0.5f * u), gap = half * 0.3f, w = std::max (1.0f, u * 1.2f);
    g.setColour (col);
    g.fillRect (c.x - half, c.y - w * 0.5f, half - gap, w);
    g.fillRect (c.x + gap, c.y - w * 0.5f, half - gap, w);
    g.fillRect (c.x - w * 0.5f, c.y - half, w, half - gap);
    g.fillRect (c.x - w * 0.5f, c.y + gap, w, half - gap);
    g.fillRect (c.x - w * 0.5f, c.y - w * 0.5f, w, w);
}

void FieldComponent::paint (Graphics& g)
{
    paintGuides (g);
    // the selected boxes on top of the rest (ixi guide §3)
    for (const bool selectedPass : { false, true })
        for (int i : model.order)
            if ((model.selected.count (i) > 0) == selectedPass) paintBox (g, model.boxes[(size_t) i]);
    paintMic (g);
    if (isDraggingSound()) paintSoundDrag (g);
    if (drag == Drag::Box && ! box.isEmpty())
    {
        Path rect, dashed;
        rect.addRectangle (box);
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType (1.0f).createDashedStroke (dashed, rect, dashes, 2);
        g.setColour (blue.withAlpha (0.07f));
        g.fillRect (box);
        g.setColour (blue);
        g.fillPath (dashed);
    }
    if (model.library.empty() && ! model.isLoading())
    {
        g.setColour ((ink() == Colours::black ? slate700 : Colours::white).withAlpha (0.7f));
        g.setFont (sans (13.0f));
        g.drawFittedText ("Load a sample (Load Sample(s) in the panel, or drop audio files on the window), "
                          "press Play (Space) and move the microphone or the boxes.",
                          getLocalBounds().reduced (40).removeFromBottom (60), Justification::centred, 3);
    }
}

/** The right-button drag (ixi guide §3): a dotted line from the box to the pointer, ringed in blue the boxes that will get the sound,
    and a label with what the release will do: "copy sound" or, with Shift, "copy all". */
void FieldComponent::paintSoundDrag (Graphics& g)
{
    const auto* src = model.getBox (grabbedIndex);
    if (src == nullptr) return;
    for (int i : model.soundTargets (grabbedIndex, soundTarget))
    {
        const auto& b = model.boxes[(size_t) i];
        const auto r = Rectangle<float> (boxPx(), boxPx()).withCentre (toPx (b.x, b.y)).expanded (4.0f);
        g.setColour (blue.withAlpha (0.12f));
        g.fillRect (r);
        g.setColour (blue);
        g.drawRect (r, 2.0f);
    }
    const auto from = toPx (src->x, src->y);
    const auto d = soundPointer - from;
    const float half = boxPx() * 0.5f, far = std::max (std::abs (d.x), std::abs (d.y));
    if (far > half)
    {
        const auto start = from + d * (half / far);   // from the edge of the box
        Path line, dotted;
        line.startNewSubPath (start);
        line.lineTo (soundPointer);
        const float dashes[] = { 2.0f, 3.0f };
        PathStrokeType (1.5f).createDashedStroke (dotted, line, dashes, 2);
        g.setColour (blue);
        g.fillPath (dotted);
        g.fillEllipse (start.x - 2.5f, start.y - 2.5f, 5.0f, 5.0f);
    }
    const String text = copyAll ? "copy all" : "copy sound";
    const auto font = sans (11.0f);
    const float w = textWidth (font, text) + 14.0f, h = 20.0f;
    const float x = soundPointer.x + 16.0f + w <= (float) getWidth() ? soundPointer.x + 16.0f : soundPointer.x - 10.0f - w;
    const Rectangle<float> pill (x, jlimit (0.0f, jmax (0.0f, (float) getHeight() - h), soundPointer.y + 14.0f), w, h);
    g.setColour (slate900.withAlpha (0.9f));
    g.fillRoundedRectangle (pill, 5.0f);
    g.setColour (Colours::white);
    g.setFont (font);
    g.drawText (text, pill, Justification::centred);
}

// ---------------------------------------------------------------- the box menu (ixi guide §3, "Item context menu")
PopupMenu FieldComponent::boxMenu (int index) const
{
    PopupMenu m, sound;
    const auto* b = model.getBox (index);
    if (b == nullptr) return m;
    const int nsel = (int) model.selected.size();
    m.addSectionHeader (nsel > 1 ? String (nsel) + " boxes" : "Box " + String (index + 1));
    m.addItem (itemMute, b->mute ? "unmute" : "mute");
    m.addItem (itemImport, u8 ("import sound\xe2\x80\xa6"));
    for (size_t i = 0; i < model.library.size(); ++i)
        sound.addItem (itemSound + (int) i, model.library[i]->name, true, model.library[i]->id == b->sampleId);
    m.addSubMenu ("sound", sound, ! model.library.empty());
    m.addSeparator();
    bool allPan = true, allPitch = true;
    for (int i : model.targetBoxes())
    {
        allPan &= model.boxes[(size_t) i].lockPan;
        allPitch &= model.boxes[(size_t) i].lockPitch;
    }
    m.addItem (itemLockPan, "lock pan", true, allPan);
    m.addItem (itemLockPitch, "lock pitch", true, allPitch);
    m.addSeparator();
    m.addItem (itemPlay, model.isPlaying() ? "stop" : "play");
    return m;
}

void FieldComponent::boxMenuChosen (int index, int item, bool wasPlaying)
{
    const auto* b = model.getBox (index);
    if (b == nullptr) return;
    if (item == itemMute) model.setMuteSelected (! b->mute);
    else if (item == itemLockPan || item == itemLockPitch)
    {
        const bool pan = item == itemLockPan;
        bool all = true;   // the tick that the menu showed
        for (int i : model.targetBoxes()) all &= pan ? model.boxes[(size_t) i].lockPan : model.boxes[(size_t) i].lockPitch;
        model.setLockSelected (pan, ! all);
    }
    else if (item == itemImport) { if (onImportSound) onImportSound(); }
    else if (item == itemPlay) { if (model.isPlaying() == wasPlaying) model.togglePlay(); }   // it may have changed with the menu open
    else if (item >= itemSound && item < itemSound + (int) model.library.size())
        model.setSampleForSelection (model.library[(size_t) (item - itemSound)]->id);
}

// ---------------------------------------------------------------- mouse
bool FieldComponent::cancelDrag()
{
    if (drag == Drag::None) return false;
    if (drag == Drag::Boxes && moved) model.moveBoxes (dragFrom);
    if (drag == Drag::Box) model.setSelection (boxFrom);
    clickedInGroup = false;
    endDrag();
    return true;
}

void FieldComponent::endDrag()
{
    drag = Drag::None;
    buttonsUpTicks = 0;
    box = {};
    dragFrom.clear();
    grabbedIndex = soundTarget = -1;
    updateCursor();
    repaint();
}

void FieldComponent::mouseDown (const MouseEvent& e)
{
    if (drag != Drag::None) endDrag();
    const auto pos = e.position;
    lastMouse = pos;
    const int index = boxAt (pos);
    const auto mods = e.mods;

    if (mods.isPopupMenu())
    {
        // right button (ixi guide §3): a click opens the box's menu at mouse up, a drag takes its sound to another box.
        // Nothing is selected yet: the drag may go to the selection. (The original muted: now a double-click)
        if (index < 0) return;
        drag = Drag::Sound;
        soundTarget = -1;
        copyAll = moved = false;
        grabbedIndex = index;
        dragStart = soundPointer = pos;
        return;
    }

    if (index >= 0)
    {
        // boxes take the clicks, also while the microphone is carried (original)
        if (mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown())
        {
            model.toggleSelected (index);
            if (! model.selected.count (index)) return;
        }
        else if (! model.selected.count (index)) model.selectOnly (index);
        clickedInGroup = model.selected.size() > 1 && ! (mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown());
        model.bringToFront (index);
        drag = Drag::Boxes;
        moved = false;
        grabbedIndex = index;
        dragStart = pos;
        dragFrom.clear();
        for (int i : model.selected) dragFrom.push_back ({ i, { model.boxes[(size_t) i].x, model.boxes[(size_t) i].y } });
        updateCursor();
        setRate (60);
        return;
    }

    if (model.micCarried)
    {
        const auto n = toNorm (pos);
        model.putDownMic (n.x, n.y);
        return;
    }
    if (! model.flag ("autoMove") && isOnMic (pos))
    {
        model.pickUpMic();
        return;
    }

    boxAdds = mods.isShiftDown() || mods.isCommandDown() || mods.isCtrlDown();
    boxFrom = model.selected;
    boxBase = boxAdds ? model.selected : std::set<int> {};
    if (! boxAdds) model.clearSelection();
    drag = Drag::Box;
    dragStart = pos;
    box = {};
    setRate (60);
}

std::vector<std::pair<int, Point<float>>> FieldComponent::draggedPositions (Point<float> delta) const
{
    float dx = delta.x / std::max (1.0f, (float) getWidth());
    float dy = -delta.y / std::max (1.0f, (float) getHeight());
    // the group moves together and stops at the edges (fixes ORIGINAL.md §6.9: no box is left outside);
    // a box that does not move that way (locked) does not stop the others
    auto boxOf = [this] (int index) -> const Box& { return model.boxes[(size_t) index]; };
    for (auto& [index, from] : dragFrom)
    {
        if (! boxOf (index).lockPan) dx = jlimit (-from.x, 1.0f - from.x, dx);
        if (! boxOf (index).lockPitch) dy = jlimit (-from.y, 1.0f - from.y, dy);
    }
    // every dragged box sticks to the pitch grid on its own (as SpinDrum)
    std::vector<std::pair<int, Point<float>>> pos;
    for (auto& [index, from] : dragFrom)
        pos.push_back ({ index, { boxOf (index).lockPan ? from.x : from.x + dx,
                                  boxOf (index).lockPitch ? from.y : model.snapY (jlimit (0.0f, 1.0f, from.y + dy), pitchStepCents()) } });
    return pos;
}

bool FieldComponent::updateCopyAll (bool shift)
{
    const auto* src = model.getBox (grabbedIndex);
    const bool all = shift || (src != nullptr && ! model.hasSound (*src));   // a box with no sound has nothing else to copy
    return std::exchange (copyAll, all) != all;
}

void FieldComponent::dragSound (Point<float> pointer, bool shift)
{
    if (! moved && pointer.getDistanceFrom (dragStart) < SOUND_DRAG_PX) return;
    if (! moved) { setMouseCursor (MouseCursor::CopyingCursor); setRate (60); }
    moved = true;
    soundPointer = pointer;
    const int t = boxAt (pointer);
    soundTarget = t == grabbedIndex ? -1 : t;
    updateCopyAll (shift);
    repaint();
}

void FieldComponent::mouseDrag (const MouseEvent& e)
{
    lastMouse = e.position;
    if (! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown()) { endDrag(); return; }
    if (model.micCarried && drag == Drag::None)
    {
        const auto n = toNorm (e.position);
        model.setMic (n.x, n.y);
    }
    if (drag == Drag::Sound) { dragSound (e.position, e.mods.isShiftDown()); return; }
    if (drag == Drag::Boxes)
    {
        if (! moved && e.position.getDistanceFrom (dragStart) < 2.0f) return;
        moved = true;
        model.moveBoxes (draggedPositions (e.position - dragStart));
    }
    else if (drag == Drag::Box)
    {
        box = Rectangle<float> (dragStart, e.position);
        std::set<int> ids = boxBase;
        const float half = boxPx() * 0.5f;
        for (auto& b : model.boxes)
        {
            const auto c = toPx (b.x, b.y);
            if (box.intersects (Rectangle<float> (c.x - half, c.y - half, 2 * half, 2 * half))) ids.insert (b.index);
        }
        model.setSelection (ids);
        repaint();
    }
}

void FieldComponent::mouseUp (const MouseEvent& e)
{
    // a click (no drag) on a box of a group selects only it
    const int index = grabbedIndex;
    if (drag == Drag::Sound)
    {
        const bool click = ! moved && e.position.getDistanceFrom (dragStart) < SOUND_DRAG_PX;
        const bool all = copyAll;            // what the label says at the release
        endDrag();
        if (! click) { if (all) model.copyAll (index, boxAt (e.position)); else model.copySound (index, boxAt (e.position)); return; }   // on itself or on the field: nothing
        if (! model.selected.count (index)) model.selectOnly (index);
        auto menu = boxMenu (index);
        menu.setLookAndFeel (&getLookAndFeel());   // a menu takes JUCE's colours by itself
        SafePointer<FieldComponent> safe (this);
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe, index, playing = model.isPlaying()] (int item)
        {
            if (safe != nullptr && item != 0) safe->boxMenuChosen (index, item, playing);
        });
        return;
    }
    const bool selectIt = drag == Drag::Boxes && ! moved && clickedInGroup;
    clickedInGroup = false;
    if (drag != Drag::None) endDrag();
    if (selectIt) model.selectOnly (index);
}

void FieldComponent::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isShiftDown() || e.mods.isCommandDown() || e.mods.isCtrlDown()) return;   // those select
    if (const int index = boxAt (e.position); index >= 0) model.toggleMute (index);
}

void FieldComponent::mouseMove (const MouseEvent& e)
{
    lastMouse = e.position;
    if (model.micCarried)
    {
        // carried: the boxes listen to the mouse (original)
        const auto n = toNorm (e.position);
        model.setMic (n.x, n.y);
    }
    hoverIndex = boxAt (e.position);
    updateCursor();
}

String FieldComponent::getTooltip()
{
    if (drag != Drag::None || ! model.tooltipOn) return {};
    const auto* b = model.getBox (hoverIndex);
    if (b == nullptr) return {};
    const auto p = model.engineParams();
    const float gain = model.gainOf (*b);
    String t;
    t << "Box " << (b->index + 1) << (b->mute ? " (muted)" : "")
      << (b->locked() ? " (locked)" : b->lockPan ? " (pan locked)" : b->lockPitch ? " (pitch locked)" : "") << "\n"
      << "sound: " << model.sampleNameOf (*b) << "\n"
      << "pitch: " << (p.pitchOn ? formatPitch (model.pitchOf (*b)) : String ("off")) << (p.pitchOn && b->detune > 0 ? u8 (", detune \xc2\xb1") + String (roundToInt (b->detune * 100.0f)) + " ct" : String()) << "\n"
      << "volume: " << (gain > 0 ? formatDb (Decibels::gainToDecibels (gain)) : String ("out of the circle")) << "\n"
      << "pan: " << (p.panOn ? formatPan (StockEngine::panFor (b->x, b->y, model.micPosition().x, model.micPosition().y, p)) : String ("off"));
    return t;
}

} // namespace stocksynth
