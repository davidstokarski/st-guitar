#pragma once
#include "Settings.h"

/** Small parts the units of the rack and the Doubler share (from ST AG's FxTools). Everything here allocates in prepare()
    only. */
namespace stg::fx
{

/** One-pole coefficient for a step of n samples at once. */
inline float blockCoeff (double ms, double fs, int n) noexcept { return (float) (1.0 - std::exp (-(double) n / (ms * 0.001 * fs))); }
/** From 0 to 1 without a corner at either end. */
template <typename T> T smooth (T x) noexcept { x = juce::jlimit (T (0), T (1), x); return x * x * (T (3) - T (2) * x); }
/** The cubic between b and c through both, `t` of the way: a and d are the samples on either side. */
inline float cubic (float a, float b, float c, float d, float t) noexcept
{
    const float m1 = 0.5f * (c - a), m2 = 0.5f * (d - b), e = b - c;
    return ((2.0f * e + m1 + m2) * t - 3.0f * e - 2.0f * m1 - m2) * t * t + m1 * t + b;
}
inline float peakOf (const float* x, int n) noexcept { const auto r = juce::FloatVectorOperations::findMinAndMax (x, n); return juce::jmax (-r.getStart(), r.getEnd()); }
inline float peakOf (const float* const* x, int n) noexcept { return juce::jmax (peakOf (x[0], n), peakOf (x[1], n)); }

/** A low or high cut, 12 dB per octave, for one or two channels at once. Its corner glides and it is never taken out of the
    path, not even at the end of its range, so nothing clicks however the knob is moved. */
class Cut
{
public:
    void prepare (double sampleRate, bool isLowCut, double quality = 0.70710678) noexcept;
    /** The next corner applies at once. */
    void reset() noexcept;
    /** n <= kMaxChunk. r may be null. */
    void process (float* l, float* r, int n, float hz) noexcept;

private:
    void design() noexcept;
    double fs = 48000.0, k = 1.414, a1 = 1.0, a2 = 0.0, a3 = 0.0;
    double corner = -1.0;                // log2 (Hz), < 0: not set yet
    bool lowCut = true;
    double s1[2] {}, s2[2] {};
};

/** A long stereo line with smooth fractional reads (cubic Hermite). Times are doubles: a float cannot hold a fraction of a
    sample at a few hundred thousand samples. */
class EchoLine
{
public:
    void prepare (int maximumDelay);
    /** Forgets everything, at no cost. */
    void clear() noexcept { filled = 0; }
    void write (float l, float r) noexcept
    {
        data[0][(size_t) pos] = l;
        data[1][(size_t) pos] = r;
        if (pos < kBehind) { data[0][(size_t) (size + pos)] = l; data[1][(size_t) (size + pos)] = r; }
    }
    void advance() noexcept { if (++pos == size) pos = 0; if (filled < size) ++filled; }
    int maximum() const noexcept { return size - 9; }
    /** delay >= 2 samples, read before the current sample is written. */
    float read (int channel, double delay) const noexcept
    {
        const int whole = (int) delay;
        if (whole + 3 > filled) return 0.0f;
        const float t = (float) (delay - (double) whole);
        const int first = pos - whole - 2;
        const float* x = data[(size_t) channel].data() + (first < 0 ? first + size : first);
        return cubic (x[3], x[2], x[1], x[0], t);
    }

private:
    static constexpr int kBehind = 3;                    // the first samples once more behind the last: a read never wraps
    std::array<std::vector<float>, 2> data;
    int pos = 0, size = 0, filled = 0;
};

/** What Delay and Reverb have in common: the mix law (up to 50 % the dry sound stays as it is and the effect comes in, above
    that the dry sound goes), and that the effect costs nothing once it has rung out with nothing to do (mix at 0). */
class Insert
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** After a reset, when nothing at all has sounded yet: the next chunk starts at its settings instead of fading in, so the
        very first pick is sent and mixed like any other. */
    void startOpen() noexcept { open = true; }
    /** First call of a chunk. False: nothing sounds any more, leave the input as it is. `holds`: what sounds is a held tail that
        nothing new gets into, so the dry sound stays, whatever the mix, to be played over it. */
    bool begin (bool on, float mix, bool holds = false) noexcept;
    /** The effect has just come in (its content may be old). */
    bool justStarted() const noexcept { return starts; }
    bool isActive() const noexcept { return active; }
    /** What goes into the effect. */
    void send (const float* const* x, float* l, float* r, int n) noexcept;
    /** Blends the effect's output into x. It has rung out once it stayed below -100 dB for `hold` samples. `loudest`: its peak
        before it was ducked (one that is ducked to silence has not rung out), < 0: it was not. */
    void finish (float* const* x, const float* l, const float* r, int n, int hold, float loudest = -1.0f) noexcept;

private:
    st::dsp::LinearSmoother sending { 0.0f }, dry { 1.0f }, wet { 0.0f };
    bool running = false, active = false, starts = false, open = false;
    int quiet = 0;
};

} // namespace stg::fx
