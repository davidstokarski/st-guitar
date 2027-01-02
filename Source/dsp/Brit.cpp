#include "Brit.h"

namespace stg
{

/*  Stage by stage:

      High -> V1, with a small cap under its cathode: 4.9 dB less gain below about 430 Hz than above -> coupling cap
      Low  ----------------------------------------------------------------------------------------+
         -> 548k with 399 pF across it -> Gain, 1M log, 1.1 nF from its top to its wiper
         -> V2, the cold one: little gain and nearly straight; far down one side it runs out of current
         -> coupling cap -> 912k with 328 pF across it, 2.35M to ground, V3's own capacitance
         -> V3 and the cathode follower on its plate, as one curve
         -> two shelves that leave the middle behind, as the follower and what it drives do to a clipped wave
         -> the tone network: 34k, 490 pF, 26 nF, 21 nF; 230k, 1M log, 25k -> Master, 1M log
         -> the splitter's grid: past 22 V it draws current, on one side, and that is in front of its coupling cap: driven hard, the
            wave is pushed off its middle, and what comes after clips it unevenly. This is what a Master far up sounds like
         -> the splitter and four pentodes, as one curve -> transformer
         -> back to the splitter through 100k onto its tail; Presence shorts that for the highs: 102 nF and a 17k pot
         -> the cone's resonance, the speaker's rise into the highs, the coils' air

    A stage's curve is written down by its slope: the gain in the middle, steeper towards one side, flatter towards both ends, and
    where it lets go at either end. The capacitors round the stages are linear and the curves have no memory.  */

namespace
{
    constexpr double kVolts = 20.0;                          // what full scale is at the first grid: a DI's peaks reach its limits
    constexpr double kLowInput = 0.64;                       // the Low jack's two resistors
    constexpr double kGainPot = 1.0e6, kMasterPot = 1.0e6, kSplitterGrid = 65.6e-12;
    constexpr double kCathodeLows = 0.570;                   // V1's gain in the lows against the rest
    constexpr double kBodyLift = 3.209, kEdgeLift = 3.568;   // V3's output below and above its middle
    constexpr double kSpeakerRise = 1.795, kAirLift = 1.992; // the speaker's highs against its lows, and the coils' on top
    constexpr double kConeHz = 93.8, kConeQ = 1.229, kConePeak = 1.936;
    // Where the circuit leaves a knob little to do, it goes on behind the power amp: Low above 5 with the cone's thump, Mid with a
    // broad lift round 700 Hz, High with the highs; Presence below 5 with the highs, downwards, and between 5 and 10, where all it
    // does comes at the very end, with a little of them in advance.
    constexpr double kMoreThump = 0.45, kMoreBark = 0.24, kMoreHighDb = 2.0, kShadeDb = -2.2, kEarlyDb = 2.7, kEarlyBack = 0.8;
    constexpr double kFeedbackR = 100.0e3, kTailR = 2.202e3, kPresencePot = 16.70e3, kPresenceCap = 101.8e-9;
    constexpr double kFeedback = 14.15;                      // volts at the splitter for 1 at the output
    constexpr double kSharpA = 0.70, kSharpB = 0.50;         // what makes up for the averages in the curves before (see Sharpen)
    constexpr double kOutput = 0.1010;

    /** A stage by the slope of its curve. */
    struct Bend
    {
        double gain, up, upSoft, down, downSoft;       // where it lets go at either end, and how softly
        double tilt, upRest, downRest;                 // how much steeper it gets per volt, and what is left of the slope beyond
        double round;                                  // how much flatter towards both ends: 1 is e times where they let go
        double slope (double x) const noexcept
        {
            auto held = [] (double z) { return 1.0 / (1.0 + std::exp (juce::jlimit (-60.0, 60.0, z))); };
            const double tilted = std::exp (juce::jlimit (-3.0, 3.0, x * (tilt - x * round / (up * down))));
            return gain * tilted * (upRest + (1.0 - upRest) * held ((x - up) / upSoft)) * (downRest + (1.0 - downRest) * held ((-x - down) / downSoft));
        }
    };

