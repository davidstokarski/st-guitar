#pragma once
#include <st_shell/st_shell.h>
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
#include <vector>

/*  Small circuit blocks the Drive pedal and the Tight amp are built from. They run per sample, in double (the antiderivative
    antialiasing needs it), with the state in plain structs so a part keeps one per channel. Tables are made on the message
    thread, once for every instance.
    Filters are topology-preserving (trapezoidal, pre-warped), so a corner sits where it is meant to at every rate. All
    of it is real-time safe: no allocation, nothing but arithmetic. */
namespace stg::circuit
{

constexpr double kPi = 3.14159265358979323846;
/** What full scale is in the circuits: a humbucker's palm mutes peak around half a volt, a DI's at -12 to -6 dBFS. */
constexpr double kFullScaleVolts = 1.4;
/** What leaves a part: nothing once it has rung out (-300 dB), so no filter after it is left with denormals to chew on. */
inline float settled (double v) noexcept { return std::abs (v) < 1.0e-15 ? 0.0f : (float) v; }

/** The instantaneous gain G of a trapezoidal one-pole at `hz` (kept below 0.45 x the rate). */
inline double onePoleGain (double hz, double fs) noexcept
{
    const double w = std::tan (kPi * juce::jlimit (1.0e-3, 0.45 * fs, hz) / fs);
    return w / (1.0 + w);
}

/** Per-sample factor of an exponential follower with time constant `seconds`. */
inline double follow (double seconds, double fs) noexcept { return 1.0 - std::exp (-1.0 / (juce::jmax (1.0e-6, seconds) * fs)); }

/** One-pole (trapezoidal) state: lp() returns the low-pass, the high-pass is x - lp. */
struct OnePole
{
    double s = 0.0;
    double lp (double x, double G) noexcept
    {
        const double v = (x - s) * G;
        const double y = v + s;
        s = y + v;
        return y;
    }
    double hp (double x, double G) noexcept { return x - lp (x, G); }
    /** First-order shelves around the one-pole's corner: `gain` below (low shelf) or above (high shelf), 1 on the other side. */
    double lowShelf (double x, double G, double gain) noexcept { const double l = lp (x, G); return x + (gain - 1.0) * l; }
    double highShelf (double x, double G, double gain) noexcept { const double l = lp (x, G); return l + gain * (x - l); }
    void flush() noexcept { if (std::abs (s) < 1.0e-30) s = 0.0; }
};

/** A mono guitar comes in as two equal channels: then a part works out the first and copies it, bit for bit what the second
    would be. Once they differ (a stereo guitar, the Doubler's second take) both run, the second one from where the first one
    stands. When they have been the same again for half a second one is enough: what the second still remembers of the
    difference is let go then, unheard, because the engine plays the first one's copy by that time (Shadow). */
class Twins
{
public:
    void prepare (double fs) noexcept { enough = juce::roundToInt (0.5 * fs); }
    void reset() noexcept { alike = true; same = 0; }
    /** Before each chunk. True: from here on they differ, so the second channel takes over the first one's state. */
    bool part (const float* const* x, int n) noexcept
    {
        if (std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) == 0)
        {
            if (! alike && (same += n) >= enough) alike = true;
            return false;
        }
        same = 0;
        return std::exchange (alike, false);
    }
    bool linked() const noexcept { return alike; }
    int channels() const noexcept { return alike ? 1 : 2; }

private:
    bool alike = true;
    int same = 0, enough = 24000;
};

//==============================================================================
/** The extra oversampling inside the pedal and the amp: a clipping stage makes harmonics far beyond what the engine's own
    oversampling holds, and what folds back is the hard, glassy edge that gives a digital amp away. These parts therefore
    run at 176 kHz or more whatever the setting: 2x or 4x on top of the rate they are given, through polyphase half-band
    filters of allpasses (elliptic, over 90 dB, next to no delay). */
struct HalfBand
{
    static constexpr int maxCoeffs = 10;
    int count = 4;
    std::array<double, maxCoeffs> a {};

