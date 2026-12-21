#include "Room.h"

namespace stg
{

namespace
{
    /** How loud the room comes back: a send at 0 dB gives a room about 5 dB under the mic. */
    constexpr float returnGain = 0.5f;
}

void Room::prepare (double sampleRate)
{
    fs = sampleRate;
    const int factor = fs > 150000.0 ? 4 : fs > 75000.0 ? 2 : 1;        // the core at 44.1 or 48 kHz
    reverb.prepare (fs, factor, kMaxChunk);
    st::dsp::Reverb::Params p;
    p.type = st::dsp::Reverb::Type::room;                                // dense early reflections, a short smooth tail
    p.decaySeconds = decaySeconds;
    p.size = 0.28f;
    p.predelayMs = 1.5f;
    p.tone = -0.2f;
    p.width = 1.0f;
    p.modulation = 0.15f;
    reverb.setParams (p);
    reset();
}

void Room::reset() noexcept
{
    reverb.reset();
}

void Room::process (const float* const* send, float* const* out, int n) noexcept
{
    if (reverb.isSilent())
    {
        float any = 0.0f;
        for (int i = 0; i < n; ++i) any += std::abs (send[0][i]) + std::abs (send[1][i]);
        if (any <= 0.0f) return;                                         // rung out, nothing comes in: nothing to do
    }
    reverb.process (send[0], send[1], wet[0], wet[1], n);
    for (int i = 0; i < n; ++i)
    {
        out[0][i] += returnGain * wet[0][i];
        out[1][i] += returnGain * wet[1][i];
    }
}

} // namespace stg
