// StockSynth — sound engine. SPDX-License-Identifier: GPL-3.0-or-later
//
// 16 boxes, each with a sample, and one microphone with a circle around it. A box sounds while it is inside the
// circle, louder the nearer it is to the centre (docs/ORIGINAL.md §3, docs/DESIGN.md §2-3). Everything that sounds
// runs here, on the audio thread, so it works with the editor closed and when a host renders offline.
//
// Does not depend on JUCE: it is tested with a plain executable (plugin/tests/engine_tests.cpp).
//
// Geometry: positions are normalised (0..1, x left -> right, y bottom -> top). Distances are in "height units":
// the field is FIELD_H (600) units high and FIELD_H * aspect wide, so the circle is round on screen.
//
// Control rate: every CONTROL_N samples, counted from prepare() (not from the block start), the engine moves the
// microphone (Auto move), measures the distances and sets each box's targets (gain, rate, pan). Per sample the
// gains, rates and pans glide to their targets. So the output does not depend on the block size.
//
// Threads:
//  - audio thread: prepare(), process(), reset(). Never allocates, locks or frees memory.
//  - message thread: writes the box table, the microphone and the sample table (atomics) and reads the Status.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

#include "../ixi/snippets/PitchGrid.h"
#include "../ixi/source/CleanReader.h"
#include "HalfSpeedCopies.h"

namespace stocksynth
{

// the pitch grid and its scales: the same file in every ixi app
using ixi::PitchGrid;
using ixi::kNumPitchGrids;
using ixi::kPitchGridIds;
using ixi::kPitchGridNames;
using ixi::kScales;
using ixi::kNumScales;
using ixi::kDefaultScale;
using ixi::pitchGridFromIndex;
using ixi::clampScale;
using ixi::forEachScaleNote;
using ixi::harmonicCount;
using ixi::harmonicSemitones;
using ixi::quantisePitch;
using ixi::pitchLabelStepCents;

constexpr int NUM_BOXES = 16;          // as the original (decision 2)
constexpr int MAX_SAMPLES = 512;       // sample library slots
constexpr double MAX_PITCH = 36.0;     // semitones, the end of Pitch Range
constexpr int CONTROL_N = 32;          // control period in samples

constexpr float FIELD_H = 600.0f;      // field height in units (the original's stage height)
constexpr float MIN_RANGE = 60.0f, MAX_RANGE = 254.0f, DEFAULT_RANGE = 128.0f;   // circle radius (original)
constexpr float BOX_UNITS = 16.0f;     // box size
constexpr float AUTO_SPEED = 100.0f;   // Auto move, units per second (original: 100 px/s)
constexpr float AUTO_LOOPINESS = 10.0f;// Auto move, deviation from a straight path (original)
constexpr float AUTO_MARGIN = 10.0f;   // Auto move stays this far from the edges

constexpr float MIC_HEIGHT = 0.2f;     // Pan from the microphone: how far over the field it listens, as a part of Range (no jump when a box passes under it)

constexpr double STUTTER_HZ = 15.0;    // Stutter: restarts per second (the original's frame rate)
constexpr double LOUD_BLOCK_S = 0.005;  // Random start: the sound is looked at in pieces this long...
constexpr double LOUD_BELOW_DB = 40.0;  // ...and the ones this far under the loudest one count as silence
constexpr size_t LOUD_AHEAD = 6;       // ...and this many pieces, from where a grain begins, are looked at
constexpr float DETUNE_MAX_ST = 1.0f;   // Detune of a box: up to +/- 100 cents, at random (as Lauki, SHELL and Clinamen)
constexpr double WANDER_MIN_S = 0.5, WANDER_MAX_S = 2.0;   // Detune in Stutter: how long until it heads somewhere else...
constexpr double WANDER_TAU = 0.4;     // ...and how slowly it goes there
constexpr double GAP_S = 0.033;        // Gap loop: silence between two passes (the original's average gap)
constexpr double GRAIN_XFADE_S = 0.003;// Stutter: crossfade between two grains
constexpr double LOOP_XFADE_S = 0.005; // Loop: crossfade at the loop point
constexpr double ATTACK_S = 0.002;     // start of a pass (Gap loop) / of a box
constexpr double END_FADE_S = 0.002;   // fade at the end of the sample
constexpr double GLIDE_S = 0.020;      // gain, pitch and pan glide (time constant)
constexpr double MUTE_S = 0.020;       // mute fade
constexpr double STOP_S = 0.030;       // stop: 30 ms fade-out (ixi-juce-guide §6)
constexpr double SWAP_S = 0.005;       // a box whose sample changes fades out before it restarts
constexpr double TAU_MASTER = 0.015;   // master volume smoothing

constexpr float MIN_DB = -60.0f, MAX_DB = 6.0f;   // volumes in dB, as the other apps; MIN_DB = silence

enum class Mode { Stutter = 0, GapLoop = 1, Loop = 2 };
constexpr int kNumModes = 3;
inline constexpr const char* kModeIds[kNumModes]   = { "stutter", "gap", "loop" };
inline constexpr const char* kModeNames[kNumModes] = { "Stutter", "Gap loop", "Loop" };
/** The modes the app offers (panel, keys 1 and 2). Gap loop is not one of them (owner, Dec 2026): it stays in the engine and in
    the host's list, so that the sessions and projects made with it sound the same. */
inline constexpr Mode kOfferedModes[] = { Mode::Stutter, Mode::Loop };
constexpr int kDefaultMode = 2;        // the original starts in mode 2 (looped)

float dbToGain (float db) noexcept;

/** Immutable sample. The model creates it and frees it on the message thread once no voice uses it. */
struct SampleData
{
    std::vector<float> c0, c1;   // empty c1 = mono
    int len = 0;
    double sr = 44100.0;
    bool stereo = false;
    std::vector<int> loud;       // where Random start may begin: the pieces that are not silent, in order (findLoud)
    std::atomic<bool> retired { false };   // set when deleted; freed when status.retiredRefs is 0

