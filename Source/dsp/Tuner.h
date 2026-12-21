#pragma once
#include "Settings.h"

namespace stg
{

/** Reads the note that is ringing, down to 55 Hz: ST AG's Tuner. The engine feeds it the input (after the input gain) only
    while the tuner is open (Engine::tunerOpen); the output is muted meanwhile. Owner: `build/fx`. */
class Tuner
{
public:
    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** Listens only. Two channels, n <= kMaxChunk. */
    void process (const float* const* x, int n, float refPitch) noexcept;

    struct Reading { int note = -1; float cents = 0.0f; };     // MIDI note, -1 = nothing to read
    /** Any thread. */
    Reading read() const noexcept { return { note.load (std::memory_order_relaxed), cents.load (std::memory_order_relaxed) }; }

private:
    double fs = 48000.0;
    std::atomic<int> note { -1 };
    std::atomic<float> cents { 0.0f };
};

} // namespace stg
