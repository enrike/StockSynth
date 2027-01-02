// StockSynth — sound engine (see StockEngine.h). SPDX-License-Identifier: GPL-3.0-or-later
#include "StockEngine.h"

#include <algorithm>
#include <cmath>

namespace stocksynth
{

namespace
{
constexpr double HALF_PI = 1.57079632679489661923;
constexpr auto relaxed = std::memory_order_relaxed;
constexpr float SILENT = 1.0e-4f;    // -80 dB: a box that left the circle stops when its gain is below this

inline float clamp1 (float x) noexcept { return x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x); }
inline float clamp01 (float x) noexcept { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// 4-point cubic Hermite interpolation, indices clamped to the sample (same as Lauki / SpinDrum)
inline float hermite (const float* s, int len, double pos) noexcept
{
    const double fl = std::floor (pos);
    const int i = (int) fl;
    const float f = (float) (pos - fl);
    const int last = len - 1;
    auto at = [s, last] (int k) noexcept { return s[k < 0 ? 0 : (k > last ? last : k)]; };
    const float x0 = at (i - 1), x1 = at (i), x2 = at (i + 1), x3 = at (i + 2);
    const float c1 = 0.5f * (x2 - x0);
    const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
    const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * f + c2) * f + c1) * f + x1;
}

// Pan law of Web Audio's StereoPannerNode, as Lauki: L = m0·inL + m1·inR, R = m2·inL + m3·inR
inline void panMatrix (float x, bool stereo, float* m) noexcept
{
    x = clamp1 (x);
    if (! stereo)
    {
        const double th = (x + 1.0) * 0.5 * HALF_PI;
        m[0] = (float) std::cos (th); m[1] = 0; m[2] = 0; m[3] = (float) std::sin (th);
    }
    else if (x <= 0)
    {
        const double th = (x + 1.0) * HALF_PI;
        m[0] = 1; m[1] = (float) std::cos (th); m[2] = 0; m[3] = (float) std::sin (th);
    }
    else
    {
        const double th = x * HALF_PI;
        m[0] = (float) std::cos (th); m[1] = 0; m[2] = (float) std::sin (th); m[3] = 1;
    }
}

inline float clampAspect (float a) noexcept { return std::isfinite (a) ? std::clamp (a, 0.25f, 8.0f) : 4.0f / 3.0f; }
} // namespace

float dbToGain (float db) noexcept { return db <= MIN_DB ? 0.0f : std::pow (10.0f, db / 20.0f); }

bool SampleData::makeSlower (const std::function<bool()>& stop)
{
    // for a device at 44.1 kHz; on a slower one the highest sounds only take more CPU
    return slower.make (c0.data(), stereo ? c1.data() : nullptr, len, std::exp2 (MAX_PITCH / 12.0) * sr / 44100.0, stop);
}

void SampleData::findLoud()
{
    loud.clear();
    const int block = std::max (1, (int) std::lround (LOUD_BLOCK_S * sr));
    std::vector<double> power;
    power.reserve ((size_t) (len / block + 1));
    double most = 0;
    for (int from = 0; from < len; from += block)
    {
        const int to = std::min (len, from + block);
        double sum = 0;
        for (int i = from; i < to; ++i)
        {
            const double a = c0[(size_t) i], b = stereo ? c1[(size_t) i] : 0.0;
            sum += a * a + b * b;
        }
        power.push_back (sum / (to - from));
        if (std::isfinite (power.back())) most = std::max (most, power.back());
    }
    const double least = most * std::pow (10.0, -LOUD_BELOW_DB / 10.0);
    auto sounds = [&] (size_t i) { return i < power.size() && power[i] > 0 && power[i] >= least; };
    // not where a sound is about to end: half of what comes next has to sound too. A sound of clicks alone has no such place: any click
    for (const size_t enough : { LOUD_AHEAD / 2, (size_t) 1 })
    {
        for (size_t i = 0; i < power.size(); ++i)
        {
            size_t n = 0;
            for (size_t k = 0; k < LOUD_AHEAD; ++k) if (sounds (i + k)) ++n;
            if (sounds (i) && n >= enough) loud.push_back ((int) i * block);
        }
        if (! loud.empty()) break;
    }
}

