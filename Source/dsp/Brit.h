#pragma once
#include "HeadKit.h"

namespace stg
{

/** The divider in front of the second tube, as it is wired: the first plate's own resistance, a resistor with a treble cap across it
    into the gain pot, and a second, larger cap from the pot's top to its wiper. Turned down it lets little but treble through,
    turned up it is flat. It is one chain, so the current through it is worked out at once, with its three caps (the grid's own is
    the third), and the pot may move while it plays. */
struct TrebleDivider
{
    double source = 0.0, series = 1.0, g4 = 0.0, g5 = 0.0, gg = 0.0;
    void prepare (double sourceOhms, double seriesOhms, double seriesCap, double potCap, double gridCap, double fs) noexcept
    {
        source = sourceOhms;
        g4 = 2.0 * seriesCap * fs;
        g5 = 2.0 * potCap * fs;
        gg = 2.0 * gridCap * fs;
        series = 1.0 / (1.0 / seriesOhms + g4);
    }
    struct State
    {
        double a = 0.0, b = 0.0, c = 0.0;
        void flush() noexcept { for (auto* v : { &a, &b, &c }) if (std::abs (*v) < 1.0e-30) *v = 0.0; }
    };
    /** `upper`, `lower`: the conductance of the pot above and below its wiper. */
    double run (double x, double upper, double lower, State& s) const noexcept
    {
        // the resistances above and below the wiper with their caps, and the whole chain's current, with one division
        const double a = upper + g5, b = lower + gg, ab = a * b, chain = (source + series) * ab + a + b, one = 1.0 / (ab * chain);
        const double ra = b * chain * one, rb = a * chain * one;
        const double held4 = g4 * s.a, held5 = g5 * s.b, heldG = gg * s.c;
        const double i = (x - held4 * series - held5 * ra - heldG * rb) * ab * ab * one;
        const double wiper = (i + heldG) * rb;
        s.a = 2.0 * (i + held4) * series - s.a;
        s.b = 2.0 * (i + held5) * ra - s.b;
        s.c = 2.0 * wiper - s.c;
        return wiper;
    }
};

/** A stage that clips hard, as a table with its first and second integral. run() averages the curve over three samples, along the
    straight lines between them and weighted towards the middle one (second-order antiderivative antialiasing): a sharp edge keeps
    far less of what would fold back than with circuit::Curve's average over two. One sample of delay. */
class HardCurve
{
public:
    static constexpr int cells = 512;                        // even: 0 lies between two of them
    /** `slope`: the curve's slope; the curve itself is 0 at 0. */
    template <typename Fn>
    void make (double range, Fn&& slope)
    {
        lo = -range;
        const double step = 2.0 * range / cells;
        inverse = 1.0 / step;
        constexpr int half = cells / 2, parts = 8;
        // the curve at the cells' ends and middles, summed up outwards from 0
        std::vector<double> f ((size_t) (2 * cells) + 1, 0.0);
        const double h = 0.5 * step / parts;
        for (int side : { -1, 1 })
            for (int i = 0; i < cells; ++i)
            {
                double sum = 0.0;
                for (int k = 0; k < parts; ++k)
                {
                    const double a = side * (0.5 * step * i + h * k), b = a + side * h;
                    sum += (slope (a) + 4.0 * slope (0.5 * (a + b)) + slope (b)) / 6.0;
                }
                f[(size_t) (cells + side * (i + 1))] = f[(size_t) (cells + side * i)] + side * h * sum;
            }
        // both integrals are 0 at 0, so that a quiet signal is worked out from small numbers
        const double area = step * step;
        auto fill = [&] (int i, double G, double F) -> const Cell&
        {
            const double a = f[(size_t) (2 * i)], b = f[(size_t) (2 * i + 2)], mean = (a + 4.0 * f[(size_t) (2 * i + 1)] + b) / 6.0;
            return table[(size_t) i] = { G, step * F, 0.5 * area * a, area * (3.0 * mean - 2.0 * a - b) / 3.0, 0.25 * area * (a + b - 2.0 * mean) };
        };
        double G = 0.0, F = 0.0;
        for (int i = half; i < cells; ++i)
        {
            const auto& c = fill (i, G, F);
            G += c.g1 + c.g2 + c.g3 + c.g4;
            F += inverse * (2.0 * c.g2 + 3.0 * c.g3 + 4.0 * c.g4);
        }
        top = { G, F, f[(size_t) (2 * cells)], (f[(size_t) (2 * cells)] - f[(size_t) (2 * cells - 2)]) * inverse };
        G = F = 0.0;
        for (int i = half - 1; i >= 0; --i)
        {
            const auto& c = fill (i, 0.0, 0.0);
            F -= inverse * (2.0 * c.g2 + 3.0 * c.g3 + 4.0 * c.g4);
            G -= step * F + c.g2 + c.g3 + c.g4;
            fill (i, G, F);
        }
        bottom = { G, F, f[0], (f[2] - f[0]) * inverse };
    }

