#include "Glass.h"

namespace stg
{
using namespace circuit;

namespace
{
    /** What a stage makes of its grid: a little bend round its rest, then a limit of its own to either side, met softly or late. */
    struct Limits { double bend, up, upKnee, down, downKnee; };
    double limited (double u, const Limits& l)
    {
        const double z = u + l.bend * u * u * std::exp (-2.0 * u * u);
        return z > 0.0 ? rounded (z, l.upKnee * l.up, l.up) : rounded (z, l.downKnee * l.down, l.down);
    }
    //                             bend    up     knee   down   knee
    constexpr Limits kStageOne {  0.704, 0.450, 0.764, 0.222, 0.292 };      // full scale at the input is 1
    constexpr Limits kStageTwo { -0.457, 0.285, 0.397, 0.459, 0.816 };
    constexpr Limits kPlates   {  0.0,   0.990, 0.809, 1.010, 0.809 };
    // the power tubes: how they bend, and how far each side of the pair goes
    constexpr double kTubesSquare = 0.0074, kTubesCube = 0.141, kTubesLimit = 1.048, kTubesUneven = -0.0664, kTubesKnee = 0.575;
    constexpr double kDrive = 2.209;                       // from the second stage to the tubes
    constexpr double kGrip = 3.7;                          // how much more firmly than its coil the speaker's cone is held, once the plates are at their end

    /** A pot's track, printed in two straight pieces: where its wiper stands with the knob at 0, at 5 and at 10. */
    struct Track
    {
        double start, middle, end;
        double at (double knob) const noexcept { return knob <= 5.0 ? start + (middle - start) * 0.2 * knob : middle + (end - middle) * 0.2 * (knob - 5.0); }
    };
    // the tone network: its tracks, what drives it, what loads it, its parts
    constexpr Track kLow { 0.00276, 0.0717, 0.56 }, kMid { 0.00759, 0.32, 0.654 }, kHigh { 1.0e-4, 0.0629, 0.6539 };
    constexpr double kSource = 0.425e6, kLoad = 0.803e6, kMakeUp = 530.0;
    constexpr ToneStackParts kNetwork { 250.0e3, 519.6e3, 25.2e3, 367.9e3, 108.6e-12, 86.4e-9, 31.3e-9 };
    constexpr double kLowGone = 1.5, kTrebleCapLeft = 0.358;    // with Low below 1.5 the treble cap works less and less: this much of it is left at 0
    constexpr double kLowEnds = 7.5, kBelow = 0.585;       // where the network has no more lows to give, and the lift (4 dB at the end) that goes on from there

    // Gain's track at 0, 1 .. 10: quick up to 2, then slower, and quicker again from 5
    constexpr std::array<double, 11> kGain { 0.0, 0.0464, 0.1092, 0.1292, 0.1529, 0.1809, 0.2358, 0.3346, 0.4749, 0.7189, 1.0 };
    constexpr double kGainPot = 1.0e6, kBrightCap = 94.0e-12, kGridCap = 7.3e-12;

    constexpr double kSend = 1.0;                          // the springs' driver rounds what is louder than this off
    constexpr double kReturn = 3.3;                        // the springs against the dry sound, with Reverb at 10
    constexpr double kOutput = 0.3281;

    /** A smooth line through a track's points that never turns back between them. */
    double through (const std::array<double, 11>& v, double x) noexcept
    {
        const int i = juce::jlimit (0, 9, (int) x);
        auto rise = [&v] (int k) { return v[(size_t) k + 1] - v[(size_t) k]; };
        auto slope = [&rise] (int k) { return k == 0 ? 1.5 * rise (0) - 0.5 * rise (1) : k == 10 ? 1.5 * rise (9) - 0.5 * rise (8) : 2.0 * rise (k - 1) * rise (k) / (rise (k - 1) + rise (k)); };
        const double t = x - i, u = 1.0 - t;
        return v[(size_t) i] + rise (i) * t * t * (3.0 - 2.0 * t) + u * t * (u * slope (i) - t * slope (i + 1));
    }