// ------------------------------------------------------------------ geometry
double StockEngine::pitchFor (float y, const Params& p) noexcept
{
    if (! p.pitchOn) return 0.0;                                   // pitch off: the sample as it is (fixes §6.2)
    const double lo = p.pitchMin, hi = std::max ((double) p.pitchMax, lo + 1.0);
    const double st = lo + (double) std::clamp (y, 0.0f, 1.0f) * (hi - lo);
    return quantisePitch (p.pitchGrid, p.scale, st, lo, hi);
}

float StockEngine::panFor (float x, float y, float micX, float micY, const Params& p) noexcept
{
    if (! p.panOn) return 0.0f;
    if (! p.panFromMic) return clamp1 (x * 2.0f - 1.0f);
    // the sine of the angle at which it is heard: straight ahead (or behind) = centre, at one side = hard left / right
    const float dx = (x - micX) * FIELD_H * clampAspect (p.aspect), d = distance (micX, micY, x, y, p.aspect);
    const float h = MIC_HEIGHT * std::clamp (std::isfinite (p.range) ? p.range : DEFAULT_RANGE, MIN_RANGE, MAX_RANGE);
    return clamp1 (dx / std::sqrt (d * d + h * h));
}

float StockEngine::distance (float x0, float y0, float x1, float y1, float aspect) noexcept
{
    const float dx = (x1 - x0) * FIELD_H * clampAspect (aspect), dy = (y1 - y0) * FIELD_H;
    return std::sqrt (dx * dx + dy * dy);
}

float StockEngine::gainFor (float d, float range) noexcept
{
    // full at the centre, 0 at the edge, linear in amplitude (fixes ORIGINAL.md §6.1)
    const float r = std::clamp (range, MIN_RANGE, MAX_RANGE);
    return d >= r ? 0.0f : 1.0f - d / r;
}

// ------------------------------------------------------------------ engine
StockEngine::StockEngine()
{
    // the original's 4 x 4 grid (x = 235, 345, 455, 565; y = 137, 247, 357, 467 on 800 x 600); the model sets
    // the real positions, these only make a fresh engine sensible
    for (int b = 0; b < NUM_BOXES; ++b)
    {
        boxes.x[(size_t) b].store ((235.0f + 110.0f * (float) (b % 4)) / 800.0f, relaxed);
        boxes.y[(size_t) b].store (1.0f - (137.0f + 110.0f * (float) (b / 4)) / 600.0f, relaxed);
        boxes.sample[(size_t) b].store (-1, relaxed);
        boxes.mute[(size_t) b].store (0, relaxed);
        boxes.detune[(size_t) b].store (0.0f, relaxed);
        status.level[(size_t) b].store (0.0f, relaxed);
        status.phase[(size_t) b].store (-1.0f, relaxed);
        status.starts[(size_t) b].store (0, relaxed);
    }
    for (auto& s : samples) s.store (nullptr, relaxed);
    prepare (44100.0);
}

void StockEngine::prepare (double sampleRate) noexcept
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    kGlide = (float) (1.0 - std::exp (-1.0 / (GLIDE_S * sr)));
    kMaster = (float) (1.0 - std::exp (-1.0 / (TAU_MASTER * sr)));
    attStep = (float) (1.0 / std::max (1.0, ATTACK_S * sr));
    muteStep = (float) (1.0 / std::max (1.0, MUTE_S * sr));
    stopStep = (float) (1.0 / std::max (1.0, STOP_S * sr));
    swapStep = (float) (1.0 / std::max (1.0, SWAP_S * sr));
    endFadeN = std::max (1.0, END_FADE_S * sr);
    grainXfN = std::max (1.0, GRAIN_XFADE_S * sr);
    loopXfN = std::max (1.0, LOOP_XFADE_S * sr);
    gapN = std::max (1.0, GAP_S * sr);
    stutterN = std::max (1.0, std::round (sr / STUTTER_HZ));
    rng = seed != 0 ? seed : 1u;
    grainRng = rng ^ 0x9e3779b9u;
    if (grainRng == 0) grainRng = 1u;
    detuneRng = rng ^ 0x5bd1e995u;
    if (detuneRng == 0) detuneRng = 1u;
    frameCounter = 0;
    autoWasOn = false;
    micX = mic.x.load (relaxed);
    micY = mic.y.load (relaxed);
    micVersion = mic.version.load (relaxed);
    reset();
}

