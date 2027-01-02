#pragma once
#include "HeadKit.h"

namespace stg
{

/** The blocks only this amp has. Tables are made on the message thread; what runs per sample is nothing but arithmetic. */
namespace chime
{
/** Curves over the same volts, for what is driven hardest: a loud wave crosses their short straight part within one sample.
    Like circuit::Curve they give the average over the way the input takes, but over two samples with the weight of a triangle
    (from the second antiderivative), which leaves far less to fold back. */
template <size_t curves>
class Steep
{
public:
    static constexpr int cells = 512;
    using Values = std::array<double, curves>;

    template <typename Fn> void make (double from, double to, double rest, Fn&& fn)
    {
        lo = from;
        hi = to;
        step = (to - from) / cells;
        inverse = 1.0 / step;
        Values F {}, G {}, f = fn (from);
        for (int i = 0; i < cells; ++i)
        {
            const Values mid = fn (from + (i + 0.5) * step), next = fn (from + (i + 1.0) * step);
            for (size_t k = 0; k < curves; ++k)
            {
                // a parabola through both ends with the cell's own mean, so that curve and antiderivatives belong together exactly
                const double mean = (f[k] + 4.0 * mid[k] + next[k]) / 6.0, c2 = 3.0 * mean - 2.0 * f[k] - next[k], c3 = f[k] + next[k] - 2.0 * mean;
                table[(size_t) i][k] = { G[k], F[k], f[k], c2, c3 };
                G[k] += step * (F[k] + step * (f[k] / 2.0 + c2 / 3.0 + c3 / 4.0));
                F[k] += step * mean;
                const double slope = (next[k] - f[k]) * inverse;
                if (i == 0) below[k] = { 0.0, 0.0, f[k], slope };
                above[k] = { G[k], F[k], next[k], slope };
            }
            f = next;
        }
        // counted from the resting point on, so that small signals keep all their digits
        Values F0, G0;
        integrals (rest, F0, G0);
        for (size_t k = 0; k < curves; ++k)
        {
            auto shift = [&] (double& second, double& first, double at) { second -= G0[k] + F0[k] * (at - rest); first -= F0[k]; };
            for (int i = 0; i < cells; ++i) shift (table[(size_t) i][k].G, table[(size_t) i][k].F, from + i * step);
            shift (below[k].G, below[k].F, from);
            shift (above[k].G, above[k].F, to);
        }
    }

