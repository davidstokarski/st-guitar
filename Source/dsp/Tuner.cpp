#include "Tuner.h"

namespace stg
{

// Stub of the foundation: reads nothing. `build/fx` ports the tuner (see Tuner.h).

void Tuner::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void Tuner::reset() noexcept
{
    note.store (-1, std::memory_order_relaxed);
    cents.store (0.0f, std::memory_order_relaxed);
}

void Tuner::process (const float* const*, int, float) noexcept {}

} // namespace stg
