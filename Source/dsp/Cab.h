#pragma once
#include "CabDesign.h"

namespace stg
{

/** An impulse response loaded from a file, kept in the state (see the processor). Replaces cab + mic of its side. */
struct ImpulseResponse
{
    juce::String name;                                          // what the menu shows (the file's name)
    double sampleRate = 48000.0;                                // of `samples`; Cab resamples
    std::vector<float> samples;                                 // mono, at most limits::maxIrSeconds
};

/** The cab with its two mics. Each side designs one impulse response (CabDesign) on a worker thread from its cab, speaker,
    mic, position and distance, or uses the impulse response of a file instead; zero-latency convolution, crossfaded when a
    design changes. Each side: level, pan, phase, and a send to the room.

    The input is the amp's output (both channels; the cab hears their sum, like a mono amp). The output is the two mics,
    panned. A side that is off is silent and costs nothing. Owner: `build/cab`. */
class Cab
{
public:
    Cab();
    ~Cab();

    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    void reset() noexcept;
    /** Zero-latency convolution: 0. */
    int latencySamples() const noexcept { return 0; }

    /** Message thread (or the thread that restores the state): an impulse response for a side (0 = left, 1 = right) instead of
        its cab and mic; nullptr = the designed cab again. Takes effect with a crossfade. */
    void setImpulseResponse (int side, std::shared_ptr<const ImpulseResponse>);
    /** Message thread: what setImpulseResponse last got for a side (nullptr = the designed cab). */
    std::shared_ptr<const ImpulseResponse> getImpulseResponse (int side) const;

    /** In place, two channels, n <= kMaxChunk. Writes the room sends of both mics into `roomSend` (two channels, n samples,
        overwritten: the sends panned like their mics). */
    void process (float* const* x, int n, const CabParams&, float* const* roomSend) noexcept;

    /** RMS of each side's output in the last chunk (linear, before pan), for the glow. Audio thread (the engine reads it). */
    float sideRms (int side) const noexcept { return rms[(size_t) juce::jlimit (0, 1, side)]; }

private:
    double fs = 48000.0;
    std::array<float, limits::numSides> rms {};
    std::array<std::shared_ptr<const ImpulseResponse>, limits::numSides> files;
};

} // namespace stg
