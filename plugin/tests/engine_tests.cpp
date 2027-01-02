// StockSynth — engine tests (no JUCE). Usage: stocksynth_engine_tests <sampleRate>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp/StockEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace stocksynth;

namespace
{
int failures = 0, checks = 0;
double SR = 44100.0;

void check (bool ok, const std::string& what)
{
    ++checks;
    if (! ok) { ++failures; std::printf ("FAIL: %s\n", what.c_str()); }
}

bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }

std::unique_ptr<SampleData> makeSample (int len, double sr, std::function<float (int)> f, bool stereo = false)
{
    auto d = std::make_unique<SampleData>();
    d->len = len; d->sr = sr; d->stereo = stereo;
    d->c0.resize ((size_t) len);
    for (int i = 0; i < len; ++i) d->c0[(size_t) i] = f (i);
    if (stereo) d->c1 = d->c0;
    return d;
}

constexpr double PI = 3.14159265358979323846;
const float CENTRE = (float) std::cos (PI / 4);   // equal-power centre pan

/** Engine + samples + helpers. Every box starts far away (outside every circle) and with no sample. */
struct Rig
{
    std::unique_ptr<StockEngine> e = std::make_unique<StockEngine>();
    std::unique_ptr<SampleData> dc, ramp;
    Params p;
    std::vector<float> L, R;

    explicit Rig (int sampleLen = (int) (SR * 0.5))
    {
        e->prepare (SR);
        dc = makeSample (sampleLen, SR, [] (int) { return 0.5f; });
        ramp = makeSample (sampleLen, SR, [sampleLen] (int i) { return 0.1f + 0.8f * (float) i / (float) sampleLen; });
        e->samples[0].store (dc.get());
        e->samples[1].store (ramp.get());
        for (int b = 0; b < NUM_BOXES; ++b) { park (b); e->boxes.sample[(size_t) b] = -1; }
        mic (0.5f, 0.5f);
        p.pitchOn = false;    // plain sample unless a test asks for pitch
        p.panOn = false;
        p.play = true;
    }

    void park (int b) { e->boxes.x[(size_t) b] = 0.0f; e->boxes.y[(size_t) b] = 0.0f; }
    void box (int b, float x, float y, int sample = 0)
    {
        e->boxes.x[(size_t) b] = x; e->boxes.y[(size_t) b] = y; e->boxes.sample[(size_t) b] = sample;
    }
    void mic (float x, float y)
    {
        e->mic.x = x; e->mic.y = y; e->mic.version.fetch_add (1);
    }
    /** x of a point `units` to the right of the field centre (aspect 4:3) */
    static float right (float units) { return 0.5f + units / (FIELD_H * 4.0f / 3.0f); }

    void run (int frames, int block = 256)
    {
        std::vector<float> l ((size_t) block), r ((size_t) block);
        for (int done = 0; done < frames;)
        {
            const int n = std::min (block, frames - done);
            e->process (l.data(), r.data(), n, p);
            e->meter (l.data(), r.data(), n);
            L.insert (L.end(), l.begin(), l.begin() + n);
            R.insert (R.end(), r.begin(), r.begin() + n);
            done += n;
        }
    }
    int frames (double s) const { return (int) std::lround (s * SR); }
    float peak (size_t from, size_t to) const
    {
        float m = 0;
        for (size_t i = from; i < std::min (to, L.size()); ++i) m = std::max ({ m, std::abs (L[i]), std::abs (R[i]) });
        return m;
    }
    float maxStep() const
    {
        float m = 0;
        for (size_t i = 1; i < L.size(); ++i) m = std::max ({ m, std::abs (L[i] - L[i - 1]), std::abs (R[i] - R[i - 1]) });
        return m;
    }
    bool finite() const
    {
        for (size_t i = 0; i < L.size(); ++i) if (! std::isfinite (L[i]) || ! std::isfinite (R[i])) return false;
        return true;
    }
};

// ---------------------------------------------------------------------------
void testGeometry()
{
    check (near (StockEngine::gainFor (0, 128), 1.0, 1e-6), "gain 1 at the centre");
    check (near (StockEngine::gainFor (64, 128), 0.5, 1e-6), "gain 0.5 at half the radius");
    check (StockEngine::gainFor (128, 128) == 0.0f && StockEngine::gainFor (500, 128) == 0.0f, "gain 0 at and past the edge");
    check (near (StockEngine::gainFor (30, 10), 0.5, 1e-6), "radius clamped to the minimum (60)");
    check (near (StockEngine::distance (0, 0, 0, 1, 2.0f), 600, 1e-3), "distance: height is 600 units");
    check (near (StockEngine::distance (0, 0, 1, 0, 2.0f), 1200, 1e-3), "distance: width is 600 x aspect");
    check (near (StockEngine::distance (0.5f, 0.5f, 0.5f + 0.3f / 4.0f * 3.0f / 1.0f, 0.5f, 4.0f / 3.0f), 180, 0.1),
           "distance: round circle at 4:3");

    Params p; p.pitchOn = true; p.pitchMin = -24; p.pitchMax = 24;
    check (near (StockEngine::pitchFor (0.5f, p), 0, 1e-9), "pitch 0 in the middle");
    check (near (StockEngine::pitchFor (1.0f, p), 24, 1e-9) && near (StockEngine::pitchFor (0.0f, p), -24, 1e-9),
           "pitch range: bottom = min, top = max");
    p.pitchOn = false;
    check (StockEngine::pitchFor (0.9f, p) == 0.0, "pitch off: the sample as it is");
    p.pitchOn = true; p.pitchGrid = PitchGrid::Scale; p.scale = 0;
    const double q = StockEngine::pitchFor (0.51f, p);
    check (near (q, std::round (q), 1e-9), "Scale grid quantises the sounding pitch");
}

