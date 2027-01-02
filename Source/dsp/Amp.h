#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

namespace stg
{

/** Tight, the red high-gain head, built the way such an amp is: five small-tube stages in a row, each with its coupling cap, the
    low-pass its grid makes, a plate that swings further one way than the other, a grid that conducts and a cathode that follows;
    the Gain pot with its caps after the first; the passive bass / mid / treble stack after the last; the power amp, whose
    feedback carries the cab's resonance, Presence and Resonance; and the most its tubes can swing.
    High input (Low = -6 dB).
    Bright is the amp's other voice: tighter in the lows, open to the top, harder. It has parts of its own throughout.
    Crunch leaves two of the stages out, with either voice: less gain, looser.
    Both switches crossfade: the amp plays on as it was while the other one, its knobs in place, runs in silently, then they
    change over.

    Power is the engine's switch: while the power is off the engine leaves the amp out (the guitar goes straight on to the
    cab) and calls neither process() nor anything else; reset() follows when it comes back on. Standby is handled here: the
    amp goes silent with a short fade, and the lamps dim.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block. */
class Amp
{
public:
    /** Message thread. May allocate. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const AmpParams&) noexcept;
    /** Latency at the oversampled rate (0: the amp has none). */
    int latencySamples() const noexcept { return 0; }

    /** The lamps, 0 (standby / dark) .. 1 (playing), eased; for the views. Any thread. */
    float getLamp() const noexcept { return lamp.load (std::memory_order_relaxed); }

    /** The tone stack's circuit for the knobs (0..10), as they stand on the plain voice. Any thread. */
    static circuit::ToneStack::Analog toneStack (float low, float mid, float high) noexcept;

    /** Gain (0..10) and Master for settings from when Gain still was the bare pot (see the .cpp). Any thread. */
    struct Knobs { float gain, master; };
    static Knobs fromBarePot (Knobs, bool bright, bool crunch) noexcept;

private:
    static constexpr int numStages = 5, numVoices = 2;
    struct Tubes;                                       // every stage's curve, made once for all instances

    /** Two poles in one (trapezoidal). */
    struct TwoPole
    {
        double g = 0.0, k = 1.4, a = 1.0;
        void design (double hz, double q, double rate) noexcept;
        struct State { double s1 = 0.0, s2 = 0.0; };
        /** What it passes under its corner; `band`: around it, 1 at the corner. */
        double lp (double x, State& s, double& band) const noexcept
        {
            const double v3 = x - s.s2, v1 = a * (s.s1 + g * v3), v2 = s.s2 + g * v1;
            s.s1 = 2.0 * v1 - s.s1;
            s.s2 = 2.0 * v2 - s.s2;
            band = k * v1;
            return v2;
        }
    };

    struct Channel
    {
        circuit::Inner::State inner;
        struct Tube
        {
            circuit::OnePole couple, grid;
            circuit::Curve::State curve;
            std::array<double, 3> before {};            // what its grid saw in the last samples, and where the curve stood at the last one:
            double after = 0.0;                         // only for one that runs in half steps
            double bias = 0.0, cathode = 0.0;
        };
        std::array<Tube, numStages> tubes;
        circuit::OnePole gainLow, gainMid, gainHigh;    // the caps around the Gain pot
        TwoPole::State wire, body, cone;
        circuit::ToneStack::State stack;
        circuit::OnePole masterLow, feedbackHigh, feedbackLow, coil, dcIn, top, deep, air, dcOut;  // around the power tubes, and after them
        circuit::OnePole sent;                          // in front of the last stage but one
        double cone1 = 0.0, cone2 = 0.0;                // the speakers' resonance, as the tubes see it
        circuit::Curve::State limit;
        void flush() noexcept;
    };

    /** What the knobs set; it glides sample by sample from block to block (shared by both channels). */
    enum Value { input, drive, driveLow, driveMid, driveHigh, driveLowAt, driveMidAt, driveHighAt, body, master, masterLow, presence, presenceAt, resonance, resonanceAt, deep, thump, air, level, numValues };
    struct Glide
    {
        std::array<double, numValues> v {};
        circuit::ToneStack stack;
    };

    /** The amp as the switches have it, playing: two of them while they change over. */
    struct Path
    {
        int voice = 0;
        bool crunch = false;
        Glide set;                                      // where the knobs are at the end of the last block
        std::array<Channel, 2> channels;
    };
    std::array<Path, 2> paths;
    int playing = 0, change = 0;                        // which of them is heard; samples left until the other one alone is (0: it stands)

    /** A voice's fixed corners at this rate. */
    struct Fixed
    {
        struct Stage
        {
            struct Grid { double couple = 0.0, low = 0.0; bool halves = false; };
            std::array<Grid, 2> grid;                   // without and with Crunch
            double charge = 0.0, recover = 0.0, cathode = 0.0;
        };
        std::array<Stage, numStages> stages;
        TwoPole wire, body, cone;
        double masterLow = 0.0, cone1 = 0.0, cone2 = 0.0, cone3 = 0.0, coil = 0.0, dcIn = 0.0, topAt = 0.0, deep = 0.0, air = 0.0, dcOut = 0.0;
        std::array<double, 2> sent {}, top {};          // without and with Crunch
    };
    std::array<Fixed, numVoices> fixed;
    const Tubes* tubes = nullptr;
    circuit::Inner inner;
    double fs = 192000.0;                               // the rate inside
    double ease = 0.0, standbyStep = 0.0;
    int settle = 0, cross = 1;                          // samples the other path runs in silently, and the crossfade after them
    circuit::Eased gainKnob, lowKnob, midKnob, highKnob, presenceKnob, resonanceKnob, masterKnob, inputKnob;
    bool fresh = true, silent = false;
    circuit::Twins twins;
    float standbyGain = 1.0f;
    std::atomic<float> lamp { 1.0f };

    static const Tubes& sharedTubes();
    void resetPath (Path&) const noexcept;
    void updateGains (Path&) const noexcept;
    void updateStack (Path&) const noexcept;
    double stage (const Path&, Channel&, int index, double share, double v) const noexcept;
    double power (const Path&, Channel&, double v, const Glide&) const noexcept;
    double tick (const Path&, Channel&, double x, const Glide&) const noexcept;
    template <int kinds> void run (Path&, float* const* x, int start, int end, const Glide& now, const Glide& step, bool tone) noexcept;
};

} // namespace stg
