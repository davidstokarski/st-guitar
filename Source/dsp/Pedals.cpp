#include "Pedals.h"

namespace stg
{

using namespace st::dsp;

namespace
{
    constexpr int kBlock = 16;                          // knobs move in steps of this many samples, gliding between them
    constexpr double kEaseMs = 12.0;

    double easeFor (double fs) { return 1.0 - std::exp (-kBlock / (kEaseMs * 0.001 * fs)); }
    double tanFor (double hz, double fs) noexcept { return std::tan (kPi * juce::jlimit (1.0, 0.45 * fs, hz) / fs); }
    double onePole (double hz, double fs) noexcept { const double t = tanFor (hz, fs); return t / (1.0 + t); }
    bool sameChannels (float* const* x, int n) noexcept { return std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) == 0; }
}

//==============================================================================
// Growl
//==============================================================================
namespace
{
    constexpr double kGrowlGain = 16.5;                 // 24.4 dB
    constexpr double kGrowlLowHz = 103.0, kGrowlLowQ = 0.957, kGrowlLowDb = 20.9;

    double clip (double x) noexcept { return juce::jlimit (-1.0, 1.0, x); }
    /** The area under the clipper: with it a clip is averaged between two samples, which keeps its corners from folding back. */
    double areaOf (double x) noexcept { const double a = std::abs (x); return a <= 1.0 ? 0.5 * x * x : a - 0.5; }
}

void Growl::prepare (double sampleRate, int)
{
    const double fs = sampleRate > 0.0 ? sampleRate : 96000.0;
    lows = BiquadCoeffs::design (BiquadType::lowShelf, fs, kGrowlLowHz, kGrowlLowQ, kGrowlLowDb);
    gIn = onePole (40.0, fs);
    gOut = onePole (8.0, fs);
    ease = easeFor (fs);
    reset();
}

void Growl::reset() noexcept
{
    channels = {};
    fresh = linked = true;
}

void Growl::process (float* const* x, int n, const GrowlParams& p) noexcept
{
    amount.target = juce::jlimit (0.0, 1.0, p.amount * 0.1);
    level.target = juce::square (juce::jlimit (0.0, 10.0, (double) p.level) * 0.2);         // 5 = as it is, 10 = +12 dB
    if (fresh) { fresh = false; amount.snap (amount.target); level.snap (level.target); }
    if (linked && ! sameChannels (x, n)) { channels[1] = channels[0]; linked = false; }

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double a0 = amount.value, l0 = level.value, inv = 1.0 / (end - start);
        amount.step (ease);
        level.step (ease);
        for (int i = start; i < end; ++i)
        {
            const double t = (i - start + 1) * inv, a = a0 + t * (amount.value - a0), l = l0 + t * (level.value - l0);
            for (int c = 0; c < (linked ? 1 : 2); ++c)
            {
                auto& s = channels[(size_t) c];
                const double in = x[c][i], hp = s.dcIn.hp (in, gIn);
                const double y = lows.b0 * hp + s.shelf[0];
                s.shelf[0] = lows.b1 * hp - lows.a1 * y + s.shelf[1];
                s.shelf[1] = lows.b2 * hp - lows.a2 * y;
                const double hot = kGrowlGain * y, area = areaOf (hot), step = hot - s.last;
                const double clipped = std::abs (step) > 1.0e-5 ? (area - s.area) / step : clip (0.5 * (hot + s.last));
                s.last = hot;
                s.area = area;
                const double dirt = s.dcOut.hp (clipped, gOut);
                // the averaging clip is half a sample late: the guitar that makes way for it is, too
                x[c][i] = (float) (l * (in + a * (dirt - 0.5 * (in + s.dry))));
                s.dry = in;
            }
            if (linked) x[1][i] = x[0][i];
        }
    }
    for (auto& s : channels)
    {
        s.dcIn.flush();
        s.dcOut.flush();
        for (auto& v : s.shelf) v = flushDenormal (v);
    }
}

//==============================================================================
// Chug
//==============================================================================
namespace
{
    constexpr double kPickWindow = 0.015;               // a pick is still rising this long after it began (s)
    constexpr float kPickRise = 1.45f;                  // what counts as one: 3.2 dB over what rang before
    constexpr float kSilence = 1.0e-5f;
    constexpr int kSlots = 30;                          // milliseconds looked back

    /** How long the lows stay down (to the middle of their way back) and how fast they come back, by the knob (s). */
    double holdFor (double a) noexcept { return 0.160 * a + 0.064 * a * a * a * a * a; }
    double returnFor (double a) noexcept { return 0.010 + 0.010 * a * a * a * a; }
}

void Chug::prepare (double sampleRate, int)
{
    fs = sampleRate > 0.0 ? sampleRate : 96000.0;
    ease = easeFor (fs);
    reset();
}

void Chug::reset() noexcept
{
    channels = {};
    peaks = {};
    peakAt = 0;
    peak = before = loudest = 0.0f;
    slotLeft = cut = 0.0;
    sincePick = 1.0;
    left = -1.0;
    fresh = linked = true;
}

