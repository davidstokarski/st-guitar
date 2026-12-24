#include "Rack.h"

namespace stg
{

using namespace st::dsp;

/*  What the well-loved ones have in common, and what this one keeps to: the voices bend the pitch by a few cents and not more,
    the sides sway against each other, and there are no lows in the voices and little above 6 kHz. On the old hardware a quick
    rate bends as much further as it is quicker, until the guitar is seasick: here the way shrinks above the mode's `knee`.

      x -+-------------------------------------------------------- the lows as they are, the rest x dry -+-> out
         +-> low cut 220 Hz, 24 dB/oct -> Tone -> a line a side -> the voices -> middle, sides x Width --+

    The low cut in front of the lines is steep, the one that decides what makes way for the voices is gentle (6 dB/oct): so the
    two don't add up to a bump. */

namespace
{
    constexpr double kLowsHz = 220.0;
    constexpr double kFadeSeconds = 0.010;               // the voices, in and out
    constexpr double kFillSeconds = 0.016;               // longer than any voice's delay: the lines are full before one is heard
    constexpr float kWideLevel = 0.70710678f, kGlideMs = 30.0f;
    constexpr float kWideOverTakes = 0.316f;             // 7 dB less: at the full level two takes would have more side than middle
    constexpr double kRound = 0.97;                      // the slow wave: 0 = a sine .. 1 = a triangle, whose corners would jump from sharp to flat

    /** What makes a mode: the voices' delays (ms), how far they sway to each side at Depth 5 while it goes slowly, above which
        rate that shrinks (Hz), the shimmer (cents), how much of the middle voice is on both sides, how much of the other
        side's voice is taken away. */
    struct Voicing { std::array<double, 3> middle; double sway, knee, shimmer; float centre, cross; };
    const Voicing& voicingOf (ChorusMode m) noexcept
    {
        static constexpr Voicing all[(size_t) ChorusMode::count] { { { 5.0, 5.0, 5.0 }, 1.8, 1.0, 0.0, 0.0f, 0.0f },
                                                                   { { 5.3, 8.3, 11.3 }, 1.5, 0.8, 2.5, 0.5f, 0.0f },
                                                                   { { 7.5, 7.5, 7.5 }, 1.5, 0.8, 0.0, 0.0f, 0.8f } };
        return all[(size_t) juce::jlimit (0, (int) ChorusMode::count - 1, (int) m)];
    }
    double shimmerHz (double rate) noexcept { return juce::jlimit (3.5, 9.0, 6.0 * std::pow (rate / 0.5, 0.25)); }

    /** `t` of the way from `z[at]` to the sample before it, through six points (the usual four put a haze beside high notes
        while the line sways: 47 dB under a 5 kHz tone, against 75 here). */
    float between (const float* z, int at, int mask, float t) noexcept
    {
        const auto past = [=] (int k) { return z[(size_t) ((at - k) & mask)]; };
        const float a = t + 2.0f, b = t + 1.0f, c = t - 1.0f, d = t - 2.0f, e = t - 3.0f;
        const float ab = a * b, de = d * e, bt = b * t, cd = c * d, tc = t * c;
        return (past (3) * ab * tc * d - past (-2) * bt * c * de) * (1.0f / 120.0f) + (past (-1) * a * tc * de - past (2) * ab * tc * e) * (1.0f / 24.0f)
             + (past (1) * ab * t * de - past (0) * ab * cd * e) * (1.0f / 12.0f);
    }
}

float Chorus::toneHz (float tone) noexcept { return 1500.0f * std::pow (8.0f, juce::jlimit (0.0f, 10.0f, tone) * 0.1f); }

float Chorus::swayMs (ChorusMode m, float depth, float rate) noexcept
{
    const auto& v = voicingOf (m);
    return (float) (v.sway * depth / 5.0 / std::sqrt (1.0 + (rate / v.knee) * (rate / v.knee)));
}

void Chorus::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    lowCut.prepare (fs, true, 0.541196);                 // the two halves of a 24 dB/oct low cut
    steeper.prepare (fs, true, 1.306563);
    high.prepare (fs, false, 0.62);
    const double w = std::tan (kPi * kLowsHz / fs);
    lowG = w / (1.0 + w);
    const int size = juce::nextPowerOfTwo ((int) (kFillSeconds * fs) + kMaxChunk + 8);
    for (auto& l : lines) l.assign ((size_t) size, 0.0f);
    mask = size - 1;
    restart();
}

void Chorus::reset() noexcept { fresh = true; }

void Chorus::restart() noexcept
{
    turn = shimmer = 0.0;
    shownTurn.store (0.0f, std::memory_order_relaxed);
    reset();
}

Chorus::Knobs Chorus::aim (const ChorusParams& p) const noexcept
{
    Knobs k;
    k.rate = juce::jlimit (0.01f, 20.0f, p.rateHz);
    k.depth = juce::jlimit (0.0f, 10.0f, p.depth);
    k.width = juce::jlimit (0.0f, 1.0f, p.width);
    if (p.mix > 0.0005f)
    {
        const float share = juce::jmin (1.0f, p.mix) * 0.5f * (float) kPi;
        const bool wide = mode == ChorusMode::wide;      // which adds its sides to a guitar that stays whole
        k.dry = wide ? 1.0f : std::cos (share);
        k.wet = (wide ? kWideLevel + juce::jlimit (0.0f, 1.0f, takes) * (kWideOverTakes - kWideLevel) : 1.0f) * std::sin (share);
    }
    return k;
}