void StockEngine::reset() noexcept
{
    for (auto& v : voice) v = Voice {};
    for (auto& l : status.level) l.store (0.0f, relaxed);
    for (auto& f : status.phase) f.store (-1.0f, relaxed);
    status.sounding.store (0, relaxed);
    status.retiredRefs.store (0, relaxed);
}

float StockEngine::nextRandom (uint32_t& state) noexcept
{
    // xorshift32: the same seed gives the same Auto move path (tests)
    state ^= state << 13; state ^= state >> 17; state ^= state << 5;
    return (float) (state >> 8) / 16777216.0f;
}

// ------------------------------------------------------------------ microphone
void StockEngine::newPath (const Params& p) noexcept
{
    // the original's "Random Movement and Rotation" behaviour (crossScript.mNewPath), in units of the field
    const float W = FIELD_H * clampAspect (p.aspect), H = FIELD_H;
    auto restrainX = [W] (float x) { return std::clamp (x, AUTO_MARGIN, W - AUTO_MARGIN); };
    auto restrainY = [H] (float y) { return std::clamp (y, AUTO_MARGIN, H - AUTO_MARGIN); };
    // previous path in units
    const float p0x = path.p3x * W, p0y = path.p3y * H;
    const float oldP2x = path.p2x * W, oldP2y = path.p2y * H;
    const float dx = AUTO_MARGIN + nextRandom (rng) * (W - 2 * AUTO_MARGIN);
    const float dy = AUTO_MARGIN + nextRandom (rng) * (H - 2 * AUTO_MARGIN);
    const float vx = dx - p0x, vy = dy - p0y;
    const float vlen = std::sqrt (vx * vx + vy * vy);
    const float loop = vlen * AUTO_LOOPINESS / 25.0f;
    const float p1x = restrainX (p0x + (p0x - oldP2x)), p1y = restrainY (p0y + (p0y - oldP2y));   // smooth join
    const float rx = (nextRandom (rng) * 2.0f - 1.0f) * loop, ry = (nextRandom (rng) * 2.0f - 1.0f) * loop;
    const float p2x = restrainX (p0x + vx * 2.0f / 3.0f + rx), p2y = restrainY (p0y + vy * 2.0f / 3.0f + ry);
    auto len = [] (float ax, float ay, float bx, float by) { return std::sqrt ((bx - ax) * (bx - ax) + (by - ay) * (by - ay)); };
    path.p0x = p0x / W; path.p0y = p0y / H;
    path.p1x = p1x / W; path.p1y = p1y / H;
    path.p2x = p2x / W; path.p2y = p2y / H;
    path.p3x = dx / W;  path.p3y = dy / H;
    path.len = std::max (1.0f, len (p0x, p0y, p1x, p1y) + len (p1x, p1y, p2x, p2y) + len (p2x, p2y, dx, dy));
    path.t = 0;
}

void StockEngine::moveMic (const Params& p) noexcept
{
    const uint32_t ver = mic.version.load (std::memory_order_acquire);
    const bool moved = ver != micVersion;
    micVersion = ver;
    if (! p.autoMove)
    {
        micX = mic.x.load (relaxed);
        micY = mic.y.load (relaxed);
        autoWasOn = false;
        return;
    }
    if (! autoWasOn || moved)
    {
        // start wandering from where the microphone is (or was put)
        if (moved || ! autoWasOn) { micX = mic.x.load (relaxed); micY = mic.y.load (relaxed); }
        path.p0x = path.p1x = path.p2x = path.p3x = micX;
        path.p0y = path.p1y = path.p2y = path.p3y = micY;
        newPath (p);
        autoWasOn = true;
    }
    path.t += AUTO_SPEED * (double) CONTROL_N / sr / path.len;
    if (path.t >= 1.0)
    {
        micX = path.p3x; micY = path.p3y;
        newPath (p);
        return;
    }
    // cubic Bézier
    const double t = path.t, u = 1.0 - t;
    const double a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
    micX = (float) (a * path.p0x + b * path.p1x + c * path.p2x + d * path.p3x);
    micY = (float) (a * path.p0y + b * path.p1y + c * path.p2y + d * path.p3y);
}

