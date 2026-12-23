#pragma once
#include "Settings.h"
#include <complex>

namespace stg
{

/** What a side's impulse response is designed from. */
struct CabDesignInput
{
    CabModel cab = CabModel::modern4x12;
    int speaker = 0;                                            // 0..3
    MicModel mic = MicModel::dynamic57;
    float position = 0.22f;                                     // 0 = cap centre .. 1 = cone edge
    float distanceCm = 2.0f;
    AmpModel head = AmpModel::count;                            // the head in front of it; count = the cab by itself

    static CabDesignInput from (const MicParams& m, AmpModel head) noexcept { return { m.cab, m.speaker, m.model, m.position, m.distanceCm, head }; }
    JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")
    bool operator== (const CabDesignInput&) const = default;
    JUCE_END_IGNORE_WARNINGS_GCC_LIKE
};

/** Designs the impulse response of one side, on ST AG's MicDesigner approach: a magnitude curve on a log grid (the speaker's
    resonance, cone breakup and roll-off; the mic's response; the cap brighter, the cone edge darker; close = proximity bass
    for directional mics, far = less bass and more early reflections), in phase with every other design: whatever the mic, its
    place and distance, the direct sound starts at the same moment (`leadSeconds`) and the same way round, and the phase in
    the mids and highs is one that all share. So two mics add up instead of combing, and the image stays where they are panned.

    Every design is scaled to the same loudness (weighted by the spectrum of a guitar amp as the ear hears it, see
    loudnessWeight), so another mic, place or distance changes the tone, not the level (a little softer from afar).

    Never on the audio thread: Cab runs designs on a worker thread. Owner: `build/cab`. */
class CabDesign
{
public:
    /** The response in dB at a frequency for displays and tests: the direct sound with its early
        reflections and the loudness scaling. Any thread, no allocation. */
    static float magnitudeDb (const CabDesignInput&, float hz) noexcept;
    /** How a head and a cab meet (dB, part of the design): a head drives a speaker in its own way, and each pair is balanced
        with the EQ's defaults as one sound (its own cab brings most of what a head needs, so little is left to do there). The mics, the loudness scaling and files know nothing of it. */
    static float headDb (AmpModel, CabModel, float hz) noexcept;
    /** When the direct sound of every design and every aligned file starts: as if all mics were 10 cm from the speaker. */
    static constexpr float leadSeconds = 0.0003f;
    /** The impulse response at a sample rate, at most maxLength samples. Allocates. */
    static std::vector<float> design (const CabDesignInput&, double sampleRate, int maxLength);

    /** How long a designed response is: the reflections are in, the cab has rung out. */
    static constexpr double responseSeconds = 0.12;
    /** Loudness weight of a frequency, per octave (linear power): the spectrum of a guitar amp as the ear hears it. Designs
        and files are scaled to the same weighted loudness. */
    static float loudnessWeight (float hz) noexcept;
    /** The gain (dB) that brings a design to that loudness. Any thread, no allocation. */
    static float levelDb (const CabDesignInput&) noexcept;
};

/** What CabDesign::design does, kept by the cab's worker: no allocation after prepare. Not for the audio thread (a design
    takes about a millisecond at 48 kHz). */
class CabDesigner
{
public:
    CabDesigner();
    ~CabDesigner();

    /** Allocates. `length`: of the responses, in samples. */
    void prepare (double sampleRate, int length);
    int getLength() const noexcept { return length; }

    /** Writes getLength() samples. */
    void design (const CabDesignInput&, float* ir);

    /** Scales an impulse response (a file's, already at this rate) to the loudness of the designs. Allocates. */
    void normalise (float* ir, int n) const;

    /** Brings a file's response (already at this rate, n samples in room for `capacity`) in line with the designs: its direct
        sound starts at leadSeconds and points the same way. Silence in front goes, reversed polarity is turned round; a file
        that rings before its sound (linear phase) becomes minimum phase, its tone unchanged. Returns the new length. Allocates. */
    int align (float* ir, int n, int capacity);

private:
    void minimumPhase();
    void makeReferences();
    using Cpx = std::complex<float>;
    double fs = 48000.0, refRate = 192000.0;
    int length = 0, size = 0, bins = 0, refSize = 0, refBins = 0;
    std::unique_ptr<juce::dsp::FFT> fft, refFft;
    std::vector<float> work, fadeOut, curve, gridHz, binPart, logMag, phase, shared, wanted;
    /** What stands for a cab: the curve all mics in front of it are measured against, and its phase against the first cab's. */
    struct Reference { std::vector<float> curve, phase; };
    std::array<Reference, (size_t) CabModel::count> references;
    std::vector<int> binAt;
    std::vector<double> refAt;
    std::vector<Cpx> spectrum, lows, lowsWanted;
};

} // namespace stg
