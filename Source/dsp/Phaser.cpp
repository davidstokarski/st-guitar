#include "Phaser.h"


namespace stg
{

/*  The pedal, solved as its circuit (volts, amperes; the parts of a classic four-stage phaser):

      in -> 10 nF (DC blocked) -+-------------------------------------------------- 150k -+
                                +-> stage 1 -> stage 2 -> stage 3 -> stage 4 -+---- 150k -+-> one transistor -> 47 nF -> out
                                                 ^------------ 22k ----------+  (Edge)
      a stage: in -> 47 nF -> node, 22k and a JFET from the node to ground; out = 2 x node - in

    Below its corner, 1 / (2 pi (22k beside the JFET) 47 nF), a stage turns the sound upside down, above it lets it pass, and at
    the corner it is a quarter turn: always equally loud. A JFET is only a resistor for small signals. Its current here is
    b (q (o)^2 - q (o - v)^2) with q (x) = (x + sqrt (x^2 + s^2)) / 2, o how far its gate stands above pinch-off and v the volts
    across it: the usual square law with a soft end, opening for one half of the wave and closing for the other. That is the
    pedal's warmth, a second harmonic that comes and goes with the sweep.
    The feedback resistor meets stage 2 behind its node, so stages 3 and 4 and the way back are one loop. Within a step of
    Newton's method each stage is a straight line in what comes in, so the loop is solved and not delayed: with a sample of
    delay the hump would move with the sample rate. The caps are solved by the trapezoidal rule.

    The oscillator is a trigger that charges a cap through Speed until it flips, up and down towards voltages that lie well
    past the points where it flips: a triangle with bent sides, 57 % of it upwards. A cap at the gates (37 ms) rounds it and makes
    a fast sweep narrower than a slow one, so it shimmers instead of wobbling. */

namespace
{
    constexpr double kStageC = 47.0e-9, kBesideR = 22.0e3, kFeedbackShare = 10.0 / 22.0;
    constexpr double kFetGain = 1.135e-3, kFetKnee = 0.234;             // the JFETs: amperes per square volt, their soft end
    constexpr double kLowest = -0.114, kSwing = 0.30;                   // the gate above pinch-off at the bottom of the sweep, how far it goes
    constexpr double kTimingC = 15.0e-6, kTimingR = 6.7e3, kSpeedPot = 500.0e3, kSpeedTaper = 81.0;
    constexpr double kUpPast = 1.30, kDownPast = 1.84;                  // how far past its ends the cap is charged, in sweeps
    constexpr double kGateSeconds = 0.0374;
    constexpr double kMixR = 150.0e3, kCollectorR = 56.0e3, kMiddle = 5.1;
    // The circuit sees the guitar 10 dB weaker than it is: a hot pickup makes a real one growl on every chord. What comes out is
    // as loud as what went in, without Edge and with it.
    constexpr double kInto = 0.3 * circuit::kFullScaleVolts, kTrim = 0.853 / kInto, kTrimEdge = 0.700 / kInto;
    constexpr double kBattery = 4.0;                                    // volts: more than that never comes in
    // With Edge the loop drops an octave from about 1.2 volts on (+9 dBFS), and a pedal turned right up in front of it gets
    // there. So the louder it has just been above this level, the smaller the share that goes round
    constexpr double kLoopVolts = 1.0, kLoopSeconds = 0.06;

    /** The transistor that mixes the two (the right way up, no DC): it runs out of room softly, sooner on one side. */
    double mixerVolts (double in, double rest, bool loaded)
    {
        constexpr double saturation = 1.4e-15, gain = 200.0, thermal = 0.02585;
        const double load = loaded ? 1.0 / kMixR : 0.0, back = 1.0 / kMixR;
        double lo = kMiddle - 1.0, hi = kMiddle + 9.0, collector = 0.0;
        for (int i = 0; i < 60; ++i)
        {
            const double base = 0.5 * (lo + hi), into = (2.0 * kMiddle + in - 2.0 * base) / kMixR;
            collector = -(into - base * back - (base * back + rest * load) / gain) / (back + (1.0 / kCollectorR + back + load) / gain);
            const double needed = collector / kCollectorR + (collector - base) * back + (collector - rest) * load;
            const double flows = saturation * (std::exp (juce::jmin (60.0, (kMiddle - base) / thermal)) - std::exp (juce::jmin (60.0, (collector - base) / thermal)));
            (flows > needed ? lo : hi) = base;          // a higher base lets less through
        }
        return collector;
    }
    constexpr double kMixerEnd = 8.0;
    const circuit::Curve& mixerCurve()
    {
        static const circuit::Curve curve = []
        {
            circuit::Curve c;
            const double rest = mixerVolts (0.0, 0.0, false);
            c.make (-kMixerEnd, kMixerEnd, [rest] (double u) { return rest - mixerVolts (u, rest, true); });
            return c;
        }();                                            // first asked for in prepare(), on the message thread
        return curve;
    }