    struct State { double x = 0.0; Values F {}, G {}, rise {}; };
    void reset (State& s, double x) const noexcept
    {
        s.x = x;
        integrals (x, s.F, s.G);
        s.rise = value (x);
        for (auto& r : s.rise) r *= 0.5;
    }
    Values run (double x, State& s) const noexcept
    {
        Values F, G, y;
        integrals (x, F, G);
        const double d = x - s.x;
        if (std::abs (d) > 0.05 * step)
        {
            const double r = 1.0 / d;
            for (size_t k = 0; k < curves; ++k)
            {
                const double both = (G[k] - s.G[k]) * r * r;
                y[k] = s.rise[k] + both - s.F[k] * r;
                s.rise[k] = F[k] * r - both;
            }
        }
        else
        {
            const Values early = value (s.x + d / 3.0), late = value (x - d / 3.0);
            for (size_t k = 0; k < curves; ++k)
            {
                y[k] = s.rise[k] + 0.5 * early[k];
                s.rise[k] = 0.5 * late[k];
            }
        }
        s.x = x;
        s.F = F;
        s.G = G;
        return y;
    }
    Values value (double u) const noexcept
    {
        Values y;
        if (u <= lo || u >= hi)
        {
            const auto& e = u <= lo ? below : above;
            for (size_t k = 0; k < curves; ++k) y[k] = e[k].f + e[k].slope * (u - (u <= lo ? lo : hi));
            return y;
        }
        const double p = (u - lo) * inverse;
        const auto i = juce::jmin (cells - 1, (int) p);
        const double t = p - i;
        for (size_t k = 0; k < curves; ++k) { const auto& c = table[(size_t) i][k]; y[k] = c.f + t * (2.0 * c.c2 + 3.0 * t * c.c3); }
        return y;
    }

private:
    void integrals (double u, Values& F, Values& G) const noexcept
    {
        if (u <= lo || u >= hi)                         // outside the table the curves go on straight
        {
            const auto& e = u <= lo ? below : above;
            const double d = u - (u <= lo ? lo : hi);
            for (size_t k = 0; k < curves; ++k)
            {
                F[k] = e[k].F + d * (e[k].f + 0.5 * d * e[k].slope);
                G[k] = e[k].G + d * (e[k].F + d * (0.5 * e[k].f + d * e[k].slope / 6.0));
            }
            return;
        }
        const double p = (u - lo) * inverse;
        const auto i = juce::jmin (cells - 1, (int) p);
        const double t = p - i, h = step * t;
        for (size_t k = 0; k < curves; ++k)
        {
            const auto& c = table[(size_t) i][k];
            F[k] = c.F + h * (c.f + t * (c.c2 + t * c.c3));
            G[k] = c.G + h * (c.F + h * (0.5 * c.f + t * (c.c2 * (1.0 / 3.0) + t * 0.25 * c.c3)));
        }
    }
    struct Cell { double G = 0.0, F = 0.0, f = 0.0, c2 = 0.0, c3 = 0.0; };
    struct End { double G = 0.0, F = 0.0, f = 0.0, slope = 0.0; };
    std::array<std::array<Cell, curves>, (size_t) cells> table {};
    std::array<End, curves> below {}, above {};
    double lo = 0.0, hi = 1.0, step = 1.0, inverse = 1.0;
};

/** A first stage: its plate's voltage around the rest for the grid's voltage against the cathode, a curve through points,
    rounded over a few tenths of a volt. The cathode follows the current through its resistor and cap. */
class Stage
{
public:
    static constexpr size_t points = 12;
    struct Parts
    {
        std::array<double, points> volts {}, plate {};
        double smooth = 0.1, rest = 0.7;                // volts: how round, and where the cathode stands without a signal
        double swing = 150.0e3, cathode = 1.0e3, bypass = 1.0e-5;     // ohms on the plate, ohms and farads under the cathode
    };
    void make (const Parts&);
    double rateFor (double fs) const noexcept { return 1.0 / (parts.bypass * fs); }
    struct State { double cathode = 0.0; circuit::Curve::State curve; };
    void reset (State& s) const noexcept { s.cathode = parts.rest; curve.reset (s.curve, -parts.rest); }
    void settle (State& s) const noexcept { if (std::abs (s.cathode - parts.rest) < 1.0e-9) s.cathode = parts.rest; }
    double run (double in, State& s, double rate) const noexcept
    {
        const double y = curve.run (in - s.cathode, s.curve) - rest;
        s.cathode -= rate * (y / parts.swing + (s.cathode - parts.rest) / parts.cathode);
        return y;
    }

private:
    Parts parts;
    circuit::Curve curve;
    double rest = 0.0;
};

/** Brilliant's second stage with the follower that carries its plate's voltage to the network, as one curve: the grid conducts
    on one side and the tube ends on the other, and the follower runs out of supply here and of current there. */
class Driver
{
public:
    void make (const circuit::TriodeParts&, double knee, double up, double down);
    using State = Steep<1>::State;
    void reset (State& s) const noexcept { curve.reset (s, 0.0); }
    double run (double in, State& s) const noexcept { return curve.run (in, s)[0] - rest; }

private:
    Steep<1> curve;
    double rest = 0.0;
};

/** The phase splitter, two triodes on one long resistor: what the driven tube's plate and the other's do for the voltage between
    the grids. Driven far, the first plate can't stay down: the cathodes lift it up again, and both sides of the power amp pull. */
class Splitter
{
public:
    static constexpr size_t points = 14;
    struct Parts
    {
        std::array<double, points> volts {}, driven {}, other {};
        double smooth = 3.0;                            // volts
        double conducts = 80.0, draws = 1.0e-5;         // from that many volts on the grid takes `draws` amperes a volt
    };
    void make (const Parts&);
    using State = Steep<2>::State;
    void reset (State& s) const noexcept { plates.reset (s, 0.0); }
    std::array<double, 2> run (double u, State& s) const noexcept { const auto v = plates.run (u, s); return { v[0] - rest[0], v[1] - rest[1] }; }
    double conducts = 0.0, draws = 0.0;

private:
    Steep<2> plates;
    std::array<double, 2> rest {};
};

/** Between the splitter's plates and the power tubes' grids, solved as one network: Cut's cap and pot from plate to plate, the
    wiring's own capacitance, and a coupling cap to either grid, which charges as soon as that grid conducts. */
class Coupling
{
public:
    struct Parts { double source = 160.0e3, stray = 100.0e-12, cut = 1.0e-9, coupling = 10.0e-9, leak = 1.0e6, grid = 100.0e3; };
    void prepare (const Parts&, double fs) noexcept;
    static constexpr size_t numbers = 4;
    /** What Cut's pot makes of it, written to g[0..3]: siemens from plate to plate, and the network solved for none, one or both of
        the grids conducting. */
    void branch (double ohms, double* g) const noexcept
    {
        const double across = 1.0 / (ohms + cutOhms), k = node + across + open, l = node + across + conducting, square = across * across;
        g[0] = across;
        g[1] = 1.0 / (k * k - square);
        g[2] = 1.0 / (k * l - square);
        g[3] = 1.0 / (l * l - square);
    }