void testStoppedSilent()
{
    Rig r;
    r.p.play = false;
    r.box (0, 0.5f, 0.5f);
    r.run (r.frames (0.2));
    check (r.peak (0, r.L.size()) == 0.0f, "stopped: silent");
    check (r.e->status.sounding.load() == 0, "stopped: nothing sounding");
}

void testCentreLevel()
{
    Rig r;
    r.box (0, 0.5f, 0.5f);
    r.run (r.frames (0.2));
    const size_t i = (size_t) r.frames (0.15);
    check (near (r.L[i], 0.5 * CENTRE, 0.005) && near (r.R[i], 0.5 * CENTRE, 0.005),
           "box at the microphone: full level, centred (" + std::to_string (r.L[i]) + ")");
    check (r.e->status.sounding.load() == 1, "one box sounding");
    check (near (r.e->status.level[0].load(), 1.0, 0.01), "status level 1");
    check (r.e->status.starts[0].load() == 1, "box started once");
    check (r.maxStep() < 0.02f, "start without click");
}

void testDistanceLevel()
{
    Rig r;
    r.box (0, Rig::right (64), 0.5f);     // half the default radius (128)
    r.box (1, Rig::right (200), 0.5f);    // outside
    r.box (2, 0.5f, 0.5f + 64.0f / FIELD_H);   // half the radius, above
    r.e->boxes.sample[2] = 0;
    r.run (r.frames (0.2));
    const size_t i = (size_t) r.frames (0.15);
    check (near (r.L[i], 2 * 0.5 * 0.5 * CENTRE, 0.006), "two boxes at half the radius: half level each ("
           + std::to_string (r.L[i]) + ")");
    check (r.e->status.starts[1].load() == 0, "box outside the circle never starts");
    check (r.e->status.sounding.load() == 2, "two boxes sounding");

    // a wider circle reaches the far box
    r.p.range = 254;
    r.run (r.frames (0.1));
    check (r.e->status.starts[1].load() == 1, "wider circle: the far box starts");
}

void testBlockSizeIndependence()
{
    std::vector<std::vector<float>> outs;
    for (int block : { 1, 64, 333, 1024 })
    {
        Rig r;
        r.p.mode = Mode::Stutter;
        r.p.autoMove = true;
        r.box (0, 0.5f, 0.5f, 1);
        r.box (1, Rig::right (40), 0.6f, 0);
        r.run (r.frames (0.5), block);
        outs.push_back (r.L);
    }
    bool same = true;
    for (size_t k = 1; k < outs.size(); ++k)
        for (size_t i = 0; i < outs[0].size(); ++i)
            if (std::abs (outs[k][i] - outs[0][i]) > 1e-6f) { same = false; break; }
    check (same, "output independent of the block size");
}

void testLoopSeamless()
{
    Rig r ((int) (SR * 0.05));
    // a sine that does not fit the length: the crossfade has to hide the jump
    auto sine = makeSample ((int) (SR * 0.05), SR, [] (int i) { return 0.5f * (float) std::sin (i * 0.0371); });
    r.e->samples[2].store (sine.get());
    r.p.mode = Mode::Loop;
    r.box (0, 0.5f, 0.5f, 2);
    r.run (r.frames (0.5));
    const size_t from = (size_t) r.frames (0.1);
    check (r.peak (from, r.L.size()) > 0.3f, "loop keeps sounding");
    // no silence longer than 1 ms after the start
    int run = 0, longest = 0;
    for (size_t i = from; i < r.L.size(); ++i) { run = std::abs (r.L[i]) < 1e-3f ? run + 1 : 0; longest = std::max (longest, run); }
    check (longest < r.frames (0.001), "loop: no gap");
    float m = 0;
    for (size_t i = from + 1; i < r.L.size(); ++i) m = std::max (m, std::abs (r.L[i] - r.L[i - 1]));
    check (m < 0.05f, "loop: no click at the loop point (" + std::to_string (m) + ")");
    check (r.e->status.starts[0].load() == 1, "loop: started once");
}

