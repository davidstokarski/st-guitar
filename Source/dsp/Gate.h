#pragma once
#include "Settings.h"

namespace stg
{

/** The gate before the pedals: ST DN's denoiser (its algorithm, tuned values and all), fitted to this chain. Zero latency.

    Each channel runs through six stages in series: a full-band expander, then five first-order high shelves (250 Hz ..
    6 kHz). Every stage has its own detector, which hears only what that stage would turn down (the guitar high-passed at
    the shelf's corner), so a ringing note keeps the stages its harmonics still need open while the buzz and hiss above them
    are turned down. A stage at 0 dB passes samples through untouched, bit for bit.

    Detector: peak over the last 20-25 ms (longer than one period of a low F#, 46 Hz, and of 100 / 120 Hz mains buzz, so the
    gain never follows single cycles), opening within a fraction of a millisecond. A sharp rise through the threshold (a pick
    attack) opens every stage at once for 20 ms, before their own detectors have made up their minds.

    Stage thresholds: the user's threshold is a full-band level. Noise is not equally loud in every band (hum is all lows,
    hiss all highs), so each stage's threshold sits below it by as much as the noise is weaker there. That shape (the noise
    profile) is learned from whatever stays below the threshold, and saved with the session.

    The engine calls process() while the gate is on and watch() while it is off (it fades the switch itself); reset() follows
    when it comes back on. prepare() on the message thread; the readers below from any thread. */
class Gate
{
public:
    static constexpr int numStages = 6;
    static constexpr float kneeDb = 6.0f;                 // full reduction this far below a stage's threshold
    static constexpr std::array<float, numStages> cornerHz { 0.0f, 250.0f, 600.0f, 1400.0f, 3000.0f, 6000.0f };
    static constexpr std::array<float, numStages> rangeDb { 36.0f, 16.0f, 16.0f, 16.0f, 16.0f, 16.0f };   // at 100 %

    /** Message thread. May allocate. */
    void prepare (double sampleRate);
    /** Audio thread, no allocation: closes the gate, clears filters and detectors. The learned noise profile stays. */
    void reset() noexcept;
    /** In place, two channels, n <= kMaxChunk. */
    void process (float* const* x, int n, const GateParams&) noexcept;
    /** While the gate is off: only the display's history goes on (what comes in goes out). */
    void watch (const float* const* x, int n) noexcept;

    //==============================================================================
    /** Noise level per channel and stage (dB); empty string while nothing has been learned. */
    juce::String getProfile() const;
    /** Restores a saved profile (an empty text forgets it): picked up by the audio thread at its next chunk. */
    void setProfile (const juce::String&);

    /** Full-band noise level learned so far (dB, the louder channel), or -120 when there is none yet. */
    float getNoiseFloorDb() const noexcept;
    /** Gain change of the stages right now at a frequency (dB, <= 0), for drawing. */
    float getResponseDb (float hz) const noexcept;
    /** How far the full-band stage is open: its gain, 1 = open. */
    float getOpen() const noexcept { return open.load (std::memory_order_relaxed); }

    /** in / out / reduction / detector levels for the display (every 4 ms). */
    st::LevelHistory history;

private:
    static constexpr int numChannels = 2, numBuckets = 5;
    using Stages = std::array<float, numStages>;
    struct HighPass { double b0 = 0.0, a1 = 0.0, a2 = 0.0; };              // b1 = -2 b0, b2 = b0

    struct Channel
    {
        double blocker = 0.0;                                              // the full-band detector's DC blocker
        std::array<std::array<double, 4>, numStages> detector {};          // the other detectors' filters (stages 1..)
        std::array<double, numStages> low {};                              // the shelves' one-pole low-passes
        std::array<std::array<float, numBuckets>, numStages> buckets {};   // detector peaks, ~5 ms each
        Stages level {}, gain {}, target {};
        Stages noiseDb {}, thresholdDb {};
        std::array<float, numBuckets> recentDb {};                         // full-band level over the last 25 ms
        int attackBuckets = 0;                                             // > 0: a pick attack holds every stage open
        bool learned = false;
        int quietMs = 0;
    };

    double fs = 48000.0;
    GateParams settings;
    std::array<Channel, numChannels> ch;
    bool twins = true;                                                     // both channels have been the same since the reset
    std::array<std::array<HighPass, 2>, numStages> detectors {};           // 24 dB/oct (stages 1..)
    std::array<double, numStages> lowG {};
    double blockerG = 0.0;
    float openCoeff = 1.0f, closeCoeff = 1.0f;
    float learnDown = 0.0f, learnUp = 0.0f;
    int bucketLength = 240, bucketCount = 0, bucketIndex = 0;
    int tickLength = 48, tickCount = 0;
    st::dsp::LinearSmoother listenAmount;

    // history frames (~4 ms)
    int frameLength = 192, frameCount = 0;
    float frameIn = 0.0f, frameOut = 0.0f, frameDet = 0.0f;
    double energyIn = 0.0, energyOut = 0.0;
    float energyCoeff = 0.0f;

    // shared with other threads
    std::array<std::array<std::atomic<float>, numStages>, numChannels> sharedNoise {}, restoredNoise {};
    std::array<std::atomic<bool>, numChannels> sharedLearned {}, restoredLearned {};
    std::atomic<bool> profileRestored { false };
    std::array<std::atomic<float>, numStages> sharedGain {};
    std::atomic<float> open { 0.0f };

    void take (const GateParams&) noexcept;
    float run (Channel&, float x) noexcept;
    void endBucket (int channels) noexcept;
    void endFrame() noexcept;
    void updateThresholds (Channel&) noexcept;
    void updateTarget (Channel&, int stage) noexcept;
    void detectAttack (Channel&) noexcept;
    void learn (int channel) noexcept;
    void publish (int channel) noexcept;
};

} // namespace stg
