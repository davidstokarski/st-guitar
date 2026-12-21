#include "Gate.h"

namespace stg
{

// Stub of the foundation: passes the sound on untouched. `build/fx` makes it a gate (see Gate.h).

void Gate::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void Gate::reset() noexcept
{
    open.store (1.0f, std::memory_order_relaxed);
}

void Gate::process (float* const*, int, const GateParams&) noexcept
{
}

} // namespace stg