void testGapLoop()
{
    Rig r ((int) (SR * 0.1));
    r.p.mode = Mode::GapLoop;
    r.box (0, 0.5f, 0.5f, 0);
    r.run (r.frames (0.5));
    // silences between passes: about GAP_S each
    std::vector<int> gaps;
    int run = 0;
    for (size_t i = (size_t) r.frames (0.05); i < r.L.size(); ++i)
    {
        if (std::abs (r.L[i]) < 1e-4f) ++run;
        else { if (run > 0) gaps.push_back (run); run = 0; }
    }
    check (gaps.size() >= 3, "gap loop: several passes (" + std::to_string (gaps.size()) + ")");
    bool ok = ! gaps.empty();
    for (int g : gaps) ok = ok && near (g, GAP_S * SR, SR * 0.003);
    check (ok, "gap loop: ~33 ms of silence between passes");
    check (r.maxStep() < 0.05f, "gap loop: no clicks");
}

void testPhase()
{
    // where the playhead is drawn: a 0.5 s sample
    Rig r ((int) (SR * 0.5));
    r.p.mode = Mode::Loop;
    r.box (0, 0.5f, 0.5f, 0);
    auto at = [&] { return r.e->status.phase[0].load(); };
    check (at() < 0, "playhead: nowhere before it sounds");
    r.run (r.frames (0.25));
    check (near (at(), 0.5, 0.01), "playhead: half way after half the sample (" + std::to_string (at()) + ")");
    check (r.e->status.phase[1].load() < 0, "playhead: none in a silent box");
    r.run (r.frames (0.375));
    check (near (at(), 0.25, 0.03), "playhead: round again (" + std::to_string (at()) + ")");
    r.p.play = false;
    r.run (r.frames (0.2));
    check (at() < 0, "playhead: none after stop");
    Rig g ((int) (SR * 0.1));
    g.p.mode = Mode::GapLoop;
    g.box (0, 0.5f, 0.5f, 0);
    g.run (g.frames (0.115));
    check (g.e->status.phase[0].load() < 0, "playhead: none in the gap");
}

void testStutter()
{
    Rig r ((int) SR);    // a 1 s ramp: each restart goes back to its start value (0.1)
    r.p.mode = Mode::Stutter;
    r.box (0, 0.5f, 0.5f, 1);
    r.run (r.frames (1.0));
    // count the restarts: the output falls back from the ramp
    int restarts = 0;
    for (size_t i = 1; i < r.L.size(); ++i)
        if (r.L[i] < 0.115f * CENTRE && r.L[i - 1] >= 0.115f * CENTRE) ++restarts;   // falls back to the start
    check (restarts >= 13 && restarts <= 15, "stutter: about 15 restarts per second (" + std::to_string (restarts) + ")");
    // the ramp never gets past 1/15 s
    check (r.peak ((size_t) r.frames (0.2), r.L.size()) < (0.1f + 0.8f / 15.0f * 1.1f) * CENTRE + 0.01f,
           "stutter: every grain is the start of the sample");
    check (r.maxStep() < 0.03f, "stutter: crossfaded restarts");
}