    ixi::HalfSpeedCopies slower; // what the clean reading reads from one octave up (makeSlower)
    /** Fills `slower`; once the sound is complete, before the engine gets it. Allocates. false: `stop` asked to leave it. */
    bool makeSlower (const std::function<bool()>& stop = {});
    void findLoud();             // fills `loud`; once the sound is complete, before the engine gets it. Allocates
};

/** Box table: written by the message thread, read by the audio thread. */
struct BoxTable
{
    std::array<std::atomic<float>, NUM_BOXES> x {}, y {};       // 0..1: left -> right (pan), bottom -> top (pitch)
    std::array<std::atomic<int32_t>, NUM_BOXES> sample {};      // index in the sample table, -1 = none
    std::array<std::atomic<uint8_t>, NUM_BOXES> mute {};
    std::array<std::atomic<float>, NUM_BOXES> detune {};        // 0..DETUNE_MAX_ST: +/- semitones, after the grid
};

/** The microphone where the model puts it. With Auto move the engine moves it from there; a new `version`
    (the user moved it, or a session was loaded) makes the engine take this position again. */
struct MicTable
{
    std::atomic<float> x { 0.5f }, y { 0.5f };
    std::atomic<uint32_t> version { 0 };
};

struct Params
{
    float masterDb = 0.0f;
    float range = DEFAULT_RANGE;       // circle radius in units
    float aspect = 4.0f / 3.0f;        // field width / height
    Mode mode = Mode::Loop;
    float pitchMin = -24.0f, pitchMax = 24.0f;
    PitchGrid pitchGrid = PitchGrid::Off;
    int scale = kDefaultScale;
    bool pitchOn = true, panOn = true;
    bool panFromMic = false;           // the pan is where the microphone hears the box, not its place on the field
    bool randomStart = false;          // Stutter: every restart is at a random point of the sound, each box its own
    bool play = false;                 // Play / Stop (Space)
    bool autoMove = false;
};

/** Published by the audio thread at the end of every block. */
struct Status
{
    std::atomic<float> micX { 0.5f }, micY { 0.5f };            // where the microphone is (also with Auto move)
    std::array<std::atomic<float>, NUM_BOXES> level {};         // 0..1: the box's gain now (drawing)
    std::array<std::atomic<float>, NUM_BOXES> phase {};         // 0..1: where the box is in its sample, -1 = nowhere (drawing)
    std::atomic<int32_t> sounding { 0 };                        // boxes sounding now (top bar badge)
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };          // max since the last read (what comes out, see meter())
    std::atomic<int32_t> retiredRefs { 0 };                     // voices still using retired samples
    std::atomic<int64_t> frames { 0 };                          // frames processed since prepare()
    std::array<std::atomic<uint32_t>, NUM_BOXES> starts {};     // +1 each time a box starts from the beginning (tests)
};