    /** The curve at one place: its two integrals, itself and its slope. Outside the table it goes on straight. */
    struct Point { double G = 0.0, F = 0.0, f = 0.0, slope = 0.0; };
    Point at (double u) const noexcept
    {
        const double p = (u - lo) * inverse;
        if (! (p >= 0.0 && p < (double) cells))
        {
            const auto& e = p < 0.0 ? bottom : top;
            const double d = p < 0.0 ? u - lo : u + lo;
            return { e.G + d * (e.F + d * (0.5 * e.f + e.slope * d * (1.0 / 6.0))), e.F + d * (e.f + 0.5 * e.slope * d), e.f + e.slope * d, e.slope };
        }
        const auto i = (size_t) p;
        const double t = p - (double) i;
        const auto& c = table[i];
        return { c.G + t * (c.g1 + t * (c.g2 + t * (c.g3 + t * c.g4))), inverse * (c.g1 + t * (2.0 * c.g2 + t * (3.0 * c.g3 + t * 4.0 * c.g4))),
                 2.0 * inverse * inverse * (c.g2 + t * (3.0 * c.g3 + t * 6.0 * c.g4)), 6.0 * inverse * inverse * inverse * (c.g3 + t * 4.0 * c.g4) };
    }

    struct State { double x1 = 0.0, x2 = 0.0, G1 = 0.0, mean1 = 0.0; bool moving = false; };
    void reset (State& s) const noexcept { s = {}; }
    double run (double x, State& s) const noexcept { return run (x, at (x), s); }
    /** `here`: the curve at x, where that is known already. */
    double run (double x, const Point& here, State& s) const noexcept
    {
        constexpr double still = 1.0e-3, near = 1.0e-4;      // volts from sample to sample
        const double d = x - s.x1, all = x - s.x2;
        double y, now = 0.0;
        if (std::abs (d) < still && std::abs (s.x1 - s.x2) < still)
        {
            y = at ((x + s.x1 + s.x2) * (1.0 / 3.0)).f;
            s.moving = false;                                // what the next sample may need of this one, it works out itself
        }
        else
        {
            // `now`: the first integral's mean on the way here, from the second one's difference; close together, from three points
            if (! s.moving) { s.G1 = at (s.x1).G; s.mean1 = close (s.x1, s.x2); }
            now = std::abs (d) > near ? (here.G - s.G1) / d : close (x, s.x1);
            if (std::abs (all) > near) y = 2.0 * (now - s.mean1) / all;
            else
            {
                const double m = 0.5 * (x + s.x2), q = m - s.x1;
                const auto middle = at (m);
                y = 2.0 / q * (middle.F + (s.G1 - middle.G) / q);
            }
            s.moving = true;
        }
        s.x2 = s.x1;
        s.x1 = x;
        s.G1 = here.G;
        s.mean1 = now;
        return y;
    }

private:
    struct Cell { double G = 0.0, g1 = 0.0, g2 = 0.0, g3 = 0.0, g4 = 0.0; };      // the second integral's powers across the cell
    std::array<Cell, (size_t) cells> table {};
    Point bottom, top;
    double lo = -1.0, inverse = 1.0;

