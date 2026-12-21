#pragma once
#include "Settings.h"

namespace stg
{

/** The room the cab stands in: the shell's Reverb as a small room, fed by the mics' room sends, returned in stereo.
    Owner: `build/cab`. */
class Room
{
public:
    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** Adds the room's return of `send` (two channels) into `out` (two channels), n <= kMaxChunk. While the sends are silent
        and the room has rung out it costs next to nothing. */
    void process (const float* const* send, float* const* out, int n) noexcept;

private:
    double fs = 48000.0;
};

} // namespace stg
