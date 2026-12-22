#include "Amps.h"

namespace stg
{

void Amps::prepare (double sampleRate, int maxBlock)
{
    for (int m = 0; m < (int) AmpModel::count; ++m) with (*this, (AmpModel) m, [=] (auto& head) { head.prepare (sampleRate, maxBlock); });
    for (auto& o : other) o.assign ((size_t) juce::jmax (1, maxBlock), 0.0f);
    fadeStep = (float) (1.0 / juce::jmax (1.0, sampleRate * 0.012));
    reset();
}

void Amps::reset() noexcept
{
    for (int m = 0; m < (int) AmpModel::count; ++m) restart ((AmpModel) m);
    fade = 0.0f;
    fresh = true;
}

void Amps::restart (AmpModel m) noexcept
{
    with (*this, m, [] (auto& head) { head.reset(); });
}

void Amps::run (AmpModel m, float* const* x, int n, const AmpParams& p) noexcept
{
    with (*this, m, [&] (auto& head) { head.process (x, n, p); });
}

void Amps::process (float* const* x, int n, const AmpParams& p) noexcept
{
    auto now = playing.load (std::memory_order_relaxed);
    if (fresh)
    {
        fresh = false;
        next = now = p.model;
        playing.store (now, std::memory_order_relaxed);
    }
    if (next == now && p.model != now)
    {
        next = p.model;
        fade = 0.0f;
        restart (next);
    }
    if (next == now) { run (now, x, n, p); return; }

    n = juce::jmin (n, (int) other[0].size());
    float* y[2] { other[0].data(), other[1].data() };
    std::copy_n (x[0], n, y[0]);
    std::copy_n (x[1], n, y[1]);
    run (now, x, n, p);
    run (next, y, n, p);
    for (int i = 0; i < n; ++i)
    {
        fade = juce::jmin (1.0f, fade + fadeStep);
        const float s = fade * fade * (3.0f - 2.0f * fade);
        x[0][i] += s * (y[0][i] - x[0][i]);
        x[1][i] += s * (y[1][i] - x[1][i]);
    }
    if (fade >= 1.0f) playing.store (next, std::memory_order_relaxed);
}

} // namespace stg
