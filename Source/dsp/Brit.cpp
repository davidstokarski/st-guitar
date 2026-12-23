#include "Brit.h"

namespace stg
{

/*  Stage by stage:

      High -> 68k -> V1: 100k plate, 2.7k and 0.68 uF under the cathode (full gain above ~150 Hz only) -> 22 nF
      Low  ------------------------------------------------------------------------------------------------+
         -> 470k with 470 pF across it -> Gain, 1M log, 1 nF from its top to its wiper
         -> V2, the cold one: 100k plate, 10k under the cathode without a cap: little gain, and the wave's one half is cut off
         -> 22 nF -> 470k with 470 pF across it, 470k to ground
         -> V3: 100k plate, 820 ohms without a cap -> straight onto the grid of a cathode follower (100k)
         -> the tone network: 33k, 470 pF, 22 nF, 22 nF; 220k, 1M, 22k -> Master, 1M log -> 22 nF
         -> the splitter: 82k and 100k plates, 470 ohms, a tail of 10k and 4.7k -> 22 nF each
         -> four pentodes idling at about 40 V of bias -> transformer -> the cab
         -> back from the 4 ohm tap through 100k onto the tail's 4.7k; Presence shorts it for the highs: 100 nF and a 22k pot

    The supply of the first two stages and of the rest follow from the currents through the two 10k in the supply line.  */

namespace
{
    constexpr double kGainPot = 1.0e6, kSeries = 470.0e3, kSeriesCap = 470.0e-12, kPotCap = 1.0e-9;
    constexpr double kSecondGrid = 45.0e-12, kThirdGrid = 95.0e-12, kSplitterGrid = 70.0e-12;     // the tubes' own capacitance
    constexpr double kSupplyA = 350.0, kSupplyB = 365.0;
    constexpr double kFeedbackR = 100.0e3, kTailR = 4.7e3, kPresencePot = 22.0e3, kPresenceCap = 100.0e-9;
    constexpr double kTapVolts = 28.3;                 // the 4 ohm tap's peak at 100 watts: what 1 stands for at the output
    constexpr double kSag = 0.10, kSagSeconds = 0.04;
    constexpr double kOutput = 0.26;
}

struct BritCircuit::Tubes
{
    std::array<circuit::Triode, 3> stages;
    circuit::Curve follower, plate;
    circuit::Splitter splitter;
    circuit::PushPull power;
    Tubes()
    {
        //              supply     plate    load     cathode bypass    source   coupling leak     divider
        stages[0].make ({ kSupplyA, 100.0e3, 470.0e3, 2.7e3,  0.68e-6,  68.0e3,  22.0e-9, 1.0e6,   1.0 });
        stages[1].make ({ kSupplyA, 100.0e3, 700.0e3, 10.0e3, 0.0,      220.0e3, 22.0e-9, 1.47e6,  0.5 });
        stages[2].make ({ kSupplyB, 100.0e3, 5.0e6,   820.0,  0.0,      235.0e3, 22.0e-9, 940.0e3, 0.5 });

        // The follower's cathode for the voltage on its grid (as V3's plate would have it, alone), around its rest. When that nears the
        // supply, the follower has hardly any voltage left across it: its grid has to go positive, draws current, and V3 can't
        // lift it any further.
        auto cathodeAt = [] (double plateVolts)
        {
            constexpr double source = 60.0e3, load = 100.0e3;
            return circuit::solveFalling ([&] (double k)
            {
                // the grid that makes this cathode's current, against the one the plate can hold
                const double needs = circuit::solveFalling ([&] (double g) { return k / load - circuit::plateCurrent (g, kSupplyB - k); }, -20.0, 20.0);
                return plateVolts - source * circuit::Triode::gridCurrent (needs) - needs - k;
            }, 0.0, kSupplyB - 1.0);
        };
        constexpr double rest = 230.0;
        const double restK = cathodeAt (rest);
        follower.make (-rest + 1.0, kSupplyB - rest + 60.0, [&] (double v) { return cathodeAt (rest + v) - restK; });

        splitter.make ({ {}, kSupplyB, 82.0e3, 100.0e3, 220.0e3, 470.0, 14.7e3 });
        power.make ({ 40.0, 50.0, 0.0, 0.0, 47.0e3, 22.0e-9, 220.0e3 });
        plate.make (-6.0, 6.0, [] (double v) { return circuit::rounded (v, 0.75, 1.3); });
    }
};

const BritCircuit::Tubes& BritCircuit::sharedTubes()
{
    static const Tubes t;                               // first asked for in prepare(), on the message thread
    return t;
}

void BritCircuit::prepare (double rate)
{
    tubes = &sharedTubes();
    fs = rate;
    for (size_t i = 0; i < rates.size(); ++i) rates[i] = tubes->stages[i].rateFor (fs);
    powerRate = tubes->power.rateFor (fs);
    cab.prepare (100.0, 2.6, 2.4, 1600.0, 3.0, fs);
    divider.prepare (kSeries, kSeriesCap, kPotCap, kSecondGrid, fs);
    // 470k over 470k, the upper one bridged for the highs
    second = { 0.5, kSeriesCap / (kSeriesCap + kThirdGrid), circuit::onePoleGain (1.0 / (circuit::kPi * kSeries * (kSeriesCap + kThirdGrid)), fs) };
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gGrid = g (21000.0);
    gCouple = g (6.0);
    gCoupleC = g (9.0);
    gDc = g (22.0);
    gLeakage = g (14000.0);
    gGrids = g (22000.0);
    gTransformer = g (8000.0);
    sagRate = circuit::follow (kSagSeconds, fs);
}

void BritCircuit::reset (Channel& c) const noexcept
{
    if (tubes == nullptr) return;
    tubes->stages[0].reset (c.one);
    tubes->stages[1].reset (c.two);
    tubes->stages[2].reset (c.three);
    tubes->follower.reset (c.follower);
    tubes->splitter.reset (c.splitter);
    tubes->power.reset (c.power);
    tubes->plate.reset (c.plate);
}

void BritCircuit::knobs (const AmpParams& p, std::array<double, numKnobs>& k) const noexcept
{
    const auto& a = p.brit;
    k = { a.input == AmpInput::low ? 1.0 : 0.0, a.gain, a.low, a.mid, a.high, a.presence, a.master };
}

circuit::ToneStack::Analog BritCircuit::toneStack (double lowKnob, double midKnob, double highKnob) noexcept
{
    // the middle cap sits on Mid's wiper: what of that pot is above it is in series with Low
    constexpr double midPot = 22.0e3, lowPot = 1.0e6, both = lowPot + midPot;
    constexpr circuit::ToneStackParts parts { 220.0e3, both, midPot, 33.0e3, 470.0e-12, 22.0e-9, 22.0e-9 };
    const double mid = 0.1 * midKnob;
    return circuit::ToneStack::analog (0.1 * highKnob, mid, (lowPot * circuit::audioTaper (0.1 * lowKnob) + midPot * (1.0 - mid)) / both, parts);
}

void BritCircuit::set (const std::array<double, numKnobs>& k, Set& s) const noexcept
{
    using circuit::audioTaper;
    const double turn = audioTaper (0.1 * k[gain], 4.2);
    s.g[gInput] = k[input];
    s.g[gUpper] = 1.0 / juce::jmax (500.0, kGainPot * (1.0 - turn));
    s.g[gLower] = 1.0 / juce::jmax (100.0, kGainPot * turn);
    const auto m = circuit::Pot::make (audioTaper (0.1 * k[master], 6.0), 1.0e6, 0.0, kSplitterGrid, fs);
    s.g[gMaster] = m.low;
    s.g[gMasterPole] = m.g;
    // what of the feedback is left above the corner that Presence's cap makes with the resistors round it
    // (the pot's taper makes the knob act evenly instead of only at its end)
    const double left = 1.0 - 0.1 * k[presence], r = kPresencePot * left * left + 30.0, tail = kTailR * r / (kTailR + r);
    s.g[gPresence] = tail / (kFeedbackR + tail) * (kFeedbackR + kTailR) / kTailR;
    s.g[gPresencePole] = circuit::onePoleGain (1.0 / (2.0 * circuit::kPi * kPresenceCap * (r + kTailR * kFeedbackR / (kTailR + kFeedbackR))), fs);
    s.stack.design (toneStack (k[low], k[mid], k[high]), fs);
}

double BritCircuit::tick (Channel& c, double x, const Set& s) const noexcept
{
    const auto& g = s.g;
    const double in = c.in.lp (circuit::kFullScaleVolts * x, gGrid);
    double v = c.coupleA.hp (tubes->stages[0].run (in, c.one, rates[0]), gCouple);
    v += g[gInput] * (in - v);
    v = tubes->stages[1].run (divider.run (v, g[gUpper], g[gLower], c.divider), c.two, rates[1]);
    v = tubes->stages[2].run (c.grids[0].lp (second.run (c.coupleB.hp (v, gCouple), c.second), gGrids), c.three, rates[2]);
    v = s.stack.run (tubes->follower.run (v, c.follower), c.stack);
    v = c.coupleC.hp (g[gMaster] * c.masterPot.lp (v, g[gMasterPole]), gCoupleC);

    double first, second_;
    tubes->splitter.run (v - c.feedback, c.splitter, first, second_);
    const double headroom = 1.0 / (1.0 + kSag * juce::jmax (0.0, c.sag));
    const double current = headroom * tubes->power.run (c.grids[1].lp (first, gGrids), c.grids[2].lp (second_, gGrids), c.power, powerRate);
    c.sag += sagRate * (c.power.draw - tubes->power.idleDraw() - c.sag);
    const double out = c.transformer.lp (-headroom * tubes->plate.run (cab.run (current, c.load) / headroom, c.plate), gTransformer);
    constexpr double back = kTapVolts * kTailR / (kTailR + kFeedbackR);
    c.feedback = back * c.presence.highShelf (out, g[gPresencePole], g[gPresence]);
    return kOutput * c.leakage.lp (c.dc.hp (out, gDc), gLeakage);
}

void BritCircuit::flush (Channel& c) const noexcept
{
    for (auto* f : { &c.in, &c.coupleA, &c.coupleB, &c.second, &c.coupleC, &c.masterPot, &c.dc, &c.leakage, &c.transformer, &c.presence, &c.load.coil }) f->flush();
    for (auto& f : c.grids) f.flush();
    c.divider.flush();
    c.stack.flush();
    for (auto* v : { &c.load.a, &c.load.b, &c.power.biasA, &c.power.biasB, &c.sag, &c.feedback }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
}

} // namespace stg
