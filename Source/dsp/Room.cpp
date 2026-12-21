#include "Room.h"

namespace stg
{

// Stub of the foundation: no room yet. `build/cab` builds it (see Room.h).

void Room::prepare (double sampleRate)
{
    fs = sampleRate;
    reset();
}

void Room::reset() noexcept {}

void Room::process (const float* const*, float* const*, int) noexcept {}

} // namespace stg
