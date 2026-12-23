#include "SoftDrive.h"

#include <cstring>

namespace stg
{

/*  The pedal, solved as its circuit (volts, amperes; the parts of a classic soft overdrive with little gain):

      in -> 10 nF (DC blocked) -> amplifier 1, not inverting. Its ground leg: 4.7k beside 3.3k + 10 nF, then 10 nF to ground, so
            it has no gain in the lows and more and more above. Its feedback: one side of Gain (100k), with 47 pF across it
         -> the other side of Gain, 220 nF, 4.7k, 220 nF, 4.7k -> amplifier 2, inverting. Its feedback: 220k beside
            6.8k + two diodes in a row each way
         -> 1k -> Tone (25k, the far end over 10 nF to ground), its wiper over 6.8k -> 10 nF to ground and Volume (100k) -> out

    Gain does two things at once: it raises the first amplifier's feedback and lowers what stands in front of the second. The
    6.8k in front of the diodes keeps the wave growing after they open: soft corners, and the touch stays. The second amplifier
    turns the wave upside down; here it comes out the right way up, so switching the pedal cancels nothing. The caps are
    solved by the trapezoidal rule, the small one across Gain by the backward one. Runs at 176 kHz or more inside. */

namespace
{
    constexpr int kBlock = 8;                        // knobs ease and coefficients follow per block of this many samples
    constexpr double kLegR = 4.7e3, kBrightR = 3.3e3, kLegC = 10.0e-9, kSmallC = 47.0e-12, kGainPot = 100.0e3;
    constexpr double kStops = 200.0;                 // what is left of a pot at its end (ohms)
    constexpr double kCouplingR = 9.4e3, kCouplingC = 110.0e-9;
    constexpr double kFeedbackR = 220.0e3, kDiodeR = 6.8e3;
    constexpr double kDiodeI = 4.0e-9, kDiodeV = 0.049;      // a silicon signal diode: saturation current, slope
    constexpr double kRail = 3.0;                    // how far the amplifiers get from the middle of a 9 V battery
    constexpr double kToneInR = 1.0e3, kTonePot = 25.0e3, kToneC = 10.0e-9, kWiperR = 6.8e3, kVolumePot = 100.0e3;
    constexpr double kVolumeMax = 4.0;               // Volume 10; Volume 5 is about unity at the default Gain

    /** An amplifier that runs into its battery: straight, then a soft corner. */
    double railed (double v) noexcept
    {
        constexpr double straight = 0.8 * kRail, rest = kRail - straight;
        const double a = std::abs (v);
        return a <= straight ? v : std::copysign (straight + rest * std::tanh ((a - straight) / rest), v);
    }

