#include "Chime.h"

namespace stg
{

namespace
{
    // The guitar in front of the first grids: volts at full scale. The sign says which half of its wave meets the soft side of a
    // stage: Brilliant takes it the other way up than Normal, and its two stages turn it over once more.
    constexpr double kGuitarBright = -3.318, kGuitarNormal = 4.997;

    // the volume pots, behind the stage that drives them, each with a cap from the top to the wiper
    constexpr double kVolumePot = 500.0e3, kVolumeSource = 67.61e3, kBrightCap = 135.4e-12, kNormalCap = 367.7e-12;

    // what arrives at the splitter's two grids, from the network and from Normal's volume (in the volts of the splitter's curves)
    constexpr double kMixBright = 1.482, kMixNormal = 7.546;
    // Normal played hard makes its grid conduct, which charges the cap in front of it: farads, and the seconds it takes to recover
    constexpr double kBlockFarads = 973.9e-9, kBlockSeconds = 0.02889;

    // Corners, Hz: in front of the first grids, the small coupling cap behind Brilliant's first stage, the wiring behind the volume
    // pots, the way into the splitter, and the output transformer.
    constexpr double kTopBright = 22.41e3, kTopNormal = 28.47e3, kFirstLows = 585.4, kGridBright = 22.0e3, kGridNormal = 28.0e3;
    constexpr double kMixLows = 20.61, kSplitterTop = 15.35e3, kOutLows = 6.645;
    constexpr double kOutput = 0.1367;                  // full scale for a volt at the cab

    // Where a knob's own network has little left to give, a shelf goes on with it: Low above 5, High and Cut below (dB at the end).
    constexpr double kMoreLows = 5.5, kLessTop = 6.5, kOpenTop = 5.0;
    constexpr double kLowsHz = 130.0, kTopHz = 2500.0, kOpenHz = 3000.0;

    /** A curve through a knob's settings, without overshoot (monotone cubic, unevenly spaced). */
    template <size_t n>
    double through (const std::array<double, n>& at, const std::array<double, n>& y, double x) noexcept
    {
        if (x <= at[0]) return y[0];
        if (x >= at[n - 1]) return y[n - 1];
        size_t i = 0;
        while (x > at[i + 1]) ++i;
        auto rise = [&] (size_t k) { return (y[k + 1] - y[k]) / (at[k + 1] - at[k]); };
        auto slope = [&] (size_t k)
        {
            if (k == 0) return rise (0);
            if (k == n - 1) return rise (n - 2);
            const double a = rise (k - 1), b = rise (k), h = at[k] - at[k - 1], g = at[k + 1] - at[k];
            return a * b <= 0.0 ? 0.0 : 3.0 * (h + g) / ((2.0 * g + h) / a + (g + 2.0 * h) / b);
        };
        const double h = at[i + 1] - at[i], t = (x - at[i]) / h, m0 = slope (i) * h, m1 = slope (i + 1) * h, t2 = t * t, t3 = t2 * t;
        return (2.0 * t3 - 3.0 * t2 + 1.0) * y[i] + (t3 - 2.0 * t2 + t) * m0 + (3.0 * t2 - 2.0 * t3) * y[i + 1] + (t3 - t2) * m1;
    }

    // the tapers: how far the volume pots are turned (as logarithms, so a step stays a step in dB), the tone pots, set
    // so that every quarter of a turn is heard, and Cut's ohms
    constexpr std::array<double, 12> kVolumeAt { 0.0, 0.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0 };
    constexpr std::array<double, 12> kBrightTurn { -4.605, -4.198, -3.819, -3.567, -3.026, -2.301, -1.742, -1.293, -0.901, -0.575, -0.270, 0.0 };
    constexpr std::array<double, 12> kNormalTurn { -4.719, -4.296, -3.919, -3.686, -3.190, -2.588, -2.111, -1.612, -1.114, -0.648, -0.287, 0.0 };
    constexpr std::array<double, 5> kQuarters { 0.0, 2.5, 5.0, 7.5, 10.0 };
    constexpr std::array<double, 5> kTrebleTurn { 0.0, 0.0915, 0.1748, 0.6000, 1.0 }, kBassTurn { 0.0063, 0.0260, 0.0871, 0.2300, 1.0 };
    constexpr std::array<double, 5> kCutOhms { 13.73, 13.60, 12.99, 11.80, 8.923 };                 // (logarithms)

