#include "Doubler.h"

namespace stg
{

using namespace st::dsp;

namespace
{
    constexpr float kTakeSide = 0.5f, kTakeMiddle = 0.16f;       // the second take: mostly at the sides, a little of it in mono
    constexpr float kTakeTimes[2] { 0.86f, 1.14f };              // the two reads, around the time
    constexpr double kGlide = 0.03;                              // a new time: ms per ms, so the pitch bends by half a semitone at most
}

float Doubler::Drift::next (double seconds, double hzA, double hzB) noexcept
{
    a += seconds * hzA;
    b += seconds * hzB;
    a -= std::floor (a);
    b -= std::floor (b);
    return (float) (0.6 * std::sin (kTwoPi * a) + 0.4 * std::sin (kTwoPi * b));
}

void Doubler::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    cutA.prepare (fs, true, 0.541196);                           // 4th-order Butterworth
    cutB.prepare (fs, true, 1.306563);
    take.prepare ((int) std::ceil (fs * 0.001 * (double) (kMostMs * kTakeTimes[1] + 6.0f)) + kMaxChunk);
    reset();
}

void Doubler::reset() noexcept
{
    running = false;
}

void Doubler::process (float* const* x, int n, const DoublerParams& p) noexcept
{
    const double ms = juce::jlimit (1.0, (double) kMostMs, (double) p.timeMs);
    if (! running)
    {
        // what is left in it is old: start afresh
        running = true;
        cutA.reset();
        cutB.reset();
        drifts[0] = { 0.1, 0.37 };
        drifts[1] = { 0.63, 0.81 };
        take.clear();
        takeTime = ms;
        takeDelay = { -1.0, -1.0 };
        takeWarm = 0.0f;
        common = power = energy = 0.0;
        lean = 0.0f;
    }

    float middle[kMaxChunk], high[kMaxChunk], added[kMaxChunk], centre[kMaxChunk];
    for (int i = 0; i < n; ++i) middle[i] = 0.5f * (x[0][i] + x[1][i]);
    std::copy_n (middle, n, high);
    const float corner = 1.25f * kMonoBelowHz;                     // so that next to nothing is left of it at the frequency itself
    cutA.process (high, nullptr, n, corner);
    cutB.process (high, nullptr, n, corner);

    // the hands of a second take: a little late, and never twice the same; 6 cents at most
    takeTime += std::copysign (juce::jmin (std::abs (ms - takeTime), 1000.0 * n / fs * kGlide), ms - takeTime);
    const double room = juce::jmin (2.5, 0.35 * takeTime), perMs = fs * 0.001;
    double from[2], step[2];
    for (size_t i = 0; i < 2; ++i)
    {
        const double moved = room * (double) drifts[i].next ((double) n / fs, i == 0 ? 0.17 : 0.21, i == 0 ? 0.31 : 0.27);
        const double goal = juce::jlimit (2.0, (double) take.maximum(), (takeTime * (double) kTakeTimes[i] + moved) * perMs);
        from[i] = takeDelay[i] < 0.0 ? goal : takeDelay[i];
        step[i] = (goal - from[i]) / (double) n;
        takeDelay[i] = goal;
    }
    const float warmStep = (float) (1.0 / (0.005 * fs));         // an empty line takes its sound in softly: no edge comes out later
    for (int i = 0; i < n; ++i)
    {
        const double t = (double) (i + 1);
        const float a = take.read (0, from[0] + step[0] * t), b = take.read (0, from[1] + step[1] * t);
        takeWarm = juce::jmin (1.0f, takeWarm + warmStep);
        take.write (takeWarm * high[i], 0.0f);
        take.advance();
        added[i] = kTakeSide * (a - b);
        centre[i] = kTakeMiddle * (a + b);
    }

    // Take out what the added sound has in common with the middle: it would make one side louder than the other.
    double s = 0.0, h = 0.0, e = 0.0;
    for (int i = 0; i < n; ++i)
    {
        s += (double) (middle[i] * added[i]);
        h += (double) (middle[i] * high[i]);
        e += (double) (high[i] * high[i]);
    }
    const double keep = std::exp (-(double) n / (fs * 0.5));
    common = flushDenormal (keep * common + s);
    power = flushDenormal (keep * power + h);
    energy = flushDenormal (keep * energy + e);
    const double base = juce::jmax (power, 0.3 * energy) + 1.0e-9;
    const float goal = (float) juce::jlimit (-1.0, 1.0, common / base);
    const float leanFrom = lean, leanStep = (goal - lean) / (float) n;
    lean = goal;
    for (int i = 0; i < n; ++i)
    {
        const float y = added[i] - (leanFrom + leanStep * (float) (i + 1)) * high[i];
        x[0][i] += centre[i] + y;
        x[1][i] += centre[i] - y;
    }
}

} // namespace stg
