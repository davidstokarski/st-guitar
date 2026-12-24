#pragma once
#include "Settings.h"

namespace stg
{

/** The EQ after the cab: ST AG's port of ST EQ's engine in its zero-latency form, without the profile layer. Eight bands:
    analog-matched filters, dynamics, depth, stereo placement, and spectral dynamics (which adds latency while a band is
    set to it: Engine::change re-times the chain).

    The engine calls process() only while the EQ is on (it fades the switch itself) or has the spectral stage, whose delay
    stays; reset() follows when it comes back on. */
class Eq
{
public:
    Eq();
    ~Eq();
    /** Message thread, not concurrently with process(). Allocates. */
    void prepare (double sampleRate, bool spectral);
    int latencySamples() const noexcept;
    bool isSpectral() const noexcept { return spectralOn; }
    void reset() noexcept;
    /** In place, two channels, n <= kMaxChunk. */
    void process (float* const* x, int n, const EqParams&) noexcept;

    /** Listening aids of the editor: one band alone (-1 = off), or what triggers its dynamics. soloBand says which band,
        soloTrigger what of it: what it works on (for a cut: what it takes away), or what its dynamics listen to. */
    std::atomic<int> soloBand { -1 };
    std::atomic<bool> soloTrigger { false };

    // For the displays (any thread, no allocation)
    /** Response of a band in dB; dynDb is added to its gain. Whether the band is used or on isn't asked. The same digital
        designs as the filters that are heard (EqFilter.h), remembered per thread: a curve costs one design and then a few
        nanoseconds per point. */
    static float bandDb (const BandParams&, float dynDb, double sampleRate, float hz) noexcept;
    /** What the dynamics of a band do right now (dB added to its gain; spectral bands: the average over the band). */
    float dynamicDb (int band) const noexcept;
    /** The same at a frequency, for spectral bands. */
    float spectralDb (int band, float hz) const noexcept;
    /** Level the dynamics of a band hear (dB) and the threshold they work with (its own, or the automatic one). */
    float detectorDb (int band) const noexcept;
    float thresholdDb (int band) const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    double fs = 48000.0;
    bool spectralOn = false;
};

} // namespace stg
