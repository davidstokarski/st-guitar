#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

namespace stg
{

/** Tight, the red high-gain head: High input (Low = -6 dB); cascaded preamp stages (coupling high-passes, a tight high-pass
    before the big gain, asymmetric soft clipping, low-passes between stages), Bright = treble boost before the gain, Crunch =
    one stage less (looser, less gain); the passive bass / mid / treble stack after the preamp; the power amp: push-pull soft
    clipping driven by Master, Presence (treble) and Resonance (a low peak) in its feedback, a little sag.

    Power is the engine's switch: while the power is off the engine leaves the amp out (the guitar goes straight on to the
    cab) and calls neither process() nor anything else; reset() follows when it comes back on. Standby is handled here: the
    amp goes silent with a short fade, and the lamps dim.

    Runs inside the oversampled section: prepare() gets the oversampled rate and the longest oversampled block.
    Owner: `build/amp`. */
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

private:
    double fs = 96000.0;
    int maxBlockSize = kMaxOversampledChunk;

    struct Channel
    {
        circuit::OnePole dcIn, grid1, tight, bright, grid2, cathode2, couple3, grid3, cathode3, couple4, grid4, cathode4, plate4,
                         transformerLow, transformerHigh;
        std::array<circuit::Adaa, 4> stages;            // the four triode stages
        std::array<double, 4> bias {};                  // their grids' shift (coupling caps charged by grid current)
        circuit::Adaa power;
        circuit::ToneStack::State stack;
        circuit::SvfState resonance, presence;
        double sag = 0.0;                               // the supply's droop follows the output
    };
    std::array<Channel, 2> channels;

    /** What the knobs set, gliding sample by sample from block to block (shared by both channels). */
    struct Glide
    {
        double input = 1.0, pre = 1.0, bright = 1.0, crunch = 0.0, master = 1.0;
        circuit::ToneStack stack;
        st::dsp::SvfCoeffs resonance, presence;
    };
    Glide set;                                          // where the knobs are at the end of the last block

    circuit::Curve triode, pentode;
    circuit::Eased gain, low, mid, high, presence, resonance, master, input, bright, crunch;
    bool fresh = true, silent = false;
    bool linked = true;                                 // both channels have only ever had the same input: run one, copy it

    // fixed per rate
    double gDcIn = 0.0, gGrid1 = 0.0, gTight = 0.0, gBright = 0.0, gGrid2 = 0.0, gCathode2 = 0.0, gCouple3 = 0.0, gGrid3 = 0.0,
           gCathode3 = 0.0, gCouple4 = 0.0, gGrid4 = 0.0, gCathode4 = 0.0, gPlate4 = 0.0, gTransformerLow = 0.0,
           gTransformerHigh = 0.0, ease = 0.0, sagAttack = 0.0, sagRelease = 0.0, biasCharge = 0.0, biasRecover = 0.0,
           standbyStep = 0.0;
    float standbyGain = 1.0f;
    std::atomic<float> lamp { 1.0f };

    void updateGains() noexcept;
    void updateStack() noexcept;
    void updateFeedback() noexcept;
    double stage (Channel&, int index, double u) noexcept;
    double tick (Channel&, double x, const Glide&) noexcept;
};

} // namespace stg
