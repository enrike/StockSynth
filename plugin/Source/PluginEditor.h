// StockSynth — editor: top bar, field, right panel, help, toasts, keys and files.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "PluginProcessor.h"
#include "ui/TopBar.h"
#include "ui/FieldComponent.h"
#include "ui/InspectorComponent.h"
#include "ui/HelpOverlay.h"
#include "ixi/ui/Toast.h"
#include "ixi/standalone/MaximiseButton.h"
#include "ixi/standalone/FullScreen.h"

class StockSynthEditor : public juce::AudioProcessorEditor,
                         public juce::FileDragAndDropTarget,
                         private stocksynth::Model::Listener,
                         private juce::Timer
{
public:
    explicit StockSynthEditor (StockSynthProcessor&);
    ~StockSynthEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override { maximise.attach (*this, proc.wrapperType); }
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragging = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragging = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    // for the tests
    stocksynth::FieldComponent& getField() { return field; }
    stocksynth::InspectorComponent& getInspector() { return inspector; }
    stocksynth::HelpOverlay& getHelp() { return help; }
    stocksynth::TopBar& getTopBar() { return topBar; }
    bool isFullScreenMode() const { return fullScreen; }
    void setFullScreenMode (bool on);
    ixi::Toast& getToast() { return toastView; }
    void openFiles (const juce::Array<juce::File>& files);

private:
    void timerCallback() override;
    void toast (const juce::String& s, bool isError = false) override { toastView.show (s, isError); toastView.toFront (false); }
    void toggleInspector();
    void toggleGuides();
    void chooseSamples();
    void chooseImage();
    void saveSession();
    void saveWithSounds();
    void importSession();
    void sessionsImported (int index, const juce::String& message);

    StockSynthProcessor& proc;
    ixi::ui::IxiLookAndFeel lnf;
    stocksynth::TopBar topBar;
    stocksynth::FieldComponent field;
    stocksynth::InspectorComponent inspector;
    stocksynth::HelpOverlay help;
    ixi::Toast toastView;
    ixi::ui::StyledButton exitFullBtn { "Exit Full Screen", ixi::ui::StyledButton::normal(), 12.0f };
    ixi::MaximiseButton maximise;
    juce::TooltipWindow tooltips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::File lastSessionDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);

    bool inspectorVisible = true, dragging = false, focusedOnce = false, fullScreen = false;
    bool spaceDown = false, vDown = false, rDown = false, escDown = false;   // held keys: the auto-repeat does not toggle again

    int escTicks = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StockSynthEditor)
};
