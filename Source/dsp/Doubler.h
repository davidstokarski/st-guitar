#pragma once
#include "RackTools.h"

namespace stg
{

/** The Doubler after the EQ: ST AG's Widen in its Doubled mode, a second take at `timeMs`, drifting a little, mono-safe.
    The engine calls process() only while it is on (it fades the switch itself); reset() follows when it comes back on.
    Owner: `build/fx`.

    The second take is the guitar a little late, never twice the same (two reads around `timeMs` that drift apart by a few
    cents), put mostly at the sides with a little in the middle. Below kMonoBelowHz everything stays in the middle; what the
    take has in common with the middle is taken out of the sides, so neither side gets louder. In mono the sides cancel: the
    sum stays within a few dB of the input's at every frequency (a third-octave never loses more than 3 dB). */
class Doubler
{
public:
    static constexpr float kMonoBelowHz = 120.0f;
    static constexpr float kMostMs = 30.0f;             // dbl_time's top

    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** In place, two channels, n <= kMaxChunk. */
    void process (float* const* x, int n, const DoublerParams&) noexcept;

private:
    /** Slow, never repeating movement, -1..1. */
    struct Drift { double a = 0.0, b = 0.0; float next (double seconds, double hzA, double hzB) noexcept; };

    double fs = 48000.0;
    fx::Cut cutA, cutB;                                  // together 24 dB per octave
    fx::EchoLine take;
    double takeTime = 0.0;
    float takeWarm = 1.0f;
    std::array<double, 2> takeDelay {};
    std::array<Drift, 2> drifts;
    // what the added sound has in common with the middle: taken out, so neither side gets louder than the other
    double common = 0.0, power = 0.0, energy = 0.0;
    float lean = 0.0f;
    bool running = false;
};

} // namespace stg
