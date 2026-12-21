#pragma once
#include <st_shell/st_shell.h>
#include <cmath>
#include <complex>

/*  Small circuit blocks the Drive pedal and the Tight amp are built from. They run at the oversampled rate, per sample, in
    double (the antiderivative antialiasing needs it), with the state in plain structs so a part keeps one per channel.
    Filters are topology-preserving (trapezoidal, pre-warped), so a corner sits where it is meant to at every rate. All
    of it is real-time safe: no allocation, nothing but arithmetic. Owner: `build/amp`. */
namespace stg::circuit
{

constexpr double kPi = 3.14159265358979323846;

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

/** A state-variable filter (trapezoidal) running the shell's SVF designs, in double. */
struct SvfState
{
    double s1 = 0.0, s2 = 0.0;
    double run (double x, const st::dsp::SvfCoeffs& c) noexcept
    {
        const double v3 = x - s2;
        const double v1 = c.a1 * s1 + c.a2 * v3;
        const double v2 = s2 + c.a2 * s1 + c.a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }
    void flush() noexcept
    {
        if (std::abs (s1) < 1.0e-30) s1 = 0.0;
        if (std::abs (s2) < 1.0e-30) s2 = 0.0;
    }
};

/** Gliding between two SVF designs sample by sample: (to - from) x scale, and adding such a step (the trapezoidal SVF
    takes coefficients that move). */
inline st::dsp::SvfCoeffs svfStep (const st::dsp::SvfCoeffs& from, const st::dsp::SvfCoeffs& to, double scale) noexcept
{
    st::dsp::SvfCoeffs d;
    d.a1 = (to.a1 - from.a1) * scale;
    d.a2 = (to.a2 - from.a2) * scale;
    d.a3 = (to.a3 - from.a3) * scale;
    d.m0 = (to.m0 - from.m0) * scale;
    d.m1 = (to.m1 - from.m1) * scale;
    d.m2 = (to.m2 - from.m2) * scale;
    return d;
}
inline void svfAdd (st::dsp::SvfCoeffs& c, const st::dsp::SvfCoeffs& d) noexcept
{
    c.a1 += d.a1;
    c.a2 += d.a2;
    c.a3 += d.a3;
    c.m0 += d.m0;
    c.m1 += d.m1;
    c.m2 += d.m2;
}

//==============================================================================
/** One side of a saturating curve: the line up to `knee x ceiling`, then a smooth (algebraic) bend that approaches the
    ceiling. knee = 0 bends from the start (soft, like a grid drawing current); a higher knee clips harder. */
struct Side
{
    double ceiling = 1.0, knee = 0.0;

    /** f (a) for a >= 0. */
    double f (double a) const noexcept
    {
        const double k = knee * ceiling;
        if (a <= k) return a;
        const double r = ceiling - k, z = (a - k) / r;
        return k + r * z / std::sqrt (1.0 + z * z);
    }
    /** The antiderivative of f from 0 (a >= 0), written so it never cancels. */
    double F (double a) const noexcept
    {
        const double k = knee * ceiling;
        if (a <= k) return 0.5 * a * a;
        const double r = ceiling - k, z = (a - k) / r;
        return k * (a - 0.5 * k) + r * r * z * z / (1.0 + std::sqrt (1.0 + z * z));
    }
};

/** A saturating curve with its own positive and negative side; slope 1 at 0, smooth everywhere. */
struct Curve
{
    Side pos, neg;
    double f (double u) const noexcept { return u >= 0.0 ? pos.f (u) : -neg.f (-u); }
    double F (double u) const noexcept { return u >= 0.0 ? pos.F (u) : neg.F (-u); }
};

/** First-order antiderivative antialiasing of a curve: the average of the curve over the straight line between two
    samples, (F (x) - F (x1)) / (x - x1), which takes most of the aliasing away (half a sample of delay). */
struct Adaa
{
    double x1 = 0.0, F1 = 0.0;

    double run (double x, const Curve& c) noexcept
    {
        const double Fx = c.F (x);
        const double d = x - x1;
        const double y = std::abs (d) > 1.0e-7 ? (Fx - F1) / d : c.f (0.5 * (x + x1));
        x1 = x;
        F1 = Fx;
        return y;
    }
    void reset (const Curve& c, double x = 0.0) noexcept { x1 = x; F1 = c.F (x); }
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
