#include "Drive.h"

namespace stg
{

// Stub of the foundation: passes the sound on untouched. `build/amp` makes it the pedal (see Drive.h).

void Drive::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    maxBlockSize = maxBlock;
    reset();
}

void Drive::reset() noexcept {}

void Drive::process (float* const*, int, const DriveParams&) noexcept {}

} // namespace stg
