#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

namespace stg
{

/** Swirl, a phaser, solved as the circuit it is: the guitar meets a copy of itself that has gone through four stages in a row,
    each of which turns its phase round a corner that a transistor sets. Where the copy arrives upside down there is a hole in
    the sound: two of them, at 0.41 and 2.41 times that corner, and one slow oscillator moves all four stages at once. Its wave
    bends as a cap charges, and the transistors follow it slowly at the bottom and quickly at the top: the swoosh. Edge
    (`feedback`) leads the last stage back to the second: a hump between the holes that sings along, and shallower holes a
    little closer together (0.46 and 2.04). As loud on as off, with Edge and without.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block. The engine
    calls process() only while the pedal is on (it fades the switch itself); reset() follows when it comes back on. */
class Phaser
{
public:
    /** Message thread. May allocate. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    /** Forgets the sound; the sweep goes on from where it was. */
    void reset() noexcept;
    /** The host's reset: the sweep starts again, too, so a bounce repeats. */
    void restart() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const PhaserParams&) noexcept;

    /** Where the sweep is, 0 (low) .. 1 (high; only a slow one gets near the ends). Any thread. */
    float getSweep() const noexcept { return shown.load (std::memory_order_relaxed); }
    /** The stages' corner at a place of the sweep, Hz. */
    static double cornerHz (double sweep) noexcept;
    /** How long the sweep takes for one turn at a Speed (0 .. 10), in seconds. */
    static double turnSeconds (double speed) noexcept;

private:
    struct Channel
    {
        circuit::OnePole dcIn, dcOut;
        std::array<double, 4> node {}, held {};         // each stage: the volts across its transistor, what its cap has kept
        double peak = 0.0;                              // of what comes in, volts, falling slowly: how much may go round the loop
    };
    std::array<Channel, 2> channels;

    /** One stage at one moment: the volts across its transistor as a straight line in what comes in, slope x in + rest. */
    struct Line { double slope, rest; };
    Line line (const Channel&, size_t stage, double open, double full) const noexcept;
    double tick (Channel&, double x, double open) const noexcept;

    const circuit::Curve* mixer = nullptr;
    double fs = 96000.0, cap = 0.0, gDcIn = 0.0, gDcOut = 0.0, gGate = 0.0, ease = 0.0, fall = 1.0;
    int steps = 2;                                      // of Newton's method per sample
    float speed = -1.0f;                                // what `charge` was worked out for
    double charge = 0.0;
    double sweep = 0.0, gate = 0.0, feedback = 0.0;     // the oscillator, what of it reaches the transistors, Edge as it fades
    bool rising = true, fresh = true;
    circuit::Twins twins;                               // both channels get the same: run one, copy it
    std::atomic<float> shown { 0.0f };
};

} // namespace stg
