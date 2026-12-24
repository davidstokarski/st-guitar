#pragma once
#include "RackTools.h"

/** Small parts the spaces of the Reverb share (Cloud, SpringTank). Everything here allocates in prepare() only. */
namespace stg::space
{

/** Every space runs at 44.1 or 48 kHz inside, whatever the rate outside: how many times that this one is. */
inline int innerRateFactor (double fs) noexcept { return fs > 150000.0 ? 4 : fs > 75000.0 ? 2 : 1; }

/** `value` on its way to `goal`, by `amount` of what is left; true while it moves. */
inline bool follow (float& value, float goal, float amount) noexcept
{
    if (juce::exactlyEqual (value, goal)) return false;
    value += amount * (goal - value);
    if (std::abs (goal - value) < 1.0e-4f) value = goal;
    return true;
}

/** The cubic between b and c, `f` of the way: a and d are the samples on either side. (fx::cubic with its terms in another order,
    which rounds differently.) */
inline float between (float a, float b, float c, float d, float f) noexcept
{
    return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
}

/** The time before a space answers: a stereo line whose tap moves by a crossfade, so turning the knob bends no pitch. In whole
    samples. */
class PreDelay
{
public:
    static constexpr double kMostMs = 200.0;
    void prepare (double sampleRate);
    /** Forgets everything, at no cost. */
    void reset() noexcept { filled = fading = 0; fresh = true; }
    /** In place, n <= kMaxChunk. */
    void process (float* l, float* r, int n, float ms) noexcept;

private:
    std::array<std::vector<float>, 2> line;
    double fs = 48000.0;
    int mask = 0, pos = 0, filled = 0;
    int now = 0, next = 0, fading = 0, fade = 1;         // samples; what is left of a crossfade, and how long one is
    bool fresh = true;
};

/** Sine and cosine of a phase whose speed wanders at random, so it never comes round to the same place: what moves in a space
    must not be heard as a wobble. */
class Wander
{
public:
    /** `number`: its own row of random numbers, the same after every start. */
    void start (double hz, double stepsPerSecond, juce::uint32 number) noexcept;
    /** One step, `speed` times as far as usual. */
    void move (float speed) noexcept;
    float sine = 0.0f, cosine = 1.0f;

private:
    double phase = 0.0, turn = 0.0;
    float first = 0.0f, second = 0.0f, slow = 0.0f, scale = 0.0f;
    juce::uint32 seed = 1;
    float noise() noexcept;
};

} // namespace stg::space
