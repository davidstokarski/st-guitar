#include "Doubler.h"

namespace stg
{

// Stub of the foundation: passes the sound on. `build/fx` builds it (see Doubler.h).

void Doubler::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void Doubler::reset() noexcept {}

void Doubler::process (float* const*, int, const DoublerParams&) noexcept {}

} // namespace stg