    /** `transition`: from the end of the passband to a quarter of the higher rate, as a share of that rate. */
    void design (int coeffs, double transition) noexcept
    {
        count = juce::jlimit (1, maxCoeffs, coeffs);
        double k = std::tan ((1.0 - 2.0 * transition) * kPi / 4.0);
        k *= k;
        const double root = std::pow (1.0 - k * k, 0.25), e = 0.5 * (1.0 - root) / (1.0 + root), e4 = e * e * e * e;
        const double q = e * (1.0 + e4 * (2.0 + e4 * (15.0 + 150.0 * e4)));
        const double order = 2.0 * count + 1.0;
        for (int c = 1; c <= count; ++c)
        {
            double num = 0.0, den = 0.5;
            for (int i = 0; i < 8; ++i) num += (i % 2 == 0 ? 1.0 : -1.0) * std::pow (q, i * (i + 1.0)) * std::sin ((2.0 * i + 1.0) * c * kPi / order);
            for (int i = 1; i < 8; ++i) den += (i % 2 == 0 ? 1.0 : -1.0) * std::pow (q, (double) i * i) * std::cos (2.0 * i * c * kPi / order);
            const double w = std::pow (q, 0.25) * num / den, w2 = w * w;
            const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
            a[(size_t) (c - 1)] = (1.0 - x) / (1.0 + x);
        }
    }

    struct State
    {
        std::array<double, maxCoeffs> x {}, y {};
        void flush() noexcept
        {
            for (auto& v : x) if (std::abs (v) < 1.0e-30) v = 0.0;
            for (auto& v : y) if (std::abs (v) < 1.0e-30) v = 0.0;
        }
    };

    /** The two branches of allpasses: every second coefficient each. */
    void branches (double& even, double& odd, State& s) const noexcept
    {
        for (int i = 0; i < count; ++i)
        {
            double& v = i % 2 == 0 ? even : odd;
            const auto k = (size_t) i;
            const double out = a[k] * (v - s.y[k]) + s.x[k];
            s.x[k] = v;
            s.y[k] = out;
            v = out;
        }
    }
    void up (double in, double& first, double& second, State& s) const noexcept { first = second = in; branches (first, second, s); }
    double down (double first, double second, State& s) const noexcept { branches (second, first, s); return 0.5 * (first + second); }
};

struct Inner
{
    int factor = 1;                                            // 1, 2 or 4
    HalfBand near, far;

    /** Returns the rate the part runs at. */
    double prepare (double fs) noexcept
    {
        factor = fs < 60000.0 ? 4 : fs < 250000.0 ? 2 : 1;
        const double top = juce::jmin (20000.0, 0.454 * fs);
        near.design (fs < 60000.0 ? 10 : 5, 0.25 - 0.5 * top / fs);
        far.design (4, 0.25 - 0.25 * top / fs);
        return fs * factor;
    }

    struct State
    {
        HalfBand::State upNear, downNear, upFar, downFar;
        void flush() noexcept { for (auto* h : { &upNear, &downNear, &upFar, &downFar }) h->flush(); }
    };

    /** One sample through `tick`, which is called `factor` times. */
    template <typename Tick>
    double run (double x, State& s, Tick&& tick) const noexcept
    {
        if (factor == 1) return tick (x);
        double a, b;
        near.up (x, a, b, s.upNear);
        if (factor == 2)
        {
            a = tick (a);
            b = tick (b);
            return near.down (a, b, s.downNear);
        }
        for (double* v : { &a, &b })
        {
            double p, q;
            far.up (*v, p, q, s.upFar);
            p = tick (p);
            q = tick (q);
            *v = far.down (p, q, s.downFar);
        }
        return near.down (a, b, s.downNear);
    }
};

//==============================================================================
/** A curve in a table, with its antiderivative: any shape a circuit gives costs the same few multiplications. The cells hold
    a cubic for the antiderivative that meets the curve at both ends, so the two belong together exactly; outside the table
    the curve goes on straight. */
class Curve
{
public:
    static constexpr int cells = 512;

