#pragma once
#include "AmpBlocks.h"
#include "Shifter.h"

namespace stg
{

/*  The pedals beside the Drive. Like it they run inside the oversampled section, in board order: prepare() gets the
    oversampled rate and the longest oversampled block; the engine calls process() only while a pedal is on (it fades the
    switch itself); reset() follows when it comes back on. In place, two channels; no latency is reported.

    A mono guitar comes in as two equal channels: then one is worked out and the other is a copy. What follows the playing
    (Chug, Squeeze, the pitch pedals) follows both channels together, so a stereo guitar stays where it is; the engine calls
    setTwoTakes (true) while the channels are the Doubler's two takes, two players with a pedal each. */

/** Growl: a wall of low dirt under the guitar. The signal is boosted until it is a square (24 dB, and up to 20 dB more in the
    lows), clipped hard at full scale, and mixed with the guitar as it came in: Growl sets how much, Level the pedal's volume
    (5 = as it is). */
class Growl
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* const* x, int n, const GrowlParams&) noexcept;

private:
    struct Channel { std::array<double, 2> shelf {}; circuit::OnePole dcIn, dcOut; double last = 0.0, area = 0.0, dry = 0.0; };
    std::array<Channel, 2> channels;
    st::dsp::BiquadCoeffs lows;
    double gIn = 0.0, gOut = 0.0, ease = 0.0;
    circuit::Eased amount, level;
    bool fresh = true;
    circuit::Twins twins;
};

/** Chug: takes the lows out of each pick attack and lets them back in while the note rings, so fast palm mutes stay tight and
    open notes keep their weight. The guitar is split at Freq (12 dB/oct each side); a pick turns the lower half down at once,
    and it comes back along an S-curve. Chug sets how long that takes (10 = about a quarter of a second), and a pick that
    rises little out of what still rings gets less. It follows the picking, not the level. */
class Chug
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* const* x, int n, const ChugParams&) noexcept;
    void setTwoTakes (bool two) noexcept { apart = two; }

    /** How far the lows are down now, 0..1 (tests). */
    float getCut() const noexcept { return (float) channels[0].cut; }

private:
    struct Channel
    {
        circuit::OnePole low, lower, high, higher;
        // the picking: the loudest of each of the last milliseconds, and how far a pick rises out of them
        std::array<float, 30> peaks {};
        int peakAt = 0;
        float peak = 0.0f, before = 0.0f, loudest = 0.0f;
        double slotLeft = 0.0;                          // of the running millisecond (s)
        double sincePick = 1.0;                         // (s)
        double left = -1.0;                             // until the lows are half way back (s)
        double cut = 0.0;

        void follow (float blockPeak, double seconds, double amountNow) noexcept;
    };
    std::array<Channel, 2> channels;
    double fs = 96000.0, g = 0.0, ease = 0.0;
    circuit::Eased amount, frequency;                   // frequency: in octaves
    bool fresh = true, apart = false;
    circuit::Twins twins;
};

/** Squeeze: a very fast compressor of the kind that turns itself down by what leaves it. Its threshold stands still: Input
    drives the guitar into it, Output brings the level back, Ratio (4:1 .. 20:1) is how firmly it holds. Attack is in
    millionths of a second, so even the pick is caught; Release lets go in two steps, quickly after a pick and more slowly
    after a held chord. The harder it works, the more of its own colour it adds. Dry mixes the guitar as it came in under it. */
class Squeeze
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* const* x, int n, const SqueezeParams&) noexcept;
    void setTwoTakes (bool two) noexcept { apart = two; }

    /** How far it turns down now, in dB (0 .. ; for the pedal's lights and tests). Any thread. */
    float getGainReductionDb() const noexcept { return shown.load (std::memory_order_relaxed); }

private:
    struct Channel
    {
        circuit::OnePole dc;
        double down = 0.0, held = 0.0, gain = 1.0;      // the gain reduction (dB), what of it has lasted
    };
    std::array<Channel, 2> channels;
    double fs = 96000.0, gDc = 0.0, ease = 0.0;
    circuit::Eased input, output, dry, ratio;           // input and output in dB
    bool fresh = true, apart = false;
    circuit::Twins twins;
    std::atomic<float> shown { 0.0f };
};

/** Transpose: the whole guitar up or down by semitones. 0 passes it bit for bit. */
class Transpose
{
public:
    void prepare (double sampleRate, int) { shifter.prepare (sampleRate); twins.prepare (sampleRate); reset(); }
    void reset() noexcept { shifter.reset(); twins.reset(); }
    void process (float* const* x, int n, const TransposeParams& p) noexcept;
    Shifter shifter;

private:
    circuit::Twins twins;
};

/** Bend: the treadle sweeps the pitch from the guitar's own (heel down) to the range (toe down). */
class Bend
{
public:
    void prepare (double sampleRate, int) { shifter.prepare (sampleRate); twins.prepare (sampleRate); reset(); }
    void reset() noexcept { shifter.reset(); twins.reset(); }
    void process (float* const* x, int n, const BendParams& p) noexcept;
    Shifter shifter;

private:
    circuit::Twins twins;
};

/** Thicken: the guitar an octave down, everything above High Cut taken off (12 dB/oct), mixed in at equal power: 0 = the guitar
    alone (bit for bit), 10 = the octave alone. */
class Thicken
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* const* x, int n, const ThickenParams&) noexcept;
    Shifter shifter;

private:
    struct Channel { double z1 = 0.0, z2 = 0.0; };
    std::array<Channel, 2> channels;
    double fs = 96000.0, ease = 0.0;
    circuit::Eased amount, cut;                         // cut: in octaves
    double g = 0.0;                                     // the low-pass's, gliding
    bool fresh = true;
    circuit::Twins twins;
    std::vector<float> dry[2];
};

} // namespace stg
