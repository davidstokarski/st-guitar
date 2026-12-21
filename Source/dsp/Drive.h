#pragma once
#include "Settings.h"

namespace stg
{

/** The green Drive pedal, a mid-hump overdrive: an input high-pass so only the mids drive the clipping, soft diode
    clipping in the gain loop, the clean signal summed back, Tone (a low-pass into a treble shelf) and Level. Level at noon
    (5) is about unity at Drive 0.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block. The engine
    calls process() only while the pedal is on (it fades the switch itself); reset() follows when it comes back on.
    Owner: `build/amp`. */
class Drive
{
public:
    /** Message thread. May allocate. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const DriveParams&) noexcept;
    /** Latency at the oversampled rate (0: the pedal has none). */
    int latencySamples() const noexcept { return 0; }

private:
    double fs = 96000.0;
    int maxBlockSize = kMaxOversampledChunk;
};

} // namespace stg
