// StockSynth — sample recorder (from Lauki), SAMPLING card: records an audio input, StockSynth's own output or both into a WAV
// file that becomes a sample of the library. The audio thread only copies into preallocated buffers and
// hands the frames to a ThreadedWriter (no allocation, no locks it waits for).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>

namespace stocksynth
{

enum class RecSource { Input1, Input2, Input12, Output, InputPlusOutput };
constexpr int kNumRecSources = 5;
inline const char* const kRecSourceNames[kNumRecSources] = {
    "Input 1", "Input 2", "Input 1+2 (stereo)", "StockSynth output", "Input + StockSynth output" };
inline const char* const kRecSourceIds[kNumRecSources] = { "in1", "in2", "in12", "out", "inout" };

constexpr float kRecThresholdOff = -61.0f;   // "Start at" slider minimum = off (record at once)
constexpr double kRecMaxSeconds = 60.0;       // a recording stops by itself after 1 minute (owner decision)

class SampleRecorder
{
public:
    enum class State { Idle, Waiting, Recording };

    SampleRecorder();
    ~SampleRecorder();

    // ---- audio thread ----
    void prepare (double sampleRate, int maxBlock);
    /** Before the output is written into the same buffer: keeps the input channels. */
    void captureInput (const juce::AudioBuffer<float>& buffer, int numInputChannels, int numSamples);
    /** After the DSP: builds the chosen source, meters it and writes it when recording. */
    void process (const float* outL, const float* outR, int numSamples);

    // ---- message thread ----
    bool start (const juce::File& file, juce::String& error);   // Waiting if a threshold is set, else Recording
    juce::File stop();                  // the file, or {} if nothing was recorded (the empty file is deleted)
    State getState() const { return (State) state.load(); }
    double recordedSeconds() const { return (double) framesWritten.load() / fileRate.load(); }
    bool reachedLimit() const { return full.load(); }
    /** The sample rate is no longer the one of the file: nothing more is written, and the owner has to stop() it (ixi guide §6). */
    bool rateChanged() const { return state.load() != (int) State::Idle && ! juce::exactlyEqual (fileRate.load(), sampleRate.load()); }
    void takePeaks (float& l, float& r);          // max since the last call
    bool sourceIsStereo (RecSource s) const;
    int numInputs() const { return inputsAvailable.load(); }

    std::atomic<int> source { (int) RecSource::Input12 };
    std::atomic<float> thresholdDb { kRecThresholdOff };
    /** Gain per source (ixi guide §6), -24..+24 dB, before the meter and Start at: what they show is what is recorded.
        Defaults: 0 dB for every source. The output-only sources default to StockSynth's own loss, which is 0 dB:
        a box in the microphone's centre plays at gain 1, the centre pan leaves a stereo sample as it is, master 0 dB. */
    static constexpr float kMinGainDb = -24.0f, kMaxGainDb = 24.0f;
    static float defaultGainDb (int /*source*/) { return 0.0f; }
    std::array<std::atomic<float>, kNumRecSources> gainDb { { {0.0f}, {0.0f}, {0.0f}, {0.0f}, {0.0f} } };

private:
    void write (const float* const* chans, int numSamples);

    juce::AudioBuffer<float> inScratch, srcScratch, preRoll;
    int preRollPos = 0, preRollLen = 0;
    std::atomic<double> sampleRate { 44100.0 }, fileRate { 44100.0 };
    std::atomic<int> inputsAvailable { 0 }, state { (int) State::Idle }, recChannels { 2 }, recSource { 0 };
    int inputFrames = 0;
    std::atomic<float> peakL { 0 }, peakR { 0 };
    float curGain = 1.0f;   // audio thread: ramps to the gain of the source, so a change does not click
    std::atomic<juce::int64> framesWritten { 0 };
    std::atomic<bool> full { false };

    juce::TimeSliceThread writerThread { "StockSynth sample recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer;
    juce::SpinLock writerLock;
    juce::File currentFile;

    JUCE_DECLARE_NON_COPYABLE (SampleRecorder)
};

} // namespace stocksynth