    /** The bass and treble network: the treble pot behind its cap, the bass pot behind a resistor and its own, a fixed resistor
        for the middle, with what drives it and what it drives. */
    struct NetworkParts { double source, slope, treblePot, bassPot, mid, load, trebleCap, bassCap, midCap; };
    constexpr NetworkParts kNetwork { 1.0e3, 188.7e3, 1.0e6, 2.609e6, 22.64e3, 837.0e3, 42.08e-12, 462.8e-9, 10.71e-9 };
    circuit::ToneStack::Analog network (const NetworkParts& p, double treble, double bass) noexcept
    {
        const double gs = 1.0 / p.source, gl = 1.0 / p.slope, gm = 1.0 / p.mid;
        const double gu = 1.0 / (juce::jmax (1.0e-4, 1.0 - treble) * p.treblePot), gd = 1.0 / (juce::jmax (1.0e-4, treble) * p.treblePot);
        const double gb = 1.0 / (juce::jmax (1.0e-4, bass) * p.bassPot), sum = gu + gd + 1.0 / p.load;
        struct Flow { double treble, bass, mid, wiper; };
        // the caps' currents and the wiper's voltage; a: behind the source, b: behind the slope resistor, v: the caps' voltages
        auto flow = [&] (double a, double b, const double* v)
        {
            const double top = a - v[0], bottom = b - v[1], m = b - v[2], w = (gu * top + gd * bottom) / sum, down = gb * (bottom - m);
            return Flow { gu * (top - w), down - gd * (w - bottom), gm * m - down, w };
        };
        auto solved = [&] (double u, const double* v)
        {
            auto miss = [&] (double a, double b)
            {
                const auto f = flow (a, b, v);
                return std::array<double, 2> { gs * (u - a) - f.treble - gl * (a - b), gl * (a - b) - f.bass - f.mid };
            };
            const auto r = miss (0.0, 0.0), x = miss (1.0, 0.0), y = miss (0.0, 1.0);
            const double a00 = x[0] - r[0], a10 = x[1] - r[1], a01 = y[0] - r[0], a11 = y[1] - r[1], det = a00 * a11 - a01 * a10;
            return flow ((a01 * r[1] - a11 * r[0]) / det, (a10 * r[0] - a00 * r[1]) / det, v);
        };
        circuit::ToneStack::Analog n;
        auto put = [&p] (const Flow& f, double& a, double& b, double& c, double& y)
        {
            a = f.treble / p.trebleCap;
            b = f.bass / p.bassCap;
            c = f.mid / p.midCap;
            y = f.wiper;
        };
        for (int k = 0; k < 3; ++k)
        {
            double v[3] {};
            v[k] = 1.0;
            put (solved (0.0, v), n.A[0][k], n.A[1][k], n.A[2][k], n.C[k]);
        }
        const double none[3] {};
        put (solved (1.0, none), n.B[0], n.B[1], n.B[2], n.D);
        return n;
    }

