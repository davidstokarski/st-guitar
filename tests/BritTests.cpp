#include "HeadRig.h"

using namespace stg;
using namespace stg::headrig;

// The Storm head: its tone network against the network's own equations, its gain, where it breaks up, its inputs and its Master.
namespace
{
    constexpr double fs = 96000.0;
    Samples play (const std::function<void (BritParams&)>& set, const Samples& x)
    {
        Rig<Brit> rig (fs, AmpModel::brit);
        set (rig.p.brit);
        return rig.run (x);
    }
    float small (const std::function<void (BritParams&)>& set, double hz) { return tone (play (set, sine (fs, hz, 1.0e-5f, 0.8)), fs, hz, 24000) + 100.0f; }
    /** The harmonics of a note against itself (dB). */
    float dirt (const Samples& y, double hz)
    {
        double sum = 0.0;
        for (int h = 2; h < 14; ++h) sum += std::pow (10.0, 0.1 * tone (y, fs, hz * h, 24000));
        return (float) (10.0 * std::log10 (sum)) - tone (y, fs, hz, 24000);
    }

    /** What the head's network answers at a frequency (dB): (sI - A) v = B, then C v + D. */
    float answer (const circuit::ToneStack::Analog& n, double hz)
    {
        using C = std::complex<double>;
        C m[3][4];
        for (int i = 0; i < 3; ++i)
        {
            for (int j = 0; j < 3; ++j) m[i][j] = (i == j ? C (0.0, kTwoPi * hz) : C()) - n.A[i][j];
            m[i][3] = n.B[i];
        }
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k)
                if (k != i) { const C f = m[k][i] / m[i][i]; for (int j = i; j < 4; ++j) m[k][j] -= f * m[i][j]; }
        C y = n.D;
        for (int i = 0; i < 3; ++i) y += n.C[i] * m[i][3] / m[i][i];
        return db (std::abs (y));
    }

    /** The tone network solved node by node (its voltages for 1 V in front), from its parts, with its load. */
    float networkDb (double hz, double low, double mid, double high)
    {
        using C = std::complex<double>;
        const C s (0.0, kTwoPi * hz);
        const auto& p = BritCircuit::kTone;
        const double r1 = p.highPot, r2 = p.lowPot * BritCircuit::lowTurn (10.0 * low), r3 = p.midPot, r4 = p.slope, tiny = p.stop;
        const C c1 = s * p.highCap, c2 = s * p.lowCap, c3 = s * p.midCap;
        // nodes: a = top of High, b = its foot and the top of Low, c = after the slope resistor, d = top of Mid, m = Mid's wiper, w = High's wiper
        C g[6][7] {};
        auto join = [&g] (int i, int j, C y) { if (i >= 0) g[i][i] += y; if (j >= 0) g[j][j] += y; if (i >= 0 && j >= 0) { g[i][j] -= y; g[j][i] -= y; } };
        auto fromIn = [&g] (int i, C y) { g[i][i] += y; g[i][6] += y; };
        fromIn (0, c1);
        fromIn (2, 1.0 / r4);
        join (0, 5, 1.0 / (r1 * (1.0 - high) + tiny));
        join (5, 1, 1.0 / (r1 * high + tiny));
        join (2, 1, c2);
        join (1, 3, 1.0 / (r2 + tiny));
        join (2, 4, c3);
        join (3, 4, 1.0 / (r3 * (1.0 - mid) + 1.0e-3));
        join (4, -1, 1.0 / (r3 * mid + tiny));
        join (5, -1, 1.0 / p.load);
        for (int i = 0; i < 6; ++i)
        {
            int best = i;
            for (int k = i + 1; k < 6; ++k) if (std::abs (g[k][i]) > std::abs (g[best][i])) best = k;
            std::swap (g[i], g[best]);
            for (int k = 0; k < 6; ++k)
                if (k != i) { const C f = g[k][i] / g[i][i]; for (int j = i; j < 7; ++j) g[k][j] -= f * g[i][j]; }
        }
        return db (std::abs (g[5][6] / g[5][5]));
    }
}