    struct State
    {
        double strayA = 0.0, strayB = 0.0, cut = 0.0, a = 0.0, b = 0.0;
        bool onA = false, onB = false;                  // which grids conduct
        void flush() noexcept;
    };
    /** In go the plates' voltages as they would be on their own, out come the grids'; above `cathode` a grid conducts. */
    std::array<double, 2> run (const std::array<double, 2>& own, double cathode, const double* g, State& s) const noexcept
    {
        const double across = g[0], p = plate * own[0] + s.strayA + across * s.cut, q = plate * own[1] + s.strayB - across * s.cut;
        double va = 0.0, vb = 0.0, ia = 0.0, ib = 0.0, ga = 0.0, gb = 0.0;
        for (int i = 0; i < 3; ++i)                     // first with the grids that conducted last; mostly that is it
        {
            const double slopeA = s.onA ? conducting : open, slopeB = s.onB ? conducting : open;
            const double pullA = slopeA * s.a + (s.onA ? pull * cathode : 0.0), pullB = slopeB * s.b + (s.onB ? pull * cathode : 0.0);
            const double inv = g[1 + (s.onA ? 1 : 0) + (s.onB ? 1 : 0)], x = p + pullA, y = q + pullB;
            va = ((node + across + slopeB) * x + across * y) * inv;
            vb = ((node + across + slopeA) * y + across * x) * inv;
            ia = slopeA * va - pullA;
            ib = slopeB * vb - pullB;
            ga = va - s.a - capOhms * ia;
            gb = vb - s.b - capOhms * ib;
            const bool nowA = ga > cathode, nowB = gb > cathode;
            if (nowA == s.onA && nowB == s.onB) break;
            s.onA = nowA;
            s.onB = nowB;
        }
        s.cut += 2.0 * cutOhms * across * (va - vb - s.cut);
        s.strayA = twoStray * va - s.strayA;
        s.strayB = twoStray * vb - s.strayB;
        s.a += 2.0 * capOhms * ia;
        s.b += 2.0 * capOhms * ib;
        return { ga, gb };
    }

private:
    double plate = 0.0, node = 1.0, twoStray = 0.0, cutOhms = 0.0, capOhms = 0.0, open = 0.0, conducting = 0.0, pull = 0.0;
};

/** The two pairs of power tubes: what each draws for its grid's voltage against the cathode, a curve through points, up to where
    the grid conducts; there it ends. Their common cathode follows the current of both. */
class Pentodes
{
public:
    static constexpr size_t points = 11;
    struct Parts
    {
        std::array<double, points> volts {}, current {};          // the current as a share of the most
        double smooth = 7.0, follow = 80.0, seconds = 0.03;       // volts: how round; the cathode's volts for that most, and how fast
    };
    void make (const Parts&);
    double rateFor (double fs) const noexcept { return circuit::follow (parts.seconds, fs); }
    struct State { double cathode = 0.0; circuit::Curve::State a, b; };
    void reset (State&) const noexcept;
    void settle (State& s) const noexcept { if (std::abs (s.cathode - rest) < 1.0e-9) s.cathode = rest; }
    std::array<double, 2> run (const std::array<double, 2>& grids, State& s, double rate) const noexcept
    {
        const double i = curve.run (grids[0] - s.cathode, s.a), j = curve.run (grids[1] - s.cathode, s.b);
        s.cathode += rate * (parts.follow * (i + j) - s.cathode);
        return { i, j };
    }
    double idle() const noexcept { return curve.value (-rest); }

private:
    Parts parts;
    circuit::Curve curve;
    double rest = 0.0;
};

/** What the tubes' current makes on the cab. A tube that pulls can take its plate only so far down: past `knee` it gives way, the
    more firmly the more it draws, which holds the voltage and takes the ring out of the cone. */
class Plates
{
public:
    struct Parts
    {
        std::array<double, 2> knee { 0.9, 0.9 };        // either side
        double give = 2.5, soft = 0.3;                  // how firmly it holds, and how gradually that begins
    };
    void prepare (const Parts&, const circuit::SpeakerLoad&, double idle) noexcept;
    struct State { circuit::SpeakerLoad::State cab; double free = 0.0, a = 0.0, b = 0.0; };
    void reset (State& s, double idle) const noexcept { s = {}; s.a = s.b = idle; }
    double run (const std::array<double, 2>& draw, State& s) const noexcept
    {
        // the cab answers at once with `at` volts per unit of current, on top of what it still holds
        auto& c = s.cab;
        const double held = coil * c.coil.s + coneA * c.a - coneB * c.b, free = at * (draw[0] - draw[1]) + held;
        // what the plates take off that, as the average over the way from the last sample to this one (Gauss, two points),
        // against aliasing
        constexpr double early = 0.21132486540518712, late = 1.0 - early;
        const double df = free - s.free, da = draw[0] - s.a, db = draw[1] - s.b;
        const double first = lost (s.free + early * df, s.a + early * da, s.b + early * db), second = lost (s.free + late * df, s.a + late * da, s.b + late * db);
        const double volts = free + rest - 0.5 * (first + second);
        s.free = free;
        s.a = draw[0];
        s.b = draw[1];
        const double i = (volts - held) * across;       // the current that is left for the cab
        c.coil.lp (i, cab.gCoil);
        const double v = i - c.b, band = cab.c1 * c.a + cab.c2 * v, body = c.b + cab.c2 * c.a + cab.c3 * v;
        c.a = 2.0 * band - c.a;
        c.b = 2.0 * body - c.b;
        return volts;
    }

private:
    /** The voltage lost where the cab would have `free`, for what either side draws. */
    double lost (double free, double a, double b) const noexcept
    {
        const double u = free - parts.knee[0], v = -free - parts.knee[1], p = hold * a, q = hold * b, p1 = 1.0 + p, q1 = 1.0 + q;
        return 0.5 * (p * q1 * (u + std::sqrt (u * u + parts.soft)) - q * p1 * (v + std::sqrt (v * v + parts.soft))) / (p1 * q1);
    }
    Parts parts;
    circuit::SpeakerLoad cab;
    double at = 1.0, across = 1.0, coil = 0.0, coneA = 0.0, coneB = 0.0, hold = 0.0, rest = 0.0;
};
}

/** Chime's circuit, in volts: two channels played together. Normal is one stage and its volume; Brilliant is a stage, a small
    coupling cap that keeps the lows back, a volume that stays bright when it is turned down, a second stage with a follower and
    a bass and treble network. Each has one of the phase splitter's two grids, both with the wave the same way up, so they add.
    Cut takes the top off between the splitter's plates. Four small power tubes, biased by their own current and with no
    feedback around them, drive the cab: they idle hot and give early, their coupling caps charge under hard playing, and the
    cab's impedance stays in the sound: round lows, and an edge on every pick where the coils kick. */
class ChimeCircuit
{
public:
    enum Knob { normal, brilliant, low, high, cut, volume };
    static constexpr size_t numKnobs = 6;
    // a volume pot takes three numbers
    enum Gain { gNormal, gBright = gNormal + 3, gCut = gBright + 3, gShare = gCut + chime::Coupling::numbers, gLows, gTops, gOpen, gVolume };
    static constexpr size_t numGains = gVolume + 1;
    struct Set { std::array<double, numGains> g {}; circuit::ToneStack stack; };
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole inBright, coupleFirst, potBright, gridBright, lows, tops, coupleBright, splitBright;
        circuit::OnePole inNormal, potNormal, gridNormal, coupleNormal, splitNormal, openA, openB, dc;
        chime::Stage::State normalStage, brightStage;
        chime::Driver::State second;
        circuit::ToneStack::State stack;
        chime::Splitter::State bright, normal;
        chime::Coupling::State coupling;
        chime::Pentodes::State power;
        chime::Plates::State plates;
        std::array<double, 2> drive {};                      // the splitter's plates, a sample ago
        double blocked = 0.0;                                // what Normal's coupling cap has charged to at the splitter
    };

