#include "Amp.h"

namespace stg
{

// Stub of the foundation: passes the sound on, silent in standby (with a fade). `build/amp` makes it the amp (see Amp.h).

void Amp::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    maxBlockSize = maxBlock;
    reset();
}

void Amp::reset() noexcept
{
    standbyGain = 1.0f;
    lamp.store (1.0f, std::memory_order_relaxed);
}

void Amp::process (float* const* x, int n, const AmpParams& p) noexcept
{
    const float target = p.standby ? 0.0f : 1.0f;
    if (juce::exactlyEqual (standbyGain, target) && juce::exactlyEqual (target, 1.0f)) return;
    const float step = (float) (1.0 / (fs * 0.02));
    for (int i = 0; i < n; ++i)
    {
        standbyGain = target > standbyGain ? juce::jmin (target, standbyGain + step) : juce::jmax (target, standbyGain - step);
        x[0][i] *= standbyGain;
        x[1][i] *= standbyGain;
    }
    lamp.store (standbyGain, std::memory_order_relaxed);
}

} // namespace stg