// ------------------------------------------------------------------ voices
double StockEngine::grainStart (const SampleData& d, double rate, const Params& p) noexcept
{
    if (p.mode != Mode::Stutter || ! p.randomStart || d.loud.empty()) return 0.0;
    // the whole grain, with its crossfade, has to fit before the end of the sound
    const double latest = (double) (d.len - 1) - (stutterN + grainXfN + endFadeN) * rate;
    if (latest <= 0) return 0.0;
    const auto n = std::upper_bound (d.loud.begin(), d.loud.end(), (int) latest) - d.loud.begin();
    if (n == 0) return latest;                                     // it only sounds at its very end
    return d.loud[std::min ((size_t) (nextRandom (grainRng) * (float) n), (size_t) n - 1)];
}

static double detuneRatio (float draw, float detune) noexcept { return detune > 0 ? std::exp2 ((double) (draw * detune) / 12.0) : 1.0; }

void StockEngine::wander (Voice& v) noexcept
{
    // Stutter sounds without a break: another detune at each of its 15 restarts a second would be a tremble (owner), so it drifts
    if (--v.drawLeft < 0)
    {
        v.drawT = nextRandom (detuneRng) * 2.0f - 1.0f;
        v.drawLeft = (int) ((WANDER_MIN_S + (WANDER_MAX_S - WANDER_MIN_S) * (double) nextRandom (detuneRng)) * sr / CONTROL_N);
    }
    v.draw += (float) (1.0 - std::exp (-CONTROL_N / (WANDER_TAU * sr))) * (v.drawT - v.draw);
}

void StockEngine::newPass (Voice& v, double fadeIn) noexcept
{
    v.draw = nextRandom (detuneRng) * 2.0f - 1.0f;
    v.ratioT = detuneRatio (v.draw, v.detune);
    v.main = { 0.0, 0.0f, (float) fadeIn, true, v.ratioT };
}

void StockEngine::startVoice (int b, const SampleData* d, int idx, const Params& p) noexcept
{
    auto& v = voice[(size_t) b];
    const float gT = v.gT;
    const double rateT = v.rateT;
    const float detune = v.detune;
    float mT[4];
    std::copy (v.mT, v.mT + 4, mT);
    v = Voice {};
    v.on = true;
    v.data = d;
    v.sampleIdx = idx;
    v.detune = detune;
    v.draw = v.drawT = nextRandom (detuneRng) * 2.0f - 1.0f;
    v.ratioT = detuneRatio (v.draw, detune);
    v.main = { grainStart (*d, rateT * v.ratioT, p), 1.0f, 0.0f, true, v.ratioT };
    v.env = 0.0f;
    v.envStep = attStep;
    v.g = 0.0f;                    // glides in (a box entering at the edge starts silent anyway)
    v.gT = gT;
    v.rate = v.rateT = rateT;
    std::copy (mT, mT + 4, v.m);
    std::copy (mT, mT + 4, v.mT);
    status.starts[(size_t) b].fetch_add (1, relaxed);
}

void StockEngine::control (const Params& p) noexcept
{
    moveMic (p);
    const float aspect = clampAspect (p.aspect);
    const float range = std::clamp (std::isfinite (p.range) ? p.range : DEFAULT_RANGE, MIN_RANGE, MAX_RANGE);
    for (int b = 0; b < NUM_BOXES; ++b)
    {
        auto& v = voice[(size_t) b];
        const auto i = (size_t) b;
        const int sid = boxes.sample[i].load (relaxed);
        const SampleData* d = sid >= 0 && sid < MAX_SAMPLES ? samples[(size_t) sid].load (std::memory_order_acquire) : nullptr;
        if (d != nullptr && (d->retired.load (relaxed) || d->len < 2)) d = nullptr;
        const float bx = boxes.x[i].load (relaxed), by = boxes.y[i].load (relaxed);
        const bool muted = boxes.mute[i].load (relaxed) != 0;
        const float dist = distance (micX, micY, bx, by, aspect);
        const bool inside = dist < range;

        v.gT = inside ? gainFor (dist, range) : 0.0f;
        if (d != nullptr)
        {
            v.rateT = std::exp2 (pitchFor (by, p) / 12.0) * d->sr / sr;
            panMatrix (panFor (bx, by, micX, micY, p), d->stereo, v.mT);
        }

        const float det = boxes.detune[i].load (relaxed);
        v.detune = p.pitchOn && std::isfinite (det) ? std::clamp (det, 0.0f, DETUNE_MAX_ST) : 0.0f;
        if (v.on && p.mode == Mode::Stutter) wander (v);
        v.ratioT = detuneRatio (v.draw, v.detune);

        const bool want = p.play && d != nullptr && inside && ! muted;
        if (! v.on)
        {
            if (want) startVoice (b, d, sid, p);
            continue;
        }
        if (! p.play)            { v.stopping = true; v.swapping = false; v.envStep = -stopStep; }
        else if (muted)          { v.stopping = true; v.swapping = false; v.envStep = -muteStep; }
        else if (d == nullptr)   { v.stopping = true; v.swapping = false; v.envStep = -stopStep; }
        else if (d != v.data || sid != v.sampleIdx)
        {
            if (! v.swapping && ! v.stopping) { v.swapping = true; v.envStep = -swapStep; }
        }
        else if (v.stopping)     { v.stopping = false; v.envStep = attStep; }   // e.g. unmuted before it faded out
    }
}

