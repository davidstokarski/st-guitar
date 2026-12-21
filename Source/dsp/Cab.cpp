#include "Cab.h"

namespace stg
{

// Stub of the foundation: each side is the amp's output (mono) with its level, phase, pan and room send, no cab sound yet.
// `build/cab` designs and convolves (see Cab.h).

Cab::Cab() = default;
Cab::~Cab() = default;

void Cab::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void Cab::reset() noexcept
{
    rms.fill (0.0f);
}

void Cab::setImpulseResponse (int side, std::shared_ptr<const ImpulseResponse> ir)
{
    files[(size_t) juce::jlimit (0, 1, side)] = std::move (ir);
}

std::shared_ptr<const ImpulseResponse> Cab::getImpulseResponse (int side) const
{
    return files[(size_t) juce::jlimit (0, 1, side)];
}

void Cab::process (float* const* x, int n, const CabParams& p, float* const* roomSend) noexcept
{
    float mono[kMaxChunk];
    for (int i = 0; i < n; ++i) mono[i] = 0.5f * (x[0][i] + x[1][i]);
    std::fill_n (x[0], n, 0.0f);
    std::fill_n (x[1], n, 0.0f);
    std::fill_n (roomSend[0], n, 0.0f);
    std::fill_n (roomSend[1], n, 0.0f);

    for (int side = 0; side < limits::numSides; ++side)
    {
        const auto& m = p.mics[(size_t) side];
        if (! m.on) { rms[(size_t) side] = 0.0f; continue; }
        const float g = st::dsp::dbToGain (m.levelDb) * (m.phase ? -1.0f : 1.0f);
        const float angle = (juce::jlimit (-1.0f, 1.0f, m.pan) + 1.0f) * 0.25f * juce::MathConstants<float>::pi;
        const float gl = std::cos (angle), gr = std::sin (angle);
        const float send = m.roomOn ? st::dsp::dbToGain (m.roomDb) : 0.0f;
        float sum = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float s = mono[i] * g;
            sum += s * s;
            x[0][i] += s * gl;
            x[1][i] += s * gr;
            roomSend[0][i] += s * gl * send;
            roomSend[1][i] += s * gr * send;
        }
        rms[(size_t) side] = n > 0 ? std::sqrt (sum / (float) n) : 0.0f;
    }
}

} // namespace stg
