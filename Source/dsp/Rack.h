#pragma once
#include "Settings.h"

namespace stg
{

/** The units of the rack. The engine runs them in the rack's order (top to bottom), calls process() only while a unit is on
    (it fades the switch itself) and reset() when it comes back on. Each unit: in place, two channels, n <= kMaxChunk.
    Owner: `build/fx` (it may split them into Rack*.h / .cpp files; this header then includes those). */

/** ST AG's Dynamics (from ST Vox's compressor) in one style: threshold, ratio, attack, release, makeup, mix. */
class Compressor
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* const* x, int n, const CompParams&) noexcept;
    /** What it takes away right now, dB (<= 0), for the needle. Any thread. */
    float getGainReductionDb() const noexcept { return reduction.load (std::memory_order_relaxed); }

private:
    double fs = 48000.0;
    std::atomic<float> reduction { 0.0f };
};

/** ST AG's Space delay, clean: the time (or the note at the host's tempo: the processor resolves Sync into `seconds`),
    feedback, tone, mix, ping-pong. */
class Delay
{
public:
    static constexpr float kMaxSeconds = 2.0f;
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* const* x, int n, const DelayParams&) noexcept;

private:
    double fs = 48000.0;
};

/** ST AG's Space reverb: Room, Hall, Plate; pre-delay, size, decay, damping, mix. */
class Reverb
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* const* x, int n, const ReverbParams&) noexcept;

private:
    double fs = 48000.0;
};

} // namespace stg