    /** The volts across the second amplifier's feedback at a current: 220k beside 6.8k and the diodes. */
    double feedbackVolts (double amps) noexcept
    {
        const auto across = [] (double d) { return kDiodeR * d + 2.0 * kDiodeV * std::asinh (d / (2.0 * kDiodeI)); };
        double lo = 0.0, hi = amps;                  // the diodes' share
        for (int k = 0; k < 60; ++k)
        {
            const double mid = 0.5 * (lo + hi);
            (mid + across (mid) / kFeedbackR < amps ? lo : hi) = mid;
        }
        return across (0.5 * (lo + hi));
    }
}

void SoftDrive::prepare (double sampleRate, int)
{
    fs = inner.prepare (sampleRate);
    gDcIn = circuit::onePoleGain (16.0, fs);
    gDcOut = circuit::onePoleGain (10.0, fs);
    ease = circuit::follow (0.025, sampleRate / kBlock);
    rails.make (-16.0, 16.0, railed);
    diodes.make ([] (double microamps) { return railed (feedbackVolts (1.0e-6 * microamps)); });

    small = kSmallC * fs;
    ohms = 1.0 / (2.0 * fs * kLegC);
    second = 1.0 / (kBrightR + ohms);
    both = 1.0 / kLegR + second;
    divide = 1.0 / (1.0 + ohms * both);
    couplingOhms = 1.0 / (2.0 * fs * kCouplingC);
    outOhms = 1.0 / (2.0 * fs * kToneC);
    const double at = 1.0 / kWiperR + 1.0 / kVolumePot + 1.0 / outOhms;
    outMix = 1.0 / (kWiperR * at);
    outHold = 1.0 / (outOhms * at);
    reset();
}

void SoftDrive::reset() noexcept
{
    channels = {};
    for (auto& c : channels) rails.reset (c.rails);
    fresh = true;
    linked = true;
}

void SoftDrive::update() noexcept
{
    const double g = gain.value / 10.0, t = tone.value / 10.0;
    set.leak = 1.0 / (kStops + kGainPot * g) + small;
    set.drive = 1.0e6 / (kStops + kGainPot * (1.0 - g) + kCouplingR + couplingOhms);

    const double a = 1.0 / (kToneInR + (1.0 - t) * kTonePot), b = 1.0 / (kStops + t * kTonePot + outOhms), w = 1.0 / kWiperR;
    const double all = 1.0 / (a + b + w * (1.0 - outMix));
    set.fromIn = a * all;
    set.fromTone = b * all;
    set.fromOut = w * outHold * all;
    set.toTone = 2.0 * outOhms * b;
    set.level = kVolumeMax * circuit::audioTaper (volume.value / 10.0);
}

double SoftDrive::tick (Channel& c, double x, const Glide& g) const noexcept
{
    const double in = c.dcIn.hp (circuit::kFullScaleVolts * x, gDcIn);

    // the first amplifier: its ground leg's current flows through its feedback
    const double leg = (in - c.shunt + ohms * second * c.bright) * divide;          // volts across the resistors of the leg
    const double through = (leg - c.bright) * second, current = leg * both - second * c.bright;
    c.shunt += 2.0 * ohms * current;
    c.bright += 2.0 * ohms * through;
    c.feedback = (current + small * c.feedback) / g.leak;
    const double first = rails.run (in + c.feedback, c.rails);

    // the second, with the diodes
    const double drive = (first - c.coupling) * g.drive;
    c.coupling += 2.0 * couplingOhms * 1.0e-6 * drive;
    const double bent = diodes.run (drive, c.diodes);

    // Tone and Volume
    const double wiper = g.fromIn * bent + g.fromTone * c.tone + g.fromOut * c.out;
    c.tone += g.toTone * (wiper - c.tone);
    const double out = outMix * wiper + outHold * c.out;
    c.out = 2.0 * out - c.out;
    return c.dcOut.hp (g.level * out, gDcOut) / circuit::kFullScaleVolts;
}

void SoftDrive::process (float* const* x, int n, const SoftParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    gain.target = juce::jlimit (0.0, 10.0, (double) p.gain);
    tone.target = juce::jlimit (0.0, 10.0, (double) p.tone);
    volume.target = juce::jlimit (0.0, 10.0, (double) p.volume);
    if (fresh)
    {
        fresh = false;
        for (auto* e : { &gain, &tone, &volume }) e->snap (e->target);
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
        for (auto* e : { &gain, &tone, &volume }) moved = e->step (ease) || moved;
        if (moved) update();
        // what the knobs set glides from sample to sample (a step per block would buzz)
        const double inv = 1.0 / (double) (end - start);
        for (int i = start; i < end; ++i)
        {
            if (moved)
            {
                const double t = (i - start + 1) * inv;
                auto mix = [t] (double a, double b) { return a + t * (b - a); };
                now = { mix (from.leak, set.leak), mix (from.drive, set.drive), mix (from.fromIn, set.fromIn), mix (from.fromTone, set.fromTone),
                        mix (from.fromOut, set.fromOut), mix (from.toTone, set.toTone), mix (from.level, set.level) };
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
        c.dcIn.flush();
        c.dcOut.flush();
        for (auto* v : { &c.shunt, &c.bright, &c.feedback, &c.coupling, &c.tone, &c.out }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
    }
}

} // namespace stg