    void prepare (double fs);
    void restart() noexcept {}
    void reset (Channel&) const noexcept;
    void knobs (const AmpParams&, std::array<double, numKnobs>&) const noexcept;
    void set (const std::array<double, numKnobs>&, Set&) const noexcept;
    bool block (double, Set&) noexcept { return false; }
    double tick (Channel&, double x, const Set&) const noexcept;
    void flush (Channel&) const noexcept;

private:
    struct Tubes;
    static const Tubes& sharedTubes();
    const Tubes* tubes = nullptr;
    double fs = 192000.0;
    chime::Coupling coupling;
    chime::Plates plates;
    double firstRate = 0.0, normalRate = 0.0, powerRate = 0.0, blockCharge = 0.0, blockRecover = 0.0, idle = 0.0;
    double gInBright = 0.0, gInNormal = 0.0, gCoupleFirst = 0.0, gGridBright = 0.0, gGridNormal = 0.0, gCouple = 0.0, gSplitter = 0.0;
    double gLowShelf = 0.0, gTopShelf = 0.0, gOpenShelf = 0.0, gDc = 0.0;
};

/** Chime, the copper head: bright, open and quick to answer; clean when it is played softly, singing when it is pushed. Normal
    and Brilliant are its two channels' volumes, Low and High the Brilliant channel's tone, Cut darkens the power amp (0 = open),
    Volume is how loud it leaves (6 dB a step), after everything. Power is the engine's switch, standby handled here, as in Amp. */
class Chime : public circuit::Head<ChimeCircuit> {};

} // namespace stg
