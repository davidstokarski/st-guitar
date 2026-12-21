#include "Rack.h"

namespace stg
{

// Stubs of the foundation: each unit passes the sound on. `build/fx` builds them (see Rack.h).

void Compressor::prepare (double sampleRate) { fs = sampleRate; reset(); }
void Compressor::reset() noexcept { reduction.store (0.0f, std::memory_order_relaxed); }
void Compressor::process (float* const*, int, const CompParams&) noexcept {}

void Delay::prepare (double sampleRate) { fs = sampleRate; reset(); }
void Delay::reset() noexcept {}
void Delay::process (float* const*, int, const DelayParams&) noexcept {}

void Reverb::prepare (double sampleRate) { fs = sampleRate; reset(); }
void Reverb::reset() noexcept {}
void Reverb::process (float* const*, int, const ReverbParams&) noexcept {}

} // namespace stg