    double speedOhms (double speed) noexcept
    {
        return kTimingR + kSpeedPot * (std::pow (kSpeedTaper, 1.0 - juce::jlimit (0.0, 10.0, speed) / 10.0) - 1.0) / (kSpeedTaper - 1.0);
    }
    double soft (double x) noexcept { return 0.5 * (x + std::sqrt (x * x + kFetKnee * kFetKnee)); }
}

double Phaser::cornerHz (double at) noexcept
{
    const double open = kLowest + kSwing * at, q = soft (open);
    return (1.0 / kBesideR + 2.0 * kFetGain * q * q / std::sqrt (open * open + kFetKnee * kFetKnee)) / (2.0 * circuit::kPi * kStageC);
}

double Phaser::turnSeconds (double knob) noexcept
{
    return speedOhms (knob) * kTimingC * std::log ((1.0 + kUpPast) / kUpPast * (1.0 + kDownPast) / kDownPast);
}

void Phaser::prepare (double sampleRate, int)
{
    fs = sampleRate;
    // the caps as the trapezoidal rule sees them, exact at 2 kHz, in the middle of the sweep's travels
    cap = kStageC * 2.0 * circuit::kPi * 2000.0 / std::tan (circuit::kPi * 2000.0 / fs);
    gDcIn = circuit::onePoleGain (33.0, fs);
    gDcOut = circuit::onePoleGain (22.6, fs);
    gGate = circuit::follow (kGateSeconds, fs);
    ease = circuit::follow (0.010, fs);
    fall = 1.0 - circuit::follow (kLoopSeconds, fs);
    twins.prepare (fs);
    steps = fs < 300000.0 ? 2 : 1;                      // from one short sample to the next a single step is exact enough
    mixer = &mixerCurve();
    speed = -1.0f;
    restart();
}

void Phaser::reset() noexcept
{
    channels = {};
    fresh = true;
    twins.reset();
}

void Phaser::restart() noexcept
{
    sweep = gate = 0.0;
    rising = true;
    shown.store (0.0f, std::memory_order_relaxed);
    reset();
}

Phaser::Line Phaser::line (const Channel& c, size_t stage, double open, double full) const noexcept
{
    const double v = c.node[stage], u = open - v, root = std::sqrt (u * u + kFetKnee * kFetKnee), q = 0.5 * (u + root), current = kFetGain * q * q;
    const double g = 2.0 * current / root, all = 1.0 / (cap + 1.0 / kBesideR + g);
    return { cap * all, (g * v - (full - current) - c.held[stage]) * all };
}

double Phaser::tick (Channel& c, double x, double open) const noexcept
{
    // (written so that a sound that is broken, not a number, is only loud)
    const double in = juce::jmin (kBattery, juce::jmax (-kBattery, kInto * x));
    const double dry = 470.0 / 480.0 * c.dcIn.hp (in, gDcIn), q = soft (open), full = kFetGain * q * q;
    c.peak = juce::jmax (std::abs (in), c.peak * fall);
    const double back = c.peak > kLoopVolts ? feedback * kLoopVolts / c.peak : feedback;
    const auto alone = [&] (size_t stage, double from)
    {
        for (int i = 0; i < steps; ++i)
        {
            const auto l = line (c, stage, open, full);
            c.node[stage] = l.slope * from + l.rest;
        }
        return 2.0 * c.node[stage] - from;
    };
    const double first = alone (0, dry);
    alone (1, first);
    const double fixed = (2.0 + back) * c.node[1] - first;
    double second = 0.0, third = 0.0, wet = 0.0;
    for (int i = 0; i < steps; ++i)
    {
        const auto a = line (c, 2, open, full), b = line (c, 3, open, full);
        const double throughA = 2.0 * a.slope - 1.0, throughB = 2.0 * b.slope - 1.0;
        second = (fixed - back * 2.0 * (throughB * a.rest + b.rest)) / (1.0 + back * throughA * throughB);
        third = throughA * second + 2.0 * a.rest;
        wet = throughB * third + 2.0 * b.rest;
        c.node[2] = a.slope * second + a.rest;
        c.node[3] = b.slope * third + b.rest;
    }
    const double before[4] { dry, first, second, third };
    for (size_t i = 0; i < 4; ++i) c.held[i] = 2.0 * cap * (before[i] - c.node[i]) - c.held[i];

    const double out = mixer->value (juce::jlimit (-kMixerEnd, kMixerEnd, dry + wet));
    return (kTrim + (kTrimEdge - kTrim) / kFeedbackShare * back) * c.dcOut.hp (out, gDcOut);
}

void Phaser::process (float* const* x, int n, const PhaserParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const double edge = p.feedback ? kFeedbackShare : 0.0;
    if (fresh)
    {
        fresh = false;
        feedback = edge;
    }
    if (! juce::exactlyEqual (speed, p.speed))
    {
        // only how fast the sweep goes on from where it is
        speed = p.speed;
        charge = circuit::follow (speedOhms (speed) * kTimingC, fs);
    }
    // a mono guitar comes in as two equal channels: then one runs and the other is a copy (bit for bit what it would be)
    if (twins.part (x, n)) channels[1] = channels[0];

    for (int i = 0; i < n; ++i)
    {
        feedback += ease * (edge - feedback);
        sweep += charge * ((rising ? 1.0 + kUpPast : -kDownPast) - sweep);
        if (rising ? sweep >= 1.0 : sweep <= 0.0) rising = ! rising;
        gate += gGate * (sweep - gate);
        const double open = kLowest + kSwing * gate;
        x[0][i] = circuit::settled (tick (channels[0], (double) x[0][i], open));
        x[1][i] = twins.linked() ? x[0][i] : circuit::settled (tick (channels[1], (double) x[1][i], open));
    }
    if (std::abs (edge - feedback) < 1.0e-6) feedback = edge;
    shown.store ((float) gate, std::memory_order_relaxed);
    for (auto& c : channels)
    {
        c.dcIn.flush();
        c.dcOut.flush();
        for (auto* a : { &c.node, &c.held })
            for (auto& v : *a) if (std::abs (v) < 1.0e-30) v = 0.0;
    }
}

} // namespace stg