void testRandomStart()
{
    auto starts = [] (Rig& r)   // the ramp says where each grain begins: read it after the crossfade, 0..1 of the sound
    {
        std::vector<double> at;
        const int period = (int) std::round (SR / STUTTER_HZ);
        for (int k = period + r.frames (0.005); k < (int) r.L.size(); k += period) at.push_back ((r.L[(size_t) k] / CENTRE - 0.1) / 0.8);
        return at;
    };
    auto rig = [] (bool random, int boxNumber)
    {
        Rig r ((int) (SR * 2));
        r.ramp->findLoud();
        r.p.mode = Mode::Stutter;
        r.p.randomStart = random;
        for (int b = 0; b <= boxNumber; ++b) r.box (b, 0.5f, 0.5f, 1);
        for (int b = 0; b < boxNumber; ++b) r.e->boxes.mute[(size_t) b] = 1;
        return r;
    };
    Rig r = rig (true, 0);
    r.run (r.frames (8.0));
    const auto at = starts (r);
    double lo = 1, hi = 0;
    int same = 0;
    for (size_t i = 0; i < at.size(); ++i) { lo = std::min (lo, at[i]); hi = std::max (hi, at[i]); if (i > 0 && near (at[i], at[i - 1], 1e-4)) ++same; }
    check (at.size() > 100 && lo < 0.1 && hi > 0.85 && hi < 0.97 && same < 5, "random start: all over the sound, and no grain is cut by its end");
    check (r.maxStep() < 0.03f, "random start: no click at the jumps");

    Rig off = rig (false, 0);
    off.run (off.frames (2.0));
    bool begins = true;
    for (double a : starts (off)) begins = begins && a < 0.01;
    check (begins, "random start off: always the beginning");

    // the same whatever the block
    Rig small = rig (true, 0);
    small.run (small.frames (1.0), 37);
    bool equal = true;
    for (size_t i = 0; i < small.L.size(); ++i) equal = equal && small.L[i] == r.L[i];
    check (equal, "random start: the same with another block size");

    // each box its own: two at the same place are not twice one of them
    Rig two = rig (true, 0);
    two.box (1, 0.5f, 0.5f, 1);
    two.run (two.frames (2.0));
    int apart = 0;
    const int period = (int) std::round (SR / STUTTER_HZ);
    for (int k = period * 2 - 10; k < (int) two.L.size(); k += period)
    {
        const double a = two.e->status.phase[0].load(), b = two.e->status.phase[1].load();
        if (! near (a, b, 1e-3)) ++apart;
        two.run (period);
        if (apart > 3 || k > period * 60) break;
    }
    check (apart > 3, "random start: each box its own point");

    // a sound with silence around: every grain sounds
    Rig s;
    auto hole = makeSample ((int) (SR * 3), SR, [] (int i) { const double t = i / SR; return t > 1.0 && t < 1.3 ? 0.5f * (float) std::sin (2 * PI * 440 * t) : 0.0f; });
    hole->findLoud();
    s.e->samples[2].store (hole.get());
    s.p.mode = Mode::Stutter; s.p.randomStart = true;
    s.box (0, 0.5f, 0.5f, 2);
    s.run (s.frames (4.0));
    float least = 1;
    for (int k = period; k + period < (int) s.L.size(); k += period) least = std::min (least, s.peak ((size_t) k + (size_t) s.frames (0.003), (size_t) (k + period)));
    check (least > 0.1f, "random start: never in the silence (" + std::to_string (least) + ")");

    // clicks alone: every grain has one
    auto clicks = makeSample ((int) (SR * 3), SR, [] (int i) { return i % (int) (SR * 0.5) < (int) (SR * 0.004) ? 0.5f : 0.0f; });
    clicks->findLoud();
    check (! clicks->loud.empty() && clicks->loud.size() <= 12, "random start: a sound of clicks begins at them");

    // silence, a sound shorter than a grain, one that only sounds at its end, and the highest pitch
    for (int kind = 0; kind < 4; ++kind)
    {
        Rig e;
        const int len = (int) (SR * (kind == 1 ? 0.03 : 0.5));
        auto d = makeSample (len, SR, [kind, len] (int i) { return kind == 0 || (kind == 2 && i < len - (int) (SR * 0.02)) ? 0.0f : 0.5f; });
        d->findLoud();
        e.e->samples[2].store (d.get());
        e.p.mode = Mode::Stutter; e.p.randomStart = true;
        e.p.pitchOn = kind == 3; e.p.pitchMin = -36; e.p.pitchMax = 36;
        if (kind == 3) e.mic (0.5f, 1.0f);
        e.box (0, 0.5f, kind == 3 ? 1.0f : 0.5f, 2);
        e.run (e.frames (1.0));
        check (e.finite() && (kind == 0) == (e.peak (0, e.L.size()) < 1e-6f), "random start: odd sound " + std::to_string (kind));
    }

    // it is only for Stutter
    Rig a = rig (true, 0), b = rig (false, 0);
    a.p.mode = b.p.mode = Mode::Loop;
    a.run (a.frames (3.0)); b.run (b.frames (3.0));
    check (a.L == b.L, "random start: nothing in Loop");
}

void testPitch()
{
    // a 0.1 s sample in Gap loop: one octave up plays it in 0.05 s
    for (float y : { 0.5f, 1.0f })
    {
        Rig r ((int) (SR * 0.1));
        r.p.mode = Mode::GapLoop;
        r.p.pitchOn = true; r.p.pitchMin = -12; r.p.pitchMax = 12;
        r.box (0, 0.5f, y, 0);
        r.mic (0.5f, y);
        r.run (r.frames (0.4));
        // length of the first sounding run
        size_t a = 0;
        while (a < r.L.size() && std::abs (r.L[a]) < 1e-4f) ++a;
        size_t b = a;
        while (b < r.L.size() && std::abs (r.L[b]) >= 1e-4f) ++b;
        const double secs = (double) (b - a) / SR;
        const double want = y > 0.9f ? 0.05 : 0.1;
        check (near (secs, want, 0.003), "pitch from the height: pass of " + std::to_string (secs) + " s");
    }
    // a 44.1 kHz sample keeps its pitch at any output rate
    Rig r;
    auto s = makeSample (44100 / 10, 44100.0, [] (int) { return 0.5f; });
    r.e->samples[3].store (s.get());
    r.p.mode = Mode::GapLoop;
    r.box (0, 0.5f, 0.5f, 3);
    r.run (r.frames (0.3));
    size_t a = 0;
    while (a < r.L.size() && std::abs (r.L[a]) < 1e-4f) ++a;
    size_t b = a;
    while (b < r.L.size() && std::abs (r.L[b]) >= 1e-4f) ++b;
    check (near ((double) (b - a) / SR, 0.1, 0.002), "44.1 kHz sample plays at its own rate");
}

