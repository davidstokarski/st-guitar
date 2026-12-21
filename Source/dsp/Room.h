#pragma once
#include "Settings.h"

namespace stg
{

/** The room the cab stands in: the shell's Reverb as a small room, fed by the mics' room sends, returned in stereo.
    Owner: `build/cab`.

    A small, lively room: mostly early reflections, a short tail (about 0.65 s), a little dark. Its core runs at 44.1 or
    48 kHz whatever the session's rate, so it sounds the same everywhere. */
class Room
{
public:
    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** Adds the room's return of `send` (two channels) into `out` (two channels), n <= kMaxChunk. While the sends are silent
        and the room has rung out it costs next to nothing. */
    void process (const float* const* send, float* const* out, int n) noexcept;

    /** The room's character (for tests): decay in seconds. */
    static constexpr float decaySeconds = 0.65f;

private:
    double fs = 48000.0;
    st::dsp::Reverb reverb;
    float wet[2][kMaxChunk] {};
};

} // namespace stg
