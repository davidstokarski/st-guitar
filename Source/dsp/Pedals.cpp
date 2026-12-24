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
    twins.prepare (fs);
    reset();
}

void Growl::reset() noexcept
{
    channels = {};
    fresh = true;
    twins.reset();
}

void Growl::process (float* const* x, int n, const GrowlParams& p) noexcept
{
    amount.target = juce::jlimit (0.0, 1.0, p.amount * 0.1);
    level.target = juce::square (juce::jlimit (0.0, 10.0, (double) p.level) * 0.2);         // 5 = as it is, 10 = +12 dB
    if (fresh) { fresh = false; amount.snap (amount.target); level.snap (level.target); }
    if (twins.part (x, n)) channels[1] = channels[0];

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double a0 = amount.value, l0 = level.value, inv = 1.0 / (end - start);
        amount.step (ease);
        level.step (ease);
        for (int i = start; i < end; ++i)
        {
            const double t = (i - start + 1) * inv, a = a0 + t * (amount.value - a0), l = l0 + t * (level.value - l0);
            for (int c = 0; c < twins.channels(); ++c)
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
            if (twins.linked()) x[1][i] = x[0][i];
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
// Squeeze
//==============================================================================
namespace
{
    constexpr double kSqueezeThreshold = -20.0;         // dBFS at 4:1; the firmer ratios start a little higher
    constexpr double kSqueezeKnee = 4.8;                // dB coming in, whatever the ratio
    constexpr double kSqueezeStep = 4.0;                // dB per step of Input and Output
    constexpr double kSqueezeLinger = 0.3;              // seconds more to let go after a long squeeze
    constexpr double kSqueezeMakeup = 5.6;              // so that the defaults leave the guitar about as loud as it came in
    constexpr double kNeper = 8.685889638065035;        // dB
}

void Squeeze::prepare (double sampleRate, int)
{
    fs = sampleRate > 0.0 ? sampleRate : 96000.0;
    gDc = onePole (8.0, fs);
    ease = easeFor (fs);
    twins.prepare (fs);
    reset();
}

void Squeeze::reset() noexcept
{
    channels = {};
    fresh = true;
    twins.reset();
    shown.store (0.0f, std::memory_order_relaxed);
}

void Squeeze::process (float* const* x, int n, const SqueezeParams& p) noexcept
{
    input.target = kSqueezeStep * (juce::jlimit (0.0, 10.0, (double) p.input) - 5.0);
    output.target = kSqueezeStep * (juce::jlimit (0.0, 10.0, (double) p.output) - 5.0) + kSqueezeMakeup;
    dry.target = juce::square (juce::jlimit (0.0, 1.0, p.dry * 0.1));
    ratio.target = juce::jlimit (4.0, 20.0, (double) p.ratio);
    if (fresh) { fresh = false; for (auto* e : { &input, &output, &dry, &ratio }) e->snap (e->target); }
    if (twins.part (x, n)) channels[1] = channels[0];
    const double dt = 1.0 / fs, attack = juce::jlimit (0.02, 0.8, (double) p.attackMs) * 0.001, release = juce::jlimit (50.0, 1100.0, (double) p.releaseMs) * 0.001;
    const double hold = 1.0 - std::exp (-dt / 0.45);
    float most = 0.0f;

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double inv = 1.0 / (end - start);
        double in = std::exp (input.value / kNeper), out = std::exp (output.value / kNeper), d = dry.value;
        for (auto* e : { &input, &output, &dry, &ratio }) e->step (ease);
        const double inStep = (std::exp (input.value / kNeper) - in) * inv, outStep = (std::exp (output.value / kNeper) - out) * inv, dStep = (dry.value - d) * inv;
        const double slope = ratio.value - 1.0, threshold = kSqueezeThreshold + 0.2 * (ratio.value - 4.0);
        const double knee = kSqueezeKnee / slope;       // what is left of it going out
        const double catching = 1.0 - std::exp (-dt / (attack * ratio.value));
        for (int i = start; i < end; ++i)
        {
            in += inStep; out += outStep; d += dStep;
            std::array<double, 2> loud {};
            for (size_t c = 0; c < (size_t) twins.channels(); ++c)
            {
                auto& s = channels[c];
                const double y = s.gain * in * x[c][i];
                loud[c] = std::abs (y);
                const double coloured = y + 0.09 * (1.0 - s.gain) * y * y;
                const double wet = std::tanh (0.7 * coloured) / 0.7;
                x[c][i] = (float) (d * x[c][i] + out * s.dc.hp (wet, gDc));
            }
            if (twins.linked()) x[1][i] = x[0][i];
            else if (! apart) loud[0] = loud[1] = juce::jmax (loud[0], loud[1]);     // both channels go down together
            // what left it, over the threshold, sets how far it goes down
            for (size_t c = 0; c < (size_t) twins.channels(); ++c)
            {
                auto& s = channels[c];
                const double over = (kNeper * std::log (juce::jmax (1.0e-6, loud[c])) - threshold) / knee;
                const double wanted = over < -8.0 ? 0.0 : kSqueezeKnee * circuit::softplus (over);
                if (wanted > s.down) s.down += catching * (wanted - s.down);
                else s.down -= s.down * dt / (release + kSqueezeLinger * juce::jmin (1.0, s.held / juce::jmax (1.0, s.down)));
                s.held += hold * (s.down - s.held);
                s.gain = std::exp (-s.down / kNeper);
            }
        }
        for (size_t c = 0; c < (size_t) twins.channels(); ++c) most = juce::jmax (most, (float) channels[c].down);
    }
    for (auto& s : channels)
    {
        if (s.down < 1.0e-9) s.down = 0.0;
        if (s.held < 1.0e-9) s.held = 0.0;
        s.dc.flush();
    }
    shown.store (most, std::memory_order_relaxed);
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
    twins.prepare (fs);
    reset();
}

void Chug::reset() noexcept
{
    channels = {};
    fresh = true;
    twins.reset();
}

void Chug::Channel::follow (float blockPeak, double seconds, double a) noexcept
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
    if (twins.part (x, n)) channels[1] = channels[0];

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double g0 = g, inv = 1.0 / (end - start);
        amount.step (ease);
        if (frequency.step (ease)) g = onePole (std::exp2 (frequency.value), fs);
        std::array<float, 2> loud {};
        for (size_t c = 0; c < 2; ++c) for (int i = start; i < end; ++i) loud[c] = juce::jmax (loud[c], std::abs (x[c][i]));
        if (! apart) loud[0] = loud[1] = juce::jmax (loud[0], loud[1]);
        const std::array<double, 2> cut0 { channels[0].cut, channels[1].cut };
        for (size_t c = 0; c < (size_t) twins.channels(); ++c) channels[c].follow (loud[c], (end - start) / fs, amount.value);

        for (int i = start; i < end; ++i)
        {
            const double t = (i - start + 1) * inv, k = g0 + t * (g - g0);
            for (int c = 0; c < twins.channels(); ++c)
            {
                auto& s = channels[(size_t) c];
                const double in = x[c][i], stays = 1.0 - (cut0[(size_t) c] + t * (s.cut - cut0[(size_t) c]));
                // the two halves add up to the guitar (only its phase turns); the lower one is the wrong way round for that
                x[c][i] = (float) (s.higher.hp (s.high.hp (in, k), k) - stays * s.lower.lp (s.low.lp (in, k), k));
            }
            if (twins.linked()) x[1][i] = x[0][i];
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
    twins.part (x, n);
    shifter.process (x, n, p.semitones, twins.linked());
}

void Bend::process (float* const* x, int n, const BendParams& p) noexcept
{
    twins.part (x, n);
    shifter.process (x, n, p.range * juce::jlimit (0.0f, 1.0f, p.position), twins.linked());
}

void Thicken::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate > 0.0 ? sampleRate : 96000.0;
    shifter.prepare (fs);
    twins.prepare (fs);
    ease = easeFor (fs);
    for (auto& d : dry) d.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    reset();
}

void Thicken::reset() noexcept
{
    shifter.reset();
    channels = {};
    fresh = true;
    twins.reset();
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
    twins.part (x, n);
    shifter.process (x, n, -12.0f, twins.linked());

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
