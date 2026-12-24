#include "ReverbTools.h"

namespace stg::space
{

using namespace st::dsp;

void PreDelay::prepare (double sampleRate)
{
    fs = sampleRate;
    const int size = juce::nextPowerOfTwo ((int) std::ceil (kMostMs * 0.001 * fs) + kMaxChunk + 1);
    for (auto& d : line) d.assign ((size_t) size, 0.0f);
    mask = size - 1;
    pos = 0;
    fade = juce::jmax (1, juce::roundToInt (0.04 * fs));
    reset();
}

void PreDelay::process (float* l, float* r, int n, float ms) noexcept
{
    const int goal = juce::roundToInt (0.001 * fs * juce::jlimit (0.0, kMostMs, (double) ms));
    if (fresh) { now = goal; fresh = false; }
    if (fading == 0 && goal != now) { next = goal; fading = fade; }
    int left = fading;
    for (int c = 0; c < 2; ++c)
    {
        float* x = c == 0 ? l : r;
        float* d = line[(size_t) c].data();
        for (int i = 0; i < n; ++i) d[(pos + i) & mask] = x[i];
        const auto at = [&] (int i, int delay) { return delay > filled + i ? 0.0f : d[(pos + i - delay) & mask]; };
        left = fading;
        int tap = now;
        for (int i = 0; i < n; ++i)
        {
            x[i] = at (i, tap);
            if (left == 0) continue;
            const float to = at (i, next);
            x[i] = to + (float) left / (float) fade * (x[i] - to);
            if (--left == 0) tap = next;
        }
    }
    if (fading > 0 && left == 0) now = next;
    fading = left;
    pos = (pos + n) & mask;
    filled = juce::jmin (filled + n, mask + 1);
}

//==============================================================================
void Wander::start (double hz, double stepsPerSecond, juce::uint32 number) noexcept
{
    seed = number * 2654435761u + 1u;
    for (int i = 0; i < 8; ++i) noise();
    turn = kTwoPi * hz / stepsPerSecond;
    phase = kPi * (1.0 + (double) noise());
    first = second = 0.0f;
    slow = (float) (1.0 - std::exp (-kTwoPi * 0.35 / stepsPerSecond));
    const float left = 1.0f - slow, open = 2.0f - slow;
    scale = std::sqrt (3.0f * open * open * open / (slow * (1.0f + left * left)));           // makes the slow noise 1 rms
    move (0.0f);
}

float Wander::noise() noexcept
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float) (juce::int32) seed * (1.0f / 2147483648.0f);
}

void Wander::move (float speed) noexcept
{
    first += slow * (noise() - first);
    second += slow * (first - second);
    phase += turn * (double) speed * (1.0 + 0.6 * (double) juce::jlimit (-1.5f, 1.5f, scale * second));
    if (phase > kTwoPi) phase -= kTwoPi;
    sine = (float) std::sin (phase);
    cosine = (float) std::cos (phase);
}

} // namespace stg::space
