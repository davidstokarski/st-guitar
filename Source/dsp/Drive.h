#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

namespace stg
{

/** The green Drive pedal, a mid-hump overdrive, solved as the circuit it is: only what is above 720 Hz is amplified, into two
    diodes that sit in the amplifier's feedback next to a small cap, the clean signal rides on top, and Tone and Level follow.
    Level at noon (5) is about unity at Drive 0.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block. The engine
    calls process() only while the pedal is on (it fades the switch itself); reset() follows when it comes back on.
    Owner: `build/amp`. */
class Drive
{
public:
    /** Message thread. May allocate. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const DriveParams&) noexcept;
    /** Latency at the oversampled rate (0: the pedal has none). */
    int latencySamples() const noexcept { return 0; }

private:
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole dcIn, mids, dcOut;
        double diodes = 0.0;                            // volts across them
        double s1 = 0.0, s2 = 0.0;                      // the tone stage
    };
    std::array<Channel, 2> channels;

    /** What the knobs set, gliding sample by sample from block to block. */
    struct Glide
    {
        double leak = 0.0;                              // the feedback resistor's conductance, with the small cap's (siemens)
        double t1 = 0.0, t2 = 0.0, t3 = 0.0, treble = 0.0;     // the tone stage
        double level = 1.0;
    };
    Glide set;

    circuit::Inner inner;
    double fs = 96000.0;                                // the rate inside
    circuit::Eased drive, tone, level;
    bool fresh = true;
    bool linked = true;                                 // both channels have only ever had the same input: run one, copy it
    double gDcIn = 0.0, gMids = 0.0, gDcOut = 0.0, ease = 0.0, capacitor = 0.0;

    void update() noexcept;
    double tick (Channel&, double x, const Glide&) const noexcept;
};

} // namespace stg