float StockEngine::readHead (const Voice& v, Head& h, float& right) const noexcept
{
    right = 0.0f;
    if (! h.on) return 0.0f;
    const SampleData* d = v.data;
    h.amp += h.step;
    if (h.amp >= 1.0f) { h.amp = 1.0f; h.step = 0.0f; }
    if (h.amp <= 0.0f && h.step < 0.0f) { h.on = false; return 0.0f; }
    const double last = (double) (d->len - 1);
    if (h.pos >= last) { h.on = false; return 0.0f; }
    float a = h.amp;
    const double rate = v.rate * h.ratio;
    const double left = (last - h.pos) / rate;
    if (left < endFadeN) a *= (float) (left / endFadeN);          // never a click at the end of the sample
    const float* const c0 = d->c0.data();
    const float* const c1 = d->stereo ? d->c1.data() : c0;
    const float mix = ixi::CleanReader::mix (rate);                // 0 up to the speed of the recording: nothing folds there
    float l = 0;
    if (mix < 1.0f)
    {
        l = hermite (c0, d->len, h.pos);
        right = d->stereo ? hermite (c1, d->len, h.pos) : l;
    }
    if (mix > 0.0f)
    {
        float cl = 0, cr = 0;
        d->slower.read (clean, c0, c1, d->len, h.pos, rate, cl, cr);
        l += mix * (cl - l);
        right += mix * (cr - right);
    }
    l *= a; right *= a;
    h.pos += rate;
    return l;
}

void StockEngine::renderSample (Voice& v, const Params& p, float& outL, float& outR) noexcept
{
    // envelope (start, stop, mute, sample swap)
    v.env += v.envStep;
    if (v.env >= 1.0f) { v.env = 1.0f; v.envStep = 0.0f; }
    if (v.env <= 0.0f && v.envStep < 0.0f)
    {
        v.env = 0.0f;
        v.on = false;                                  // stopped; a swap restarts at the next control tick
        return;
    }
    // glides
    v.g += kGlide * (v.gT - v.g);
    v.rate += kGlide * (v.rateT - v.rate);
    v.main.ratio += kGlide * (v.ratioT - v.main.ratio);
    for (int c = 0; c < 4; ++c) v.m[c] += kGlide * (v.mT[c] - v.m[c]);
    if (v.gT <= 0.0f && v.g < SILENT) { v.on = false; v.g = 0.0f; return; }   // left the circle

    const SampleData* d = v.data;
    const double last = (double) (d->len - 1);
    switch (p.mode)
    {
        case Mode::Stutter:
            if (frameCounter % (int64_t) stutterN == 0)                 // the global 15 Hz clock
            {
                const double xf = std::min (grainXfN, stutterN * 0.5);
                if (v.main.on) { v.tail = v.main; v.tail.step = (float) (-1.0 / xf); }
                v.main = { grainStart (*d, std::max (v.rate, v.rateT) * v.main.ratio, p), 0.0f, (float) (1.0 / xf), true, v.main.ratio };
            }
            break;
        case Mode::GapLoop:
            if (! v.main.on)
            {
                if (v.gapLeft < 0) v.gapLeft = gapN;
                v.gapLeft -= 1.0;
                if (v.gapLeft <= 0) { newPass (v, attStep); v.gapLeft = -1; }
            }
            break;
        case Mode::Loop:
        {
            // crossfade the end of the sample into its start
            const double rate = v.rate * v.main.ratio;
            const double xf = std::min (loopXfN, last / std::max (1e-9, rate) * 0.25);
            if (! v.main.on) newPass (v, 1.0 / std::max (1.0, xf));
            else if (! v.tail.on && v.main.pos >= last - xf * rate)
            {
                v.tail = v.main;
                v.tail.step = (float) (-1.0 / std::max (1.0, xf));
                newPass (v, 1.0 / std::max (1.0, xf));
            }
            break;
        }
    }

    float rA = 0, rB = 0;
    const float lA = readHead (v, v.main, rA);
    const float lB = readHead (v, v.tail, rB);
    const float a = lA + lB, b = rA + rB;
    const float g = v.env * v.g;
    outL += g * (v.m[0] * a + v.m[1] * b);
    outR += g * (v.m[2] * a + v.m[3] * b);
}

