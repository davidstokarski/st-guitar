#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

namespace stg
{

/** Tight, the red high-gain head, built the way such an amp is: five small-tube stages in a row, each solved from its tube's
    curves (the third biased almost shut, which gives the attack its edge), with the losses, the coupling caps and the falling
    top between them; the passive bass / mid / treble stack; the power amp as a loop, with four tubes in push-pull, their
    transformer, the cab's impedance as their load, and Presence and Resonance in the feedback around them.
    High input (Low = -6 dB); Bright = treble boost before the gain; Crunch = two stages less (looser, less gain).
    Gain sets the dirt over all of its travel, with Crunch too, and is never lost: part of what a stage that isn't driven leaves
    missing is made up for in front of Master.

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

    /** The tone stack's pot positions for the knobs (0..10), after their tapers; and its analog circuit. Any thread. */
    static circuit::ToneStack::Analog toneStack (float low, float mid, float high) noexcept;

    /** Gain (0..10) and Master for the sound two other values gave while Gain still was the bare pot (see the .cpp). Any thread. */
    struct Knobs { float gain, master; };
    static Knobs fromBarePot (Knobs, bool bright, bool crunch) noexcept;

private:
    static constexpr int numStages = 5;
    struct Tubes;                                       // the curves, made once for every instance

    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole tight, bright, plateTop, splitter, dcOut, transformer;
        std::array<circuit::OnePole, numStages> couple, grid;      // in front of each stage: the coupling cap, the grid's low-pass
        std::array<circuit::Triode::State, numStages> stages;
        circuit::ToneStack::State stack;
        // the power amp's loop
        circuit::Curve::State push, plate;
        circuit::OnePole coil, leakage, feedbackHigh, feedbackLow;
        double cone1 = 0.0, cone2 = 0.0;                // the speakers' resonance, as the tubes see it
        double feedback = 0.0, sag = 0.0;
    };
    std::array<Channel, 2> channels;

    /** What the knobs set, gliding sample by sample from block to block (shared by both channels). */
    struct Glide
    {
        double input = 1.0, pre = 1.0, bright = 1.0, crunch = 0.0, hold = 1.0, master = 1.0, presence = 1.0, resonance = 1.0;
        circuit::ToneStack stack;
    };
    Glide set;                                          // where the knobs are at the end of the last block

    const Tubes* tubes = nullptr;
    circuit::Inner inner;
    double fs = 192000.0;                               // the rate inside
    std::array<circuit::Triode::Rate, numStages> stageRates;
    circuit::Eased gain, low, mid, high, presence, resonance, master, input, bright, crunch;
    circuit::Eased crunchSwitch;                        // leads crunch, so that this sets off softly
    bool fresh = true, silent = false;
    circuit::Twins twins;

    // fixed per rate
    std::array<double, numStages> gCouple {}, gGrid {};
    double gTight = 0.0, gBright = 0.0, gCoil = 0.0, gLeakage = 0.0, gFeedbackHigh = 0.0, gFeedbackLow = 0.0,
           gPlate = 0.0, gSplitter = 0.0, gTransformer = 0.0, gDcOut = 0.0, cone1 = 0.0, cone2 = 0.0, cone3 = 0.0, ease = 0.0, sagAttack = 0.0, sagRelease = 0.0,
           standbyStep = 0.0;
    float standbyGain = 1.0f;
    std::atomic<float> lamp { 1.0f };

    static const Tubes& sharedTubes();
    void updateGains() noexcept;
    void updateStack() noexcept;
    double stage (Channel&, int index, double v) const noexcept;
    double power (Channel&, double v, const Glide&) const noexcept;
    double tick (Channel&, double x, const Glide&) const noexcept;
};

} // namespace stg
