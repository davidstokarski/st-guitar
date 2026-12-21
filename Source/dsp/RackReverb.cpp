#include "Rack.h"

namespace stg
{

using namespace st::dsp;
using fx::blockCoeff;

namespace
{
    constexpr float kReverbLevel = 0.75f;               // as loud as the guitar it comes from at 100 %
    constexpr float kLowCutHz = 110.0f;                 // the lows of a guitar make a reverb muddy
}

float Reverb::dampingHz (float damping) noexcept { return 16000.0f * std::pow (3000.0f / 16000.0f, juce::jlimit (0.0f, 10.0f, damping) * 0.1f); }

void Reverb::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    insert.prepare (fs);
    engine.prepare (fs, fs > 150000.0 ? 4 : fs > 75000.0 ? 2 : 1, kMaxChunk);      // the room itself always runs at 44.1 / 48 kHz
    low.prepare (fs, true);
    high.prepare (fs, false);
    wood.prepare (2);
    reset();
}

void Reverb::reset() noexcept
{
    insert.reset();
    engine.reset();
    low.reset();
    high.reset();
    wood.reset();
    woodDb = 0.0f;
}

void Reverb::process (float* const* x, int n, const ReverbParams& p) noexcept
{
    if (! insert.begin (p.on, p.mix)) return;
    const bool room = p.type == ReverbType::room;
    const float size = juce::jlimit (0.0f, 1.0f, p.size * 0.1f), damping = juce::jlimit (0.0f, 1.0f, p.damping * 0.1f);
    st::dsp::Reverb::Params r;
    r.type = room ? st::dsp::Reverb::Type::room : p.type == ReverbType::plate ? st::dsp::Reverb::Type::plate : st::dsp::Reverb::Type::hall;
    r.decaySeconds = p.decaySeconds;
    r.predelayMs = p.preDelayMs;
    r.size = room ? 0.3f + 0.6f * size : p.type == ReverbType::hall ? 0.7f + 0.5f * (size - 0.5f) : 0.5f + 0.6f * (size - 0.5f);
    r.tone = juce::jlimit (-1.0f, 1.0f, 0.5f - 1.2f * damping - (room ? 0.35f : 0.0f));         // the default (4.4) is neutral
    r.width = 1.0f;
    r.modulation = p.type == ReverbType::plate ? 0.25f : 0.5f;                     // enough that no single tone rings on
    engine.setParams (r);
    const float woodGoal = room ? 3.0f : 0.0f;
    if (insert.justStarted())
    {
        // nothing is left in it: a start with other settings than before must not glide there
        if (r.type != last.type || ! juce::exactlyEqual (r.size, last.size) || ! juce::exactlyEqual (r.predelayMs, last.predelayMs) || ! juce::exactlyEqual (r.decaySeconds, last.decaySeconds)) engine.reset();
        low.reset();
        high.reset();
        wood.reset();
        woodDb = -1.0f;
    }
    last = r;

    float inL[kMaxChunk], inR[kMaxChunk], l[kMaxChunk], q[kMaxChunk];
    insert.send (x, inL, inR, n);
    engine.process (inL, inR, l, q, n);
    if (! juce::exactlyEqual (woodDb, woodGoal))
    {
        woodDb = woodDb < 0.0f ? woodGoal : woodDb + blockCoeff (40.0, fs, n) * (woodGoal - woodDb);
        if (std::abs (woodDb - woodGoal) < 0.01f) woodDb = woodGoal;
        wood.setParameters (BiquadType::peak, fs, 300.0, 0.6, (double) woodDb);
    }
    if (woodDb > 0.0f) { wood.process (l, n, 0); wood.process (q, n, 1); }
    low.process (l, q, n, kLowCutHz);
    high.process (l, q, n, dampingHz (p.damping));
    for (int i = 0; i < n; ++i) { l[i] *= kReverbLevel; q[i] *= kReverbLevel; }
    insert.finish (x, l, q, n, (int) ((0.35 + 0.001 * (double) p.preDelayMs) * fs));
}

} // namespace stg