void Chug::follow (float blockPeak, double seconds, double a) noexcept
{
    sincePick += seconds;
    left = juce::jmax (-1.0, left - seconds);
    if (sincePick > kPickWindow)
    {
        // what rang before: the loudest of the last 28 ms, the latest 2 left out (they may belong to the pick)
        float ringing = 0.0f;
        for (int k = 3; k <= kSlots; ++k) ringing = juce::jmax (ringing, peaks[(size_t) ((peakAt + kSlots - k) % kSlots)]);
        ringing += kSilence;
        if (blockPeak > kPickRise * ringing) { sincePick = 0.0; before = ringing; loudest = 0.0f; }
    }
    if (sincePick <= kPickWindow && blockPeak > loudest)
    {
        loudest = blockPeak;
        const double rise = juce::Decibels::gainToDecibels ((double) loudest / before);
        left = juce::jmax (left, holdFor (a) * juce::jlimit (0.0, 1.0, 0.115 + 0.046 * rise) - sincePick);
    }
    peak = juce::jmax (peak, blockPeak);
    if ((slotLeft -= seconds) <= 0.0)
    {
        slotLeft += 0.001;
        peaks[(size_t) peakAt] = peak;
        peakAt = (peakAt + 1) % kSlots;
        peak = 0.0f;
    }
    // down within a millisecond, back along the curve
    const double to = juce::jmin (1.0, 8.0 * a) / (1.0 + std::exp (juce::jmin (60.0, -left / returnFor (a))));
    cut = to > cut ? to + (cut - to) * std::exp (-seconds / 0.0004) : to;
    if (cut < 1.0e-6) cut = 0.0;
}

void Chug::process (float* const* x, int n, const ChugParams& p) noexcept
{
    amount.target = juce::jlimit (0.0, 1.0, p.amount * 0.1);
    frequency.target = std::log2 (juce::jlimit (20.0, 2500.0, (double) p.frequency));
    if (fresh)
    {
        fresh = false;
        amount.snap (amount.target);
        frequency.snap (frequency.target);
        g = onePole (std::exp2 (frequency.value), fs);
    }
    if (linked && ! sameChannels (x, n)) { channels[1] = channels[0]; linked = false; }

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double g0 = g, cut0 = cut, inv = 1.0 / (end - start);
        amount.step (ease);
        if (frequency.step (ease)) g = onePole (std::exp2 (frequency.value), fs);
        float loud = 0.0f;
        for (int i = start; i < end; ++i) loud = juce::jmax (loud, std::abs (x[0][i]), std::abs (x[1][i]));
        follow (loud, (end - start) / fs, amount.value);

        for (int i = start; i < end; ++i)
        {
            const double t = (i - start + 1) * inv, k = g0 + t * (g - g0), stays = 1.0 - (cut0 + t * (cut - cut0));
            for (int c = 0; c < (linked ? 1 : 2); ++c)
            {
                auto& s = channels[(size_t) c];
                const double in = x[c][i];
                // the two halves add up to the guitar (only its phase turns); the lower one is the wrong way round for that
                x[c][i] = (float) (s.higher.hp (s.high.hp (in, k), k) - stays * s.lower.lp (s.low.lp (in, k), k));
            }
            if (linked) x[1][i] = x[0][i];
        }
    }
    for (auto& s : channels)
        for (auto* f : { &s.low, &s.lower, &s.high, &s.higher }) f->flush();
}

//==============================================================================
// The pitch pedals
//==============================================================================
void Transpose::process (float* const* x, int n, const TransposeParams& p) noexcept
{
    shifter.process (x, n, p.semitones, sameChannels (x, n));
}

void Bend::process (float* const* x, int n, const BendParams& p) noexcept
{
    shifter.process (x, n, p.range * juce::jlimit (0.0f, 1.0f, p.position), sameChannels (x, n));
}

void Thicken::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate > 0.0 ? sampleRate : 96000.0;
    shifter.prepare (fs);
    ease = easeFor (fs);
    for (auto& d : dry) d.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    reset();
}

void Thicken::reset() noexcept
{
    shifter.reset();
    channels = {};
    fresh = true;
}

void Thicken::process (float* const* x, int n, const ThickenParams& p) noexcept
{
    amount.target = juce::jlimit (0.0, 1.0, p.amount * 0.1);
    cut.target = std::log2 (juce::jlimit (20.0, 20000.0, (double) p.highCut));
    if (fresh)
    {
        fresh = false;
        amount.snap (amount.target);
        cut.snap (cut.target);
        g = tanFor (std::exp2 (cut.value), fs);
    }
    n = juce::jmin (n, (int) dry[0].size());
    for (size_t c = 0; c < 2; ++c) std::copy_n (x[c], n, dry[c].data());
    const bool mono = sameChannels (x, n);
    shifter.process (x, n, -12.0f, mono);

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double a0 = amount.value, g0 = g, inv = 1.0 / (end - start);
        amount.step (ease);
        if (cut.step (ease)) g = tanFor (std::exp2 (cut.value), fs);
        for (int i = start; i < end; ++i)
        {
            const double t = (i - start + 1) * inv, a = a0 + t * (amount.value - a0), k = g0 + t * (g - g0);
            const double below = std::sqrt (a), own = std::sqrt (1.0 - a), h = 1.0 / (1.0 + k * (k + 1.41421356));
            for (int c = 0; c < 2; ++c)
            {
                auto& s = channels[(size_t) c];
                const double band = (k * (x[c][i] - s.z2) + s.z1) * h, low = s.z2 + k * band;     // 12 dB/oct, Q 0.707
                s.z1 = 2.0 * band - s.z1;
                s.z2 = 2.0 * low - s.z2;
                x[c][i] = a > 0.0 ? (float) (own * dry[(size_t) c][(size_t) i] + below * low) : dry[(size_t) c][(size_t) i];
            }
        }
    }
    for (auto& s : channels) { s.z1 = flushDenormal (s.z1); s.z2 = flushDenormal (s.z2); }
}

} // namespace stg