void testCleanReading()
{
    // a sound played faster than recorded: what no longer fits is not heard, what fits keeps its level; with the copies and without them
    auto tone = [] (double part, int copies)   // a tone at `part` of the sample rate
    {
        auto d = makeSample ((int) (SR * 6), SR, [part] (int i) { return 0.5f * (float) std::sin (2 * PI * part * i); }, copies == 2);
        if (copies) check (d->makeSlower() && d->slower.count() >= 2, "clean reading: the copies are made");
        return d;
    };
    auto play = [] (const SampleData& d, double st, double seconds, double stEnd)   // the left channel, without its start
    {
        Rig r;
        r.e->samples[5].store (&d);
        r.p.pitchOn = true; r.p.pitchMin = -36; r.p.pitchMax = (float) st;
        r.box (0, 0.5f, 1.0f, 5);
        r.mic (0.5f, 1.0f);
        r.run (r.frames (0.3));
        const size_t from = r.L.size();
        r.p.pitchMax = (float) stEnd;
        r.run (r.frames (seconds));
        return std::vector<float> (r.L.begin() + (long) from, r.L.end());
    };
    auto level = [] (const std::vector<float>& x, double full) { double s = 0; for (float v : x) s += (double) v * v; return 10 * std::log10 (s / (double) x.size() / (full * full * 0.5) + 1e-20); };
    for (int copies : { 0, 1, 2 })   // none, mono, stereo
    {
        const double full = copies == 2 ? 0.5 : 0.5 * CENTRE;
        const std::string how = copies == 0 ? " (no copies)" : copies == 1 ? " (mono)" : " (stereo)";
        struct Case { double st, folds, fits; };
        for (const Case c : { Case { 12, 0.3, 0.18 }, Case { 13, 0.3, 0.17 }, Case { 24, 0.17, 0.09 }, Case { 25, 0.16, 0.085 }, Case { 36, 0.1, 0.045 } })
        {
            const double bad = level (play (*tone (c.folds, copies), c.st, 0.3, c.st), full), good = level (play (*tone (c.fits, copies), c.st, 0.3, c.st), full);
            check (bad < -55, "clean reading: +" + std::to_string (c.st) + " st, what does not fit at " + std::to_string (bad) + " dB" + how);
            check (std::abs (good) < 0.5, "clean reading: +" + std::to_string (c.st) + " st, what fits at " + std::to_string (good) + " dB" + how);
        }
    }
    // up to the speed of the recording nothing changes, and a glide through every octave gives the same with the copies as without them
    const auto plain = tone (0.03, 0), copied = tone (0.03, 1);
    check (play (*plain, 0, 0.3, 0) == play (*copied, 0, 0.3, 0), "clean reading: at the original pitch the copies are not used");
    const auto a = play (*plain, 0, 0.4, 36), b = play (*copied, 0, 0.4, 36);
    float off = 0;
    for (size_t i = 0; i < a.size(); ++i) off = std::max (off, std::abs (a[i] - b[i]));
    check (off < 0.002f, "clean reading: a glide of three octaves, " + std::to_string (off) + " off at the most");
    // asked to stop: no copies, and it says so
    const auto s = tone (0.03, 1);
    check (! s->makeSlower ([] { return true; }) && s->slower.count() == 0, "clean reading: it stops when asked to");
}

void testDetune()
{
    // the speed of a box, in cents, every 32 samples (0: where a pass or a grain begins)
    auto speeds = [] (Rig& r, int box, int len, double seconds)
    {
        std::vector<double> c;
        double was = -1;
        for (int i = 0; i < r.frames (seconds) / 32; ++i)
        {
            r.run (32, 32);
            const double at = (double) r.e->status.phase[(size_t) box].load() * (len - 1);
            c.push_back (was >= 0 && at > was ? 1200.0 * std::log2 ((at - was) / 32.0) : 0.0);
            was = at;
        }
        return c;
    };
    const int len = (int) (SR * 0.25);
    for (const float det : { 0.0f, 0.3f, 1.0f })
    {
        // Loop: one detune in each pass, another one in the next
        Rig r (len);
        r.p.pitchOn = true; r.p.pitchMin = -12; r.p.pitchMax = 12;
        r.box (0, 0.5f, 0.5f);
        r.e->boxes.detune[0] = det;
        const auto c = speeds (r, 0, len, 20);
        std::vector<double> pass;
        for (size_t i = 3; i + 3 < c.size(); ++i)   // two the same in a row: inside a pass
            if (std::abs (c[i] - c[i - 1]) < 1 && (pass.empty() || std::abs (c[i] - pass.back()) > 1)) pass.push_back (c[i]);
        const double most = *std::max_element (pass.begin(), pass.end()), least = *std::min_element (pass.begin(), pass.end());
        const std::string how = "detune " + std::to_string ((int) std::lround (det * 100)) + " in Loop: ";
        check (most <= det * 100 + 1 && least >= -det * 100 - 1, how + "from " + std::to_string (least) + " to " + std::to_string (most) + " cents");
        if (det <= 0) check (pass.size() == 1, how + "always the same pitch");
        else check (pass.size() > 40 && most > det * 60 && least < -det * 60, how + std::to_string (pass.size()) + " different passes of 80");
        check (r.maxStep() < 0.02f, how + "no clicks (step " + std::to_string (r.maxStep()) + ")");

        // Stutter: it drifts, and two boxes do not go together
        Rig s ((int) SR);
        s.p.mode = Mode::Stutter;
        s.p.pitchOn = true; s.p.pitchMin = -12; s.p.pitchMax = 12;
        s.box (0, 0.5f, 0.5f); s.box (1, 0.5f, 0.5f);
        s.e->boxes.detune[0] = s.e->boxes.detune[1] = det;
        std::vector<double> grain, other;
        const int clock = (int) std::round (SR / STUTTER_HZ);
        for (int g = 0; g < 600; ++g)   // 40 s: the mean speed in the middle of each grain
        {
            const int at = s.frames (0.03);
            s.run (at);
            const double a0 = s.e->status.phase[0], b0 = s.e->status.phase[1];
            s.run (s.frames (0.02));
            auto cents = [&] (double from, double to) { return 1200.0 * std::log2 ((to - from) * (SR - 1) / s.frames (0.02)); };
            grain.push_back (cents (a0, s.e->status.phase[0]));
            other.push_back (cents (b0, s.e->status.phase[1]));
            s.run (clock - at - s.frames (0.02));
        }
        double high = -1000, low = 1000, leap = 0, apart = 0;
        for (size_t i = 0; i < grain.size(); ++i)
        {
            high = std::max (high, grain[i]); low = std::min (low, grain[i]);
            if (i > 0) leap = std::max (leap, std::abs (grain[i] - grain[i - 1]));
            apart = std::max (apart, std::abs (grain[i] - other[i]));
        }
        const std::string st = "detune " + std::to_string ((int) std::lround (det * 100)) + " in Stutter: ";
        check (high <= det * 100 + 1 && low >= -det * 100 - 1 && high >= det * 50 - 1 && low <= -det * 50 + 1, st + "from " + std::to_string (low) + " to " + std::to_string (high) + " cents");
        check (leap <= det * 35 + 1, st + "it drifts (" + std::to_string (leap) + " cents from one restart to the next, at the most)");
        check (apart >= det * 50 - 1, st + "each box on its own (" + std::to_string (apart) + " cents apart)");
    }
    // Pitch off: every sample as it is. A value that is not a number: none
    auto out = [] (float det, bool pitch, bool wander)
    {
        Rig r;
        r.p.pitchOn = pitch; r.p.autoMove = wander;
        r.box (0, 0.5f, 0.5f, 1);
        r.e->boxes.detune[0] = det;
        r.run (r.frames (2));
        return std::make_pair (r.L, r.e->status.micX.load());
    };
    check (out (1.0f, false, false).first == out (0.0f, false, false).first, "detune: nothing with Pitch off");
    check (out (std::nanf (""), true, false).first == out (0.0f, true, false).first, "detune: not a number, none");
    check (out (1.0f, true, true).second == out (0.0f, true, true).second, "detune: the microphone wanders the same way");
}