void Chorus::process (float* const* x, int n, const ChorusParams& p) noexcept
{
    const auto wanted = (ChorusMode) juce::jlimit (0, (int) ChorusMode::count - 1, (int) p.mode);
    if (fresh) knobs = {};
    if (p.mix <= 0.0005f && juce::exactlyEqual (knobs.dry, 1.0f) && juce::exactlyEqual (knobs.wet, 0.0f))
    {
        fresh = true;                                    // nothing to be heard: the next voice comes in from the start
        return;
    }
    // The voices come in when the lines are full, and go out while the mode changes: what jumps then isn't heard.
    const bool jump = fresh || (voices <= 0.0f && mode != wanted);
    if (fresh)
    {
        fresh = false;
        voices = 0.0f;
        filled = 0;
        low = {};
        for (auto* c : { &lowCut, &steeper, &high }) c->reset();
    }
    if (voices <= 0.0f) mode = wanted;
    const Knobs from = jump ? aim (p) : knobs, goal = aim (p);
    const float glide = jump ? 1.0f : fx::blockCoeff (kGlideMs, fs, n);
    const auto ease = [glide] (float a, float b) { const float v = a + glide * (b - a); return std::abs (b - v) < 1.0e-5f ? b : v; };
    knobs = { ease (from.rate, goal.rate), ease (from.depth, goal.depth), ease (from.width, goal.width), ease (from.dry, goal.dry), ease (from.wet, goal.wet) };
    const float voicesFrom = voices, fade = (float) (n / (kFadeSeconds * fs));
    if (mode != wanted) voices = juce::jmax (0.0f, voices - fade);
    else if (filled >= (int) (kFillSeconds * fs)) voices = juce::jmin (1.0f, voices + fade);

    // the oscillators, once per chunk; the voices' delays go straight from one to the next
    const auto& v = voicingOf (mode);
    const auto round = [] (double at, double step) { at += step; return at - std::floor (at); };
    const double quickHz = shimmerHz (knobs.rate);
    turn = round (turn, n * (double) knobs.rate / fs);
    shimmer = round (shimmer, n * quickHz / fs);
    shownTurn.store ((float) turn, std::memory_order_relaxed);
    const double sway = swayMs (mode, knobs.depth, knobs.rate);
    const double quick = v.shimmer * knobs.depth / 5.0 / (1200.0 / std::log (2.0)) / (kTwoPi * quickHz) * 1000.0;
    const double slope = std::asin (kRound * std::sin (kTwoPi * turn)) / std::asin (kRound);
    std::array<double, numVoices> start, step;
    for (size_t k = 0; k < numVoices; ++k)
    {
        const double third = (double) k / 3.0;
        const double ms = v.middle[k] + (mode == ChorusMode::ensemble ? sway * std::sin (kTwoPi * (turn + third)) + quick * std::sin (kTwoPi * (shimmer + third))
                                                                      : (k == 0 ? sway : -sway) * slope);
        const double samples = juce::jmax (4.0, ms * 0.001 * fs);
        start[k] = jump ? samples : delays[k];
        step[k] = (samples - start[k]) / n;
        delays[k] = samples;
    }

    // into the lines
    float l[kMaxChunk], r[kMaxChunk];
    std::copy_n (x[0], n, l);
    std::copy_n (x[1], n, r);
    lowCut.process (l, r, n, (float) kLowsHz);
    steeper.process (l, r, n, (float) kLowsHz);
    high.process (l, r, n, toneHz (p.tone));
    for (int i = 0; i < n; ++i)
    {
        lines[0][(size_t) ((pos + i) & mask)] = l[i];
        lines[1][(size_t) ((pos + i) & mask)] = r[i];
    }

    // the voices, and what of the guitar makes way for them
    const auto voice = [&] (size_t channel, size_t k, int i)
    {
        const double back = start[k] + step[k] * (i + 1);
        const int whole = (int) back;
        return between (lines[channel].data(), pos + i - whole, mask, (float) (back - whole));
    };
    const float side = std::sqrt (1.0f - v.centre * v.centre), inverse = 1.0f / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float t = (float) (i + 1) * inverse, in = voicesFrom + t * (voices - voicesFrom), width = from.width + t * (knobs.width - from.width);
        float left = voice (0, 0, i), right = voice (1, 1, i);
        if (mode == ChorusMode::ensemble)
        {
            const float both = v.centre * 0.5f * (voice (0, 2, i) + voice (1, 2, i));
            left = side * left + both;
            right = side * right + both;
        }
        else if (v.cross > 0.0f)
        {
            const float own = left, cross = v.cross * width;
            left -= cross * right;
            right -= cross * own;
        }
        const float wet = in * (from.wet + t * (knobs.wet - from.wet)), away = in * (from.dry + t * (knobs.dry - from.dry) - 1.0f);
        const float mid = 0.5f * (left + right), sides = 0.5f * (left - right) * width;
        for (size_t c = 0; c < 2; ++c)
        {
            const double d = (x[c][i] - low[c]) * lowG, below = low[c] + d;
            low[c] = below + d;
            x[c][i] += away * (float) (x[c][i] - below) + wet * (c == 0 ? mid + sides : mid - sides);
        }
    }
    for (auto& z : low) z = flushDenormal (z);
    pos = (pos + n) & mask;
    filled = juce::jmin (mask, filled + n);
}

} // namespace stg