    template <typename Fn>
    void make (double from, double to, Fn&& fn)
    {
        lo = from;
        step = (to - from) / cells;
        inverse = 1.0 / step;
        std::vector<double> f ((size_t) cells + 1), mid ((size_t) cells);
        for (int i = 0; i <= cells; ++i) f[(size_t) i] = fn (from + i * step);
        for (int i = 0; i < cells; ++i) mid[(size_t) i] = fn (from + (i + 0.5) * step);
        double F = 0.0;
        for (int i = 0; i < cells; ++i)
        {
            const double a = f[(size_t) i], b = f[(size_t) i + 1], mean = (a + 4.0 * mid[(size_t) i] + b) / 6.0;
            table[(size_t) i] = { F, a, 3.0 * mean - 2.0 * a - b, a + b - 2.0 * mean };
            F += step * mean;
        }
        below = (f[1] - f[0]) * inverse;
        above = (f[(size_t) cells] - f[(size_t) cells - 1]) * inverse;
        hi = to;
        hiF = F;
        hif = f[(size_t) cells];
    }

    /** The curve and its antiderivative at u. */
    double value (double u) const noexcept
    {
        if (u <= lo) return table[0].f + below * (u - lo);
        if (u >= hi) return hif + above * (u - hi);
        const double p = (u - lo) * inverse;
        const auto i = juce::jmin (cells - 1, (int) p);
        const double t = p - i;
        const auto& c = table[(size_t) i];
        return c.f + t * (2.0 * c.c2 + 3.0 * t * c.c3);
    }
    double integral (double u) const noexcept
    {
        if (u <= lo) { const double d = u - lo; return d * (table[0].f + 0.5 * below * d); }
        if (u >= hi) { const double d = u - hi; return hiF + d * (hif + 0.5 * above * d); }
        const double p = (u - lo) * inverse;
        const auto i = juce::jmin (cells - 1, (int) p);
        const double t = p - i;
        const auto& c = table[(size_t) i];
        return c.F + step * t * (c.f + t * (c.c2 + t * c.c3));
    }

    /** First-order antiderivative antialiasing: the average of the curve over the straight line between two samples, which
        takes most of what would fold back away (half a sample of delay). */
    struct State { double x = 0.0, F = 0.0; };
    void reset (State& s, double x = 0.0) const noexcept { s.x = x; s.F = integral (x); }
    double run (double x, State& s) const noexcept
    {
        const double F = integral (x), d = x - s.x;
        const double y = std::abs (d) > 1.0e-5 ? (F - s.F) / d : value (0.5 * (x + s.x));
        s.x = x;
        s.F = F;
        return y;
    }

private:
    struct Cell { double F = 0.0, f = 0.0, c2 = 0.0, c3 = 0.0; };
    std::array<Cell, (size_t) cells> table {};
    double lo = -1.0, hi = 1.0, step = 1.0, inverse = 1.0, below = 0.0, above = 0.0, hiF = 0.0, hif = 0.0;
};

//==============================================================================
/** The zero of a falling function between lo and hi (regula falsi, the Illinois way). */
template <typename Fn>
double solveFalling (Fn&& fn, double lo, double hi)
{
    double a = fn (lo), b = fn (hi);
    if (a <= 0.0) return lo;
    if (b >= 0.0) return hi;
    const double close = 1.0e-15 * (hi - lo);
    for (int i = 0, side = 0; i < 80 && hi - lo > close; ++i)
    {
        const double m = i % 8 == 7 ? 0.5 * (lo + hi) : (lo * b - hi * a) / (b - a), v = fn (m);
        if (std::abs (v) < 1.0e-18) return m;
        if (v > 0.0) { lo = m; a = v; if (side == 1) b *= 0.5; side = 1; }
        else         { hi = m; b = v; if (side == -1) a *= 0.5; side = -1; }
    }
    return 0.5 * (lo + hi);
}

/** The usual fit of a small triode's plate current: the numbers are the tube's. */
struct TubeFit { double mu = 100.0, power = 1.4, scale = 1060.0, cut = 600.0, knee = 300.0; };
inline double softplus (double x) noexcept { return x > 30.0 ? x : x < -30.0 ? 0.0 : std::log1p (std::exp (x)); }
/** Amperes, for the grid's and the plate's voltage against the cathode. */
inline double plateCurrent (double grid, double plate, const TubeFit& t = {}) noexcept
{
    if (plate <= 0.0) return 0.0;
    const double e = plate / t.cut * softplus (t.cut * (1.0 / t.mu + grid / std::sqrt (t.knee + plate * plate)));
    return 2.0 * std::pow (e, t.power) / t.scale;
}