void testPan()
{
    Rig r;
    r.p.panOn = true;
    r.box (0, Rig::right (100), 0.5f);
    r.run (r.frames (0.2));
    const size_t i = (size_t) r.frames (0.15);
    check (r.R[i] > r.L[i] * 1.2f, "box to the right sounds to the right");
    r.p.panOn = false;
    r.run (r.frames (0.2));
    check (near (r.L.back(), r.R.back(), 1e-4), "pan off: centred");
}

void testPanFromMic()
{
    Rig r;
    r.p.panOn = r.p.panFromMic = true;
    const float x = Rig::right (100);
    auto pan = [&] (float bx, float by, float mx, float my) { return StockEngine::panFor (bx, by, mx, my, r.p); };
    check (pan (x, 0.5f, 0.5f, 0.5f) > 0.95f && near (pan (x, 0.5f, Rig::right (200), 0.5f), -pan (x, 0.5f, 0.5f, 0.5f), 1e-4), "pan from the microphone: right of it, right; left of it, left");
    check (near (pan (0.9f, 0.8f, 0.9f, 0.3f), 0, 1e-6) && near (pan (0.2f, 0.4f, 0.2f, 0.4f), 0, 1e-6), "straight ahead, behind or under it: the centre");
    // sideways across a box it goes from one side to the other with no jump
    float last = pan (0.5f, 0.5f, Rig::right (-60), 0.5f), most = 0;
    for (int k = -59; k <= 60; ++k) { const float q = pan (0.5f, 0.5f, Rig::right ((float) k), 0.5f); most = std::max (most, std::abs (q - last)); last = q; }
    check (most < 0.05f && last < -0.9f, "no jump when a box passes under it (" + std::to_string (most) + ")");
    // the same box, first at the right and then at the left of the microphone
    r.box (0, x, 0.5f);
    r.run (r.frames (0.2));
    check (r.R.back() > r.L.back() * 5.0f, "the engine: at the right");
    r.mic (Rig::right (200), 0.5f);
    r.run (r.frames (0.4));
    check (r.L.back() > r.R.back() * 5.0f, "the microphone goes to the other side: at the left");
    check (r.maxStep() < 0.05f, "with no click");
    r.p.panFromMic = false;
    check (near (pan (0.75f, 0.1f, 0.9f, 0.9f), 0.5f, 1e-6), "off: the place on the field");
}