static test::Suite network ("storm: the tone network is the circuit's", []
{
    float worst = 0.0f, dip = 0.0f;
    for (auto [l, m, h] : { std::tuple { 5.0, 5.0, 5.0 }, std::tuple { 5.0, 6.0, 6.0 }, std::tuple { 0.5, 2.0, 9.0 }, std::tuple { 9.5, 8.0, 1.0 }, std::tuple { 5.0, 0.5, 5.0 } })
    {
        const auto n = BritCircuit::toneStack (l, m, h);
        for (double hz = 40.0; hz < 12000.0; hz *= 1.25)
        {
            const auto v = answer (n, hz);
            worst = juce::jmax (worst, std::abs (v - networkDb (hz, 0.1 * l, 0.1 * m, 0.1 * h)));
        }
        if (juce::approximatelyEqual (m, 5.0)) for (double hz = 200.0; hz < 2000.0; hz *= 1.05) dip = juce::jmin (dip, networkDb (hz, 0.5, 0.5, 0.5));
    }
    measured (worst < 0.3f, "against the nodes' equations, 40 Hz to 12 kHz at five settings: within " + str (worst, 3) + " dB; at 5, 5, 5 it dips to " + str (dip) + " dB");
});

static test::Suite breakup ("storm: clean from the guitar's volume, a crunch at full, the bass cleaner than the mids", []
{
    auto at = [] (float gain, double hz, float dbfs) { return dirt (play ([gain] (BritParams& p) { p.gain = gain; }, sine (fs, hz, std::pow (10.0f, dbfs / 20.0f), 0.8)), hz); };
    const float soft = at (6.0f, 440.0, -55.0f), full = at (6.0f, 440.0, -14.0f), low = at (6.0f, 110.0, -14.0f), up = at (9.0f, 440.0, -14.0f), down = at (2.0f, 440.0, -30.0f);
    measured (soft < -24.0f && full > -16.0f && full > soft + 12.0f, "Gain 6, 440 Hz: harmonics " + str (soft) + " dB at -55 dBFS, " + str (full) + " dB at -14");
    measured (low < full - 3.0f && up > full, "at -14 dBFS: 110 Hz " + str (low) + " dB; Gain 9 " + str (up) + " dB");
    measured (down < -24.0f, "Gain 2, softly: " + str (down) + " dB");

    // the cold stage bends one side of the wave before the other: even harmonics first
    const auto y = play ([] (BritParams&) {}, sine (fs, 440.0, 0.004f, 0.8));
    const float second = tone (y, fs, 880.0, 24000) - tone (y, fs, 440.0, 24000), third = tone (y, fs, 1320.0, 24000) - tone (y, fs, 440.0, 24000);
    measured (second > third + 4.0f && second > -35.0f, "it begins on one side: at -48 dBFS the second harmonic is at " + str (second) + " dB, the third at " + str (third));
});

static test::Suite inputs ("storm: the Low input, the bright Gain, the Master", []
{
    auto of = [] (AmpInput i, double hz) { return small ([i] (BritParams& p) { p.input = i; }, hz); };
    const float less = of (AmpInput::high, 1000.0) - of (AmpInput::low, 1000.0);
    measured (less > 26.0f && less < 40.0f, "Low has a stage less: " + str (less) + " dB");
    auto tilt = [] (float gain) { return small ([gain] (BritParams& p) { p.gain = gain; }, 4000.0) - small ([gain] (BritParams& p) { p.gain = gain; }, 300.0); };
    measured (tilt (3.0f) > tilt (10.0f) + 6.0f, "4 kHz against 300 Hz: " + str (tilt (3.0f)) + " dB at Gain 3, " + str (tilt (10.0f)) + " dB at 10");

    const auto x = guitar (fs, 1.5);
    Samples level;
    for (float m : { 0.0f, 1.0f, 3.0f, 6.0f, 10.0f }) level.push_back (db (rms (play ([m] (BritParams& p) { p.master = m; }, x), 48000)));
    measured (level[0] < -100.0f && level[2] - level[1] > 7.0f && level[3] > level[2] && level[4] - level[3] < 2.0f, "Master 1, 3, 6, 10: " + str (level[1]) + ", " + str (level[2]) + ", " + str (level[3]) + ", " + str (level[4]) + " dB: a volume first, then the power tubes");

    // thrown from one input to the other while a note rings: no jump
    Rig<Brit> rig (fs, AmpModel::brit);
    rig.p.brit.gain = 2.0f;
    const auto note = sine (fs, 200.0, 0.004f, 0.5);
    rig.run (note);
    rig.p.brit.input = AmpInput::low;
    const auto y = rig.run (note);
    float step = 0.0f, own = 0.0f;
    for (size_t i = 1; i < y.size(); ++i) (i < 4800 ? step : own) = juce::jmax (i < 4800 ? step : own, std::abs (y[i] - y[i - 1]));
    const auto before = small ([] (BritParams& p) { p.gain = 2.0f; }, 200.0);
    measured (step < 1.5f * std::pow (10.0f, before / 20.0f) * 0.004f * (float) (kTwoPi * 200.0 / fs), "High to Low without a click: largest step " + str (step, 5) + ", then " + str (own, 5));
});
