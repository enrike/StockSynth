// StockSynth — AudioProcessor: parameters, the engine, the model, WAV recording and the plugin state.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>

#include "dsp/StockEngine.h"
#include "Model.h"
#include "ixi/source/Limiter.h"
#include "ixi/snippets/TimedMessageLock.h"

class StockSynthProcessor : public juce::AudioProcessor,
                          private juce::AsyncUpdater,
                          private juce::Timer
{
public:
    StockSynthProcessor();
    ~StockSynthProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    // Host bypass = silence. JUCE's default leaves the input channels in the buffer, so with an input bus
    // a bypass would pass the input to the output (ixi guide §6).
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer& m) override { b.clear(); m.clear(); }
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "StockSynth"; }
    bool acceptsMidi() const override { return true; }     // no MIDI yet (DECISIONS 14): kept so hosts see an instrument
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- Rec WAV (top bar) ----
    bool startRecording (juce::File& fileOut, juce::String& error);
    /** Stops Rec WAV. Returns false (and deletes the file) when nothing was written, e.g. with the audio
        engine suspended. */
    bool stopRecording();
    juce::int64 recordedFrames() const { return recordedSamples.load(); }
    bool isRecording() const { return recording.load(); }
    double recordingSeconds() const;
    juce::File recordDir;                    // empty = Music/StockSynth (tests use another)

    // Declared first so that it is released after every other member (see TimedMessageLock.h)
    std::unique_ptr<ixi::TimedMessageLock> destructionLock;

    stocksynth::StockEngine engine;
    ixi::Limiter limiter;                    // at the output (ixi guide §6)
    juce::AudioProcessorValueTreeState apvts;
    stocksynth::Model model { engine, apvts };

private:
    static BusesProperties makeBuses();

    void writeState (juce::MemoryBlock&);
    void readState (const void* data, int size);
    void refreshStateCache();
    void handleAsyncUpdate() override;
    void forgetPendingState (juce::uint32 applied);
    void timerCallback() override { endRecordingsOfAnotherRate(); refreshStateCache(); }
    juce::CriticalSection stateCacheLock;
    juce::MemoryBlock stateCache, pendingState;
    bool hasPendingState = false;
    juce::uint32 stateCounter = 0;           // one more with every setState, also under stateCacheLock

    std::atomic<float>* pPlay = nullptr;
    std::atomic<float>* pMaster = nullptr;
    std::atomic<float>* pRange = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pAutoMove = nullptr;
    std::atomic<float>* pPitchMin = nullptr;
    std::atomic<float>* pPitchMax = nullptr;
    std::atomic<float>* pPitchGrid = nullptr;
    std::atomic<float>* pScale = nullptr;
    std::atomic<float>* pPitchOn = nullptr;
    std::atomic<float>* pPanOn = nullptr;
    std::atomic<float>* pLimiter = nullptr;
    std::atomic<float>* pPanFromMic = nullptr;
    std::atomic<float>* pRandomStart = nullptr;

    void endRecordingsOfAnotherRate();       // SAMPLING and Rec WAV (ixi guide §6); message thread
    std::atomic<double> currentSampleRate { 44100.0 }, recordingRate { 44100.0 };
    juce::AudioBuffer<float> monoScratch;

    juce::TimeSliceThread writerThread { "StockSynth recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threadedWriter;
    juce::SpinLock writerLock;
    std::atomic<bool> recording { false };
    std::atomic<juce::int64> recordedSamples { 0 };
    juce::File recordingFile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StockSynthProcessor)
};