/** The parts around one half of a small dual triode (mu 100) as a gain stage. */
struct TriodeParts
{
    double supply = 320.0, plate = 100.0e3, load = 500.0e3;    // volts, ohms; the load is what the next stage puts on the plate
    double cathode = 1.8e3, bypass = 1.0e-6;                   // ohms, farads (0: not bypassed, the cathode follows at once)
    double source = 200.0e3;                                   // ohms the grid sees: what limits the current it draws
    double coupling = 22.0e-9, leak = 1.0e6;                   // the cap in front of it and the resistance it recovers through
    double divider = 1.0;                                      // the share of that cap's voltage that reaches the grid
};

/** One triode stage in volts, solved from the tube's curves and its load line when it is made: the plate voltage against the
    grid, soft where the grid starts to draw current and rounded into cutoff on the other side, never the same on both. Two
    things move while it plays, and make it breathe: the bypassed cathode follows the current it carries, and the grid's
    current charges the coupling cap, which pushes the bias towards cutoff until it leaks away. */
class Triode
{
public:
    void make (const TriodeParts& p)
    {
        parts = p;
        // at rest
        restI = solve ([&p] (double i) { return plateCurrent (-i * p.cathode, p.supply - i * (p.plate + p.cathode)) - i; }, 0.0, p.supply / (p.plate + p.cathode));
        const double restPlate = p.supply - restI * p.plate;
        swing = p.plate * p.load / (p.plate + p.load);
        const bool bypassed = p.bypass > 0.0;
        restCathode = restI * p.cathode;

        // u = the source's voltage (against the cathode where that is held by its cap); for a grid-cathode voltage v:
        auto currentAt = [this, restPlate, bypassed, &p] (double v)
        {
            return solve ([&] (double i)
                          {
                              const double plate = restPlate - (i - restI) * swing;
                              return plateCurrent (v, plate - (bypassed ? restCathode : i * p.cathode)) - i;
                          }, 0.0, 2.0e-2);
        };
        auto drive = [bypassed, currentAt, &p] (double v)
        {
            const double grid = gridCurrent (v);
            return v + p.source * grid + (bypassed ? 0.0 : p.cathode * (currentAt (v) + grid));
        };
        onset = drive (0.1) - p.source * gridCurrent (0.1);                             // from here on the grid conducts
        const double from = bypassed ? -9.0 : -12.0, to = bypassed ? 15.0 : 60.0;
        curve.make (from, to, [&] (double u)
        {
            const double v = solve ([&] (double g) { return u - drive (g); }, -60.0, 6.0);
            return (restI - currentAt (v)) * swing;
        });
        // where it settles without a signal, by the table itself: then silence in is silence out, to the last bit
        if (bypassed)
            restCathode = solve ([this, &p] (double k) { return restI - curve.value (-k) / swing + juce::jmax (0.0, -k - onset) / p.source - k / p.cathode; }, 0.0, 10.0);
        rest = bypassed ? -restCathode : 0.0;
        gain = (curve.value (rest + 0.01) - curve.value (rest - 0.01)) / 0.02;
        offset = curve.value (rest);
    }

    struct Rate { double cathode = 0.0, recover = 0.0, charge = 0.0; };
    Rate rateFor (double fs) const noexcept
    {
        const double cc = parts.coupling * parts.leak;
        return { parts.bypass > 0.0 ? 1.0 / (parts.bypass * fs) : 0.0, 1.0 / (cc * fs), parts.divider * parts.divider / (parts.coupling * fs) };
    }

    struct State { double cathode = 0.0, bias = 0.0; Curve::State curve; };
    void reset (State& s) const noexcept
    {
        s.cathode = parts.bypass > 0.0 ? restCathode : 0.0;
        s.bias = 0.0;
        curve.reset (s.curve, rest);
    }

