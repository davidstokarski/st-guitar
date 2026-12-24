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
    design changes. Both sides are always in phase, whatever their mics and distances. Each side: level, pan, phase, and a send to the room.

    The input is the amp's output (both channels; the cab hears their sum, like a mono amp). The output is the two mics,
    panned. A side that is off is silent and costs nothing.

    Two takes (the Doubler's) are two amps in front of two cabs, both with these mics: each channel goes through on its own, both
    mics in the middle of it, as loud as they are together where they are panned. Doubler::place puts the takes to their sides.

    Inside: per side a convolution with no latency (the first samples of the response as a plain filter, the rest in FFT
    partitions, small ones first and larger ones for the long tail of a file, whose work is spread evenly over the chunks),
    fed new responses by the worker without locks and fading each one in over the last (both hear the same past, so nothing
    drops out). Files are lined up with the designs and brought to their loudness on the worker (CabFile), so both sides
    always sound at the same time; only Phase turns one round. Level, pan, phase, on/off and the sends glide.

    The worker sleeps until it is asked for something. Playing, a side sounds as it did until the new response is there;
    rendering (setOffline), the sound waits for it, so a bounce is the same every time. */
class Cab
{
public:
    Cab();
    ~Cab();

    /** Message thread. Allocates. Designs for the defaults of the parameters, or for what process() last asked. */
    void prepare (double sampleRate);
    /** Message thread. Allocates. Makes the responses for `startWith` before it returns, so the first chunk already sounds
        as it should (a bounce right after a session opens). At the rate it already runs at it keeps its buffers and every
        response that is still the right one. */
    void prepare (double sampleRate, const CabParams& startWith);
    void reset() noexcept;
    /** Audio thread, before process(): rendering faster (or slower) than real time. Then process() waits for the worker. */
    void setOffline (bool) noexcept;
    /** Zero-latency convolution: 0. */
    int latencySamples() const noexcept { return 0; }

    /** Message thread (or the thread that restores the state): an impulse response for a side (0 = left, 1 = right) instead of
        its cab and mic; nullptr = the designed cab again. Takes effect with a crossfade. */
    void setImpulseResponse (int side, std::shared_ptr<const ImpulseResponse>);
    /** Message thread: what setImpulseResponse last got for a side (nullptr = the designed cab). */
    std::shared_ptr<const ImpulseResponse> getImpulseResponse (int side) const;

    /** In place, two channels, n <= kMaxChunk. Writes the room sends of both mics into `roomSend` (two channels, n samples,
        overwritten: the sends panned like their mics). `twoTakes`: each channel by itself (a change of it glides). */
    void process (float* const* x, int n, const CabParams&, float* const* roomSend, bool twoTakes = false) noexcept;

    /** RMS of each side's output in the last chunk (linear, before pan), for the glow. Audio thread (the engine reads it). */
    float sideRms (int side) const noexcept { return rms[(size_t) juce::jlimit (0, 1, side)]; }

    /** True while the worker still has to make a response that process() asked for (or a file it was given). Any thread. */
    bool isDesigning() const noexcept;
    /** Tests and offline tools: waits until isDesigning() is false, at most `timeoutMs`. The next process() then starts fading
        the new responses in. Returns false on the timeout. */
    bool waitForDesigns (int timeoutMs) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    double fs = 48000.0;
    std::array<float, limits::numSides> rms {};
};

} // namespace stg
