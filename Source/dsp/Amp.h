#pragma once
#include "Settings.h"

namespace stg
{

/** Tight, the red high-gain head: High input (Low = -6 dB); cascaded preamp stages (coupling high-passes, a tight high-pass
    before the big gain, asymmetric soft clipping, low-passes between stages), Bright = treble boost before the gain, Crunch =
    one stage less (looser, less gain); the passive bass / mid / treble stack after the preamp; the power amp: push-pull soft
    clipping driven by Master, Presence (treble) and Resonance (a low peak) in its feedback, a little sag.

    Power is the engine's switch: while the power is off the engine leaves the amp out (the guitar goes straight on to the
    cab) and calls neither process() nor anything else; reset() follows when it comes back on. Standby is handled here: the
    amp goes silent with a short fade, and the lamps dim.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block.
    Owner: `build/amp`. */
class Amp
{
public:
    /** Message thread. May allocate. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const AmpParams&) noexcept;
    /** Latency at the oversampled rate (0: the amp has none). */
    int latencySamples() const noexcept { return 0; }

    /** The lamps, 0 (standby / dark) .. 1 (playing), eased; for the views. Any thread. */
    float getLamp() const noexcept { return lamp.load (std::memory_order_relaxed); }

private:
    double fs = 96000.0;
    int maxBlockSize = kMaxOversampledChunk;
    float standbyGain = 1.0f;
    std::atomic<float> lamp { 1.0f };
};

} // namespace stg
