#include "Rack.h"

namespace stg
{

using namespace st::dsp;
using fx::blockCoeff;

namespace
{
    constexpr double kEarHz = 60.0;                      // the detector's low cut: the lowest notes don't pump it
    constexpr double kWindowMs = 1.2, kPeakFallMs = 10.0;
    constexpr double kCatchMs = 12.0;                    // half a wave of the lowest notes: their peak is in it
    constexpr float kSqrt2 = 1.41421356f;

    float curveGain (float threshold, float slope, float level) noexcept
    {
        constexpr float knee = Compressor::kKneeDb;
        const float over = level - threshold, t = over + knee * 0.5f;
        if (t <= 0.0f) return 0.0f;
        return t >= knee ? over * slope : slope * t * t / (2.0f * knee);
    }

    float slopeOf (float ratio) noexcept { return 1.0f / juce::jlimit (1.0f, 100.0f, ratio) - 1.0f; }
}

float Compressor::staticGainDb (const CompParams& p, float levelDb) noexcept
{
    return curveGain (p.thresholdDb, slopeOf (p.ratio), levelDb);
}

//==============================================================================
void Compressor::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    tick = juce::jmax (1, juce::roundToInt (fs / 12000.0));
    makeup.prepare (fs, 20.0);
    blend.prepare (fs, 20.0);
    reset();
}

void Compressor::reset() noexcept
{
    ear = {};
    peak = amount = 0.0f;
    gain = 1.0f;
    step = 0.0f;
    count = 0;
    catching = (int) (0.001 * kCatchMs * fs);
    fresh = true;
    reduction.store (0.0f, std::memory_order_relaxed);
}

void Compressor::Ear::hear (const float* l, const float* r, int n, double g) noexcept
{
    double a = low[0], b = low[1];
    float s0 = sum[0], s1 = sum[1], top = peak;
    for (int i = 0; i < n; ++i)
    {
        const double va = (l[i] - a) * g, vb = (r[i] - b) * g;
        const auto da = (float) (l[i] - (va + a)), db = (float) (r[i] - (vb + b));
        a += 2.0 * va;
        b += 2.0 * vb;
        s0 += da * da;
        s1 += db * db;
        top = juce::jmax (top, std::abs (da), std::abs (db));
    }
    low = { flushDenormal (a), flushDenormal (b) };
    sum = { s0, s1 };
    peak = top;
}

float Compressor::Ear::power (int samples, float window) noexcept
{
    for (size_t c = 0; c < 2; ++c)
    {
        square[c] += window * (sum[c] / (float) samples - square[c]);
        if (square[c] < 1.0e-15f) square[c] = 0.0f;
        sum[c] = 0.0f;
    }
    return juce::jmax (square[0], square[1]);
}

void Compressor::process (float* const* x, int n, const CompParams& p) noexcept
{
    const float goalThreshold = p.thresholdDb, goalSlope = slopeOf (p.ratio);
    makeup.setTarget (dbToGain (p.makeupDb));
    blend.setTarget (juce::jlimit (0.0f, 1.0f, p.mix));
    if (fresh)
    {
        fresh = false;
        makeup.setCurrentAndTarget (makeup.getTarget());
        blend.setCurrentAndTarget (blend.getTarget());
        threshold = goalThreshold;
        slope = goalSlope;
    }
    else
    {
        const float glide = blockCoeff (10.0, fs, n);
        threshold += glide * (goalThreshold - threshold);
        slope += glide * (goalSlope - slope);
        if (std::abs (goalThreshold - threshold) < 1.0e-4f) threshold = goalThreshold;
        if (std::abs (goalSlope - slope) < 1.0e-6f) slope = goalSlope;
    }

    float dry[2][kMaxChunk];
    const bool mixing = blend.isSmoothing() || blend.getCurrent() < 1.0f;
    if (mixing) for (int c = 0; c < 2; ++c) std::copy_n (x[c], n, dry[c]);

    // the level needs a moment itself (its window): what is left of the attack belongs to the gain
    const auto coeff = [this] (double ms) { return blockCoeff (juce::jmax (0.02, ms), fs, tick); };
    // and the level itself takes a moment to fall (its peak): what is left of the release belongs to the gain
    const float attack = coeff (catching > 0 ? 0.1 : (double) p.attackMs - 0.25), release = coeff (juce::jmax (0.6 * (double) p.releaseMs, (double) p.releaseMs - 10.0));
    const float window = coeff (kWindowMs), fall = coeff (kPeakFallMs);
    const double bend = std::tan (kPi * kEarHz / fs), earG = bend / (1.0 + bend);

    float deepest = 0.0f;
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (tick - count, n - done);
        ear.hear (x[0] + done, x[1] + done, m, earG);
        if (! (juce::exactlyEqual (gain, 1.0f) && juce::exactlyEqual (step, 0.0f)))
            for (int i = done; i < done + m; ++i)
            {
                gain += step;
                x[0][i] *= gain;
                x[1][i] *= gain;
            }
        done += m;
        if ((count += m) < tick) continue;
        count = 0;
        // mostly the peaks, a little the average: a steady tone reads its peak, a pick's edge is caught
        const float average = kSqrt2 * std::sqrt (ear.power (tick, window));
        peak = juce::jmax (ear.peak, peak + fall * (ear.peak - peak));
        ear.peak = 0.0f;
        const float level = 0.35f * average + 0.65f * peak;
        const float wanted = -curveGain (threshold, slope, fastGainToDb (level));
        amount += (wanted > amount ? attack : release) * (wanted - amount);
        if (amount < 1.0e-3f && wanted < 1.0e-3f) amount = 0.0f;       // a thousandth of a dB: done (the gain still ramps there)
        const float goal = juce::exactlyEqual (amount, 0.0f) ? 1.0f : fastDbToGain (-amount);
        step = juce::exactlyEqual (goal, gain) ? 0.0f : (goal - gain) / (float) tick;
        if (juce::exactlyEqual (goal, 1.0f) && std::abs (gain - 1.0f) < 1.0e-6f) { gain = 1.0f; step = 0.0f; }
        deepest = juce::jmax (deepest, amount);
    }
    peak = flushDenormal (peak);
    catching = juce::jmax (0, catching - n);

    // makeup, then the mix with what came in
    if (makeup.isSmoothing() || ! juce::exactlyEqual (makeup.getCurrent(), 1.0f))
        for (int i = 0; i < n; ++i)
        {
            const float g = makeup.getNext();
            x[0][i] *= g;
            x[1][i] *= g;
        }
    if (mixing)
        for (int i = 0; i < n; ++i)
        {
            const float m = blend.getNext();
            for (int c = 0; c < 2; ++c) x[c][i] = dry[c][i] + m * (x[c][i] - dry[c][i]);
        }
    reduction.store (-deepest, std::memory_order_relaxed);
}

} // namespace stg
