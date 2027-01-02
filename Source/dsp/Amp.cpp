#include "Amp.h"

namespace stg
{

/*  Tight, stage by stage:

      in -> High / Low (-6 dB) -> V1 -> the Gain pot and its caps
         -> V2 -> V3 -> V4                                           (Crunch: V3 and V4 left out)
         -> what the wiring loses at the top -> V5 -> the passive bass / mid / treble stack -> Master
         -> the power amp: its tubes with the feedback around them, which carries the cab's resonance near 100 Hz, Presence
                           (less feedback in the highs) and Resonance (less in the lows)
         -> what of the lows still gets there -> the most the tubes can swing, a limit with a short knee -> out

    In front of each stage stand a coupling cap, a divider and the grid with its capacitance: a high-pass and a low-pass. V2's
    is what keeps the lows tight; the low-passes in front of V1 to V4 are what keeps the plain voice round however much gain
    there is, and Bright's stand far higher. A stage is its plate's curve around the point where it idles: it gives way gently
    first, then it meets its ends. When its grid conducts, the coupling cap charges and pushes it towards cutoff until that
    leaks away, and its cathode follows the current it carries (V1's does not). So the stages find the middle of what they play
    by themselves, and an attack is another sound than what rings on.

    The power tubes' loop is solved on the spot, without a delay in it. Their limit stands behind it: on the plain voice the
    lows reach it first, and what the last quarter of Master adds is above them.

    The whole amp runs at 176 kHz or more inside, its curves antialiased. Bright's V2 to V4, and V5 with Crunch, take every
    sample in two steps: their edges are quicker than the plain voice's. What all this costs at the top is put back in two
    places, so every rate sounds alike. Knobs ease over ~25 ms; Bright and Crunch crossfade. */

namespace
{
    constexpr int kBlock = 8;                          // knobs ease and coefficients follow per block of this many samples
    constexpr double kEaseSeconds = 0.025;
    constexpr double kGainFalls = 1.0;                 // of the Gain knob: from this far on it counts as falling
    constexpr double kSettleSeconds = 0.040, kCrossSeconds = 0.020;            // a switch: the other path runs in, then they change over

    /** Values at some of a knob's positions, a monotone cubic in between. */
    template <size_t n>
    struct Along
    {
        std::array<double, n> at, value;
        double operator() (double x) const noexcept
        {
            if (x <= at[0]) return value[0];
            if (x >= at[n - 1]) return value[n - 1];
            size_t i = 0;
            while (x > at[i + 1]) ++i;
            const double h = at[i + 1] - at[i], t = (x - at[i]) / h, u = 1.0 - t;
            return u * u * ((1.0 + 2.0 * t) * value[i] + t * h * slope (i)) + t * t * ((3.0 - 2.0 * t) * value[i + 1] - u * h * slope (i + 1));
        }

    private:
        double rise (size_t i) const noexcept { return (value[i + 1] - value[i]) / (at[i + 1] - at[i]); }
        double slope (size_t i) const noexcept
        {
            if (i == 0) return rise (0);
            if (i == n - 1) return rise (n - 2);
            const double a = rise (i - 1), b = rise (i);
            if (a * b <= 0.0) return 0.0;
            const double before = at[i] - at[i - 1], after = at[i + 1] - at[i];
            return 3.0 * (before + after) / ((2.0 * after + before) / a + (after + 2.0 * before) / b);
        }
    };

    constexpr std::array<double, 13> kGainAt { 0.0, 1.0, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0 };
    constexpr std::array<double, 5> kQuarters { 0.0, 2.5, 5.0, 7.5, 10.0 }, kCorners { 0.0, 3.0, 6.0, 8.0, 10.0 };

    /** Straight through the middle and towards `most` on either side; the knee says how sharply it turns. */
    double rounded (double v, double most, double knee) noexcept { return v / std::pow (1.0 + std::pow (std::abs (v) / most, knee), 1.0 / knee); }
    /** How many times `most` goes in for the last percent to come out. */
    double reach (double knee) noexcept { return juce::jlimit (1.05, 5.0, std::pow (1.0 / (std::pow (0.99, -knee) - 1.0), 1.0 / knee)); }

    /** One tube as a gain stage, in volts at its grid; its own gain is 1, what it amplifies is in the next one's share. */
    struct TubeStage
    {
        double share;                                   // of what comes in gets through to its grid
        double lowHz, highHz;                           // the coupling cap's corner; the low-pass its grid makes
        double up, down, kneeUp, kneeDown;              // how far it goes until the grid holds it and until it is cut off, and how sharp the ends are
        double give;                                    // the volts by which it gives way, gently, long before that
        double rest;                                    // where it idles between the two ends
        double onset, charge, recover;                  // from here on the grid conducts: how fast its cap charges and lets go (1/s)
        double cathode, cathodeHz;                      // how far the cathode follows the current, and up to where

        double plate (double v) const noexcept { return side (rest) - side (v + rest); }
        /** The volts at the grid between which it moves at all. */
        double lowest() const noexcept { return -end (down, kneeDown) - rest; }
        double highest() const noexcept { return end (up, kneeUp) - rest; }