    /** The plate's voltage around its rest for the voltage in front of the grid. */
    double run (double in, State& s, const Rate& r) const noexcept
    {
        const double u = in - s.bias - s.cathode;
        const double y = curve.run (u, s.curve) - offset;
        const double grid = juce::jmax (0.0, u - onset) / parts.source;                   // amperes, once it conducts
        s.bias += r.charge * grid - r.recover * s.bias;
        if (parts.bypass > 0.0) s.cathode += r.cathode * (restI - (y + offset) / swing + grid - s.cathode / parts.cathode);
        return y;
    }
    /** Small-signal gain around the rest (negative: it inverts), without the cathode's own feedback in the lows. */
    double smallSignalGain() const noexcept { return gain; }
    /** Amperes a grid draws for its voltage against the cathode. */
    static double gridCurrent (double v) noexcept { return 6.0e-4 * std::pow (0.12 * softplus ((v + 0.1) / 0.12), 1.5); }

private:
    TriodeParts parts;
    Curve curve;
    double restI = 0.0, restCathode = 0.0, rest = 0.0, offset = 0.0, onset = 0.0, swing = 1.0, gain = 1.0;

    template <typename Fn> static double solve (Fn&& fn, double lo, double hi) { return solveFalling (fn, lo, hi); }
};

//==============================================================================
/** The phase splitter in front of the power tubes: two triodes that share one long resistor under their cathodes. One grid
    gets the signal, the other the feedback (or nothing); the two plates swing against each other, not quite alike, and round
    off on their own when they are pushed. */
class Splitter
{
public:
    struct Parts
    {
        TubeFit tube;
        double supply = 300.0, plateA = 100.0e3, plateB = 100.0e3, load = 220.0e3, cathode = 1.2e3, tail = 47.0e3;
    };
    void make (const Parts& p)
    {
        // the current both draw for the two grids' voltages; the grids sit where the cathode resistor ends
        auto currents = [&p] (double first, double second, double base)
        {
            const double k = solveFalling ([&] (double v)
            {
                return one (p, p.plateA, base + first - v, v) + one (p, p.plateB, base + second - v, v) - v / (p.cathode + p.tail);
            }, 0.0, p.supply);
            return std::array<double, 2> { one (p, p.plateA, base + first - k, k), one (p, p.plateB, base + second - k, k) };
        };
        double base = 60.0;
        for (int i = 0; i < 60; ++i) { const auto q = currents (0.0, 0.0, base); base += 0.5 * ((q[0] + q[1]) * p.tail - base); }
        const auto rest = currents (0.0, 0.0, base);
        auto swing = [&p] (double plate) { return plate * p.load / (plate + p.load); };
        a.make (-14.0, 14.0, [&] (double x) { return (rest[0] - currents (x, 0.0, base)[0]) * swing (p.plateA); });
        b.make (-14.0, 14.0, [&] (double x) { return (rest[1] - currents (x, 0.0, base)[1]) * swing (p.plateB); });
        restA = a.value (0.0);
        restB = b.value (0.0);
    }
    struct State { Curve::State a, b; };
    void reset (State& s) const noexcept { a.reset (s.a); b.reset (s.b); }
    /** The two plates' voltages around their rest: `first` inverts, `second` follows. */
    void run (double x, State& s, double& first, double& second) const noexcept
    {
        first = a.run (x, s.a) - restA;
        second = b.run (x, s.b) - restB;
    }

private:
    Curve a, b;
    double restA = 0.0, restB = 0.0;
    /** One half's current with its plate resistor in the way. */
    static double one (const Parts& p, double plate, double grid, double cathode)
    {
        return solveFalling ([&] (double i) { return plateCurrent (juce::jmin (grid, 0.6), p.supply - i * plate - cathode, p.tube) - i; }, 0.0, p.supply / plate);
    }
};

/** A volume pot with the next grid's capacitance on its wiper and, where there is one, the cap that keeps it bright when it is
    turned down: together a single pole with one gain below it and another above. */
struct Pot
{
    double low = 1.0, high = 0.0, g = 0.5;
    /** `turn`: 0..1 after the taper. */
    static Pot make (double turn, double ohms, double brightFarads, double gridFarads, double fs) noexcept
    {
        turn = juce::jlimit (0.0, 1.0, turn);
        const double r = juce::jmax (2.0e3, ohms * turn * (1.0 - turn)), c = brightFarads + gridFarads;
        return { turn, brightFarads / c * juce::jmin (1.0, 500.0 * turn), onePoleGain (1.0 / (2.0 * kPi * r * c), fs) };
    }
    double run (double x, OnePole& s) const noexcept { const double l = s.lp (x, g); return low * l + high * (x - l); }
};

