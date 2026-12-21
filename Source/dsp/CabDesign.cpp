#include "CabDesign.h"

namespace stg
{

// Stub of the foundation: a flat response, an impulse at the arrival time. `build/cab` designs the real thing (see CabDesign.h).

float CabDesign::magnitudeDb (const CabDesignInput&, float) noexcept
{
    return 0.0f;
}

std::vector<float> CabDesign::design (const CabDesignInput& in, double sampleRate, int maxLength)
{
    std::vector<float> ir ((size_t) juce::jmax (1, maxLength), 0.0f);
    const int at = juce::jlimit (0, (int) ir.size() - 1, juce::roundToInt (arrivalSeconds (in.distanceCm) * sampleRate));
    ir[(size_t) at] = 1.0f;
    return ir;
}

} // namespace stg