    private:
        double side (double v) const noexcept
        {
            const double bent = rounded (v, give, 2.0);
            return v > 0.0 ? rounded (bent, up, kneeUp) : rounded (bent, down, kneeDown);
        }
        double end (double most, double knee) const noexcept
        {
            const double x = most * reach (knee), part = x / give;
            return part < 0.98 ? juce::jmin (6.0 * most, x / std::sqrt (1.0 - part * part)) : 6.0 * juce::jmin (most, give);
        }
    };

    /** The passive tone stack with what drives it and what hangs on its wiper. */
    struct StackParts { double treblePot, bassPot, midPot, slope, trebleCap, bassCap, midCap, source, load; };

    circuit::ToneStack::Analog stackOf (const StackParts& p, double treble, double mid, double bass) noexcept
    {
        const double t = juce::jlimit (1.0e-4, 0.9999, treble), m = juce::jlimit (5.0e-4, 1.0, mid), l = juce::jlimit (5.0e-5, 1.0, bass);
        const double top = 1.0 / ((1.0 - t) * p.treblePot), bottom = 1.0 / (t * p.treblePot), low = 1.0 / (l * p.bassPot), middle = 1.0 / (m * p.midPot),
                     slope = 1.0 / p.slope, source = 1.0 / p.source, load = 1.0 / p.load;
        // three nodes: behind the source, after the slope resistor, the treble pot's wiper. The caps' voltages tie the others to
        // them: the treble cap the treble pot's top to the first, the bass and mid caps their pots to the second.
        double k[3][7] { { source + slope + top, -slope, -top,                   top, 0.0, 0.0, source },
                         { -slope, slope + bottom + middle, -bottom,             0.0, bottom, middle, 0.0 },
                         { -top, -bottom, top + bottom + load,                   -top, -bottom, 0.0, 0.0 } };
        for (int i = 0; i < 3; ++i)
        {
            const double pivot = 1.0 / k[i][i];
            for (int c = i; c < 7; ++c) k[i][c] *= pivot;
            for (int r = 0; r < 3; ++r)
            {
                if (r == i) continue;
                const double f = k[r][i];
                for (int c = i; c < 7; ++c) k[r][c] -= f * k[i][c];
            }
        }
        circuit::ToneStack::Analog a;
        for (int c = 0; c < 4; ++c)                     // for one volt on each cap, then for one at the input
        {
            const double first = k[0][3 + c] - (c == 0 ? 1.0 : 0.0), second = k[1][3 + c], wiper = k[2][3 + c];
            const double atBass = second - (c == 1 ? 1.0 : 0.0), atMid = second - (c == 2 ? 1.0 : 0.0);
            const double into[3] { (first - wiper) * top / p.trebleCap, ((atBass - wiper) * bottom + (atBass - atMid) * low) / p.bassCap,
                                   (atMid * middle + (atMid - atBass) * low) / p.midCap };
            for (int r = 0; r < 3; ++r) (c < 3 ? a.A[r][c] : a.B[r]) = into[r];
            (c < 3 ? a.C[c] : a.D) = wiper;
        }
        return a;
    }

    double unity (double db) noexcept { return std::pow (10.0, db / 20.0); }

    /** All that is a voice's own. */
    struct Voice
    {
        double volts;                                   // at V1's grid for full scale

        /** Around the Gain pot, for each of its positions: what it passes (dB), and what its caps and the grid behind it add
            under three corners (dB; the corners in octaves over 1 Hz). */
        struct Gain
        {
            std::array<double, 13> level, low, mid, high;
            std::array<double, 5> lowAt, midAt, highAt;
        } gain;

        std::array<TubeStage, 5> stages;
        bool halves;                                    // V2 to V4 run in half steps: their edges are too quick for whole ones
        double wireHz, wireQ;                           // what the wiring loses at the top in front of the last one

        StackParts stack;
        std::array<double, 5> low, mid, high;           // the pots' positions for the knobs'

        /** The power tubes in their feedback: how much of it there is, the cab's resonance and its coils in what they play
            into, and the two networks the knobs turn (their parts as they stand to one another). */
        struct Power
        {
            double feedback, coneHz, coneQ, conePeak, coilHz, coilRise;
            double presenceSource, presenceCap, presencePot, resonanceSource, resonanceCap, resonancePot;
            std::array<double, 5> presence, resonance;
        } power;

        /** Master: into the power tubes, and what comes out behind them (dB); and the lows that go with it into them (dB). */
        std::array<double, 10> master, level;
        std::array<double, 6> masterLow;
        double masterLowHz;
        double lowestHz, most, knee, dcHz;              // the lows that still get to the tubes' limit, the limit; what the transformer keeps back

        /** What the knobs still do where the circuit has nothing left to give, dB for their positions: Mid around 500 Hz, Low
            under 120 Hz, Resonance around 95 Hz, Presence over 3.5 kHz. */
        std::array<double, 5> body, deep, thump, air;

        /** Two stages less: how much of V2 the last one gets then, a bigger coupling cap in front of V2 and less of a
            low-pass at its grid (their corners), what Gain passes and what is made up for behind it all (dB). */
        double crunchShare, crunchLowHz, crunchHighHz;
        std::array<double, 5> crunchGain, crunchLevel;
    };
    constexpr double kBodyHz = 500.0, kBodyQ = 0.5, kDeepHz = 120.0, kThumpHz = 95.0, kThumpQ = 1.0, kAirHz = 3500.0, kTopHz = 30000.0;
    constexpr std::array<double, 10> kMasterAt { 0.0, 0.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.5, 10.0 };
    constexpr std::array<double, 6> kMasterLowAt { 0.0, 1.0, 3.0, 5.0, 8.0, 10.0 };

