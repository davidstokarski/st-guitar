#pragma once
#include "Settings.h"

namespace stg
{

/** The noise gate before the pedals, keyed on its own input: threshold, a fixed fast attack (0.5 ms), hold (30 ms), release
    (80 ms), a little hysteresis (it opens at the threshold and closes 4 dB below it). Costs a few operations per sample.

    The engine calls process() only while the gate is on (it fades the switch itself); reset() follows when it comes back on.
    Owner: `build/fx`. */
class Gate
{
public:
    /** Message thread. May allocate. */
    void prepare (double sampleRate);
    /** Audio thread, no allocation: closes the gate and forgets the envelope. */
    void reset() noexcept;
    /** In place, two channels, n <= kMaxChunk. */
    void process (float* const* x, int n, const GateParams&) noexcept;

    /** How far it is open, 0 (shut) .. 1 (open), for a display. Any thread. */
    float getOpen() const noexcept { return open.load (std::memory_order_relaxed); }

private:
    double fs = 48000.0;
    float rise = 0.04f, fall = 0.0003f, keyFall = 0.998f;      // per sample
    int holdSamples = 1440;
    float key = 0.0f, position = 0.0f;                         // the key's level; 0..1 of the way open (before the S-curve)
    bool opened = false;
    int held = 0;
    std::atomic<float> open { 0.0f };
};

} // namespace stg
