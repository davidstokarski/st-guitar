#pragma once
#include "Settings.h"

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

    static CabDesignInput from (const MicParams& m) noexcept { return { m.cab, m.speaker, m.model, m.position, m.distanceCm }; }
    JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")
    bool operator== (const CabDesignInput&) const = default;
    JUCE_END_IGNORE_WARNINGS_GCC_LIKE
};

/** Designs the impulse response of one side, on ST AG's MicDesigner approach: a magnitude curve on a log grid (the speaker's
    resonance, cone breakup and roll-off; the mic's response; the cap brighter, the cone edge darker; close = proximity bass
    for directional mics, far = less bass and more early reflections), made minimum phase, plus the arrival delay by distance
    (so two mics really comb when mixed, and Phase matters).

    Never on the audio thread: Cab runs designs on a worker thread. Owner: `build/cab`. */
class CabDesign
{
public:
    /** The response in dB at a frequency (without the arrival delay), for displays and tests. Any thread, no allocation. */
    static float magnitudeDb (const CabDesignInput&, float hz) noexcept;
    /** Time from the speaker to the mic. */
    static float arrivalSeconds (float distanceCm) noexcept { return distanceCm * 0.01f / 343.0f; }
    /** The impulse response at a sample rate, at most maxLength samples, arrival delay included. Allocates. */
    static std::vector<float> design (const CabDesignInput&, double sampleRate, int maxLength);
};

} // namespace stg
