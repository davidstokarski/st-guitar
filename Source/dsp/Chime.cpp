#include "Chime.h"

namespace stg
{

namespace
{
    constexpr double kVolumePot = 500.0e3, kGridCap = 110.0e-12, kBrightCap = 100.0e-12;
    constexpr double kMix = 0.42;                      // each channel's share at the splitter
    constexpr double kCutCap = 4.7e-9, kCutPot = 250.0e3, kPlates = 82.0e3;    // Cut's cap and pot across the splitter's two plates
    constexpr double kSag = 0.22, kSagSeconds = 0.028;
    constexpr double kOutput = 0.095;
}

struct ChimeCircuit::Tubes
{
    circuit::Triode first, second;
    circuit::Splitter splitter;
    circuit::PushPull power;
    circuit::Curve plate;
    Tubes()
    {
        //           supply  plate    load     cathode bypass    source   coupling leak    divider
        first.make  ({ 275.0, 220.0e3, 500.0e3, 1.5e3, 25.0e-6,  34.0e3,  22.0e-9, 1.0e6,  1.0 });
        second.make ({ 290.0, 100.0e3, 2.0e6,   1.5e3, 25.0e-6,  120.0e3, 22.0e-9, 500.0e3, 1.0 });
        splitter.make ({ {}, 300.0, 100.0e3, 100.0e3, 220.0e3, 1.2e3, 47.0e3 });
        power.make ({ 11.0, 19.3, 19.6, 0.0125, 45.0e3, 100.0e-9, 220.0e3 });
        plate.make (-6.0, 6.0, [] (double v) { return circuit::rounded (v, 0.55, 1.2); });
    }
};

const ChimeCircuit::Tubes& ChimeCircuit::sharedTubes()
{
    static const Tubes t;                               // first asked for in prepare(), on the message thread
    return t;
}

void ChimeCircuit::prepare (double rate)
{
    tubes = &sharedTubes();
    fs = rate;
    firstRate = tubes->first.rateFor (fs);
    secondRate = tubes->second.rateFor (fs);
    powerRate = tubes->power.rateFor (fs);
    cab.prepare (88.0, 2.4, 1.9, 1500.0, 2.8, fs);
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gGrid = g (28000.0);
    gCoupleA = g (12.0);
    gCoupleB = g (160.0);
    gMix = g (10.0);
    gDc = g (24.0);
    gLeakage = g (20000.0);
    gGrids = g (22000.0);
    sagRate = circuit::follow (kSagSeconds, fs);
}

void ChimeCircuit::reset (Channel& c) const noexcept
{
    if (tubes == nullptr) return;
    tubes->first.reset (c.normalStage);
    tubes->first.reset (c.brilliantStage);
    tubes->second.reset (c.second);
    tubes->splitter.reset (c.splitter);
    tubes->power.reset (c.power);
    tubes->plate.reset (c.plate);
}

void ChimeCircuit::knobs (const AmpParams& p, std::array<double, numKnobs>& k) const noexcept
{
    k = { p.chime.normal, p.chime.brilliant, p.chime.low, p.chime.high, p.chime.cut, p.chime.volume };
}

void ChimeCircuit::set (const std::array<double, numKnobs>& k, Set& s) const noexcept
{
    using circuit::audioTaper;
    const auto a = circuit::Pot::make (audioTaper (0.1 * k[normal], 4.2), kVolumePot, 0.0, kGridCap, fs);
    const auto b = circuit::Pot::make (audioTaper (0.1 * k[brilliant], 4.2), kVolumePot, kBrightCap, kGridCap, fs);
    const double r = kCutPot * (1.0 - audioTaper (0.1 * k[cut], -2.2)) + 500.0;
    s.g[gNormal] = a.low;
    s.g[gNormalPole] = a.g;
    s.g[gBrilliant] = b.low;
    s.g[gBrilliantTop] = b.high;
    s.g[gBrilliantPole] = b.g;
    s.g[gCutPole] = circuit::onePoleGain (1.0 / (2.0 * circuit::kPi * (r + kPlates) * kCutCap), fs);
    s.g[gCutTop] = r / (r + kPlates);
    s.g[gVolume] = kOutput * circuit::volumeGain (k[volume]);
    circuit::ToneStackParts parts { 1.0e6, 1.0e6, 10.0e3, 100.0e3, 50.0e-12, 22.0e-9, 22.0e-9 };
    s.stack.design (circuit::ToneStack::analog (audioTaper (0.1 * k[high], 1.6), 1.0, audioTaper (0.1 * k[low], 5.0), parts), fs);
}

double ChimeCircuit::tick (Channel& c, double x, const Set& s) const noexcept
{
    const auto& g = s.g;
    const double in = c.in.lp (circuit::kFullScaleVolts * x, gGrid);
    // Normal
    double a = tubes->first.run (in, c.normalStage, firstRate);
    a = g[gNormal] * c.normalPot.lp (c.coupleA.hp (a, gCoupleA), g[gNormalPole]);
    // Brilliant: its second stage turns the wave round once more
    double b = c.coupleB.hp (tubes->first.run (in, c.brilliantStage, firstRate), gCoupleB);
    const double under = c.brilliantPot.lp (b, g[gBrilliantPole]);
    b = tubes->second.run (c.grids[0].lp (g[gBrilliant] * under + g[gBrilliantTop] * (b - under), gGrids), c.second, secondRate);
    b = s.stack.run (b, c.stack);

    double first, second;
    tubes->splitter.run (c.grids[1].lp (c.coupleMix.hp (kMix * (b - a), gMix), gGrids), c.splitter, first, second);
    const double middle = 0.5 * (first + second);
    double apart = 0.5 * (first - second);
    apart = c.grids[2].lp (c.cutPole.highShelf (apart, g[gCutPole], g[gCutTop]), gGrids);

    const double headroom = 1.0 / (1.0 + kSag * juce::jmax (0.0, c.sag));
    const double current = headroom * tubes->power.run (middle + apart, middle - apart, c.power, powerRate);
    c.sag += sagRate * (c.power.draw - tubes->power.idleDraw() - c.sag);
    const double out = headroom * tubes->plate.run (cab.run (current, c.load) / headroom, c.plate);
    return -g[gVolume] * c.leakage.lp (c.dc.hp (out, gDc), gLeakage);
}

void ChimeCircuit::flush (Channel& c) const noexcept
{
    for (auto* f : { &c.in, &c.coupleA, &c.coupleB, &c.normalPot, &c.brilliantPot, &c.coupleMix, &c.cutPole, &c.dc, &c.leakage, &c.load.coil }) f->flush();
    for (auto& f : c.grids) f.flush();
    c.stack.flush();
    for (auto* v : { &c.load.a, &c.load.b, &c.power.biasA, &c.power.biasB, &c.sag }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
}

} // namespace stg
