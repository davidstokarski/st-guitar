#include "Rack.h"

namespace stg
{

using namespace st::dsp;
using fx::blockCoeff;
using fx::peakOf;

namespace
{
    constexpr float kReverbLevel = 0.75f;               // as loud as the guitar it comes from at 100 %
    constexpr float kLowCutHz = 110.0f;                 // the lows of a guitar make a reverb muddy
    constexpr double kTypeMs = 30.0;                    // from one type to another
    constexpr float kSilence = 1.0e-6f, kGone = 1.0e-5f;       // -120 dB goes in, -100 dB comes out: nobody hears it any more
}

float Reverb::dampingHz (float damping) noexcept { return 16000.0f * std::pow (3000.0f / 16000.0f, juce::jlimit (0.0f, 10.0f, damping) * 0.1f); }

float Reverb::lowCutHz (float low) noexcept { return kLowCutHz * std::pow (40.0f / kLowCutHz, (juce::jlimit (0.0f, 10.0f, low) - 5.0f) * 0.2f); }

Reverb::Space Reverb::spaceOf (ReverbType t) noexcept
{
    switch (t)
    {
        case ReverbType::cloud: case ReverbType::shimmer: return cloud;
        case ReverbType::spring: return springs;
        case ReverbType::room: case ReverbType::hall: case ReverbType::plate: case ReverbType::count: default: return rooms;
    }
}

double Reverb::tailSeconds (const ReverbParams& p) noexcept
{
    double tail = 1.5 * (double) p.decaySeconds;
    if (canHold (p.type))
    {
        // the diffusers come on top, the lows may outlast the rest, and so do the octaves: each climbs through the whole space again
        const double lows = 1.0 + 0.07 * juce::jmax (0.0, (double) p.low - 5.0);
        tail = 0.4 + 1.25 * lows * juce::jmax ((double) Cloud::kLeastDecay, (double) p.decaySeconds);
        if (p.type == ReverbType::shimmer && p.shimmer > 0.0f) tail += 0.4 + (double) p.shimmer * (0.3 + 0.03 * (double) p.decaySeconds);
    }
    return 0.001 * (double) p.preDelayMs + tail;
}

void Reverb::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    insert.prepare (fs);
    ducker.prepare (fs);
    engine.prepare (fs, space::innerRateFactor (fs), kMaxChunk);
    mist.prepare (fs);
    tank.prepare (fs);
    low.prepare (fs, true);
    high.prepare (fs, false);
    wood.prepare (2);
    reset();
}

void Reverb::reset() noexcept
{
    insert.reset();
    ducker.reset();
    engine.reset();
    mist.reset();
    tank.reset();
    low.reset();
    high.reset();
    wood.reset();
    woodDb = 0.0f;
    voices = {};
    wasOn = true;
    idle();
}

void Reverb::idle() noexcept
{
    held = false;
    ducking.store (0.0f, std::memory_order_relaxed);
    holding.store (false, std::memory_order_relaxed);
}

//==============================================================================
int Reverb::waitFor (Space s, const ReverbParams& p) const noexcept
{
    return (int) (((s == cloud ? Cloud::kLongestWay : 0.35) + 0.001 * (double) p.preDelayMs) * fs);
}

bool Reverb::feed (Space s, const float* const* in, float* const* out, int n, const ReverbParams& p) noexcept
{
    auto& v = voices[(size_t) s];
    const bool plays = spaceOf (p.type) == s;
    if (! plays && ! v.runs) { v.gate = 0.0f; return false; }
    const float goal = plays ? 1.0f : 0.0f, step = (float) (1.0 / (0.001 * kTypeMs * fs));
    if (juce::exactlyEqual (v.gate, goal))
        for (int c = 0; c < 2; ++c) { if (plays) std::copy_n (in[c], n, out[c]); else std::fill_n (out[c], n, 0.0f); }
    else
        for (int i = 0; i < n; ++i)
        {
            v.gate = plays ? juce::jmin (1.0f, v.gate + step) : juce::jmax (0.0f, v.gate - step);
            out[0][i] = v.gate * in[0][i];
            out[1][i] = v.gate * in[1][i];
        }
    return true;
}

void Reverb::rest (Space s, const float* const* in, const float* const* out, int n, const ReverbParams& p) noexcept
{
    auto& v = voices[(size_t) s];
    v.quiet = peakOf (in, n) < kSilence && peakOf (out, n) < kGone ? v.quiet + n : 0;
    // (the rooms know themselves when there is nothing to do)
    if (v.quiet > waitFor (s, p) && (s != rooms || spaceOf (p.type) != rooms)) v.runs = false;
}