    /** The first integral's mean between two values that lie close together. */
    double close (double a, double b) const noexcept { return (at (a).F + 4.0 * at (0.5 * (a + b)).F + at (b).F) * (1.0 / 6.0); }
};

/** The curves average neighbouring samples, which keeps them from folding back and takes a little treble. This gives it back, so that
    the sound is the same at every rate. `amount`: a quarter of what the averages take, in units of the square of (pi f / fs), which is
    4/3 for each HardCurve and 1/2 for each Curve; a little less in use, as the shelves rise slightly further at the lower rates. It
    belongs in front of the next stage that clips, which would make the loss final. */
struct Sharpen
{
    double last = 0.0, before = 0.0;
    double run (double x, double amount) noexcept
    {
        const double y = last + amount * (2.0 * last - x - before);
        before = last;
        last = x;
        return y;
    }
};

/** Storm's circuit, in volts: a stage that leaves the lows behind and flattens both sides of the wave when it is hit hard; the gain
    pot with its two treble caps; a cold second stage, nearly straight, that runs out of current far down one side; a divider that is
    bright too; a third stage with the cathode follower behind it, where most of the crunch is made, one side before the other; the
    tone network with the master's pot as its load; the splitter's grid, which a Master far up drives into current on one side, so
    that the wave moves off its middle; and the power amp, which clips hard inside a strong feedback loop that Presence loosens in
    the highs. The loop is solved within each sample, so it is equally tight at every rate. Nothing in it sags: it answers a hard
    stroke at once and is back at once. The Low input skips the first stage. */
class BritCircuit
{
public:
    enum Knob { input, gain, low, mid, high, presence, master };
    static constexpr size_t numKnobs = 7;
    enum Gain { gInput, gUpper, gLower, gMaster, gMasterPole, gPresence, gPresencePole, gCone, gBark, gHighs };
    static constexpr size_t numGains = 10;
    struct Set { std::array<double, numGains> g {}; circuit::ToneStack stack; };
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole in, cathode, coupleA, coupleB, second, miller, body, edge, masterPot, coupleC;
        circuit::OnePole transformer, presence, barkHigh, barkLow, rise, air, leakage;
        TrebleDivider::State divider;
        HardCurve::State one, three, grid, power;
        circuit::Curve::State two;
        circuit::ToneStack::State stack;
        Sharpen sharpA, sharpB;
        std::array<double, 3> waiting {};                    // between the pieces of the chain
        double drive = 0.0;                                  // where the power amp's loop stood, and its curve there
        HardCurve::Point there;
        double coneA = 0.0, coneB = 0.0;
    };

    void prepare (double fs);
    void restart() noexcept {}
    void reset (Channel&) const noexcept;
    void knobs (const AmpParams&, std::array<double, numKnobs>&) const noexcept;
    void set (const std::array<double, numKnobs>&, Set&) const noexcept;
    bool block (double, Set&) noexcept { return false; }
    double tick (Channel&, double x, const Set&) const noexcept;
    void flush (Channel&) const noexcept;

    /** The tone network at three knobs (0..10), with the master's pot on it as its load. This, its parts and Low's taper (how far the
        pot is turned at a knob, 0..1) are open for tests. */
    static circuit::ToneStack::Analog toneStack (double low, double mid, double high) noexcept;
    struct ToneParts { double highPot, lowPot, midPot, slope, highCap, lowCap, midCap, load, stop; };   // stop: what a pot keeps at its end
    static constexpr ToneParts kTone { 226.0e3, 0.989e6, 24.9e3, 34.1e3, 488.0e-12, 26.0e-9, 20.8e-9, 0.976e6, 120.0 };
    static double lowTurn (double knob) noexcept;

private:
    struct Tubes;
    static const Tubes& sharedTubes();
    double powerAmp (Channel&, double v, double presence, double presencePole) const noexcept;
    const Tubes* tubes = nullptr;
    double fs = 192000.0;
    TrebleDivider divider;
    circuit::Pot second;
    double gIn = 0.0, gCathode = 0.0, gCoupleA = 0.0, gCoupleB = 0.0, gCoupleC = 0.0, gMiller = 0.0, gBody = 0.0, gEdge = 0.0;
    double gTransformerLow = 0.0, gBarkHigh = 0.0, gBarkLow = 0.0, gRise = 0.0, gAir = 0.0, gLeakage = 0.0;
    double cone1 = 0.0, cone2 = 0.0, cone3 = 0.0;
};

/** Storm, the violet head: barking and cutting, between Chime and Tight. It answers the pick, cleans up from the guitar's volume and
    takes a pedal in front well. Gain is its preamp volume, bright when it is low: just breaking up around 2, a crunch by 3, a wall
    from 6 on. Low, Mid and High are the passive tone network, Presence opens the power amp's top, and Master is what the power tubes
    get: up to about 3 it sets the level, beyond that they give in, too. Low input: one stage less. Power is the engine's switch,
    standby handled here, as in Amp. (The code and the parameters call it `brit`, whatever its name is on screen.) */
class Brit : public circuit::Head<BritCircuit> {};

} // namespace stg