class StockEngine
{
public:
    StockEngine();

    // --- message thread ---
    BoxTable boxes;
    MicTable mic;
    std::array<std::atomic<const SampleData*>, MAX_SAMPLES> samples {};
    Status status;
    uint32_t seed = 0x1234567u;   // Auto move random generator (set before prepare(); tests)

    // --- audio thread ---
    void prepare (double sampleRate) noexcept;
    void process (float* outL, float* outR, int n, const Params& p) noexcept;
    /** The L/R meters: call it with what goes out, after the limiter. R = nullptr: mono. */
    void meter (const float* L, const float* R, int n) noexcept;
    void reset() noexcept;        // every voice silent at once (no fade)

    /** Pitch (semitones) of a box at height y (0..1) with these parameters. Shared with the UI. */
    static double pitchFor (float y, const Params& p) noexcept;
    /** Pan (-1..1) of a box with the microphone at micX, micY. Shared with the UI. */
    static float panFor (float x, float y, float micX, float micY, const Params& p) noexcept;
    /** Distance in units between two normalised points of a field with this aspect. */
    static float distance (float x0, float y0, float x1, float y1, float aspect) noexcept;
    /** Gain (0..1) of a box at distance d from the microphone with this radius: 1 at the centre, 0 at the edge. */
    static float gainFor (float d, float range) noexcept;

private:
    struct Head
    {
        double pos = 0; float amp = 0, step = 0; bool on = false;   // step < 0: fading out
        double ratio = 1;                                           // the speed that its detune gives it; the one that fades out keeps its own
    };
    struct Voice
    {
        bool on = false;                  // started (inside the circle, playing)
        const SampleData* data = nullptr;
        int sampleIdx = -1;
        Head main, tail;                  // tail: the previous grain / loop pass, fading out
        float env = 0, envStep = 0;       // start / stop / mute envelope (linear)
        bool stopping = false, swapping = false;
        float g = 0, gT = 0;              // distance gain, glides to gT
        double rate = 1, rateT = 1;       // without the detune
        float detune = 0, draw = 0, drawT = 0;   // semitones, and which part of them it has now (-1..1); Stutter: where it is going
        double ratioT = 1;                // what they come to; main.ratio glides to it
        int drawLeft = 0;                 // Stutter: control ticks until it heads somewhere else
        float m[4] {}, mT[4] {};          // pan matrix
        double gapLeft = -1;              // Gap loop: output samples of silence left (< 0: not in a gap)
    };

    void control (const Params& p) noexcept;
    void moveMic (const Params& p) noexcept;
    void newPath (const Params& p) noexcept;
    void startVoice (int b, const SampleData* d, int idx, const Params& p) noexcept;
    double grainStart (const SampleData& d, double rate, const Params& p) noexcept;   // where a grain of Stutter begins
    void renderSample (Voice& v, const Params& p, float& l, float& r) noexcept;
    void wander (Voice& v) noexcept;  // the detune in Stutter, at each control tick
    void newPass (Voice& v, double fadeIn) noexcept;   // Loop, Gap loop: from the beginning, with another detune, at once
    float readHead (const Voice& v, Head& h, float& b) const noexcept;
    static float nextRandom (uint32_t& state) noexcept;   // 0..1

    std::array<Voice, NUM_BOXES> voice {};
    const ixi::CleanReader clean;     // a sound played faster than recorded, without aliasing

    double sr = 44100.0;
    float kGlide = 0, kMaster = 0, mGain = 1.0f;
    bool masterSettled = false;
    float attStep = 0, muteStep = 0, stopStep = 0, swapStep = 0;
    double endFadeN = 88, grainXfN = 132, loopXfN = 220, gapN = 1455, stutterN = 2940;
    int64_t frameCounter = 0;

    // microphone (units of the field) and Auto move
    float micX = 0.5f, micY = 0.5f;
    uint32_t micVersion = 0;
    bool autoWasOn = false;
    struct Path { float p0x, p0y, p1x, p1y, p2x, p2y, p3x, p3y; double len = 0, t = 0; } path {};
    uint32_t rng = 1, grainRng = 1, detuneRng = 1;   // apart, so that Random start and Detune do not change the paths of Auto move
};

} // namespace stocksynth