/** A host can send a value that is not a number. In a glide it would stay for ever, so it takes the default instead. */
static Params withNumbers (Params p) noexcept
{
    const Params d;
    auto fix = [] (float& v, float def) { if (! std::isfinite (v)) v = def; };
    fix (p.masterDb, d.masterDb);
    fix (p.range, d.range);
    fix (p.pitchMin, d.pitchMin);
    fix (p.pitchMax, d.pitchMax);
    return p;
}

void StockEngine::process (float* outL, float* outR, int n, const Params& given) noexcept
{
    const Params p = withNumbers (given);
    for (int k = 0; k < n; ++k) { outL[k] = 0.0f; outR[k] = 0.0f; }
    if (n <= 0) return;

    const float target = dbToGain (std::clamp (p.masterDb, MIN_DB, MAX_DB));
    if (std::abs (target - mGain) >= 1.0e-6f) masterSettled = false;
    for (int k = 0; k < n; ++k)
    {
        if (frameCounter % CONTROL_N == 0)
        {
            control (p);
            // a box whose sample changed restarts once it has faded out
            for (int b = 0; b < NUM_BOXES; ++b)
            {
                auto& v = voice[(size_t) b];
                if (! v.on && v.swapping) v.swapping = false;
            }
        }
        float l = 0, r = 0;
        for (auto& v : voice)
            if (v.on) renderSample (v, p, l, r);
        if (! masterSettled)   // smooth only while the master moves, then hold it exactly
        {
            mGain += kMaster * (target - mGain);
            if (std::abs (target - mGain) < 1.0e-6f) { mGain = target; masterSettled = true; }
        }
        l *= mGain; r *= mGain;
        outL[k] = l; outR[k] = r;
        ++frameCounter;
    }

    int sounding = 0, retired = 0;
    for (int b = 0; b < NUM_BOXES; ++b)
    {
        const auto& v = voice[(size_t) b];
        const float lv = v.on ? v.env * v.g : 0.0f;
        status.level[(size_t) b].store (lv, relaxed);
        status.phase[(size_t) b].store (v.on && v.main.on ? std::min (1.0f, (float) (v.main.pos / (double) (v.data->len - 1))) : -1.0f, relaxed);
        if (lv > 0.001f) ++sounding;
        if (v.on && v.data != nullptr && v.data->retired.load (relaxed)) ++retired;
    }
    status.sounding.store (sounding, relaxed);
    status.retiredRefs.store (retired, std::memory_order_release);
    status.micX.store (micX, relaxed);
    status.micY.store (micY, relaxed);
    status.frames.store (frameCounter, std::memory_order_release);
}

void StockEngine::meter (const float* L, const float* R, int n) noexcept
{
    float pkL = 0, pkR = 0;
    for (int k = 0; k < n; ++k)
    {
        pkL = std::max (pkL, std::abs (L[k]));
        pkR = std::max (pkR, std::abs (R != nullptr ? R[k] : L[k]));
    }
    if (pkL > status.peakL.load (relaxed)) status.peakL.store (pkL, relaxed);
    if (pkR > status.peakR.load (relaxed)) status.peakR.store (pkR, relaxed);
}

} // namespace stocksynth
