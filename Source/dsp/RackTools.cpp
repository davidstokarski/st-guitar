#include "RackTools.h"

namespace stg::fx
{

using namespace st::dsp;

//==============================================================================
void Cut::prepare (double sampleRate, bool isLowCut, double quality) noexcept
{
    fs = sampleRate;
    lowCut = isLowCut;
    k = 1.0 / quality;
    reset();
}

void Cut::reset() noexcept
{
    corner = -1.0;
    for (int c = 0; c < 2; ++c) s1[c] = s2[c] = 0.0;
}

void Cut::design() noexcept
{
    const double g = std::tan (kPi * juce::jmin (std::exp2 (corner), 0.45 * fs) / fs);
    a1 = 1.0 / (1.0 + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

void Cut::process (float* l, float* r, int n, float hz) noexcept
{
    const double goal = std::log2 (juce::jlimit (10.0, 24000.0, (double) hz));
    if (corner < 0.0) { corner = goal; design(); }
    else if (! juce::exactlyEqual (corner, goal))
    {
        corner += (double) blockCoeff (12.0, fs, n) * (goal - corner);
        if (std::abs (goal - corner) < 0.002) corner = goal;
        design();
    }
    // both channels at once
    const Double2 g1 = pair (a1), g2 = pair (a2), g3 = pair (a3), two = pair (2.0);
    Double2 p = pair (s1[0], s1[1]), q = pair (s2[0], s2[1]);
    const auto run = [&] (auto tap)
    {
        for (int i = 0; i < n; ++i)
        {
            const Double2 v0 = pair (l[i], r != nullptr ? r[i] : 0.0f), v3 = v0 - q;
            const Double2 v1 = g1 * p + g2 * v3, v2 = q + g2 * p + g3 * v3;
            p = two * v1 - p;
            q = two * v2 - q;
            const Double2 y = tap (v0, v1, v2);
            l[i] = (float) first (y);
            if (r != nullptr) r[i] = (float) second (y);
        }
    };
    const Double2 damping = pair (k);
    if (lowCut) run ([damping] (Double2 v0, Double2 v1, Double2 v2) { return v0 - damping * v1 - v2; });
    else        run ([] (Double2, Double2, Double2 v2) { return v2; });
    s1[0] = flushDenormal (first (p));
    s1[1] = flushDenormal (second (p));
    s2[0] = flushDenormal (first (q));
    s2[1] = flushDenormal (second (q));
}

//==============================================================================
void EchoLine::prepare (int maximum)
{
    size = maximum + 16;                                 // no power of two: seconds at 192 kHz are megabytes
    for (auto& d : data) d.assign ((size_t) (size + kBehind), 0.0f);
    pos = filled = 0;
}

//==============================================================================
void Insert::prepare (double sampleRate) noexcept
{
    sending.prepare (sampleRate, 10.0);
    dry.prepare (sampleRate, 25.0);
    wet.prepare (sampleRate, 25.0);
    reset();
}

void Insert::reset() noexcept
{
    sending.setCurrentAndTarget (0.0f);
    dry.setCurrentAndTarget (1.0f);
    wet.setCurrentAndTarget (0.0f);
    running = active = starts = open = false;
    quiet = 0;
}

bool Insert::begin (bool on, float mix, bool holds) noexcept
{
    const bool atOnce = std::exchange (open, false);
    active = on && mix > 0.0005f;
    starts = active && ! running;
    if (! active && ! running) return false;
    const float level = juce::jmin (1.0f, 2.0f * mix);
    if (starts) { running = true; wet.setCurrentAndTarget (level); }
    // switched off, the effect keeps its level and rings out; only the mix turns it down
    if (on) wet.setTarget (active ? level : 0.0f);
    dry.setTarget (active && ! holds ? juce::jmin (1.0f, 2.0f - 2.0f * mix) : 1.0f);
    sending.setTarget (active ? 1.0f : 0.0f);
    if (atOnce) for (auto* s : { &sending, &dry }) s->setCurrentAndTarget (s->getTarget());
    return true;
}

void Insert::send (const float* const* x, float* l, float* r, int n) noexcept
{
    if (! sending.isSmoothing())
    {
        const float g = sending.getCurrent();
        for (int i = 0; i < n; ++i) { l[i] = g * x[0][i]; r[i] = g * x[1][i]; }
        return;
    }
    for (int i = 0; i < n; ++i)
    {
        const float g = sending.getNext();
        l[i] = g * x[0][i];
        r[i] = g * x[1][i];
    }
}

void Insert::finish (float* const* x, const float* l, const float* r, int n, int hold, float loudest) noexcept
{
    const float peak = loudest >= 0.0f ? loudest : juce::jmax (peakOf (l, n), peakOf (r, n));
    quiet = ! active && sending.getCurrent() <= 0.0f && peak < 1.0e-5f ? quiet + n : 0;
    if (dry.isSmoothing() || wet.isSmoothing())
        for (int i = 0; i < n; ++i)
        {
            const float d = dry.getNext(), w = wet.getNext();
            x[0][i] = d * x[0][i] + w * l[i];
            x[1][i] = d * x[1][i] + w * r[i];
        }
    else
    {
        const float d = dry.getCurrent(), w = wet.getCurrent();
        for (int i = 0; i < n; ++i)
        {
            x[0][i] = d * x[0][i] + w * l[i];
            x[1][i] = d * x[1][i] + w * r[i];
        }
    }
    if (quiet > hold && ! dry.isSmoothing()) { running = false; quiet = 0; }
}

} // namespace stg::fx