    // both in the order of the struct above; the tables run along their knob, the stages from V1 to V5
    constexpr std::array<Voice, 2> kVoices
    { {
        // without Bright
        {
            3.997,
            {
                { -37.6, -32.73, -20.95, -13.04, -3.781, 1.187, -0.3441, 1.047, 2.417, 3.331, 4.981, 5.878, 6.48 },
                { 1.35, 1.702, 4.412, 5.304, 6.402, 8.805, 10.26, 11.86, 13.8, 14.48, 14.67, 12.01, 12.49 },
                { 8.722, 10.02, 8.332, 7.353, 7.217, 5.003, 3.013, -3.915, -11.86, -6.338, -2.925, -0.1204, 5.691 },
                { -10.96, -13.03, -13.31, -13.41, -14.46, -12.94, -9.984, -2.573, 6.135, 2.6, 1.31, 3.795, 4.196 },
                { 4.0, 4.0, 4.0, 4.0, 4.0 },
                { 8.593, 9.297, 11.53, 8.832, 9.007 },
                { 12.76, 12.52, 10.74, 10.49, 9.196 }
            },
            { {
                { 1.0, 2.0, 4119.0, 1.28, 8.026, 1.502, 11.01, 1000.0, -6.07, 1.5, 668.4, 45.45, 0.0, 0.05 },
                { 221.9, 1107.0, 4108.0, 10.6, 16.5, 2.405, 3.556, 876.2, 0.3318, 7.73, 104.9, 742.4, 1.024, 91.54 },
                { 63.31, 15.73, 1673.0, 30.0, 21.9, 3.116, 1.269, 964.3, 8.0, 17.61, 29.81, 269.4, 0.001, 1.7 },
                { 2.387, 4.186, 5734.0, 16.37, 12.06, 8.198, 16.38, 806.1, 1.741, 4.068, 1.436, 20.0, 0.07209, 400.0 },
                { 0.09896, 23.7, 1.07e4, 1.964, 9.441, 50.0, 10.87, 3.512, 0.184, 3.344, 2.908, 20.0, 45.52, 0.5 }
            } },
            false,
            1.719e4, 1.058,
            { 2.018e5, 4.118e6, 3.342e4, 6.91e4, 6.299e-10, 2.476e-8, 1.583e-8, 9.0e4, 3.774e5 },
            { 0.001803, 0.0338, 0.07044, 0.2703, 0.9985 }, { 0.05255, 0.438, 0.6853, 0.8485, 0.9627 }, { 0.000338, 0.2602, 0.505, 0.7511, 0.9957 },
            {
                1.475, 105.1, 3.167, 2.402, 1433.0, 1.838, 2.122, 0.0001749, 16.29, 370.2, 1.04e-6, 680.0,
                { 0.03263, 0.4556, 0.695, 0.895, 1.0 }, { 0.0008281, 1.092, 1.29, 1.675, 1.529 }
            },
            { -40.0, -8.3, 2.392, -0.9304, 13.78, 18.7, 23.93, 24.88, 24.62, 29.01 },
            { -26.88, -26.88, -26.88, -12.61, -22.26, -24.77, -26.88, -26.78, -25.92, -27.61 },
            { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 }, 100.0,
            27.18, 5.0, 7.312, 7.365,
            { 0.0, 0.0, 0.0, 0.6, 2.0 },
            { 0.0, 0.0, 0.0, 1.2, 3.6 },
            { 0.0, -2.2, 0.0, 1.8, 3.8 },
            { -4.0, -2.0, 0.0, 0.0, 0.0 },
            0.2, 420.0, 9000.0, { -18.0, -8.5, 0.0, 5.5, 11.0 }, { 7.9, 3.8, 0.3, -0.7, -0.9 }
        },
        // with Bright
        {
            2.567,
            {
                { -22.94, -21.03, -18.49, -16.85, -14.9, -12.9, -11.12, -8.182, -5.548, -3.405, -0.8089, 4.397, 12.13 },
                { 21.99, 19.54, 18.63, 18.99, 19.78, 20.56, 20.92, 20.34, 19.35, 18.27, 17.6, 17.64, 17.95 },
                { 7.621, 13.26, 14.68, 13.34, 10.07, 5.978, 2.176, -6.393, -11.68, -9.739, -6.595, -4.236, -1.994 },
                { -12.47, -15.3, -15.71, -14.51, -11.53, -7.726, -4.045, 5.235, 11.21, 10.07, 7.497, 2.654, -4.969 },
                { 6.761, 6.699, 6.726, 6.768, 7.918 },
                { 10.84, 9.255, 11.95, 11.51, 11.33 },
                { 12.86, 12.42, 9.506, 9.542, 12.09 }
            },
            { {
                { 1.0, 2.941, 2.4e4, 4.728, 13.9, 1.502, 1.444, 1000.0, -8.0, 1.5, 668.4, 45.45, 0.0, 0.05 },
                { 213.9, 1473.0, 2.4e4, 29.7, 15.0, 1.0, 1.0, 144.6, 0.04154, 8.477, 1080.0, 262.0, 11.03, 43.21 },
                { 22.12, 6.072, 1.6e4, 24.79, 27.17, 1.145, 50.0, 47.63, -8.0, 20.0, 3.0e4, 3000.0, 0.001, 2.076 },
                { 8.363, 12.76, 1.6e4, 6.294, 6.649, 2.513, 2.378, 309.9, -0.1351, 0.02278, 139.5, 2784.0, 0.003715, 1.174 },
                { 0.06936, 10.91, 5614.0, 0.9043, 9.643, 9.484, 10.86, 8.187, -2.618, 3.276, 2.91, 20.0, 19.42, 0.5186 }
            } },
            true,
            1.451e4, 1.875,
            { 1.293e6, 1.187e6, 6204.0, 6988.0, 1.044e-10, 4.0e-7, 8.486e-8, 2.295e4, 2.23e7 },
            { 0.002157, 0.005586, 0.01689, 0.05697, 0.999 }, { 0.02123, 0.2631, 0.5076, 0.7516, 0.9843 }, { 0.000338, 0.2515, 0.4917, 0.7348, 0.9957 },
            {
                1.107, 116.4, 29.91, 62.49, 824.7, 5.097, 0.2761, 0.0004262, 161.0, 318.6, 1.424e-6, 1243.0,
                { 0.01833, 0.01865, 0.9786, 0.996, 1.0 }, { 0.002515, 0.9718, 1.181, 1.441, 1.312 }
            },
            { -40.0, -4.7, 6.576, 16.01, 21.79, 21.4, 21.0, 22.64, 25.41, 28.69 },
            { -16.14, -16.14, -16.14, -20.27, -21.3, -18.62, -16.14, -16.14, -16.14, -16.14 },
            { 0.0, -15.2, -11.69, -9.009, -7.136, -7.136 }, 375.3,
            5.0, 5.0, 29.15, 7.587,
            { 0.0, 0.0, 0.0, 0.0, 0.0 },
            { 0.0, 0.0, 0.0, 0.3, 1.3 },
            { 0.0, -2.2, 0.0, 1.8, 3.8 },
            { -4.0, -2.0, 0.0, 1.0, 0.0 },
            0.085, 950.0, 1.6e4, { -6.0, 7.0, 18.0, 25.0, 31.0 }, { 4.3, -3.0, -7.0, -7.3, -6.0 }
        }
    } };

