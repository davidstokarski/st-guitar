#include "TapTools.h"
#include "Shared.h"

namespace stg
{

using namespace st::dsp;

void PickDetector::prepare (double fs, double deafSeconds) noexcept
{
    static constexpr double corners[] { 1200.0, 4000.0 };                   // the body of the pick, and its click over a ringing chord
    static constexpr float over[] { 1.6f, 1.4f };                           // an attack's highs against those before, per band
    const auto share = [fs] (double corner) { const double t = std::tan (kPi * corner / fs); return t / (1.0 + t); };
    g = pair (share (corners[0]), share (corners[1]));
    for (size_t b = 0; b < bands.size(); ++b) bands[b].ratio = over[b];
    binLength = juce::jmax (1, juce::roundToInt (0.00025 * fs));
    pause = (int) (0.035 * fs);
    start = deafSeconds > 0.0 ? pause - (int) (deafSeconds * fs) : longAgo;
    reset();
}

void PickDetector::reset() noexcept
{
    state.fill (pair (0.0));
    for (auto& b : bands)
    {
        b.bins.fill (0.0f);
        b.peak = b.most = 0.0f;
    }
    inBin = bin = 0;
    since = start;
}

/** How long ago what has just been heard began to rise: a soft pick is heard late. */
int PickDetector::began() const noexcept
{
    const auto& b = bands[0];
    const auto back = [&] (int k) { return b.bins[(size_t) ((bin - 1 - k + 2 * numBins) % numBins)]; };
    const float before = 1.2f * back (25);
    int k = 0;
    while (k < 24 && back (k) > 0.35f * b.peak && back (k) > before) ++k;
    return k * binLength;
}

void PickDetector::endBin() noexcept
{
    inBin = 0;
    for (auto& b : bands)
    {
        b.bins[(size_t) bin] = b.peak;
        b.peak = 0.0f;
        b.most = *std::max_element (b.bins.begin(), b.bins.end());
    }
    for (auto& s : state) s = pair (flushDenormal (first (s)), flushDenormal (second (s)));
    bin = (bin + 1) % numBins;
}

//==============================================================================
SincTable::SincTable (int numPhases) : phases (numPhases), rows ((size_t) numPhases + 1)
{
    for (int p = 0; p <= phases; ++p)
    {
        const double at = (double) p / phases;
        double sum = 0.0;
        std::array<double, taps> h {};
        for (int k = 0; k < taps; ++k)
        {
            const double t = (double) (k - (taps / 2 - 1)) - at, w = std::cos (0.5 * kPi * t / (0.5 * taps + 0.02));
            const double sinc = std::abs (t) < 1.0e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t);
            h[(size_t) k] = std::abs (t) < 0.5 * taps ? sinc * w * w : 0.0;
            sum += h[(size_t) k];
        }
        for (size_t k = 0; k < taps; ++k) rows[(size_t) p][k] = (float) (h[k] / sum);
    }
}

std::shared_ptr<const SincTable> SincTable::shared (int phases)
{
    static Shared<int, SincTable> all;
    return all.get (phases, [phases] { return std::make_shared<const SincTable> (phases); });
}

} // namespace stg
