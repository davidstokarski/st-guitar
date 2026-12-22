#include "Glass.h"

namespace stg
{

namespace
{
    constexpr double kVolumePot = 1.0e6, kGridCap = 110.0e-12, kBrightCap = 120.0e-12;
    constexpr double kSendVolts = 45.0;                // the driver rounds what is louder than this off
    constexpr double kReturn = 0.22;                   // of the dry sound's level at the third grid, with Reverb at 10
    constexpr double kFeedback = 2.1;                  // volts that come back at full output
    constexpr double kSag = 0.07, kSagSeconds = 0.05;
    constexpr double kOutput = 0.15;
}

struct GlassCircuit::Tubes
{
    std::array<circuit::Triode, 3> stages;
    circuit::Splitter splitter;
    circuit::PushPull power;
    circuit::Curve plate, driver;
    Tubes()
    {
        //              supply  plate    load     cathode bypass    source   coupling leak    divider
        stages[0].make ({ 280.0, 100.0e3, 300.0e3, 1.5e3, 25.0e-6,  34.0e3,  22.0e-9, 1.0e6,  1.0 });
        stages[1].make ({ 280.0, 100.0e3, 500.0e3, 1.6e3, 25.0e-6,  150.0e3, 22.0e-9, 1.0e6,  1.0 });
        stages[2].make ({ 280.0, 100.0e3, 45.0e3,  1.6e3, 25.0e-6,  206.0e3, 22.0e-9, 220.0e3, 1.0 });
        splitter.make ({ { 60.0, 1.35, 460.0, 300.0, 300.0 }, 420.0, 82.0e3, 100.0e3, 220.0e3, 470.0, 22.0e3 });
        power.make ({ 52.0, 72.0, 0.0, 0.0, 42.0e3, 100.0e-9, 220.0e3 });
        plate.make (-6.0, 6.0, [] (double v) { return circuit::rounded (v, 0.8, 1.3); });
        driver.make (-6.0, 6.0, [] (double v) { return std::tanh (v); });
    }
};

const GlassCircuit::Tubes& GlassCircuit::sharedTubes()
{
    static const Tubes t;                               // first asked for in prepare(), on the message thread
    return t;
}

void GlassCircuit::prepare (double rate)
{
    tubes = &sharedTubes();
    fs = rate;
    for (size_t i = 0; i < rates.size(); ++i) rates[i] = tubes->stages[i].rateFor (fs);
    powerRate = tubes->power.rateFor (fs);
    cab.prepare (82.0, 2.6, 2.4, 1600.0, 3.0, fs);
    // 3.3 megohms and a tiny cap into the third grid
    mix = { 0.0625, 0.0833, circuit::onePoleGain (6400.0, fs) };
    springs.prepare (fs);
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gGrid = g (28000.0);
    gCoupleA = g (4.0);
    gCoupleB = g (8.0);
    gCoupleC = g (10.0);
    gSplitter = g (75.0);
    gDc = g (22.0);
    gLeakage = g (14000.0);
    gGrids = g (22000.0);
    gTransformer = g (7000.0);
    sagRate = circuit::follow (kSagSeconds, fs);
}

void GlassCircuit::reset (Channel& c) const noexcept
{
    c.spring.reset();
    if (tubes == nullptr) return;
    tubes->stages[0].reset (c.one);
    tubes->stages[1].reset (c.two);
    tubes->stages[2].reset (c.three);
    tubes->splitter.reset (c.splitter);
    tubes->power.reset (c.power);
    tubes->plate.reset (c.plate);
}

void GlassCircuit::knobs (const AmpParams& p, std::array<double, numKnobs>& k) const noexcept
{
    const auto& a = p.glass;
    k = { a.gain, a.bright ? 1.0 : 0.0, a.low, a.mid, a.high, a.reverb, a.speed, a.depth, a.volume };
}

void GlassCircuit::set (const std::array<double, numKnobs>& k, Set& s) const noexcept
{
    using circuit::audioTaper;
    const auto v = circuit::Pot::make (audioTaper (0.1 * k[gain], 4.2), kVolumePot, kBrightCap * k[bright], kGridCap, fs);
    s.g[gVolume] = v.low;
    s.g[gVolumeTop] = v.high;
    s.g[gVolumePole] = v.g;
    s.reverb = kReturn * std::pow (0.1 * k[reverb], 1.7);
    s.g[gReverb] = s.reverb;
    s.g[gOut] = kOutput * circuit::volumeGain (k[volume]);
    s.speed = tremoloHz (k[speed]);
    s.depth = 0.1 * k[depth];
    circuit::ToneStackParts parts { 250.0e3, 250.0e3, 10.0e3, 100.0e3, 250.0e-12, 100.0e-9, 47.0e-9 };
    s.stack.design (circuit::ToneStack::analog (audioTaper (0.1 * k[high], 1.6), 0.1 * k[mid], audioTaper (0.1 * k[low], 3.0), parts), fs);
}

bool GlassCircuit::block (double seconds, Set& s) noexcept
{
    const double before = s.g[gTremolo];
    phase += seconds * s.speed;
    phase -= std::floor (phase);
    // the lamp is lit for half of the turn; the cell sees it at once and forgets it slowly
    const double lit = juce::jlimit (0.0, 1.0, 0.5 + 1.6 * std::sin (2.0 * circuit::kPi * phase));
    cell += (lit - cell) * circuit::follow (lit > cell ? 0.012 : juce::jmin (0.038, 0.17 / s.speed), 1.0 / seconds);
    s.g[gTremolo] = 1.0 / (1.0 + 6.0 * s.depth * s.depth * cell);
    return ! juce::exactlyEqual (before, s.g[gTremolo]);
}

double GlassCircuit::tick (Channel& c, double x, const Set& s) const noexcept
{
    const auto& g = s.g;
    double v = tubes->stages[0].run (c.in.lp (circuit::kFullScaleVolts * x, gGrid), c.one, rates[0]);
    v = s.stack.run (c.coupleA.hp (v, gCoupleA), c.stack);
    const double under = c.volumePot.lp (v, g[gVolumePole]);
    v = c.coupleB.hp (tubes->stages[1].run (c.grids[0].lp (g[gVolume] * under + g[gVolumeTop] * (v - under), gGrids), c.two, rates[1]), gCoupleB);

    double wet = 0.0;
    if (g[gReverb] > 0.0 || ! c.spring.isQuiet()) wet = c.spring.run (g[gReverb] > 0.0 ? tubes->driver.value (v / kSendVolts) * kSendVolts : 0.0, springs);
    v = mix.run (v, c.mixPole) + g[gReverb] * wet;
    v = g[gTremolo] * c.coupleC.hp (tubes->stages[2].run (v, c.three, rates[2]), gCoupleC);

    double first, second;
    tubes->splitter.run (c.grids[1].lp (c.splitterIn.hp (v, gSplitter), gGrids) - c.feedback, c.splitter, first, second);
    const double headroom = 1.0 / (1.0 + kSag * juce::jmax (0.0, c.sag));
    const double current = headroom * tubes->power.run (c.grids[2].lp (first, gGrids), c.grids[3].lp (second, gGrids), c.power, powerRate);
    c.sag += sagRate * (c.power.draw - tubes->power.idleDraw() - c.sag);
    // the transformer's own limit sits inside the loop, which wins most of it back
    const double out = c.transformer.lp (-headroom * tubes->plate.run (cab.run (current, c.load) / headroom, c.plate), gTransformer);
    c.feedback = kFeedback * out;
    return g[gOut] * c.leakage.lp (c.dc.hp (out, gDc), gLeakage);
}

void GlassCircuit::flush (Channel& c) const noexcept
{
    for (auto* f : { &c.in, &c.coupleA, &c.volumePot, &c.coupleB, &c.mixPole, &c.coupleC, &c.splitterIn, &c.dc, &c.leakage, &c.transformer, &c.load.coil }) f->flush();
    for (auto& f : c.grids) f.flush();
    c.stack.flush();
    for (auto* v : { &c.load.a, &c.load.b, &c.power.biasA, &c.power.biasB, &c.sag, &c.feedback }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
}

} // namespace stg
