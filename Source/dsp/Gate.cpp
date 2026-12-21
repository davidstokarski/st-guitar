#include "Gate.h"

namespace stg
{

/*  How it listens and moves:
      - the key is the louder side of its own input, as a peak that falls slowly (kKeyMs), so a low string's single cycles
        read as one level;
      - it opens as soon as the key passes the threshold, and closes only once the key has stayed kHysteresisDb under it for
        the hold time: neither the ripple of a low note nor a chord dying away through the threshold makes it chatter, and it
        doesn't open again until the guitar is played again (louder than where it closed by kHysteresisDb);
      - the gain rises in kAttackMs and falls in kReleaseMs, along an S-curve both ways, so nothing clicks. */
namespace
{
    constexpr double kAttackMs = 0.5, kHoldMs = 30.0, kReleaseMs = 80.0, kKeyMs = 12.0;
    constexpr float kHysteresisDb = 4.0f;

    inline float sCurve (float t) noexcept { return t * t * (3.0f - 2.0f * t); }
}

void Gate::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    rise = (float) (1.0 / juce::jmax (1.0, kAttackMs * 0.001 * fs));
    fall = (float) (1.0 / juce::jmax (1.0, kReleaseMs * 0.001 * fs));
    holdSamples = juce::jmax (1, juce::roundToInt (kHoldMs * 0.001 * fs));
    keyFall = (float) std::exp (-1.0 / (kKeyMs * 0.001 * fs));
    reset();
}

void Gate::reset() noexcept
{
    key = 0.0f;
    position = 0.0f;
    opened = false;
    held = 0;
    open.store (0.0f, std::memory_order_relaxed);
}

void Gate::process (float* const* x, int n, const GateParams& p) noexcept
{
    const float above = st::dsp::dbToGain (p.thresholdDb), below = st::dsp::dbToGain (p.thresholdDb - kHysteresisDb);
    float k = key, pos = position;
    bool on = opened;
    int h = held;
    for (int i = 0; i < n; ++i)
    {
        const float a = juce::jmin (1.0e4f, juce::jmax (std::abs (x[0][i]), std::abs (x[1][i])));     // nothing broken stays in the key
        k = a > k ? a : k * keyFall;
        if (on)
        {
            if (k >= below) h = holdSamples;
            else if (--h <= 0) on = false;
        }
        else if (k >= above)
        {
            on = true;
            h = holdSamples;
        }
        pos = on ? juce::jmin (1.0f, pos + rise) : juce::jmax (0.0f, pos - fall);
        if (pos >= 1.0f) continue;                       // open: the sound passes as it is
        const float g = sCurve (pos);
        x[0][i] *= g;
        x[1][i] *= g;
    }
    key = k < 1.0e-12f ? 0.0f : k;
    position = pos;
    opened = on;
    held = h;
    open.store (sCurve (pos), std::memory_order_relaxed);
}

} // namespace stg
