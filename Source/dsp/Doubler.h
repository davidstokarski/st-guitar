#pragma once
#include "Settings.h"

namespace stg
{

/** The Doubler after the EQ: ST AG's Widen in its Doubled mode, a second take at `timeMs`, drifting a little, mono-safe.
    The engine calls process() only while it is on (it fades the switch itself); reset() follows when it comes back on.
    Owner: `build/fx`. */
class Doubler
{
public:
    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** In place, two channels, n <= kMaxChunk. */
    void process (float* const* x, int n, const DoublerParams&) noexcept;

private:
    double fs = 48000.0;
};

} // namespace stg