    /** A volume pot turned to `turn`, with its cap: what is left below and above the corner, and the corner. The last half step
        down fades it out. */
    void volumePot (double* g, double turn, double cap, double knob, double fs) noexcept
    {
        const double up = juce::jmax (100.0, (1.0 - turn) * kVolumePot), down = juce::jmax (10.0, turn * kVolumePot);
        const double around = kVolumeSource + down, fade = juce::jmin (1.0, 2.0 * knob);
        g[0] = fade * down / (around + up);
        g[1] = fade * down / around;
        g[2] = circuit::onePoleGain ((around + up) / (2.0 * circuit::kPi * cap * up * around), fs);
    }
    double throughPot (double x, circuit::OnePole& s, const double* g) noexcept { const double l = s.lp (x, g[2]); return g[0] * l + g[1] * (x - l); }
    /** The gain of a one-pole low-pass that also evens out what the curves behind it lose: they answer with an average over the
        last sample or two, which costs top, the more the lower the rate. `loss` counts it: 3 for a Curve, 4 for a Steep. The
        corner moves with the rate so that 13 kHz always comes out as at 192 kHz. */
    double evened (double hz, int loss, double fs) noexcept
    {
        const double here = circuit::kPi * 13.0e3 / fs, there = circuit::kPi * 13.0e3 / 192.0e3;
        const double ratio = std::tan (there) / std::tan (circuit::kPi * hz / 192.0e3);
        const double w = std::tan (here) / std::sqrt (juce::jmax (1.0e-3, (1.0 + ratio * ratio) * std::exp (loss * (there * there - here * here) / 3.0) - 1.0));
        return w / (1.0 + w);
    }
    double gainOf (double decibels) noexcept { return std::pow (10.0, 0.05 * decibels); }