//==============================================================================
/** A value that eases towards its target (a knob, a switch's amount): one-pole, advanced a block at a time. */
struct Eased
{
    double value = 0.0, target = 0.0;

    void snap (double v) noexcept { value = target = v; }
    /** Moves by `factor` (0..1) of the way; true while it moves (coefficients that depend on it need computing again). */
    bool step (double factor) noexcept
    {
        if (juce::exactlyEqual (value, target)) return false;
        value += (target - value) * factor;
        if (std::abs (target - value) < 1.0e-6) value = target;
        return true;
    }
};

/** An audio-taper pot: 0..1 turned to 0..1 the way a log pot opens (about 15 % at half way). */
inline double audioTaper (double x, double k = 3.6) noexcept
{
    x = juce::jlimit (0.0, 1.0, x);
    return (std::exp (k * x) - 1.0) / (std::exp (k) - 1.0);
}

//==============================================================================
/** The classic passive bass / mid / treble network after a preamp: the input drives a small cap into the treble pot (its
    wiper is the output) and, through the slope resistor, two caps: one into the bottom of the treble pot and the bass pot,
    one into the mid pot to ground. Modelled from the circuit itself (nodal analysis, three capacitor states), turned
    discrete with the trapezoidal rule. The states are the capacitors' voltages, so turning a knob while it plays only
    changes what the circuit would change. Pot positions are 0..1, after their tapers. */
struct ToneStackParts
{
    double treblePot = 250.0e3, bassPot = 1.0e6, midPot = 25.0e3, slope = 47.0e3;
    double trebleCap = 330.0e-12, bassCap = 22.0e-9, midCap = 22.0e-9;
};

struct ToneStack
{
    using Parts = ToneStackParts;
    /** dv/dt = A v + B u, y = C v + D u (v: the three capacitor voltages). */
    struct Analog
    {
        double A[3][3] {}, B[3] {}, C[3] {}, D = 0.0;
    };

