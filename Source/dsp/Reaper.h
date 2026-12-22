#pragma once
#include "Settings.h"
#include "AmpBlocks.h"
#include "Amp.h"

namespace stg
{

/** Reaper, the dark green head: modern, tight and very saturated, with the same punch however hard it is driven. The input is
    rounded a little, a filter takes the lows out and lifts the mids, Drive (0 to nearly 80 dB) pushes that into a soft-kneed
    clip, a voicing filter puts the weight back, a three-band leveller holds the lows, mids and highs each in their place (it
    lifts what is quiet as much as it holds what is loud: that is the sustain), and a last filter sets the tone. Low, Mid, High
    and Presence come after all of that, so they change the tone and nothing else: 5 is flat, 0 and 10 are 12 dB down and up.
    Volume is 6 dB a step.

    Power is the engine's switch and standby is handled here, as in Amp. Runs inside the oversampled section: prepare() gets the
    oversampled rate and the longest oversampled block. Owner: `build/amp`. */
class Reaper
{
public:
    /** Message thread. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const AmpParams&) noexcept;
    /** Latency at the oversampled rate (0: the amp has none). */
    int latencySamples() const noexcept { return 0; }
    /** The lamp, 0 (standby / dark) .. 1 (playing), eased; for the views. Any thread. */
    float getLamp() const noexcept { return lamp.load (std::memory_order_relaxed); }

    /** What Drive (0..10) puts in front of the clip, in dB. Any thread. */
    static double driveDb (double knob) noexcept;

private:
    /** A fixed filter section, second order at most. */
    struct Section
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        struct State { double s1 = 0.0, s2 = 0.0; };
        double run (double x, State& s) const noexcept
        {
            const double y = b0 * x + s.s1;
            s.s1 = b1 * x - a1 * y + s.s2;
            s.s2 = b2 * x - a2 * y;
            return y;
        }
    };
    template <size_t N>
    struct Chain
    {
        std::array<Section, N> sections;
        struct State { std::array<typename Section::State, N> s; };
        double run (double x, State& st) const noexcept
        {
            for (size_t i = 0; i < N; ++i) x = sections[i].run (x, st.s[i]);
            return x;
        }
    };
    static constexpr size_t numFront = 5, numVoice = 12, numFinal = 18;
    static constexpr int numBands = 3, numTones = 4;

    /** Two integrators (trapezoidal): low and band at once, high = in - damping x band - low. */
    struct Pair
    {
        double s1 = 0.0, s2 = 0.0;
        void flush() noexcept { if (std::abs (s1) < 1.0e-30) s1 = 0.0; if (std::abs (s2) < 1.0e-30) s2 = 0.0; }
    };
    struct Corner
    {
        double g = 0.0, k = 1.0, a1 = 1.0, a2 = 0.0, a3 = 0.0;
        void set (double newG, double damping) noexcept { g = newG; k = damping; a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
        void run (double x, Pair& s, double& lowOut, double& bandOut) const noexcept
        {
            const double v3 = x - s.s2;
            bandOut = a1 * s.s1 + a2 * v3;
            lowOut = s.s2 + a2 * s.s1 + a3 * v3;
            s.s1 = 2.0 * bandOut - s.s1;
            s.s2 = 2.0 * lowOut - s.s2;
        }
    };
    /** A tone knob: a corner and how much of its outputs is added. */
    struct Tone { Corner corner; double in = 1.0, band = 0.0, low = 0.0; };

    struct Channel
    {
        circuit::Inner::State inner;
        double clipX = 0.0, clipF = 0.0, frontX = 0.0, frontF = 0.0;       // the two clips' last input and its antiderivative
        Chain<numFront>::State front;
        Chain<numVoice>::State voice;
        Chain<numFinal>::State last;
        std::array<Pair, 6> split;                                         // both crossovers, 24 dB/oct each
        std::array<double, numBands> level {}, gain { 1.0, 1.0, 1.0 }, gainStep {};
        std::array<Pair, numTones> tones;
    };
    std::array<Channel, 2> channels;

    /** What the knobs set, gliding sample by sample from block to block (shared by both channels). */
    struct Glide
    {
        double drive = 1.0, volume = 1.0;
        std::array<Tone, numTones> tones;
    };
    Glide set;

    circuit::Inner inner;
    double fs = 192000.0;                                                  // the rate inside
    Chain<numFront> front;
    Chain<numVoice> voice;
    Chain<numFinal> last;
    Corner splitLow, splitHigh;
    std::array<double, numBands> attack {}, release {};
    std::array<double, numTones> toneG {};
    circuit::Eased drive, low, mid, high, presence, volume;
    double ease = 0.0;
    bool fresh = true, silent = false;
    bool linked = true;                                                    // both channels have only ever had the same input
    float standbyGain = 1.0f, standbyStep = 0.001f;
    std::atomic<float> lamp { 1.0f };

    void updateGains() noexcept;
    void updateTones() noexcept;
    void level (Channel&) const noexcept;
    double tick (Channel&, double x, const Glide&) const noexcept;
};

//==============================================================================
/** The head there is on the cab: every amp model, the chosen one playing. Changing it while it plays crossfades. The engine
    runs it as one part. */
class Amps
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset() noexcept;
    void process (float* const* x, int n, const AmpParams&) noexcept;
    int latencySamples() const noexcept { return 0; }
    float getLamp() const noexcept { return playing.load (std::memory_order_relaxed) == AmpModel::reaper ? reaper.getLamp() : tight.getLamp(); }

private:
    Amp tight;
    Reaper reaper;
    std::atomic<AmpModel> playing { AmpModel::tight };
    AmpModel next = AmpModel::tight;                                       // what is fading in (the same as `playing`: nothing)
    float fade = 0.0f, fadeStep = 0.001f;
    bool fresh = true;
    std::array<std::vector<float>, 2> other;

    void run (AmpModel, float* const* x, int n, const AmpParams&) noexcept;
    void restart (AmpModel) noexcept;
};

} // namespace stg
