// Copies of a sound at half the speed, a quarter..., so that CleanReader costs the same at any pitch. SPDX-License-Identifier: GPL-3.0-or-later
//
// CleanReader looks at more samples the faster it reads: three octaves up, four times as many as one octave up. Here each octave has its copy, made
// when the sound is loaded, already without what does not fit, so the reader never goes over about twice the speed of the copy that it reads. They take as
// much memory as the sound, at the most. Without them (not made, no memory) it reads the sound itself: the same result, with more CPU.
//
// No JUCE and nothing of StockSynth: proposed for the guide, as a companion of CleanReader.h.
#pragma once
#include <functional>
#include <new>
#include <utility>
#include <vector>

#include "../ixi/source/CleanReader.h"

namespace ixi
{
class HalfSpeedCopies
{
public:
    /** Once the sound is complete, not on the audio thread. R = nullptr: mono. `highest`: the highest rate at which it will be read.
        false: `stop` asked to leave it, and there are none. */
    bool make (const float* L, const float* R, int len, double highest, const std::function<bool()>& stop = {})
    {
        copies.clear();
        const CleanReader reader;
        try
        {
            for (double rate = highest; rate > TURN && len > 1; rate *= 0.5)
            {
                Copy c;
                const int n = (len + 1) / 2;
                c.L.resize ((size_t) n);
                if (R != nullptr) c.R.resize ((size_t) n);
                for (int i = 0; i < n; ++i)
                {
                    if (i % 65536 == 0 && stop && stop()) { copies.clear(); return false; }
                    float l = 0, r = 0;
                    readOne (reader, L, R != nullptr ? R : L, len, 2.0 * i, 2.0, l, r);
                    c.L[(size_t) i] = l;
                    if (R != nullptr) c.R[(size_t) i] = r;
                }
                copies.push_back (std::move (c));
                L = copies.back().L.data();
                R = R != nullptr ? copies.back().R.data() : nullptr;
                len = n;
            }
        }
        catch (const std::bad_alloc&) { copies.clear(); }
        return true;
    }

    int count() const noexcept { return (int) copies.size(); }

    /** As CleanReader::read, with the sound the copies were made from. Past the ends: the first or the last sample. */
    void read (const CleanReader& reader, const float* L, const float* R, int len, double pos, double rate, float& l, float& r) const noexcept
    {
        int k = 0;
        double size = std::abs (rate), part = 1.0;
        while (size > TURN && k < count()) { size *= 0.5; part *= 0.5; ++k; }
        readCopy (reader, k, L, R, len, pos * part, rate * part, l, r);
        const float mix = (float) ((size - 1.0) * 50.0);
        if (k == 0 || mix >= 1.0f) return;
        float l0 = 0, r0 = 0;                                       // a third of a semitone from one copy to the next, reading both: no step in a glide
        readCopy (reader, k - 1, L, R, len, pos * part * 2.0, rate * part * 2.0, l0, r0);
        l = l0 + mix * (l - l0);
        r = r0 + mix * (r - r0);
    }

private:
    static constexpr double TURN = 2.0002;   // a little over 2: a whole octave up is read from one copy alone
    struct Copy { std::vector<float> L, R; };

    static void readOne (const CleanReader& reader, const float* L, const float* R, int len, double pos, double rate, float& l, float& r) noexcept
    {
        reader.read (L, R, len, pos, rate, l, r, [=] (int i, float& a, float& b) { const int e = i < 0 ? 0 : len - 1; a = L[e]; b = R[e]; });
    }

    void readCopy (const CleanReader& reader, int k, const float* L, const float* R, int len, double pos, double rate, float& l, float& r) const noexcept
    {
        if (k == 0) { readOne (reader, L, R, len, pos, rate, l, r); return; }
        const Copy& c = copies[(size_t) k - 1];
        readOne (reader, c.L.data(), c.R.empty() ? c.L.data() : c.R.data(), (int) c.L.size(), pos, rate, l, r);
    }

    std::vector<Copy> copies;
};
}