    /** Points joined by a smooth curve, level beyond the last ones, and all of it rounded over `smooth` volts either way. */
    template <size_t n>
    double rounding (const std::array<double, n>& at, const std::array<double, n>& y, double smooth, double x) noexcept
    {
        double v = 0.0, sum = 0.0;
        for (int i = -24; i <= 24; ++i)
        {
            const double z = 0.125 * i, w = std::exp (-0.5 * z * z);
            v += w * through (at, y, x + smooth * z);
            sum += w;
        }
        return v / sum;
    }
}

void chime::Stage::make (const Parts& p)
{
    parts = p;
    const double beyond = 4.0 * p.smooth;
    curve.make (p.volts.front() - beyond, p.volts.back() + beyond, [&p] (double u) { return rounding (p.volts, p.plate, p.smooth, u); });
    rest = curve.value (-p.rest);
}

void chime::Driver::make (const circuit::TriodeParts& p, double knee, double up, double down)
{
    circuit::Triode stage;
    stage.make (p);
    circuit::Triode::State s;
    stage.reset (s);
    const double cathode = s.cathode;                   // its bypass cap is so big that it stays where it is
    curve.make (-9.0, 15.0, 0.0, [&] (double u)
    {
        s = {};
        stage.run (u - cathode, s, {});
        const double v = stage.run (u - cathode, s, {}), most = v > 0.0 ? up : down;
        return Steep<1>::Values { circuit::rounded (v, knee * most, most) };
    });
    rest = curve.value (0.0)[0];
}

void chime::Splitter::make (const Parts& p)
{
    const double beyond = 4.0 * p.smooth;
    plates.make (p.volts.front() - beyond, p.volts.back() + beyond, 0.0, [&p] (double u)
    {
        return Steep<2>::Values { rounding (p.volts, p.driven, p.smooth, u), rounding (p.volts, p.other, p.smooth, u) };
    });
    rest = plates.value (0.0);
    conducts = p.conducts;
    draws = p.draws;
}

void chime::Coupling::prepare (const Parts& p, double fs) noexcept
{
    // the wiring's capacitance as it has to be at this rate to do at 13 kHz what it does in the circuit
    const double turn = circuit::kPi * 13.0e3 / fs;
    plate = 1.0 / p.source;
    twoStray = 4.0 * p.stray * fs * turn / std::tan (turn);
    node = plate + 0.5 * twoStray;
    cutOhms = 0.5 / (p.cut * fs);
    capOhms = 0.5 / (p.coupling * fs);
    open = 1.0 / (p.leak + capOhms);
    const double on = 1.0 / p.leak + 1.0 / p.grid, share = 1.0 / (1.0 + on * capOhms);
    conducting = on * share;
    pull = share / p.grid;
}

void chime::Coupling::State::flush() noexcept
{
    for (auto* v : { &strayA, &strayB, &cut, &a, &b }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
}

void chime::Pentodes::make (const Parts& p)
{
    parts = p;
    const double from = p.volts.front(), to = p.volts.back();
    curve.make (2.0 * from, 1.2 * to, [&] (double v) { return rounding (p.volts, p.current, p.smooth, v); });
    rest = circuit::solveFalling ([this, &p] (double k) { return 2.0 * p.follow * curve.value (-k) - k; }, 0.0, -from);
}

void chime::Pentodes::reset (State& s) const noexcept
{
    s = {};
    s.cathode = rest;
    curve.reset (s.a, -rest);
    curve.reset (s.b, -rest);
}

void chime::Plates::prepare (const Parts& p, const circuit::SpeakerLoad& l, double idle) noexcept
{
    parts = p;
    cab = l;
    at = l.gCoil + l.coilRise * (1.0 - l.gCoil) + l.peak * l.c2;
    across = 1.0 / at;
    coil = (1.0 - l.gCoil) * (1.0 - l.coilRise);
    coneA = l.peak * l.c1;
    coneB = l.peak * l.c2;
    hold = at * p.give;
    rest = lost (0.0, idle, idle);
}

struct ChimeCircuit::Tubes
{
    chime::Stage first, normal;
    chime::Driver second;
    chime::Splitter splitter;
    chime::Pentodes power;
    Tubes()
    {
        // the plate's voltage around its rest, over the grid's against the cathode
        chime::Stage::Parts bright { { -5.0, -3.5, -2.5, -1.8, -1.2, -0.72, -0.42, -0.12, 0.3, 1.0, 2.5, 5.0 },
                                     { 129.8, 95.1, 67.6, 67.3, 31.1, 0.0, -14.1, -21.1, -22.6, -22.8, -33.0, -31.7 } };
        bright.smooth = 0.09109;
        bright.rest = 0.72;
        bright.swing = 152.8e3;
        bright.cathode = 350.0;
        bright.bypass = 10.28e-6;
        first.make (bright);

        chime::Stage::Parts plain { { -4.0, -2.8, -2.2, -1.8, -1.4, -0.9, -0.6, -0.3, 0.0, 0.6, 2.0, 4.5 },
                                    { 44.4, 42.4, 43.1, 35.7, 22.3, 0.0, -15.0, -25.6, -41.7, -38.0, -38.5, -73.3 } };
        plain.smooth = 0.1795;
        plain.rest = 0.9;
        plain.swing = 152.8e3;
        plain.cathode = 719.5;
        plain.bypass = 837.0e-6;
        normal.make (plain);

        //                                    supply plate    load     cathode bypass   source    (no cap in front of the grid that could charge)
        second.make (circuit::TriodeParts { 653.5, 100.0e3, 2.0e6, 335.4, 1.0e-3, 4.972e6, 1.0, 1.0e-3, 1.0 }, 0.832, 127.8, 46.32);

        // both plates over the voltage between the grids
        chime::Splitter::Parts tail { { -120.0, -60.0, -20.0, -8.0, -3.0, 0.0, 3.0, 8.0, 20.0, 45.0, 80.0, 130.0, 200.0, 300.0 },
                                      { 143.7, 178.8, 160.0, 122.1, 58.6, 0.0, -53.8, -86.5, -74.4, -58.7, -47.0, 18.0, 19.6, 44.7 },
                                      { -195.3, -196.9, -164.9, -126.9, -63.0, 0.0, 48.2, 92.9, 80.3, 76.5, 82.6, 91.2, 53.2, 46.6 } };
        tail.smooth = 2.842;
        tail.conducts = 83.89;
        tail.draws = 9.916e-6;
        splitter.make (tail);

        // nothing far below the cathode, and nearly all there is once the grid stands as high as the cathode
        chime::Pentodes::Parts pair { { -166.4, -130.0, -104.0, -83.2, -62.4, -41.6, -20.8, 0.0, 26.0, 72.8, 208.0 },
                                      { 0.0, 0.0000, 0.0001, 0.0024, 0.0659, 0.3113, 0.6761, 1.0000, 1.0000, 1.0001, 1.3081 } };
        pair.smooth = 7.505;
        pair.follow = 77.24;
        pair.seconds = 0.02797;
        power.make (pair);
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
    normalRate = tubes->normal.rateFor (fs);
    powerRate = tubes->power.rateFor (fs);
    circuit::SpeakerLoad cab;
    cab.prepare (76.0, 4.379, 2.744, 893.6, 5.237, fs);
    idle = tubes->power.idle();
    plates.prepare ({ { 0.9078, 0.8948 }, 2.431, 0.2473 }, cab, idle);
    coupling.prepare ({ 187.8e3, 126.5e-12, 1.138e-9, 11.77e-9, 1.444e6, 297.8e3 }, fs);
    blockCharge = tubes->splitter.draws / (kBlockFarads * fs);
    blockRecover = 1.0 / (kBlockSeconds * fs);
    gInBright = evened (kTopBright, 3, fs);
    gInNormal = evened (kTopNormal, 3, fs);
    gGridBright = evened (kGridBright, 4, fs);
    gSplitter = evened (kSplitterTop, 5, fs);          // (as measured: the splitter, the tubes and the plates together)
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gCoupleFirst = g (kFirstLows);
    gGridNormal = g (kGridNormal);
    gCouple = g (kMixLows);
    gLowShelf = g (kLowsHz);
    gTopShelf = g (kTopHz);
    gOpenShelf = g (kOpenHz);
    gDc = g (kOutLows);
}

void ChimeCircuit::reset (Channel& c) const noexcept
{
    if (tubes == nullptr) return;
    tubes->first.reset (c.brightStage);
    tubes->normal.reset (c.normalStage);
    tubes->second.reset (c.second);
    tubes->splitter.reset (c.bright);
    tubes->splitter.reset (c.normal);
    tubes->power.reset (c.power);
    plates.reset (c.plates, idle);
}

void ChimeCircuit::knobs (const AmpParams& p, std::array<double, numKnobs>& k) const noexcept
{
    k = { p.chime.normal, p.chime.brilliant, p.chime.low, p.chime.high, p.chime.cut, p.chime.volume };
}

void ChimeCircuit::set (const std::array<double, numKnobs>& k, Set& s) const noexcept
{
    const double bright = std::exp (through (kVolumeAt, kBrightTurn, k[brilliant])), plain = std::exp (through (kVolumeAt, kNormalTurn, k[normal]));
    volumePot (s.g.data() + gBright, bright, kBrightCap, k[brilliant], fs);
    volumePot (s.g.data() + gNormal, plain, kNormalCap, k[normal], fs);
    // how much of the splitter's work is Brilliant's when both play
    const double a = bright * bright * juce::jmin (1.0, k[brilliant]), b = plain * plain * juce::jmin (1.0, k[normal]);
    s.g[gShare] = b > 0.0 ? a / (a + b) : 1.0;
    coupling.branch (std::exp (through (kQuarters, kCutOhms, k[cut])), s.g.data() + gCut);
    s.g[gOpen] = gainOf (kOpenTop * juce::jmax (0.0, 1.0 - 0.2 * k[cut]));

    s.stack.design (network (kNetwork, through (kQuarters, kTrebleTurn, k[high]), through (kQuarters, kBassTurn, k[low])), fs);
    s.g[gLows] = gainOf (kMoreLows * juce::jmax (0.0, 0.2 * k[low] - 1.0)) - 1.0;
    s.g[gTops] = gainOf (-kLessTop * juce::jmax (0.0, 1.0 - 0.2 * k[high])) - 1.0;
    s.g[gVolume] = kOutput * circuit::volumeGain (k[volume]);
}

double ChimeCircuit::tick (Channel& c, double x, const Set& s) const noexcept
{
    const auto& g = s.g;
    const auto& t = *tubes;

    // Brilliant: a stage, its volume, the second stage with its follower, the network
    double b = c.coupleFirst.hp (t.first.run (c.inBright.lp (kGuitarBright * x, gInBright), c.brightStage, firstRate), gCoupleFirst);
    b = c.gridBright.lp (throughPot (b, c.potBright, g.data() + gBright), gGridBright);
    b = s.stack.run (t.second.run (-b, c.second), c.stack);
    b += g[gLows] * c.lows.lp (b, gLowShelf) + g[gTops] * c.tops.hp (b, gTopShelf);
    b = c.splitBright.lp (c.coupleBright.hp (-kMixBright * b, gCouple), gSplitter);

    // Normal: one stage and its volume, on the splitter's other grid; left alone while it is down
    if (g[gNormal + 1] > 0.0 || c.blocked > 0.0)
    {
        double a = t.normal.run (c.inNormal.lp (kGuitarNormal * x, gInNormal), c.normalStage, normalRate);
        a = throughPot (a, c.potNormal, g.data() + gNormal);
        a = c.splitNormal.lp (c.coupleNormal.hp (-kMixNormal * c.gridNormal.lp (a, gGridNormal), gCouple), gSplitter) - c.blocked;
        c.blocked += blockCharge * juce::jmax (0.0, a - t.splitter.conducts) - blockRecover * c.blocked;
        b -= a;
    }

    // The power amp plays what the splitter gave a sample ago (5 microseconds): so the processor can work on both halves at once,
    // instead of on one long chain
    const auto grids = coupling.run (c.drive, c.power.cathode, g.data() + gCut, c.coupling);
    const double out = plates.run (t.power.run (grids, c.power, powerRate), c.plates);

    // The splitter hears the difference. Which of its tubes is the driven one depends on the channel, and with both played
    // on how loud either is
    auto& drive = c.drive;
    drive = {};
    const double share = g[gShare];
    if (share > 0.0) { const auto v = t.splitter.run (b, c.bright); drive = { share * v[0], share * v[1] }; }
    if (share < 1.0) { const auto v = t.splitter.run (-b, c.normal); drive[0] += (1.0 - share) * v[1]; drive[1] += (1.0 - share) * v[0]; }
    if (g[gOpen] > 1.0) drive = { c.openA.highShelf (drive[0], gOpenShelf, g[gOpen]), c.openB.highShelf (drive[1], gOpenShelf, g[gOpen]) };

    return -g[gVolume] * c.dc.hp (out, gDc);
}

void ChimeCircuit::flush (Channel& c) const noexcept
{
    for (auto* f : { &c.inBright, &c.coupleFirst, &c.potBright, &c.gridBright, &c.lows, &c.tops, &c.coupleBright, &c.splitBright, &c.inNormal,
                     &c.potNormal, &c.gridNormal, &c.coupleNormal, &c.splitNormal, &c.openA, &c.openB, &c.dc, &c.plates.cab.coil }) f->flush();
    c.stack.flush();
    c.coupling.flush();
    for (auto* v : { &c.plates.cab.a, &c.plates.cab.b, &c.plates.free }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
    if (c.blocked < 1.0e-9) c.blocked = 0.0;
    // the cathodes come to rest instead of creeping up to it for ever
    tubes->first.settle (c.brightStage);
    tubes->normal.settle (c.normalStage);
    tubes->power.settle (c.power);
}

} // namespace stg
