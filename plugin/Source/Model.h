// StockSynth — model (message thread): the 16 boxes, the microphone, the sample library, the selection, sessions
// and the bridge to the engine. Lives in the AudioProcessor, so it survives closing the editor (docs/DESIGN.md §4).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <JuceHeader.h>

#include <optional>
#include <set>

#include "dsp/StockEngine.h"
#include "SampleRecorder.h"
#include "ixi/look/BackImage.h"
#include "ixi/session/SessionStore.h"

namespace stocksynth
{

// ---------------------------------------------------------------- parameters (automatable, APVTS)
struct ParamDef
{
    const char* id;
    const char* name;
    float min, max, def, step;
    const char* unit;
    enum Kind { Float, Int, Bool, Choice } kind;
};

inline constexpr ParamDef PARAMS[] = {
    { "play",         "Play",            0.0f,   1.0f,   0.0f,   1.0f, "",    ParamDef::Bool },
    { "masterVolume", "Master Volume",   -60.0f, 6.0f,   0.0f,   0.1f, "dB",  ParamDef::Float },
    { "range",        "Range",           MIN_RANGE, MAX_RANGE, DEFAULT_RANGE, 1.0f, "", ParamDef::Float },
    { "mode",         "Mode",            0.0f,   (float) (kNumModes - 1), (float) kDefaultMode, 1.0f, "", ParamDef::Choice },
    { "pitchMin",     "Pitch Range Min", -36.0f, 36.0f,  -12.0f, 1.0f, "st",  ParamDef::Int },
    { "pitchMax",     "Pitch Range Max", -36.0f, 36.0f,  12.0f,  1.0f, "st",  ParamDef::Int },
    { "pitchGrid",    "Pitch Grid",      0.0f,   (float) (kNumPitchGrids - 1), 0.0f, 1.0f, "", ParamDef::Choice },
    { "scale",        "Scale",           0.0f,   (float) (kNumScales - 1), (float) kDefaultScale, 1.0f, "", ParamDef::Choice },
    { "pitchOn",      "Pitch",           0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
    { "panOn",        "Pan",             0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
    { "autoMove",     "Auto Move",       0.0f,   1.0f,   0.0f,   1.0f, "",    ParamDef::Bool },
    { "limiter",      "Limiter",         0.0f,   1.0f,   1.0f,   1.0f, "",    ParamDef::Bool },
    { "panFromMic",   "Pan From Microphone", 0.0f, 1.0f, 0.0f,   1.0f, "",    ParamDef::Bool },
    { "randomStart",  "Random Start",    0.0f,   1.0f,   0.0f,   1.0f, "",    ParamDef::Bool },
};

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
juce::StringArray choiceNames (const char* paramId);

// ---------------------------------------------------------------- constants
constexpr int NUM_PEAKS = 120;
constexpr double kMaxSampleSeconds = 30.0 * 60.0;   // longer files are refused (a damaged header can claim hours)
constexpr int kLoadChunk = 1 << 20;                  // frames read at a time, so the loader can stop between chunks
inline const juce::Colour DEFAULT_BACKGROUND { 0xffffffff };   // the original's white stage
constexpr float DEFAULT_ASPECT = 4.0f / 3.0f;                  // the original's 800 x 600

/** The colour of a box at height y (0..1): the original's pastel hue ramp (colorTable), over the whole height. */
juce::Colour heightColour (float y);
/** The original's 4 x 4 grid, box b (0..15), in a field of this aspect. */
juce::Point<float> gridPosition (int b, float aspect);

juce::String formatDb (float db);
juce::String formatPitch (double st);
juce::String formatPan (float pan);

struct SampleRef { juce::String name, path; };

struct Box
{
    int index = 0;                      // 0..15: engine slot and number shown (index + 1)
    float x = 0.5f, y = 0.5f;           // 0..1: left -> right (pan), bottom -> top (pitch)
    int sampleId = 0;                   // 0 = none
    std::optional<SampleRef> pending;   // sample of a session not loaded yet
    bool mute = false;
    bool lockPan = false, lockPitch = false;   // it does not move sideways / up and down
    float detune = 0;                   // random detune, +/- semitones (up to 1: 100 cents)
    bool locked() const { return lockPan && lockPitch; }
};

struct SampleItem
{
    int id = 0;
    juce::String name, path;
    double duration = 0;
    std::unique_ptr<SampleData> data;
    std::array<float, NUM_PEAKS> peaks {};
    int engineSlot = -1;
};

class Model : private juce::Timer
{
public:
    Model (StockEngine& engine, juce::AudioProcessorValueTreeState& apvts);
    ~Model() override;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void boxesChanged() {}          // moved, sample, mute, order
        virtual void selectionChanged() {}
        virtual void micChanged() {}            // put somewhere, picked up, put down
        virtual void libraryChanged() {}
        virtual void settingsChanged() {}
        virtual void sessionsChanged() {}
        virtual void recorderChanged() {}
        virtual void toast (const juce::String&, bool /*isError*/) {}
    };
    void addListener (Listener* l) { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    // ---- data ----
    std::array<Box, NUM_BOXES> boxes;        // by index
    std::array<int, NUM_BOXES> order {};     // drawing order (box indices): the last one is on top
    std::set<int> selected;                  // box indices
    int currentSampleId = 0;                 // the Sample menu: new samples go to the selected boxes
    std::vector<std::unique_ptr<SampleItem>> library;
    juce::Colour background = DEFAULT_BACKGROUND;

    /** The user's picture behind the field (ixi guide §3, "Background image"): a score, a graphic score, a map, a
        photo... Only seen, never part of the sound. Sessions link it like the samples ({ path, name, amount, fit });
        `data` is only kept for sessions saved with a copy inside (before Dec 2026). */
    struct BackgroundImage
    {
        juce::String path, name, data, id;
        float amount = ixi::BackImage::kDefaultAmount;   // mixed with the background colour
        bool crop = false;      // Fit: Stretch (default) | Crop
        juce::Image image;      // loaded off the message thread, no larger than the screen needs
        float brightness = 1.0f, cover = 1.0f;   // of the image: for the ink of the guides and the microphone
        bool isValid() const { return image.isValid(); }
        bool hasLink() const { return name.isNotEmpty() || path.isNotEmpty() || data.isNotEmpty(); }   // shown in the row
    };
    BackgroundImage bgImage;
    /** A PNG or JPG file becomes the background image, loaded in the background; if it cannot be read, a toast and the
        image there was stays. */
    void loadBackgroundImage (const juce::File&);
    void clearBackgroundImage();
    void setImageAmount (float a);
    void setImageCrop (bool c);
    bool isImageLoading() const { return imageLoads > 0; }
    bool guidesVisible = false;
    /** The panel's cards (ixi guide §3, "Cards that move"): plugin state only, not in the session files.
        Folded ones: 1 SAMPLING, 2 SESSIONS, 4 SETTINGS, 8 BOXES, 16 MICROPHONE, 32 SOUND. The first time SAMPLING and SESSIONS are closed. */
    static constexpr int kFoldedAtFirst = 1 | 2;
    int foldedCards = kFoldedAtFirst;
    juce::StringArray cardOrder;             // of the user; empty = the app's
    bool tooltipOn = true;                   // F: hover info
    std::function<float()> takeLimiterDb;           // how much the limiter has turned down since the last call, 0 or less (set by the processor; only the panel asks)
    std::atomic<float> aspect { DEFAULT_ASPECT };   // field width / height, set by the editor (read by the audio thread)

    const Box* getBox (int index) const { return index >= 0 && index < NUM_BOXES ? &boxes[(size_t) index] : nullptr; }
    Box* getBox (int index) { return index >= 0 && index < NUM_BOXES ? &boxes[(size_t) index] : nullptr; }
    SampleItem* getSample (int id);
    const SampleItem* getSample (int id) const;

    // ---- parameters ----
    float param (const char* id) const;
    bool flag (const char* id) const { return param (id) >= 0.5f; }
    void setParam (const char* id, float value);   // with a gesture, as a user edit
    void toggleParam (const char* id) { setParam (id, flag (id) ? 0.0f : 1.0f); }
    Params engineParams() const;                   // for StockEngine::pitchFor / gainFor
    double pitchOf (const Box& b) const;           // semitones it plays (grid applied)
    float snapY (float y, int centsStep = 10) const;   // where a dragged box sticks for the pitch grid
    float gainOf (const Box& b) const;             // 0..1 from the distance to the microphone now
    juce::String sampleNameOf (const Box& b) const;

    // ---- boxes ----
    void selectOnly (int index);
    void toggleSelected (int index);
    void setSelection (std::set<int> indices);
    void selectAll();
    void clearSelection();
    void bringToFront (int index);
    void moveBoxes (const std::vector<std::pair<int, juce::Point<float>>>& positions);   // index -> new x, y (not on a locked axis)
    void nudgeSelected (float dx, float dy);       // normalised
    bool hasSound (const Box& b) const { return getSample (b.sampleId) != nullptr || b.pending.has_value(); }   // also one not found yet
    /** The boxes that get `from`'s sound when it is dropped on `to` (ixi guide §3): every selected one but `from` if `to` is selected, else `to`. */
    std::vector<int> soundTargets (int from, int to) const;
    /** Copies it to them and says so in a toast. Returns how many got it. */
    int copySound (int from, int to);
    /** All of it (ixi guide §3, "copy all"): the sound and the detune; the place, the mute and the locks stay. */
    int copyAll (int from, int to);
    void setDetuneSelected (float semitones);
    /** Lock the pan (or the pitch) of the target boxes: neither dragging nor the arrows move them that way. */
    void setLockSelected (bool pan, bool on);
    /** What the BOXES card acts on (ixi guide §3): the selected boxes, or every box when none is selected. */
    std::vector<int> targetBoxes() const;
    bool actsOnAll() const { return selected.empty() || (int) selected.size() == NUM_BOXES; }
    void setMuteSelected (bool on);
    void toggleMute (int index);                   // double-click on the field
    void setSampleForSelection (int sampleId);     // the Sample menu
    void boxChanged (const Box& b);                // writes the engine table
    void pushAll();

    // ---- microphone ----
    juce::Point<float> micPosition() const;        // where it is now (with Auto move: where the engine moved it)
    void setMic (float x, float y);                // put it there (the engine starts from there with Auto move)
    void centreMic() { setMic (0.5f, 0.5f); }
    bool micCarried = false;                       // picked up: follows the mouse until the next click
    void pickUpMic();
    void putDownMic (float x, float y);
    void setAutoMove (bool on);                    // puts a carried microphone down first

    // ---- play ----
    bool isPlaying() const { return flag ("play"); }
    void setPlaying (bool on) { setParam ("play", on ? 1.0f : 0.0f); }
    void togglePlay() { setPlaying (! isPlaying()); }

    // ---- engine read-back (UI) ----
    float phaseOf (int index) const { return engine.status.phase[(size_t) index].load (std::memory_order_relaxed); }   // -1 = nowhere
    float levelOf (int index) const { return engine.status.level[(size_t) index].load (std::memory_order_relaxed); }
    int sounding() const { return engine.status.sounding.load (std::memory_order_relaxed); }
    void takePeaks (float& l, float& r);

    // ---- library ----
    void importAudioFiles (const juce::Array<juce::File>& files);
    void deleteSample (int sampleId);
    void deleteAllSamples();
    bool isLoading() const { return loadingJobs > 0; }

    // ---- SAMPLING card (SampleRecorder.h) ----
    SampleRecorder recorder;
    RecSource recSource() const { return (RecSource) recorder.source.load(); }
    void setRecSource (RecSource s);
    float recThresholdDb() const { return recorder.thresholdDb.load(); }
    void setRecThresholdDb (float db);
    float recGainDb() const { return recorder.gainDb[(size_t) recSource()].load(); }   // of the current source
    void setRecGainDb (float db);
    bool isRecorderActive() const { return recorder.getState() != SampleRecorder::State::Idle; }
    void toggleRecorder();
    void startRecorder();
    void stopRecorder();
    /** Ends a recording made at another sample rate than the present one, and tells it in red. True if there was one. */
    bool stopRecorderIfRateChanged();
    juce::File recordingsDir;                      // empty = Music/StockSynth/recordings (tests use another)
    juce::File recordingsFolder() const;
    juce::File nextRecordingFile() const;

    // ---- sessions (ixi::SessionStore) and plugin state ----
    ixi::SessionStore store { "StockSynth" };
    juce::var toSessionJson() const;
    bool applySessionJson (const juce::var& data, const juce::File& sessionFile);
    juce::String selectSession (int index);        // applies a stored session; returns the toast message (an error: store.messageIsError)
    juce::String lastSessionNote;
    static bool isBuiltIn (const juce::String& path);   // the sound inside the app: "builtin:music_box"
    juce::String currentSampleName() const;
    void newSession();
    void resetToDefault();
    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& v);

    void notifyBoxes()     { listeners.call ([] (Listener& l) { l.boxesChanged(); }); }
    void notifySelection() { listeners.call ([] (Listener& l) { l.selectionChanged(); }); }
    void notifyMic()       { listeners.call ([] (Listener& l) { l.micChanged(); }); }
    void notifySettings()  { listeners.call ([] (Listener& l) { l.settingsChanged(); }); }
    void notifySessions()  { listeners.call ([] (Listener& l) { l.sessionsChanged(); }); }
    void notifyRecorder()  { listeners.call ([] (Listener& l) { l.recorderChanged(); }); }
    /** isError: something could not be done or found (a red toast, ixi guide §3). */
    void notifyToast (const juce::String& s, bool isError = false) { listeners.call ([&s, isError] (Listener& l) { l.toast (s, isError); }); }

    juce::AudioFormatManager formats;

private:
    void timerCallback() override;
    void resetBoxes();                             // the grid, no samples, no mute
    enum class LoadKind { Restore, User, Recording };
    SampleItem* addBuiltInSound();                // the one there is, or a new one; nullptr: no room
    int removeSample (int sampleId);              // without telling anybody; the boxes that had it
    bool recordingCut = false;                    // the recording being loaded ended because the sample rate changed
    void loadFilesAsync (juce::Array<juce::File> files, LoadKind kind, juce::String activePath = {});
    void onFilesLoaded (std::vector<std::unique_ptr<SampleItem>> items, LoadKind kind, const juce::String& activePath,
                        bool someRefused = false);
    SampleItem* findSample (const SampleRef& ref);
    int relinkPending();
    void retire (std::unique_ptr<SampleItem> item);
    void applySettingsJson (const juce::var& settings, bool withImage);
    void applyLook (const juce::var& settings, bool withImage);
    int soundForSilentBoxes();                     // after a preset with nothing loaded: its boxes take the current sound
    void applyImage (const juce::var& image, const juce::File& sessionFile);
    /** Reads a picture on the loader thread; `done` on the message thread, unless another image came meanwhile. */
    void readImage (std::function<ixi::BackImage::Picture()> read, std::function<void (ixi::BackImage::Picture)> done);
    void setImage (const ixi::BackImage::Picture&);
    juce::String missingImage;                     // name of the last session's image, if it was not found
    bool lastSessionMisses = false;
    bool lastSessionSilent = false;                // it came without samples (a preset) and there is none loaded yet
    int imageGeneration = 0, imageLoads = 0;
    juce::File lookSessionFile;
    std::shared_ptr<int> lifeToken = std::make_shared<int> (0);   // async image loads check it
    juce::var imageJson() const;

    StockEngine& engine;
    juce::AudioProcessorValueTreeState& apvts;
    juce::ListenerList<Listener> listeners;

    float micX = 0.5f, micY = 0.5f;                // where the model put the microphone
    int nextSampleId = 1;
    std::vector<int> freeSampleSlots;
    bool restoringState = false;
    int loadingJobs = 0;

    // retired samples: freed once no voice uses them (status.retiredRefs == 0 after a few blocks)
    std::vector<std::unique_ptr<SampleItem>> graveyard;
    int64_t graveyardFrames = 0;

    juce::ThreadPool loader { juce::ThreadPoolOptions {}.withNumberOfThreads (1).withThreadName ("StockSynth loader") };

    JUCE_DECLARE_WEAK_REFERENCEABLE (Model)
    JUCE_DECLARE_NON_COPYABLE (Model)
};

} // namespace stocksynth
