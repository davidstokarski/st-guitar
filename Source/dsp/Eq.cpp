#include "Eq.h"

namespace stg
{

// Stub of the foundation: passes the sound on; the display maths already answer (the analog design of each band).
// `build/fx` ports the engine (see Eq.h).

struct Eq::Impl {};

Eq::Eq() : impl (std::make_unique<Impl>()) {}
Eq::~Eq() = default;

void Eq::prepare (double sampleRate, bool spectral)
{
    fs = sampleRate;
    spectralOn = spectral;
    reset();
}

int Eq::latencySamples() const noexcept { return 0; }

void Eq::reset() noexcept {}

void Eq::process (float* const*, int, const EqParams&) noexcept {}

float Eq::bandDb (const BandParams& b, float dynDb, double, float hz) noexcept
{
    st::dsp::EqBandSpec spec;
    spec.shape = b.shape;
    spec.freq = b.freq;
    spec.gainDb = b.gain + dynDb;
    spec.q = b.q;
    spec.order = slopeToOrder (b.slope);
    return (float) st::dsp::eq::designAnalog (spec).magnitudeDb (hz);
}

float Eq::dynamicDb (int) const noexcept { return 0.0f; }
float Eq::spectralDb (int, float) const noexcept { return 0.0f; }
float Eq::detectorDb (int) const noexcept { return -100.0f; }
float Eq::thresholdDb (int) const noexcept { return -30.0f; }

} // namespace stg