    static Analog analog (double treble, double mid, double bass, const Parts& p = {}) noexcept
    {
        const double t = juce::jlimit (0.0, 1.0, treble);
        const double m = juce::jlimit (0.02, 1.0, mid);      // a pot never quite reaches 0 ohms
        const double l = juce::jlimit (0.005, 1.0, bass);
        const double g1 = 1.0 / p.treblePot, g2 = 1.0 / (l * p.bassPot), g3 = 1.0 / (m * p.midPot), g4 = 1.0 / p.slope;
        const double gs = g1 + g3 + g4;
        // the node after the slope resistor, from the input and the capacitor voltages
        const double au = (g4 + g1) / gs, a1 = -g1 / gs, a2 = g1 / gs, a3 = g3 / gs;
        // capacitor currents: through the treble cap (= the treble pot), into the bass cap, into the mid cap
        const double i1[3] { g1 * (-1.0 - a1), g1 * (1.0 - a2), -g1 * a3 }, i1u = g1 * (1.0 - au);
        const double i2[3] { -i1[0], -g2 - i1[1], g2 - i1[2] }, i2u = -i1u;
        const double i3[3] { g3 * a1, g3 * a2 + g2, g3 * (a3 - 1.0) - g2 }, i3u = g3 * au;
        const double caps[3] { p.trebleCap, p.bassCap, p.midCap };
        const double* rows[3] { i1, i2, i3 };
        const double us[3] { i1u, i2u, i3u };
        Analog a;
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c) a.A[r][c] = rows[r][c] / caps[r];
            a.B[r] = us[r] / caps[r];
        }
        // the wiper: t of the way from the bottom of the treble pot to its top
        a.C[0] = -t + (1.0 - t) * a1;
        a.C[1] = (1.0 - t) * (a2 - 1.0);
        a.C[2] = (1.0 - t) * a3;
        a.D = t + (1.0 - t) * au;
        return a;
    }

    /** The analog circuit's response at `hz` (for displays and tests). */
    static std::complex<double> response (const Analog& a, double hz) noexcept
    {
        using C = std::complex<double>;
        const C s (0.0, 2.0 * kPi * hz);
        C m[3][4];
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c) m[r][c] = (r == c ? s : C (0.0)) - a.A[r][c];
            m[r][3] = a.B[r];
        }
        for (int k = 0; k < 3; ++k)                          // Gauss-Jordan with partial pivoting
        {
            int best = k;
            for (int r = k + 1; r < 3; ++r) if (std::abs (m[r][k]) > std::abs (m[best][k])) best = r;
            for (int c = 0; c < 4; ++c) std::swap (m[k][c], m[best][c]);
            for (int r = 0; r < 3; ++r)
            {
                if (r == k) continue;
                const C f = m[r][k] / m[k][k];
                for (int c = k; c < 4; ++c) m[r][c] -= f * m[k][c];
            }
        }
        C y = a.D;
        for (int r = 0; r < 3; ++r) y += a.C[r] * m[r][3] / m[r][r];
        return y;
    }

    /** Discrete form: v = M s + N u, y = C v + D u, then s = 2 v - s. */
    double M[3][3] {}, N[3] {}, C[3] {}, D = 0.0;

    void design (const Analog& a, double fs) noexcept
    {
        const double h = 0.5 / fs;
        double k[3][3];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) k[r][c] = (r == c ? 1.0 : 0.0) - h * a.A[r][c];
        // M = k^-1 by cofactors
        const double c00 = k[1][1] * k[2][2] - k[1][2] * k[2][1], c01 = k[1][2] * k[2][0] - k[1][0] * k[2][2], c02 = k[1][0] * k[2][1] - k[1][1] * k[2][0];
        const double det = k[0][0] * c00 + k[0][1] * c01 + k[0][2] * c02;
        const double inv = 1.0 / det;
        M[0][0] = c00 * inv; M[0][1] = (k[0][2] * k[2][1] - k[0][1] * k[2][2]) * inv; M[0][2] = (k[0][1] * k[1][2] - k[0][2] * k[1][1]) * inv;
        M[1][0] = c01 * inv; M[1][1] = (k[0][0] * k[2][2] - k[0][2] * k[2][0]) * inv; M[1][2] = (k[0][2] * k[1][0] - k[0][0] * k[1][2]) * inv;
        M[2][0] = c02 * inv; M[2][1] = (k[0][1] * k[2][0] - k[0][0] * k[2][1]) * inv; M[2][2] = (k[0][0] * k[1][1] - k[0][1] * k[1][0]) * inv;
        for (int r = 0; r < 3; ++r)
        {
            N[r] = h * (M[r][0] * a.B[0] + M[r][1] * a.B[1] + M[r][2] * a.B[2]);
            C[r] = a.C[r];
        }
        D = a.D;
    }

    /** For gliding between two designs sample by sample: (to - from) x scale, and adding such a step. */
    static ToneStack step (const ToneStack& from, const ToneStack& to, double scale) noexcept
    {
        ToneStack d;
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c) d.M[r][c] = (to.M[r][c] - from.M[r][c]) * scale;
            d.N[r] = (to.N[r] - from.N[r]) * scale;
            d.C[r] = (to.C[r] - from.C[r]) * scale;
        }
        d.D = (to.D - from.D) * scale;
        return d;
    }
    void add (const ToneStack& d) noexcept
    {
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c) M[r][c] += d.M[r][c];
            N[r] += d.N[r];
            C[r] += d.C[r];
        }
        D += d.D;
    }

    struct State
    {
        double s[3] {};
        void flush() noexcept { for (auto& v : s) if (std::abs (v) < 1.0e-30) v = 0.0; }
    };

    double run (double u, State& st) const noexcept
    {
        const double v0 = M[0][0] * st.s[0] + M[0][1] * st.s[1] + M[0][2] * st.s[2] + N[0] * u;
        const double v1 = M[1][0] * st.s[0] + M[1][1] * st.s[1] + M[1][2] * st.s[2] + N[1] * u;
        const double v2 = M[2][0] * st.s[0] + M[2][1] * st.s[1] + M[2][2] * st.s[2] + N[2] * u;
        st.s[0] = 2.0 * v0 - st.s[0];
        st.s[1] = 2.0 * v1 - st.s[1];
        st.s[2] = 2.0 * v2 - st.s[2];
        return C[0] * v0 + C[1] * v1 + C[2] * v2 + D * u;
    }
};

} // namespace stg::circuit