    /*  Gain as it was when an older version's knob got the scale it has had since: the bare pot turned only from 2.5 up, from 5
        with Crunch, and part of what it took away was made up for in front of Master. Only fromBarePot still needs it. */
    constexpr double kPotLow = 2.5, kPotLowCrunch = 5.0;
    double pregain (double pot) noexcept { return 3.0e-4 + (1.0 - 3.0e-4) * std::pow (juce::jlimit (0.0, 1.0, pot / 10.0), 5.0); }
    double brightDb (double pot) noexcept { return 3.0 + 12.0 * std::pow (1.0 - juce::jlimit (0.0, 1.0, pot / 10.0), 1.5); }
    double makeup (double pot) noexcept { const double x = juce::jmax (0.0, 5.0 - pot) / (5.0 - kPotLow); return 13.0 * x * x; }
    double makeupCrunch (double pot) noexcept { const double x = juce::jmax (0.0, 10.0 - pot) / (10.0 - kPotLowCrunch); return 15.0 * x * x; }
}

Amp::Knobs Amp::fromBarePot (Knobs old, bool bright, bool crunch) noexcept
{
    const double was = juce::jlimit (0.0, 10.0, (double) old.gain), pot = juce::jmax (crunch ? kPotLowCrunch : kPotLow, was);
    const double knob = crunch ? 2.0 * (pot - kPotLowCrunch) : pot >= 5.0 ? pot : 2.0 * (pot - kPotLow);
    // Master takes the makeup back, and under the pot's low end, where all was clean, what the pot took away. Bright did more
    // down there: what it lifted the whole sound by is given back. Master was a square law.
    const double less = (crunch ? makeupCrunch (pot) : makeup (pot)) + 20.0 * std::log10 (pregain (pot) / pregain (was))
                        - (bright ? 0.9 * (brightDb (was) - brightDb (pot)) : 0.0);
    return { (float) knob, (float) (old.master * std::pow (10.0, -less / 40.0)) };
}

//==============================================================================
struct Amp::Tubes
{
    struct Stage { circuit::Curve curve; double offset = 0.0; };
    std::array<std::array<Stage, numStages>, numVoices> stages;
    std::array<circuit::Curve, numVoices> limit;
    Tubes()
    {
        for (size_t v = 0; v < (size_t) numVoices; ++v)
        {
            for (size_t i = 0; i < (size_t) numStages; ++i)
            {
                const auto& p = kVoices[v].stages[i];
                table (stages[v][i].curve, p.lowest(), p.highest(), [&p] (double u) { return p.plate (u); });
                stages[v][i].offset = stages[v][i].curve.value (0.0);          // by the table itself: then silence in is silence out, to the last bit
            }
            const double most = kVoices[v].most, knee = kVoices[v].knee, far = most * reach (knee);
            table (limit[v], -far, far, [=] (double u) { return rounded (u, most, knee); });
        }
    }

private:
    /** Flat from its ends on (the first and the last cell are, and so is what lies beyond): a grid may be driven a hundred
        times past them. */
    template <typename Fn> static void table (circuit::Curve& curve, double from, double to, Fn&& fn)
    {
        const double cell = (to - from) / (circuit::Curve::cells - 2);
        curve.make (from - cell, to + cell, [&] (double u) { return fn (juce::jlimit (from, to, u)); });
    }
};

const Amp::Tubes& Amp::sharedTubes()
{
    static const Tubes tubes;                           // first asked for in prepare(), on the message thread
    return tubes;
}

circuit::ToneStack::Analog Amp::toneStack (float lowAt, float midAt, float highAt) noexcept
{
    const auto& v = kVoices[0];
    return stackOf (v.stack, Along<5> { kQuarters, v.high } (highAt), Along<5> { kQuarters, v.mid } (midAt), Along<5> { kQuarters, v.low } (lowAt));
}

void Amp::TwoPole::design (double hz, double q, double rate) noexcept
{
    g = std::tan (circuit::kPi * juce::jmin (hz, 0.45 * rate) / rate);
    k = 1.0 / q;
    a = 1.0 / (1.0 + g * (g + k));
}

void Amp::Channel::flush() noexcept
{
    auto still = [] (double& v) { if (std::abs (v) < 1.0e-30) v = 0.0; };
    inner.flush();
    for (auto& t : tubes) { t.couple.flush(); t.grid.flush(); for (auto& v : t.before) still (v); still (t.bias); still (t.cathode); }
    for (auto* f : { &gainLow, &gainMid, &gainHigh, &masterLow, &feedbackHigh, &feedbackLow, &sent, &coil, &dcIn, &top, &deep, &air, &dcOut }) f->flush();
    for (auto* s : { &wire, &body, &cone }) { still (s->s1); still (s->s2); }
    stack.flush();
    still (cone1);
    still (cone2);
}

void Amp::prepare (double sampleRate, int)
{
    tubes = &sharedTubes();
    fs = inner.prepare (sampleRate);
    twins.prepare (sampleRate);
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    // What the averaging in the curves and the low-passes at the grids take off at 10 kHz, beyond what the circuit would, is
    // put back, so that all rates sound alike: all that is lost up to the last tube but one in front of it, what the last two
    // and the limit lose behind them. The highs that clipping makes are theirs, and a clean guitar's get back all of it.
    const double at = 10000.0, w10 = circuit::kPi * at / fs, whole = std::cos (w10), half = std::pow (std::cos (0.5 * w10), 3.0);
    const auto atGrid = [&] (double hz)
    {
        const double x = std::tan (w10) / std::tan (circuit::kPi * juce::jmin (hz, 0.45 * fs) / fs), y = at / hz;
        return std::sqrt ((1.0 + y * y) / (1.0 + x * x));
    };
    const auto back = [&] (double left)                 // the shelf that does it, for what is left there
    {
        const double x = std::tan (w10) / std::tan (circuit::kPi * kTopHz / fs);
        return std::sqrt (juce::jmax (0.0, (1.0 + x * x) / (left * left) - 1.0)) / x;
    };
    for (size_t v = 0; v < (size_t) numVoices; ++v)
    {
        const auto& p = kVoices[v];
        auto& f = fixed[v];
        std::array<double, 2> before { 1.0, 1.0 }, behind { whole, whole };       // what is left there, without and with Crunch
        for (size_t i = 0; i < (size_t) numStages; ++i)
        {
            const auto& s = p.stages[i];
            const bool second = i == 1, last = i + 1 == (size_t) numStages, halves = p.halves && i > 0 && ! last;
            const double low = second ? p.crunchLowHz : s.lowHz, high = second ? p.crunchHighHz : s.highHz;
            f.stages[i] = { { Fixed::Stage::Grid { g (s.lowHz), g (s.highHz), halves }, Fixed::Stage::Grid { g (low), g (high), halves || last } }, s.charge / fs, s.recover / fs, 2.0 * circuit::kPi * s.cathodeHz / fs };
            for (size_t c = 0; c < 2; ++c)
            {
                const size_t late = c == 0 ? 3 : 1;     // the last but one
                const bool there = c == 0 || i < 2 || last;
                const double at10k = atGrid (c == 0 ? s.highHz : high), curve = f.stages[i].grid[c].halves ? half : whole;
                if (there) (i <= late ? before : behind)[c] *= at10k;
                if (there) (i < late ? before : behind)[c] *= curve;
            }
        }
        for (size_t c = 0; c < 2; ++c)
        {
            f.sent[c] = back (before[c]);
            f.top[c] = back (behind[c]);
        }
        f.topAt = g (kTopHz);
        f.wire.design (p.wireHz, p.wireQ, fs);
        f.body.design (kBodyHz, kBodyQ, fs);
        f.cone.design (kThumpHz, kThumpQ, fs);
        f.masterLow = g (p.masterLowHz);
        f.coil = g (p.power.coilHz * p.power.coilRise);
        f.dcIn = g (p.lowestHz);
        f.deep = g (kDeepHz);
        f.air = g (kAirHz);
        f.dcOut = g (p.dcHz);
        const double w = std::tan (circuit::kPi * p.power.coneHz / fs);
        f.cone1 = 1.0 / (1.0 + w * (w + 1.0 / p.power.coneQ));
        f.cone2 = w * f.cone1;
        f.cone3 = w * f.cone2;
    }
    ease = circuit::follow (kEaseSeconds, sampleRate / kBlock);
    settle = juce::roundToInt (kSettleSeconds * sampleRate / kBlock) * kBlock;
    cross = juce::roundToInt (kCrossSeconds * sampleRate / kBlock) * kBlock;
    standbyStep = 1.0 / (sampleRate * 0.02);
    reset();
}

void Amp::resetPath (Path& p) const noexcept
{
    for (auto& c : p.channels)
    {
        c = {};
        if (tubes == nullptr) continue;
        for (size_t i = 0; i < (size_t) numStages; ++i)
        {
            const auto& tube = tubes->stages[(size_t) p.voice][i];
            tube.curve.reset (c.tubes[i].curve);
            c.tubes[i].after = tube.offset;
        }
        tubes->limit[(size_t) p.voice].reset (c.limit);
    }
}

void Amp::reset() noexcept
{
    for (auto& p : paths) resetPath (p);
    fresh = true;
    silent = false;
    change = 0;
    twins.reset();
}

//==============================================================================
void Amp::updateGains (Path& p) const noexcept
{
    const auto& v = kVoices[(size_t) p.voice];
    auto& set = p.set.v;
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    const double k = gainKnob.value;
    set[input] = v.volts * (1.0 - 0.5 * inputKnob.value);
    set[drive] = unity (p.crunch ? Along<5> { kQuarters, v.crunchGain } (k) : Along<13> { kGainAt, v.gain.level } (k));
    set[driveLow] = unity (Along<13> { kGainAt, v.gain.low } (k)) - 1.0;
    set[driveMid] = unity (Along<13> { kGainAt, v.gain.mid } (k)) - 1.0;
    set[driveHigh] = unity (Along<13> { kGainAt, v.gain.high } (k)) - 1.0;
    set[driveLowAt] = g (std::exp2 (Along<5> { kCorners, v.gain.lowAt } (k)));
    set[driveMidAt] = g (std::exp2 (Along<5> { kCorners, v.gain.midAt } (k)));
    set[driveHighAt] = g (std::exp2 (Along<5> { kCorners, v.gain.highAt } (k)));

    // Master closes the last bit of its way for good
    const double m = masterKnob.value;
    set[master] = unity (Along<10> { kMasterAt, v.master } (m)) * juce::jmin (1.0, 4.0 * m);
    set[masterLow] = unity (Along<6> { kMasterLowAt, v.masterLow } (m)) - 1.0;
    set[level] = unity (Along<10> { kMasterAt, v.level } (m) + (p.crunch ? Along<5> { kQuarters, v.crunchLevel } (k) : 0.0));

    // Presence takes the feedback's highs to ground through its cap, Resonance keeps its lows out with one
    const auto& w = v.power;
    const double pot = w.presencePot * (1.0 - Along<5> { kQuarters, w.presence } (presenceKnob.value));
    set[presence] = pot / (w.presenceSource + pot);
    set[presenceAt] = g (1.0 / (2.0 * circuit::kPi * (w.presenceSource + pot) * w.presenceCap));
    const double leg = w.resonancePot * juce::jmax (1.0e-4, Along<5> { kQuarters, w.resonance } (resonanceKnob.value));
    set[resonance] = w.resonanceSource / (w.resonanceSource + leg) - 1.0;
    set[resonanceAt] = g ((1.0 / w.resonanceSource + 1.0 / leg) / (2.0 * circuit::kPi * w.resonanceCap));

    set[body] = unity (Along<5> { kQuarters, v.body } (midKnob.value)) - 1.0;
    set[deep] = unity (Along<5> { kQuarters, v.deep } (lowKnob.value)) - 1.0;
    set[thump] = unity (Along<5> { kQuarters, v.thump } (resonanceKnob.value)) - 1.0;
    set[air] = unity (Along<5> { kQuarters, v.air } (presenceKnob.value));
}

void Amp::updateStack (Path& p) const noexcept
{
    const auto& v = kVoices[(size_t) p.voice];
    p.set.stack.design (stackOf (v.stack, Along<5> { kQuarters, v.high } (highKnob.value), Along<5> { kQuarters, v.mid } (midKnob.value), Along<5> { kQuarters, v.low } (lowKnob.value)), fs);
}

/** The mean of what lies above zero on the straight line from a to b. */
static inline double over (double a, double b) noexcept
{
    if (a <= 0.0 && b <= 0.0) return 0.0;
    if (a > 0.0 && b > 0.0) return 0.5 * (a + b);
    const double most = juce::jmax (a, b);
    return 0.5 * most * most / std::abs (b - a);
}

inline double Amp::stage (const Path& p, Channel& c, int index, double share, double v) const noexcept
{
    const auto i = (size_t) index, voice = (size_t) p.voice;
    const auto& f = fixed[voice].stages[i];
    const auto& grid = f.grid[p.crunch ? 1 : 0];
    const auto& part = kVoices[voice].stages[i];
    const auto& tube = tubes->stages[voice][i];
    auto& t = c.tubes[i];
    v = t.couple.hp (share * v, grid.couple);
    const double u = t.grid.lp (v, grid.low) - t.bias - t.cathode, was = t.before[2];
    double y;
    if (grid.halves)
    {
        // a step and a half behind: the point between two samples by a cubic through the two on either side
        const double between = (9.0 * (t.before[1] + was) - t.before[0] - u) * (1.0 / 16.0);
        y = 0.5 * tube.curve.run (between, t.curve) + 0.25 * t.after;
        t.after = tube.curve.run (was, t.curve);
        y += 0.25 * t.after;
        t.before[0] = t.before[1];
        t.before[1] = was;
    }
    else y = tube.curve.run (u, t.curve);
    t.before[2] = u;
    y -= tube.offset;
    t.bias += f.charge * over (was - part.onset, u - part.onset) - f.recover * t.bias;
    t.cathode -= f.cathode * (part.cathode * y + t.cathode);
    return y;
}

inline double Amp::power (const Path& p, Channel& c, double v, const Glide& s) const noexcept
{
    const auto& g = s.v;
    const auto& f = fixed[(size_t) p.voice];
    const auto& w = kVoices[(size_t) p.voice].power;
    // the loop at one go: the output is what the tubes give for the drive less the feedback, into a load that rises where the
    // cab resonates; the feedback is that output less what Resonance and Presence keep of it
    const double peak = w.conePeak / w.coneQ, load = 1.0 + peak * f.cone2;
    const double lowNow = 1.0 + g[resonance] * g[resonanceAt], lowHeld = g[resonance] * c.feedbackLow.s * (1.0 - g[resonanceAt]);
    const double highNow = g[presenceAt] + g[presence] * (1.0 - g[presenceAt]), highHeld = c.feedbackHigh.s * (1.0 - g[presenceAt]) * (1.0 - g[presence]);
    const double held = peak * (f.cone1 * c.cone1 - f.cone2 * c.cone2);
    const double y = (load * (v - w.feedback * (highNow * lowHeld + highHeld)) + held) / (1.0 + w.feedback * load * highNow * lowNow);

    const double lows = y + g[resonance] * c.feedbackLow.lp (y, g[resonanceAt]);
    const double current = v - w.feedback * c.feedbackHigh.highShelf (lows, g[presenceAt], g[presence]);
    const double rest = current - c.cone2, band = f.cone1 * c.cone1 + f.cone2 * rest, under = c.cone2 + f.cone2 * c.cone1 + f.cone3 * rest;
    c.cone1 = 2.0 * band - c.cone1;
    c.cone2 = 2.0 * under - c.cone2;
    const double out = tubes->limit[(size_t) p.voice].run (c.dcIn.hp (c.coil.highShelf (y, f.coil, w.coilRise), f.dcIn), c.limit);
    return c.top.highShelf (out, f.topAt, f.top[p.crunch ? 1 : 0]);
}

inline double Amp::tick (const Path& p, Channel& c, double x, const Glide& s) const noexcept
{
    const auto& g = s.v;
    const auto& voice = kVoices[(size_t) p.voice];
    const auto& f = fixed[(size_t) p.voice];
    double v = stage (p, c, 0, 1.0, g[input] * x), band;
    v += g[driveHigh] * c.gainHigh.lp (v, g[driveHighAt]);
    v += g[driveMid] * c.gainMid.lp (v, g[driveMidAt]);
    v += g[driveLow] * c.gainLow.lp (v, g[driveLowAt]);
    const auto sent = [&] (double u) { return c.sent.highShelf (u, f.topAt, f.sent[p.crunch ? 1 : 0]); };
    v = stage (p, c, 1, voice.stages[1].share, p.crunch ? sent (g[drive] * v) : g[drive] * v);
    if (! p.crunch) v = stage (p, c, 3, voice.stages[3].share, sent (stage (p, c, 2, voice.stages[2].share, v)));
    v = stage (p, c, 4, p.crunch ? voice.crunchShare : voice.stages[4].share, f.wire.lp (v, c.wire, band));

    v = s.stack.run (v, c.stack);
    f.body.lp (v, c.body, band);
    v = g[master] * (v + g[body] * band);
    v = power (p, c, v + g[masterLow] * c.masterLow.lp (v, f.masterLow), s);

    // the cab's side of the transformer
    v += g[deep] * c.deep.lp (v, f.deep);
    f.cone.lp (v, c.cone, band);
    v = c.air.highShelf (v + g[thump] * band, f.air, g[air]);
    return g[level] * c.dcOut.hp (v, f.dcOut);
}

void Amp::process (float* const* x, int n, const AmpParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const float wanted = p.standby ? 0.0f : 1.0f;
    const int voice = p.bright ? 1 : 0;

    auto knob = [] (circuit::Eased& e, float v) { e.target = juce::jlimit (0.0, 10.0, (double) v); };
    knob (gainKnob, p.gain);
    knob (lowKnob, p.low);
    knob (midKnob, p.mid);
    knob (highKnob, p.high);
    knob (presenceKnob, p.presence);
    knob (resonanceKnob, p.resonance);
    knob (masterKnob, p.master);
    inputKnob.target = p.input == AmpInput::low ? 1.0 : 0.0;

    // a path with the switches and knobs as they are now
    const auto place = [&] (Path& path)
    {
        path.voice = voice;
        path.crunch = p.crunch;
        for (auto* e : { &gainKnob, &lowKnob, &midKnob, &highKnob, &presenceKnob, &resonanceKnob, &masterKnob, &inputKnob }) e->snap (e->target);
        updateGains (path);
        updateStack (path);
    };

    const bool wakes = silent && wanted > 0.0f;           // out of standby: the knobs may stand anywhere by now
    if (fresh || wakes)
    {
        fresh = false;
        change = 0;
        place (paths[(size_t) playing]);
        resetPath (paths[(size_t) playing]);
        if (! wakes) standbyGain = wanted;
    }

    // standby: silent once it has faded; the circuit starts afresh when it comes back
    if (silent || (standbyGain <= 0.0f && wanted <= 0.0f))
    {
        if (wanted <= 0.0f)
        {
            std::fill_n (x[0], n, 0.0f);
            std::fill_n (x[1], n, 0.0f);
            if (! silent) { reset(); fresh = false; silent = true; }
            lamp.store (0.0f, std::memory_order_relaxed);
            return;
        }
        silent = false;
    }

    if (twins.part (x, n)) for (auto& path : paths) path.channels[1] = path.channels[0];

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double inv = 1.0 / (double) (end - start);
        // Bright or Crunch switched: the other path starts from rest, its knobs in place. The one that is heard keeps its own
        // where they are until it is gone.
        if (change == 0 && (paths[(size_t) playing].voice != voice || paths[(size_t) playing].crunch != p.crunch))
        {
            auto& next = paths[(size_t) (1 - playing)];
            place (next);
            resetPath (next);
            change = settle + cross;
        }

        // Another preset's knobs at once: what makes it louder waits for what makes it softer, or both together would be a burst.
        // The wait is over when what falls is about 3 dB from where it goes: a knob that follows a fade is never further
        // behind, so two that are moved against each other go together.
        auto& path = paths[(size_t) (change > 0 ? 1 - playing : playing)];
        const bool falls = gainKnob.value > gainKnob.target + kGainFalls || masterKnob.value > 1.2 * masterKnob.target + 0.3;
        bool gains = false, tone = false;
        for (auto* e : { &gainKnob, &masterKnob }) if (e->target <= e->value || ! falls) gains = e->step (ease) || gains;
        for (auto* e : { &inputKnob, &presenceKnob, &resonanceKnob }) gains = e->step (ease) || gains;
        for (auto* e : { &lowKnob, &midKnob, &highKnob }) tone = e->step (ease) || tone;

        // everything the knobs set glides sample by sample from where the last block left it (a step per block would buzz)
        Glide now = path.set, step;
        if (gains || tone)
        {
            updateGains (path);
            for (size_t i = 0; i < (size_t) numValues; ++i) step.v[i] = (path.set.v[i] - now.v[i]) * inv;
        }
        if (tone)
        {
            updateStack (path);
            step.stack = circuit::ToneStack::step (now.stack, path.set.stack, inv);
        }

        // only while they change over: the one that leaves, and what is left of it
        const bool both = change > 0;
        std::array<std::array<float, kBlock>, 2> old;
        if (both)
        {
            for (int ch = 0; ch < twins.channels(); ++ch) std::copy_n (x[ch] + start, end - start, old[(size_t) ch].begin());
            auto& leaving = paths[(size_t) playing];
            for (int ch = 0; ch < twins.channels(); ++ch)
            {
                auto& c = leaving.channels[(size_t) ch];
                for (int i = 0; i < end - start; ++i)
                {
                    float& v = old[(size_t) ch][(size_t) i];
                    v = (float) inner.run ((double) v, c.inner, [&] (double s) { return tick (leaving, c, s, leaving.set); });
                }
            }
        }

        for (int i = start; i < end; ++i)
        {
            if (gains || tone) for (size_t k = 0; k < (size_t) numValues; ++k) now.v[k] += step.v[k];
            if (tone) now.stack.add (step.stack);
            for (int ch = 0; ch < twins.channels(); ++ch)
            {
                auto& c = path.channels[(size_t) ch];
                x[ch][i] = circuit::settled (inner.run ((double) x[ch][i], c.inner, [&] (double s) { return tick (path, c, s, now); }));
            }
        }

        if (both)
        {
            for (int i = start; i < end; ++i)
            {
                const float in = juce::jlimit (0.0f, 1.0f, 1.0f - (float) (change - (i - start)) / (float) cross), smooth = in * in * (3.0f - 2.0f * in);
                for (int ch = 0; ch < twins.channels(); ++ch) x[ch][i] = old[(size_t) ch][(size_t) (i - start)] + smooth * (x[ch][i] - old[(size_t) ch][(size_t) (i - start)]);
            }
            change = juce::jmax (0, change - (end - start));
            if (change == 0) playing = 1 - playing;
        }
        if (twins.linked()) std::copy (x[0] + start, x[0] + end, x[1] + start);
    }

    // standby fades
    if (! juce::exactlyEqual (standbyGain, wanted))
    {
        const float step = (float) standbyStep;
        for (int i = 0; i < n; ++i)
        {
            standbyGain = wanted > standbyGain ? juce::jmin (wanted, standbyGain + step) : juce::jmax (wanted, standbyGain - step);
            x[0][i] *= standbyGain;
            x[1][i] *= standbyGain;
        }
    }
    else if (standbyGain <= 0.0f)
    {
        std::fill_n (x[0], n, 0.0f);
        std::fill_n (x[1], n, 0.0f);
    }
    lamp.store (standbyGain, std::memory_order_relaxed);

    for (auto& path : paths) for (auto& c : path.channels) c.flush();
}

} // namespace stg