    /** The tone network with the source and the load it really has, treble pot's wiper out. States: the voltages of the treble,
        the bass and the mid cap; pots 0..1 along their tracks. */
    ToneStack::Analog network (double treble, double mid, double bass, double trebleCap) noexcept
    {
        const auto& p = kNetwork;
        const double t = juce::jlimit (1.0e-4, 1.0 - 1.0e-4, treble);
        const double gSource = 1.0 / kSource, gSlope = 1.0 / p.slope, gLoad = 1.0 / kLoad, gAbove = 1.0 / (p.treblePot * (1.0 - t)), gUnder = 1.0 / (p.treblePot * t);
        const double gBass = 1.0 / (p.bassPot * bass), gMid = 1.0 / (p.midPot * mid);
        // three nodes: the input behind its source, the wiper, and the far end of the slope resistor. What flows in and out of them:
        const double k[3][3] { { gSource + gSlope + gAbove, -gAbove, -gSlope }, { -gAbove, gAbove + gUnder + gLoad, -gUnder }, { -gSlope, -gUnder, gSlope + gUnder + gMid } };
        const double from[3][4] { { gAbove, 0.0, 0.0, gSource }, { -gAbove, -gUnder, 0.0, 0.0 }, { 0.0, gUnder, gMid, 0.0 } };     // per cap voltage, and the input
        double inverse[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
            {
                const int r1 = (r + 1) % 3, r2 = (r + 2) % 3, c1 = (c + 1) % 3, c2 = (c + 2) % 3;
                inverse[c][r] = k[r1][c1] * k[r2][c2] - k[r1][c2] * k[r2][c1];
            }
        const double scale = 1.0 / (k[0][0] * inverse[0][0] + k[0][1] * inverse[1][0] + k[0][2] * inverse[2][0]);
        ToneStack::Analog a;
        for (int c = 0; c < 4; ++c)
        {
            double node[3] {};
            for (int r = 0; r < 3; ++r) for (int j = 0; j < 3; ++j) node[r] += scale * inverse[r][j] * from[j][c];
            const double top = node[0] - (c == 0 ? 1.0 : 0.0), foot = node[2] - (c == 1 ? 1.0 : 0.0), tail = node[2] - (c == 2 ? 1.0 : 0.0);
            const double alongBass = (foot - tail) * gBass;
            const double into[3] { (top - node[1]) * gAbove / trebleCap, ((foot - node[1]) * gUnder + alongBass) / p.bassCap, (tail * gMid - alongBass) / p.midCap };
            for (int r = 0; r < 3; ++r) (c < 3 ? a.A[r][c] : a.B[r]) = into[r];
            (c < 3 ? a.C[c] : a.D) = node[1];
        }
        return a;
    }
}

struct GlassCircuit::Tubes
{
    Curve one, two, power, plates, driver;
    Tubes()
    {
        one.make (-6.0, 6.0, [] (double u) { return limited (u, kStageOne); });
        two.make (-6.0, 6.0, [] (double u) { return limited (u, kStageTwo); });
        power.make (-12.0, 12.0, [] (double u)
        {
            const double z = u + u * u * (kTubesSquare - kTubesCube * u) * std::exp (-0.5 * u * u), limit = kTubesLimit * (z > 0.0 ? 1.0 + kTubesUneven : 1.0 - kTubesUneven);
            return rounded (z, kTubesKnee * limit, limit);
        });
        plates.make (-8.0, 8.0, [] (double u) { return limited (u, kPlates); });
        driver.make (-6.0, 6.0, [] (double u) { return std::tanh (u); });
    }
};

const GlassCircuit::Tubes& GlassCircuit::sharedTubes()
{
    static const Tubes t;                                  // first asked for in prepare(), on the message thread
    return t;
}

void GlassCircuit::prepare (double rate)
{
    tubes = &sharedTubes();
    fs = rate;
    auto g = [this] (double hz) { return onePoleGain (hz, fs); };
    auto warped = [this] (double hz) { return std::tan (kPi * juce::jmin (hz, 0.45 * fs) / fs); };
    // a shelf that starts at one corner and is done at the other, both where they belong at every rate
    auto shelf = [&g, &warped] (double from, double to) { return Shelf { g (to), warped (to) / warped (from) }; };
    gIn = g (41900.0);
    // the first stage's cathode cap is small: it works less on the low notes, and what follows evens that out
    bodyIn = { g (186.8), 61.7 / 186.8 };
    bodyOut = { g (61.7), 186.8 / 61.7 };
    gCoupleA = g (4.0);
    gBelowHz = g (110.0);
    cathode = shelf (152.6, 279.2);                        // the second stage's is small, too, and nothing evens it out
    air = shelf (16010.0, 45420.0);
    gCoupleB = g (44.7);
    gCoupleC = g (65.3);
    presence = shelf (2450.0, 3012.0);
    gGrids = g (16900.0);
    gCoupleD = g (27.3);
    core.prepare (19.6, 0.42, fs);
    SpeakerLoad load;
    load.prepare (118.6, 2.035, 0.966, 10360.0, 1.64, fs);
    speaker.prepare (load, kGrip);
    top = shelf (10200.0, 18380.0);
    gCabinet = g (10.5);
    // every antialiased curve averages over a sample, and four in a row take a little top off, more at a low rate: the last corner makes up for it
    const double leakage = 16140.0, lost = 2.0 * kPi * leakage / fs;
    gLeakage = g (leakage / std::sqrt (juce::jmax (0.1, 1.0 - lost * lost)));
    springs.prepare (fs);
    charge = 4.42 / fs;
    recover = 23.9 / fs;
}

void GlassCircuit::reset (Channel& c) const noexcept
{
    c.spring.reset();
    if (tubes == nullptr) return;
    tubes->one.reset (c.one);
    tubes->two.reset (c.two);
    tubes->power.reset (c.power);
    tubes->plates.reset (c.out.plates);
}

void GlassCircuit::knobs (const AmpParams& p, std::array<double, numKnobs>& k) const noexcept
{
    const auto& a = p.glass;
    k = { a.gain, a.bright ? 1.0 : 0.0, a.low, a.mid, a.high, a.reverb, a.speed, a.depth, a.volume };
}

void GlassCircuit::set (const std::array<double, numKnobs>& k, Set& s) const noexcept
{
    const auto v = Pot::make (through (kGain, k[gain]), kGainPot, kBrightCap * k[bright], kGridCap, fs);
    s.g[gVolume] = v.low;
    s.g[gVolumeTop] = v.high;
    s.g[gVolumePole] = v.g;
    s.g[gBelow] = 1.0 + kBelow * juce::jmax (0.0, (k[low] - kLowEnds) / (10.0 - kLowEnds));
    s.g[gReverb] = kReturn * std::pow (0.1 * k[reverb], 1.7);
    s.g[gOut] = kOutput * volumeGain (k[volume]);
    s.speed = tremoloHz (k[speed]);
    s.depth = 0.1 * k[depth];
    const double cap = kNetwork.trebleCap * (1.0 - (1.0 - kTrebleCapLeft) * juce::jmax (0.0, 1.0 - k[low] / kLowGone));
    s.stack.design (network (kHigh.at (k[high]), kMid.at (k[mid]), kLow.at (k[low]), cap), fs);
}

bool GlassCircuit::block (double seconds, Set& s) noexcept
{
    const double before = s.g[gTremolo];
    phase += seconds * s.speed;
    phase -= std::floor (phase);
    // the lamp is lit for half of the turn; the cell sees it at once and forgets it slowly
    const double lit = juce::jlimit (0.0, 1.0, 0.5 + 1.6 * std::sin (2.0 * kPi * phase));
    cell += (lit - cell) * follow (lit > cell ? 0.012 : juce::jmin (0.038, 0.17 / s.speed), 1.0 / seconds);
    s.g[gTremolo] = 1.0 / (1.0 + 6.0 * s.depth * s.depth * cell);
    return ! juce::exactlyEqual (before, s.g[gTremolo]);
}

double GlassCircuit::tick (Channel& c, double x, const Set& s) const noexcept
{
    const auto& g = s.g;
    // the first stage: its grid charges a little when it is pushed, and the tube stays colder for a while
    const double grid = c.bodyIn.lowShelf (c.in.lp (x, gIn), bodyIn.g, bodyIn.gain) - c.bias;
    c.bias += charge * juce::jmax (0.0, grid) - recover * c.bias;
    double v = -c.bodyOut.lowShelf (tubes->one.run (grid, c.one), bodyOut.g, bodyOut.gain);

    v = kMakeUp * s.stack.run (c.coupleA.hp (v, gCoupleA), c.stack);
    v = c.below.lowShelf (v, gBelowHz, g[gBelow]);
    const double under = c.volumePot.lp (v, g[gVolumePole]);
    v = g[gVolume] * under + g[gVolumeTop] * (v - under);

    // the second stage. The springs' driver listens at its grid: what the clipping takes off the dry sound, the springs still get
    const double grid2 = c.coupleB.hp (c.air.highShelf (c.cathode.highShelf (v, cathode.g, cathode.gain), air.g, air.gain), gCoupleB);
    v = c.coupleC.hp (-tubes->two.run (grid2, c.two), gCoupleC);
    if (g[gReverb] > 0.0 || ! c.spring.isQuiet()) v += g[gReverb] * c.spring.run (g[gReverb] > 0.0 ? -kSend * tubes->driver.value (grid2 / kSend) : 0.0, springs);
    v *= g[gTremolo];

    v = tubes->power.run (kDrive * c.grids.lp (c.presence.highShelf (v, presence.g, presence.gain), gGrids), c.power);
    v = speaker.run (c.core.hp (c.coupleD.hp (v, gCoupleD), core), tubes->plates, c.out);
    v = c.cabinet.hp (c.top.highShelf (v, top.g, top.gain), gCabinet);
    return -g[gOut] * c.leakage.lp (v, gLeakage);
}

void GlassCircuit::flush (Channel& c) const noexcept
{
    for (auto* f : { &c.in, &c.bodyIn, &c.bodyOut, &c.coupleA, &c.below, &c.volumePot, &c.cathode, &c.air, &c.coupleB, &c.coupleC, &c.presence, &c.grids, &c.coupleD, &c.top, &c.cabinet, &c.leakage, &c.out.load.coil }) f->flush();
    c.stack.flush();
    for (auto* v : { &c.bias, &c.core.a, &c.core.b, &c.out.load.a, &c.out.load.b }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
}
} // namespace stg