void Reverb::playRooms (const float* const* in, float* const* out, int n, const ReverbParams& p, bool starts) noexcept
{
    const bool plays = spaceOf (p.type) == rooms;
    const float size = juce::jlimit (0.0f, 1.0f, p.size * 0.1f), damping = juce::jlimit (0.0f, 1.0f, p.damping * 0.1f);
    st::dsp::Reverb::Params r;
    r.type = ! plays ? last.type : p.type == ReverbType::room ? st::dsp::Reverb::Type::room : p.type == ReverbType::plate ? st::dsp::Reverb::Type::plate : st::dsp::Reverb::Type::hall;
    const bool room = r.type == st::dsp::Reverb::Type::room, plate = r.type == st::dsp::Reverb::Type::plate;
    r.decaySeconds = p.decaySeconds;
    r.predelayMs = p.preDelayMs;
    r.size = room ? 0.3f + 0.6f * size : ! plate ? 0.7f + 0.5f * (size - 0.5f) : 0.5f + 0.6f * (size - 0.5f);
    r.tone = juce::jlimit (-1.0f, 1.0f, 0.5f - 1.2f * damping - (room ? 0.35f : 0.0f));         // the default (4.4) is neutral
    r.width = 1.0f;
    // the default (4): enough that no single tone rings on; in Room and Hall that is half of what there is, and 10 is all of it
    r.modulation = juce::jlimit (0.0f, 1.0f, plate ? 0.0625f * p.mod : p.mod <= 4.0f ? 0.125f * p.mod : 0.5f + (p.mod - 4.0f) / 12.0f);
    engine.setParams (r);
    const float woodGoal = room ? 3.0f : 0.0f;
    if (starts)
    {
        // nothing is left in it: a start with other settings than before must not glide there
        if (r.type != last.type || ! juce::exactlyEqual (r.size, last.size) || ! juce::exactlyEqual (r.predelayMs, last.predelayMs) || ! juce::exactlyEqual (r.decaySeconds, last.decaySeconds)) engine.reset();
        wood.reset();
        woodDb = -1.0f;
    }
    last = r;

    engine.process (in[0], in[1], out[0], out[1], n);
    if (! juce::exactlyEqual (woodDb, woodGoal))
    {
        woodDb = woodDb < 0.0f ? woodGoal : woodDb + blockCoeff (40.0, fs, n) * (woodGoal - woodDb);
        if (std::abs (woodDb - woodGoal) < 0.01f) woodDb = woodGoal;
        wood.setParameters (BiquadType::peak, fs, 300.0, 0.6, (double) woodDb);
    }
    if (woodDb > 0.0f) { wood.process (out[0], n, 0); wood.process (out[1], n, 1); }
}

void Reverb::process (float* const* x, int n, const ReverbParams& p) noexcept
{
    if (! insert.begin (p.on, p.mix, held)) { idle(); return; }
    if (insert.justStarted())
    {
        voices = {};
        voices[(size_t) spaceOf (p.type)].gate = 1.0f;
        low.reset();
        high.reset();
        ducker.snap (p.playing, p.duck);
    }
    const bool pressed = (again.load (std::memory_order_relaxed) && again.exchange (false, std::memory_order_relaxed)) || ! wasOn;
    wasOn = p.hold;
    if (! p.hold || ! p.on || ! canHold (p.type) || insert.justStarted()) held = false;
    else if (pressed) held = voices[cloud].runs;
    holding.store (held, std::memory_order_relaxed);

    float sent[2][kMaxChunk], given[2][kMaxChunk], got[2][kMaxChunk], l[kMaxChunk], q[kMaxChunk];
    float* const in[2] { given[0], given[1] };
    float* const out[2] { got[0], got[1] };
    float* const wet[2] { l, q };
    const float* const from[2] { sent[0], sent[1] };
    insert.send (x, sent[0], sent[1], n);
    int wait = 0;
    // a space that rests wakes up when there is something to hear; the rooms look after that themselves
    const auto wakes = [&] (Space s)
    {
        auto& v = voices[(size_t) s];
        if (v.runs || (s != rooms && peakOf (in, n) < kSilence)) return false;
        v.runs = true;
        v.quiet = 0;
        return true;
    };

    std::fill_n (l, n, 0.0f);
    std::fill_n (q, n, 0.0f);
    bool cuts = false;
    if (feed (rooms, from, in, n, p))
    {
        playRooms (in, wet, n, p, wakes (rooms));
        rest (rooms, in, wet, n, p);
        wait = waitFor (rooms, p);
        cuts = true;
    }
    if (feed (springs, from, in, n, p))
    {
        if (wakes (springs)) tank.reset();
        if (voices[springs].runs)
        {
            tank.process (in[0], in[1], out[0], out[1], n, { p.preDelayMs, p.decaySeconds, p.size, p.damping, p.low, p.mod, p.dwell });
            rest (springs, in, out, n, p);
            for (int i = 0; i < n; ++i) { l[i] += got[0][i]; q[i] += got[1][i]; }
        }
        wait = juce::jmax (wait, waitFor (springs, p));
        cuts = true;
    }
    if (cuts)
    {
        low.process (l, q, n, lowCutHz (p.low));
        high.process (l, q, n, dampingHz (p.damping));
        for (int i = 0; i < n; ++i) { l[i] *= kReverbLevel; q[i] *= kReverbLevel; }
    }
    if (feed (cloud, from, in, n, p))
    {
        if (wakes (cloud)) mist.reset();
        if (voices[cloud].runs)
        {
            mist.process (in[0], in[1], out[0], out[1], n, { p.preDelayMs, p.decaySeconds, p.size, p.diffusion, p.mod, p.low, p.damping,
                                                             p.type == ReverbType::shimmer ? p.shimmer : 0.0f, held });
            rest (cloud, in, out, n, p);
            for (int i = 0; i < n; ++i) { l[i] += got[0][i]; q[i] += got[1][i]; }
        }
        wait = juce::jmax (wait, waitFor (cloud, p));
    }

    // ducked, the space is only turned down: whether it still rings is asked before
    const float loudest = peakOf (wet, n), decay = held ? 12.0f : p.decaySeconds;
    ducker.process (l, q, n, p.duck, p.playing, juce::jlimit (150.0f, 200.0f, 75.0f * decay), juce::jlimit (60.0f, 220.0f, 60.0f * decay));
    ducking.store (p.on ? ducker.reduction() : 0.0f, std::memory_order_relaxed);
    insert.finish (x, l, q, n, wait, loudest);
}

} // namespace stg
