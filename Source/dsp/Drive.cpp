#include "Drive.h"

#include <cstring>

namespace stg
{

/*  The pedal, solved as its circuit (volts, amperes; the parts of a classic green mid-hump overdrive):

      in -> buffer (DC blocked) -+-> 4.7k and 47 nF: the current of what is above 720 Hz
                                 |     -> through the feedback: 51k + Drive 500k, 51 pF and two diodes, side by side
                                 +---- the clean signal ---------------------------------------- + the volts across them -> sum
      sum -> 1k, 220 nF (720 Hz) -> the tone amplifier: a 20k pot between its two inputs, its wiper to ground through 220 ohms
             and 220 nF -> Level -> out (DC blocked)

    The diodes have no ceiling: their voltage grows with the logarithm of the current, so the pedal bends early, keeps
    following how hard the strings are hit, and never flattens. The small cap in parallel rounds every corner the diodes make,
    the more the higher Drive stands. One equation holds all three at every sample (solved by Newton's method); below the
    diodes' knee it is a plain amplifier. Runs at 176 kHz or more inside. */

namespace
{
    constexpr int kBlock = 8;                        // knobs ease and coefficients follow per block of this many samples
    constexpr double kGroundR = 4.7e3, kGroundC = 47.0e-9, kFeedbackR = 51.0e3, kDriveR = 500.0e3, kFeedbackC = 51.0e-12;
    constexpr double kToneR = 1.0e3, kToneC = 220.0e-9, kTonePot = 20.0e3, kWiperR = 220.0;
    constexpr double kDiodeI = 4.0e-9, kDiodeV = 0.049;      // a silicon signal diode: saturation current, slope
    constexpr double kLevelMax = 3.9;                // Level 10; Level 5 is about unity at Drive 0

    /** The volts v where leak x v plus the diodes' current is `current`. */
    double diodeVolts (double current, double leak) noexcept
    {
        const double i = std::abs (current), line = i / leak;
        if (line < 1.0e-9) return current / leak;
        // from above (the diodes alone, or the resistor alone) Newton's method comes down onto the solution
        const double h = i / (2.0 * kDiodeI);
        double v = juce::jmin (line, kDiodeV * std::log (h + std::sqrt (h * h + 1.0)));
        for (int k = 0; k < 4; ++k)
        {
            const double e = std::exp (v * (1.0 / kDiodeV)), e2 = e * e;
            const double step = ((leak * v - i) * e + kDiodeI * (e2 - 1.0)) / (leak * e + kDiodeI / kDiodeV * (e2 + 1.0));
            v -= step;
            if (std::abs (step) < 1.0e-5) break;             // the next step would be its square
        }
        return current < 0.0 ? -v : v;
    }
}

void Drive::prepare (double sampleRate, int)
{
    fs = inner.prepare (sampleRate);
    gDcIn = circuit::onePoleGain (10.0, fs);
    gMids = circuit::onePoleGain (1.0 / (2.0 * circuit::kPi * kGroundR * kGroundC), fs);
    gDcOut = circuit::onePoleGain (15.0, fs);
    capacitor = kFeedbackC * fs;
    ease = circuit::follow (0.025, sampleRate / kBlock);
    reset();
}

void Drive::reset() noexcept
{
    channels = {};
    fresh = true;
    linked = true;
}

void Drive::update() noexcept
{
    set.leak = 1.0 / (kFeedbackR + kDriveR * circuit::audioTaper (drive.value / 10.0)) + capacitor;

    // the tone stage's transfer, from its nodes: (1 + b s) / (1 + a s + c s^2)
    const double t = tone.value / 10.0, toMinus = (1.0 - t) * kTonePot, toPlus = t * kTonePot;
    const double rc = kToneR * kToneC, wiper = kToneC * (kWiperR + toPlus * toMinus / kTonePot);
    const double b = wiper + rc * toPlus / kTonePot, a = wiper + rc * (1.0 + toMinus / kTonePot), c = rc * wiper;
    const double w = 1.0 / std::sqrt (c), g = std::tan (0.5 * w / fs), k = a * w;
    set.t1 = 1.0 / (1.0 + g * (g + k));
    set.t2 = g * set.t1;
    set.t3 = g * set.t2;
    set.treble = b * w;
    set.level = kLevelMax * circuit::audioTaper (level.value / 10.0);
}

double Drive::tick (Channel& c, double x, const Glide& g) const noexcept
{
    const double in = c.dcIn.hp (circuit::kFullScaleVolts * x, gDcIn);
    c.diodes = diodeVolts (c.mids.hp (in, gMids) / kGroundR + capacitor * c.diodes, g.leak);
    const double sum = in + c.diodes;

    const double v3 = sum - c.s2, band = g.t1 * c.s1 + g.t2 * v3, low = c.s2 + g.t2 * c.s1 + g.t3 * v3;
    c.s1 = 2.0 * band - c.s1;
    c.s2 = 2.0 * low - c.s2;
    return c.dcOut.hp (g.level * (low + g.treble * band), gDcOut) / circuit::kFullScaleVolts;
}

void Drive::process (float* const* x, int n, const DriveParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    drive.target = juce::jlimit (0.0, 10.0, (double) p.drive);
    tone.target = juce::jlimit (0.0, 10.0, (double) p.tone);
    level.target = juce::jlimit (0.0, 10.0, (double) p.level);
    if (fresh)
    {
        fresh = false;
        for (auto* e : { &drive, &tone, &level }) e->snap (e->target);
        update();
    }
    // a mono guitar comes in as two equal channels: then one runs and the other is a copy (bit for bit what it would be)
    if (linked && std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) != 0)
    {
        channels[1] = channels[0];
        linked = false;
    }

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const Glide from = set;
        Glide now = set;
        bool moved = false;
        for (auto* e : { &drive, &tone, &level }) moved = e->step (ease) || moved;
        if (moved) update();
        // what the knobs set glides from sample to sample (a step per block would buzz)
        const double inv = 1.0 / (double) (end - start);
        for (int i = start; i < end; ++i)
        {
            if (moved)
            {
                const double t = (i - start + 1) * inv;
                auto mix = [t] (double a, double b) { return a + t * (b - a); };
                now = { mix (from.leak, set.leak), mix (from.t1, set.t1), mix (from.t2, set.t2), mix (from.t3, set.t3),
                        mix (from.treble, set.treble), mix (from.level, set.level) };
            }
            for (int ch = 0; ch < (linked ? 1 : 2); ++ch)
            {
                auto& c = channels[(size_t) ch];
                x[ch][i] = circuit::settled (inner.run ((double) x[ch][i], c.inner, [this, &c, &now] (double v) { return tick (c, v, now); }));
            }
            if (linked) x[1][i] = x[0][i];
        }
    }
    for (auto& c : channels)
    {
        c.inner.flush();
        for (auto* f : { &c.dcIn, &c.mids, &c.dcOut }) f->flush();
        for (auto* v : { &c.diodes, &c.s1, &c.s2 }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
    }
}

} // namespace stg
