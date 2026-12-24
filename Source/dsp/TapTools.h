#pragma once
#include "Settings.h"

/** What the Shifter and the Doubler have in common: both read a guitar from its last moments, somewhere between two samples,
    and both go by its picks. */
namespace stg
{

/** Hears a pick attack: the highs jump over anything of the last 30 ms, in one of two bands. A string that rings repeats itself
    in less than that, and strings that beat against each other come and go more slowly, so neither sets it off, however
    loud. */
class PickDetector
{
public:
    /** `deafSeconds`: how long it hears nothing after a reset, for who would take the first sound at all for a pick. */
    void prepare (double sampleRate, double deafSeconds = 0.0) noexcept;
    void reset() noexcept;
    /** One sample; true when an attack is heard (most within half a millisecond of it), then not again for 35 ms. */
    bool next (float x) noexcept
    {
        if (since < longAgo) ++since;
        auto y = st::dsp::pair ((double) x);                                // both bands at once
        for (auto& s : state)
        {
            const auto v = (y - s) * g, low = v + s;
            s = low + v;
            y = y - low;
        }
        bands[0].peak = juce::jmax (bands[0].peak, (float) std::abs (st::dsp::first (y)));
        bands[1].peak = juce::jmax (bands[1].peak, (float) std::abs (st::dsp::second (y)));
        const bool jumped = bands[0].jumped() || bands[1].jumped();
        const bool picked = jumped && since > pause;
        if (picked) since = began();
        if (++inBin >= binLength) endBin();
        return picked;
    }
    /** Samples since the last attack began (it is heard a little later than that), at most `longAgo`. */
    int sinceLast() const noexcept { return since; }
    static constexpr int longAgo = 1 << 28;

private:
    static constexpr int numBins = 120;                                     // of a quarter of a millisecond
    static constexpr float quietest = 1.0e-4f;
    struct Band
    {
        float ratio = 1.0f, peak = 0.0f, most = 0.0f;                       // of the running bin, of all those kept
        std::array<float, numBins> bins {};
        bool jumped() const noexcept { return peak > ratio * most + quietest; }
    };
    st::dsp::Double2 g = st::dsp::pair (0.0);
    std::array<st::dsp::Double2, 2> state { g, g };
    std::array<Band, 2> bands;
    int binLength = 12, inBin = 0, bin = 0, since = longAgo, pause = 0, start = longAgo;

    int began() const noexcept;
    void endBin() noexcept;
};

/** A windowed sinc over eight samples: a row for each of `phases` places between two samples, and one for the next sample. */
class SincTable
{
public:
    static constexpr int taps = 8;
    explicit SincTable (int phases);
    /** The table for so many phases, the same for every instance. Message thread. */
    static std::shared_ptr<const SincTable> shared (int phases);

    /** What a ring (`mask`: its length less one) has at an index that need not be a whole one. It takes taps / 2 samples after it. */
    float read (const std::vector<float>& ring, int mask, double at) const noexcept
    {
        const double whole = std::floor (at), between = (at - whole) * phases;
        const int phase = (int) between, first = (int) whole - (taps / 2 - 1);
        const float part = (float) (between - phase);
        const auto& a = rows[(size_t) phase];
        const auto& b = rows[(size_t) phase + 1];
        // (in one piece, but where the ring begins again)
        std::array<float, taps> pieces;
        const int start = first & mask;
        const float* x = ring.data() + start;
        if (start + taps > mask + 1)
        {
            for (int k = 0; k < taps; ++k) pieces[(size_t) k] = ring[(size_t) ((first + k) & mask)];
            x = pieces.data();
        }
        auto all = st::dsp::four (0.0f);
        const auto share = st::dsp::four (part);
        for (int k = 0; k < taps; k += 4)
        {
            const auto from = st::dsp::load4 (a.data() + k);
            all = all + st::dsp::load4 (x + k) * (from + share * (st::dsp::load4 (b.data() + k) - from));
        }
        return st::dsp::sum (all);
    }

private:
    int phases;
    std::vector<std::array<float, taps>> rows;
};

} // namespace stg