    /** The curve itself, 0 at 0, from -range to range. */
    void make (circuit::Curve& curve, const Bend& bend, double range)
    {
        constexpr int points = circuit::Curve::cells * 8;
        const double h = 2.0 * range / points;
        std::vector<double> y ((size_t) points + 1, 0.0);
        for (int i = 1; i <= points; ++i)
        {
            const double x = i * h - range;
            y[(size_t) i] = y[(size_t) i - 1] + h / 6.0 * (bend.slope (x - h) + 4.0 * bend.slope (x - 0.5 * h) + bend.slope (x));
        }
        const double rest = y[(size_t) points / 2];
        curve.make (-range, range, [&] (double x) { return y[(size_t) juce::jlimit (0, points, juce::roundToInt ((x + range) / h))] - rest; });
    }

    /** A pot's taper through a few points: smooth, and never turning back. `first`: how steeply it sets out. */
    template <size_t N>
    struct Taper
    {
        std::array<double, N> x {}, y {}, d {};
        Taper (const std::array<double, N>& knob, const std::array<double, N>& turn, double first) : x (knob), y (turn)
        {
            std::array<double, N> h {}, m {};
            for (size_t i = 0; i + 1 < N; ++i) { h[i] = x[i + 1] - x[i]; m[i] = (y[i + 1] - y[i]) / h[i]; }
            d[0] = first;
            d[N - 1] = m[N - 2];
            for (size_t i = 1; i + 1 < N; ++i)
            {
                const double a = 2.0 * h[i] + h[i - 1], b = h[i] + 2.0 * h[i - 1];
                d[i] = m[i - 1] * m[i] <= 0.0 ? 0.0 : (a + b) / (a / m[i - 1] + b / m[i]);
            }
        }
        double at (double v) const noexcept
        {
            if (v <= x[0]) return y[0] + d[0] * (v - x[0]);
            if (v >= x[N - 1]) return y[N - 1];
            size_t i = 0;
            while (v > x[i + 1]) ++i;
            const double h = x[i + 1] - x[i], t = (v - x[i]) / h, u = 1.0 - t;
            return u * u * (1.0 + 2.0 * t) * y[i] + t * t * (3.0 - 2.0 * t) * y[i + 1] + h * t * u * (u * d[i] - t * d[i + 1]);
        }
    };
    template <size_t N>
    std::array<double, N> logs (std::array<double, N> v) { for (auto& a : v) a = std::log (a); return v; }
    /** A volume's taper, smooth in decibels; below its first point it goes down in proportion to the knob, and 0 is silent. */
    template <size_t N>
    double volume (const Taper<N>& t, double knob) noexcept { return knob <= 0.0 ? 0.0 : std::exp (t.at (std::log (knob))); }

