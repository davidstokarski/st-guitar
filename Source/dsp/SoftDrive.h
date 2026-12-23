#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

namespace stg
{

/** The Ember pedal, a soft overdrive with little gain, solved as the circuit it is: a first amplifier that lifts the top, the
    Gain pot between it and a second one, whose feedback holds two pairs of diodes behind a resistor, so it bends and goes on
    growing instead of flattening; then a gentle Tone and Volume. No hump: the whole guitar goes through it. Volume at noon (5)
    is about unity at the default Gain.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block. The engine
    calls process() only while the pedal is on (it fades the switch itself); reset() follows when it comes back on. */
class SoftDrive
{
public:
    /** Message thread. May allocate. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const SoftParams&) noexcept;

    /** The second amplifier with its diodes: volts out for microamperes in (for the tests). */
    double diodeStage (double microamps) const noexcept { return diodes.value (microamps); }

private:
    /** An odd curve in two tables, fine around its knee and coarse beyond it, with the antiderivative for the antialiasing. */
    struct OddCurve
    {
        static constexpr double join = 30.0, end = 500.0;
        circuit::Curve inner, outer;
        double joinF = 0.0;

        template <typename Fn> void make (Fn&& fn) { inner.make (0.0, join, fn); outer.make (join, end, fn); joinF = inner.integral (join); }
        double value (double u) const noexcept
        {
            const double a = std::abs (u), v = a < join ? inner.value (a) : outer.value (a);
            return u < 0.0 ? -v : v;
        }
        double integral (double u) const noexcept { const double a = std::abs (u); return a < join ? inner.integral (a) : joinF + outer.integral (a); }
        double run (double u, circuit::Curve::State& s) const noexcept
        {
            const double F = integral (u), d = u - s.x;
            const double y = std::abs (d) > 1.0e-4 ? (F - s.F) / d : value (0.5 * (u + s.x));
            s.x = u;
            s.F = F;
            return y;
        }
    };

    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole dcIn, dcOut;
        double shunt = 0.0, bright = 0.0;               // the two caps of the first amplifier's ground leg
        double feedback = 0.0;                          // volts across its feedback
        double coupling = 0.0;                          // the caps between the two
        double tone = 0.0, out = 0.0;                   // the tone network's caps
        circuit::Curve::State rails, diodes;
    };
    std::array<Channel, 2> channels;

    /** What the knobs set, gliding sample by sample from block to block. */
    struct Glide
    {
        double leak = 1.0;                              // the first feedback's conductance, with its small cap's (siemens)
        double drive = 0.0;                             // microamperes into the second amplifier per volt
        double fromIn = 0.0, fromTone = 0.0, fromOut = 0.0, toTone = 0.0;    // the voltage at Tone's wiper, the current into its cap
        double level = 1.0;
    };
    Glide set;

    circuit::Inner inner;
    circuit::Curve rails;
    OddCurve diodes;
    double fs = 96000.0;                                // the rate inside
    circuit::Eased gain, tone, volume;
    bool fresh = true;
    bool linked = true;                                 // both channels have only ever had the same input: run one, copy it
    double gDcIn = 0.0, gDcOut = 0.0, ease = 0.0;
    double small = 0.0, ohms = 0.0, both = 0.0, second = 0.0, divide = 1.0, couplingOhms = 0.0;     // the caps as the solver sees them
    double outOhms = 0.0, outMix = 0.0, outHold = 0.0;

    void update() noexcept;
    double tick (Channel&, double x, const Glide&) const noexcept;
};

} // namespace stg