void testMuteAndStop()
{
    Rig r;
    r.box (0, 0.5f, 0.5f);
    r.run (r.frames (0.1));
    r.e->boxes.mute[0] = 1;
    const size_t m = r.L.size();
    r.run (r.frames (0.1));
    check (r.peak (m + (size_t) r.frames (MUTE_S + 0.003), r.L.size()) == 0.0f, "mute: silent after the fade");
    check (r.maxStep() < 0.02f, "mute: no click");
    r.e->boxes.mute[0] = 0;
    r.run (r.frames (0.1));
    check (r.e->status.starts[0].load() == 2, "unmute: the box starts again from the beginning");

    r.p.play = false;
    const size_t s = r.L.size();
    r.run (r.frames (0.1));
    check (r.peak (s + (size_t) r.frames (STOP_S + 0.003), r.L.size()) == 0.0f, "stop: silent after 30 ms");
    check (r.peak (s, s + (size_t) r.frames (0.010)) > 0.1f, "stop: fades, does not cut");
    check (r.maxStep() < 0.02f, "stop: no click");
    r.p.play = true;
    r.run (r.frames (0.05));
    check (r.e->status.starts[0].load() == 3, "play again: starts again");
}

void testLeaveAndEnter()
{
    Rig r;
    r.box (0, 0.5f, 0.5f);
    r.run (r.frames (0.1));
    r.mic (0.1f, 0.1f);                     // the microphone leaves
    r.run (r.frames (0.3));
    check (r.e->status.sounding.load() == 0, "box out of the circle stops");
    check (r.peak (r.L.size() - 100, r.L.size()) == 0.0f, "and is silent");
    r.mic (0.5f, 0.5f);
    r.run (r.frames (0.1));
    check (r.e->status.starts[0].load() == 2, "re-entering starts from the beginning");
    check (r.maxStep() < 0.03f, "moving the microphone: no click");
}

void testSwapSample()
{
    Rig r;
    r.box (0, 0.5f, 0.5f, 0);
    r.run (r.frames (0.1));
    r.e->boxes.sample[0] = 1;
    r.run (r.frames (0.1));
    check (r.e->status.starts[0].load() == 2, "new sample: the box restarts with it");
    check (r.maxStep() < 0.03f, "sample swap: no click");
    r.e->boxes.sample[0] = -1;
    r.run (r.frames (0.1));
    check (r.e->status.sounding.load() == 0 && r.peak (r.L.size() - 100, r.L.size()) == 0.0f, "no sample: silent");
}

void testRetired()
{
    Rig r;
    r.box (0, 0.5f, 0.5f, 0);
    r.run (r.frames (0.1));
    r.dc->retired = true;
    r.run (256);
    r.run (r.frames (0.1));
    check (r.e->status.retiredRefs.load() == 0, "retired sample released");
    check (r.peak (r.L.size() - 100, r.L.size()) == 0.0f, "retired sample stops sounding");
}

void testAutoMove()
{
    std::vector<float> xs1;
    int differ = 0;
    for (int pass = 0; pass < 2; ++pass)
    {
        Rig r;
        r.p.autoMove = true;
        float lastX = 0.5f, lastY = 0.5f, maxSpeed = 0, minX = 1, maxX = 0, minY = 1, maxY = 0;
        const int step = r.frames (0.05);
        double travelled = 0;
        for (int k = 0; k < 200; ++k)     // 10 s
        {
            r.run (step);
            const float x = r.e->status.micX.load(), y = r.e->status.micY.load();
            if (pass == 0) xs1.push_back (x);
            else if (x != xs1[(size_t) k]) ++differ;
            const double d = StockEngine::distance (lastX, lastY, x, y, 4.0f / 3.0f);
            travelled += d;
            maxSpeed = std::max (maxSpeed, (float) (d / 0.05));
            minX = std::min (minX, x); maxX = std::max (maxX, x); minY = std::min (minY, y); maxY = std::max (maxY, y);
            lastX = x; lastY = y;
        }
        if (pass == 1)
        {
            check (maxSpeed < AUTO_SPEED * 3.0f, "auto move: speed bounded (" + std::to_string (maxSpeed) + ")");
            check (travelled > 300, "auto move: it moves (" + std::to_string (travelled) + " units in 10 s)");
            check (minX >= 0 && maxX <= 1 && minY >= 0 && maxY <= 1, "auto move: stays in the field");
            check (maxX - minX > 0.2f || maxY - minY > 0.2f, "auto move: wanders around");
            check (differ == 0, "auto move: deterministic for a seed");
        }
    }
    {
        // same seed, same path
        Rig a, b;
        a.p.autoMove = b.p.autoMove = true;
        a.run (a.frames (2.0)); b.run (b.frames (2.0));
        check (a.e->status.micX.load() == b.e->status.micX.load(), "auto move: same seed, same path");
    }
    {
        // putting the microphone somewhere while it wanders: it continues from there
        Rig r;
        r.p.autoMove = true;
        r.run (r.frames (1.0));
        r.mic (0.1f, 0.9f);
        r.run (CONTROL_N * 2);
        check (StockEngine::distance (r.e->status.micX.load(), r.e->status.micY.load(), 0.1f, 0.9f, 4.0f / 3.0f) < 2.0f,
               "auto move: continues from where the microphone is put");
        r.p.autoMove = false;
        r.mic (0.3f, 0.3f);
        r.run (CONTROL_N * 2);
        check (r.e->status.micX.load() == 0.3f && r.e->status.micY.load() == 0.3f, "auto move off: microphone where the model puts it");
    }
}