    const Taper<8> gainTaper (logs<8> ({ 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 10.0 }),
                              logs<8> ({ 0.00161, 0.0126, 0.0371, 0.0837, 0.144, 0.249, 0.373, 1.0 }), 1.0);
    const Taper<5> masterTaper (logs<5> ({ 1.0, 3.0, 4.0, 6.0, 10.0 }), logs<5> ({ 0.0356, 0.1224, 0.1451, 0.1881, 1.0 }), 1.0);
    const Taper<7> lowTaper ({ 0.0, 2.5, 4.0, 5.0, 6.0, 7.5, 10.0 }, { 0.0, 0.0467, 0.074, 0.115, 0.235, 0.65, 1.0 }, 0.018);
}

struct BritCircuit::Tubes
{
    HardCurve one, three, grid, power;
    circuit::Curve two;
    Tubes()
    {
        //                    gain    lets go at      and at          tilt     left beyond      round
        const Bend first    { -37.3,  2.706, 0.0723,  2.610, 0.353,    0.186,  0.0453, 0.183,    0.313 };
        const Bend cold     { -5.5,   3.828, 6.377,   17.38, 0.456,    0.0982, 0.00451, 0.0463,  0.108 };
        const Bend third    { -24.9,  1.764, 0.6216,  3.061, 0.8567,  -0.0458, 0.0001, 0.00257,  0.0111 };
        const Bend splitter { 1.0,    21.86, 3.108,   46.66, 1.244,    0.0,    0.00763, 0.364,   0.0 };
        const Bend pentodes { 0.3744, 0.5338, 0.8068, 4.225, 0.9189,   0.519,  0.0, 0.0,        -0.149 };
        one.make (14.0, [&] (double x) { return first.slope (x); });
        make (two, cold, 40.0);
        three.make (20.0, [&] (double x) { return third.slope (x); });
        grid.make (90.0, [&] (double x) { return splitter.slope (x); });
        power.make (10.0, [&] (double x) { return pentodes.slope (x); });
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
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gIn = g (49900.0);
    gCathode = g (432.0);
    gCoupleA = g (14.6);
    divider.prepare (21.3e3, 548.0e3, 399.0e-12, 1.06e-9, 14.5e-12, fs);
    gCoupleB = g (31.5);
    constexpr double upper = 912.0e3, lower = 2350.0e3, bridge = 328.0e-12, grid = 5.0e-12;
    second = { lower / (upper + lower), bridge / (bridge + grid), g ((upper + lower) / (2.0 * circuit::kPi * upper * lower * (bridge + grid))) };
    gMiller = g (14000.0);
    gBody = g (519.0);
    gEdge = g (2211.0);
    gCoupleC = g (28.9);
    gTransformerLow = g (9.10);
    const double w = std::tan (circuit::kPi * kConeHz / fs);
    cone1 = 1.0 / (1.0 + w * (w + 1.0 / kConeQ));
    cone2 = w * cone1;
    cone3 = w * cone2;
    gBarkHigh = g (1500.0);
    gBarkLow = g (330.0);
    gRise = g (1129.0);
    gAir = g (19000.0);
    gLeakage = g (20500.0);
}

void BritCircuit::reset (Channel& c) const noexcept
{
    if (tubes == nullptr) return;
    tubes->one.reset (c.one);
    tubes->two.reset (c.two);
    tubes->grid.reset (c.grid);
    tubes->three.reset (c.three);
    tubes->power.reset (c.power);
    c.there = tubes->power.at (0.0);
}

void BritCircuit::knobs (const AmpParams& p, std::array<double, numKnobs>& k) const noexcept
{
    const auto& a = p.brit;
    k = { a.input == AmpInput::low ? 1.0 : 0.0, a.gain, a.low, a.mid, a.high, a.presence, a.master };
}

double BritCircuit::lowTurn (double knob) noexcept { return lowTaper.at (knob); }

/*  The network as in ToneStack, but with its load, which its knobs feel: High's wiper drives the master's pot, so the lows come
    through that pot's lower half, and turning High down brings them up. Written for the three capacitors' voltages (High's from
    the input to the pot's top, Low's and Mid's from the node behind the slope resistor); the middle cap sits on Mid's wiper, and
    what of that pot is above it is in series with Low.  */
circuit::ToneStack::Analog BritCircuit::toneStack (double lowKnob, double midKnob, double highKnob) noexcept
{
    const auto& p = kTone;
    const double mid = 0.1 * midKnob, high = 0.1 * highKnob;
    const double above = 1.0 / (p.highPot * (1.0 - high) + 100.0), below = 1.0 / (p.highPot * high + 100.0);
    const double across = 1.0 / (p.lowPot * lowTurn (lowKnob) + p.midPot * (1.0 - mid) + p.stop), foot = 1.0 / (p.midPot * mid + p.stop);
    const double wiper = 1.0 / (above + below + 1.0 / p.load), node = 1.0 / (1.0 / p.slope + below + foot - below * below * wiper);

    circuit::ToneStack::Analog a;
    // each voltage's share, one source at a time: the input, then the three capacitors
    for (int i = 0; i < 4; ++i)
    {
        const double in = i == 0 ? 1.0 : 0.0, vHigh = i == 1 ? 1.0 : 0.0, vLow = i == 2 ? 1.0 : 0.0, vMid = i == 3 ? 1.0 : 0.0;
        const double top = in - vHigh;
        const double behind = node * (in / p.slope + below * wiper * above * top + (below - below * below * wiper) * vLow + foot * vMid);
        const double bottom = behind - vLow, middle = behind - vMid, out = wiper * (above * top + below * bottom);
        const double through[3] { above * (top - out) / p.highCap, (below * (bottom - out) + across * (bottom - middle)) / p.lowCap,
                                  (foot * middle - across * (bottom - middle)) / p.midCap };
        for (int r = 0; r < 3; ++r) (i == 0 ? a.B[r] : a.A[r][i - 1]) = through[r];
        (i == 0 ? a.D : a.C[i - 1]) = out;
    }
    return a;
}

void BritCircuit::set (const std::array<double, numKnobs>& k, Set& s) const noexcept
{
    const double turn = volume (gainTaper, k[gain]), m = volume (masterTaper, k[master]);
    s.g[gInput] = k[input];
    s.g[gUpper] = 1.0 / (kGainPot * (1.0 - turn) + 500.0);
    s.g[gLower] = 1.0 / (kGainPot * turn + 100.0);
    s.g[gMaster] = m;
    s.g[gMasterPole] = circuit::onePoleGain (1.0 / (2.0 * circuit::kPi * (kMasterPot * m * (1.0 - m) + 30.0e3) * kSplitterGrid), fs);
    // what of the feedback is left above the corner that Presence's cap makes with the resistors round it
    const double r = kPresencePot * (1.0 - 0.1 * k[presence]) + 6.0, tail = kTailR * r / (kTailR + r);
    s.g[gPresence] = tail / (kFeedbackR + tail) * (kFeedbackR + kTailR) / kTailR;
    s.g[gPresencePole] = circuit::onePoleGain (1.0 / (2.0 * circuit::kPi * kPresenceCap * (r + kTailR * kFeedbackR / (kTailR + kFeedbackR))), fs);
    auto beyond = [&k] (Knob n) { return juce::jmax (0.0, 0.2 * k[n] - 1.0); };          // 0 up to 5, 1 at 10
    const double thump = beyond (low), bark = beyond (mid), highs = beyond (high), early = beyond (presence);
    const double shade = juce::jmax (0.0, 1.0 - 0.2 * k[presence]);                       // 1 at 0, 0 from 5 on
    const double highsDb = kMoreHighDb * highs * highs + kShadeDb * shade + kEarlyDb * early * (1.0 - kEarlyBack * early);
    s.g[gCone] = kConePeak / kConeQ * (1.0 + kMoreThump * thump * thump);
    s.g[gBark] = kMoreBark * bark;
    s.g[gHighs] = kSpeakerRise * std::pow (10.0, 0.05 * highsDb);
    s.stack.design (toneStack (k[low], k[mid], k[high]), fs);
}

/*  What the tubes send depends on the feedback, and the feedback on what they send in this very sample. Everything between the
    two is linear, so it is a number that is known plus k times the current: u + k f (u) = w is all there is to solve, with f the
    curve's average on the way from the last sample. The curve's height and slope there land close, and one Newton step finishes it
    but on the steepest edges.  */
double BritCircuit::powerAmp (Channel& c, double v, double shelf, double pole) const noexcept
{
    const double lows = 1.0 - gTransformerLow, highs = pole + shelf * (1.0 - pole);
    const double held = (1.0 - shelf) * (1.0 - pole) * c.presence.s - highs * lows * c.transformer.s;
    const double k = kFeedback * highs * lows, w = v - kFeedback * held;
    const auto& tube = tubes->power;
    const auto last = c.there;
    double way = (w - c.drive - k * last.f) / (1.0 + 0.5 * k * last.slope);
    for (int n = 0; n < 4; ++n)
    {
        // the average so far and how it grows; hardly any way at all: the curve's height and half its slope
        const auto there = tube.at (c.drive + way);
        const bool far = std::abs (way) > 1.0e-5;
        const double each = far ? 1.0 / way : 0.0, f = far ? (there.F - last.F) * each : 0.5 * (there.f + last.f);
        const double off = (c.drive + way + k * f - w) / (1.0 + k * (far ? (there.f - f) * each : 0.5 * last.slope));
        way -= off;
        if (std::abs (off) < 0.02) break;                // the next step would be its square
    }
    c.drive += way;
    c.there = tube.at (c.drive);
    const double out = c.transformer.hp (tube.run (c.drive, c.there, c.power), gTransformerLow);
    c.presence.highShelf (out, pole, shelf);             // what goes back: the next sample finds it in the filter
    return out;
}

/*  One long chain, in which every step waits for the one before. Cut into four pieces that work on neighbouring samples side by side
    it takes two thirds of the time, and comes out three samples later (15 microseconds): `waiting` hands over between them.  */
double BritCircuit::tick (Channel& c, double x, const Set& s) const noexcept
{
    const auto& g = s.g;
    const double in = c.in.lp (kVolts * x, gIn);
    double v = c.coupleA.hp (tubes->one.run (c.cathode.lowShelf (in, gCathode, kCathodeLows), c.one), gCoupleA);
    v = std::exchange (c.waiting[0], v + g[gInput] * (kLowInput * in - v));

    v = tubes->two.run (divider.run (v, g[gUpper], g[gLower], c.divider), c.two);
    v = tubes->three.run (c.miller.lp (second.run (c.coupleB.hp (v, gCoupleB), c.second), gMiller), c.three);
    v = std::exchange (c.waiting[1], c.sharpA.run (v, kSharpA));

    v = s.stack.run (c.edge.highShelf (c.body.lowShelf (v, gBody, kBodyLift), gEdge, kEdgeLift), c.stack);
    v = c.coupleC.hp (tubes->grid.run (g[gMaster] * c.masterPot.lp (v, g[gMasterPole]), c.grid), gCoupleC);
    const double out = powerAmp (c, std::exchange (c.waiting[2], v), g[gPresence], g[gPresencePole]);

    const double e = out - c.coneB, band = cone1 * c.coneA + cone2 * e, cone = c.coneB + cone2 * c.coneA + cone3 * e;
    c.coneA = 2.0 * band - c.coneA;
    c.coneB = 2.0 * cone - c.coneB;
    v = out + g[gCone] * band;
    v += g[gBark] * c.barkLow.hp (c.barkHigh.lp (v, gBarkHigh), gBarkLow);
    v = c.air.highShelf (c.rise.highShelf (v, gRise, g[gHighs]), gAir, kAirLift);
    return kOutput * c.sharpB.run (c.leakage.lp (v, gLeakage), kSharpB);
}

void BritCircuit::flush (Channel& c) const noexcept
{
    for (auto* f : { &c.in, &c.cathode, &c.coupleA, &c.coupleB, &c.second, &c.miller, &c.body, &c.edge, &c.masterPot, &c.coupleC,
                     &c.transformer, &c.presence, &c.barkHigh, &c.barkLow, &c.rise, &c.air, &c.leakage }) f->flush();
    c.divider.flush();
    c.stack.flush();
    for (auto* v : { &c.sharpA.last, &c.sharpA.before, &c.sharpB.last, &c.sharpB.before, &c.drive, &c.coneA, &c.coneB,
                     &c.waiting[0], &c.waiting[1], &c.waiting[2] }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
}

} // namespace stg