void testMasterAndMeters()
{
    Rig r;
    r.box (0, 0.5f, 0.5f);
    r.p.masterDb = -6.0f;
    r.run (r.frames (0.2));
    check (near (r.L.back(), 0.5 * CENTRE * std::pow (10.0, -6.0 / 20.0), 0.004), "master volume in dB");
    check (r.e->status.peakL.load() > 0.1f, "peak meter");
    r.p.masterDb = MIN_DB;
    r.run (r.frames (0.2));
    check (std::abs (r.L.back()) < 1e-4f, "master at minimum: silent");
    check (r.finite(), "no NaN / inf");
}

void testScales()
{
    // a scale's notes may lie between semitones: Pelog has one at 670 cents
    Params p;
    p.pitchOn = true; p.pitchMin = -12; p.pitchMax = 12;
    p.pitchGrid = PitchGrid::Scale;
    p.scale = kDefaultScale;               // minor pentatonic: 0 3 5 7 10
    check (near (StockEngine::pitchFor (0.5f + 1.2f / 24, p), 0.0, 1e-9), "Scale grid: 1.2 st goes to 0");
    for (int i = 0; i < kNumScales; ++i) if (std::string (kScales[i].id) == "pelog") p.scale = i;
    check (near (StockEngine::pitchFor (0.5f + 6.4f / 24, p), 6.7, 1e-9), "Pelog: 6.4 st goes to 6.7");
}

void testPitchLabels()
{
    // at least 3 numbered pitch references in any range (ixi guide §3); margin = 16 px of a 900 px field
    auto step = [] (double lo, double hi) { return pitchLabelStepCents (lo, hi, 16.0 * (hi - lo) / 900.0); };
    check (step (-12, 12) == 600, "pitch labels: +/-12 st -> every 6 st (-6, 0, +6)");
    check (step (-24, 24) == 1200, "pitch labels: +/-24 st -> every octave");
    check (step (1, 8) == 100, "pitch labels: +1 to +8 st -> every semitone");
    check (step (4, 5) == 10, "pitch labels: +4 to +5 st -> every 10 cents");
    check (step (-1, 1) == 50, "pitch labels: +/-1 st -> every 50 cents");
    for (double lo = -36; lo < 36; lo += 0.5)
        for (double w : { 1.0, 2.0, 5.0, 12.0, 24.0, 72.0 })
        {
            const double hi = std::min (36.0, lo + w), m = 16.0 * (hi - lo) / 900.0;
            if (hi - lo < 1.0) continue;
            const int st = pitchLabelStepCents (lo, hi, m);
            const auto n = (long long) std::floor ((hi - m) * 100.0 / st) - (long long) std::ceil ((lo + m) * 100.0 / st) + 1;
            if (n < 3) { check (false, "pitch labels: fewer than 3 in " + std::to_string (lo) + ".." + std::to_string (hi)); return; }
        }
    check (true, "pitch labels: 3 or more in every range");
}

void testStress()
{
    // every box, every mode, a moving microphone, stereo samples, changing pitch range: finite and bounded
    Rig r;
    auto st = makeSample ((int) (SR * 0.3), SR, [] (int i) { return 0.9f * (float) std::sin (i * 0.05); }, true);
    st->makeSlower();
    for (auto& d : r.e->boxes.detune) d = 1.0f;
    r.e->samples[4].store (st.get());
    r.p.autoMove = true; r.p.pitchOn = true; r.p.panOn = true; r.p.range = MAX_RANGE;
    for (int b = 0; b < NUM_BOXES; ++b) r.box (b, 0.2f + 0.2f * (float) (b % 4), 0.2f + 0.2f * (float) (b / 4), b % 2 == 0 ? 4 : 1);
    for (int k = 0; k < 30; ++k)
    {
        r.p.mode = (Mode) (k % 3);
        r.p.pitchGrid = pitchGridFromIndex (k % 4);
        r.p.pitchMin = (float) -(k % 25); r.p.pitchMax = (float) (k % 25);
        r.run (r.frames (0.1), 1 + (k * 97) % 700);
    }
    check (r.finite(), "stress: finite");
    check (r.peak (0, r.L.size()) < 16.0f, "stress: bounded");
}
} // namespace

int main (int argc, char** argv)
{
    if (argc > 1) SR = std::atof (argv[1]);
    if (SR <= 0) SR = 44100.0;
    testGeometry();
    testStoppedSilent();
    testCentreLevel();
    testDistanceLevel();
    testBlockSizeIndependence();
    testLoopSeamless();
    testGapLoop();
    testPhase();
    testStutter();
    testRandomStart();
    testPitch();
    testCleanReading();
    testDetune();
    testPan();
    testPanFromMic();
    testMuteAndStop();
    testLeaveAndEnter();
    testSwapSample();
    testRetired();
    testAutoMove();
    testMasterAndMeters();
    testScales();
    testPitchLabels();
    testStress();
    std::printf ("%s: %d checks, %d failures (%.0f Hz)\n", failures ? "FAILED" : "OK", checks, failures, SR);
    return failures ? 1 : 0;
}
