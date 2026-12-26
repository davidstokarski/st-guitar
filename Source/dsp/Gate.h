#pragma once
#include "AmpBlocks.h"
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

    A dying chord wavers, as its strings beat against each other, and a high-gain amp would make a swell of every waver. So a
    stage goes by the loudest of the last 200 ms, and once it has begun to shut it only shuts further, slowly enough to be a
    fade: until a new note, or a level clearly over its threshold. A hand on the strings (the level falls faster than a string
    does by itself) shuts it at the Release.

    Stage thresholds: the user's threshold is a full-band level. Noise is not equally loud in every band (hum is all lows,
    hiss all highs), so each stage's threshold sits below it by as much as the noise is weaker there. That shape (the noise
    profile) is learned from whatever stays below the threshold, and saved with the session. A sound that stands still for a
    second is noise too, even a little over the threshold (every string dies away), and then the gate works from just above it.

    The engine calls process() while the gate is on and watch() while it is off (it fades the switch itself); reset() follows
    when it comes back on. prepare() on the message thread; the readers below from any thread. */
class Gate
{
public:
    static constexpr int numStages = 6;
    static constexpr float kneeDb = 6.0f;                 // a stage takes its whole range this far below its threshold
    static constexpr std::array<float, numStages> cornerHz { 0.0f, 250.0f, 600.0f, 1400.0f, 3000.0f, 6000.0f };
    static constexpr std::array<float, numStages> rangeDb { 36.0f, 16.0f, 16.0f, 16.0f, 16.0f, 16.0f };   // at 100 %, over the knee
    static constexpr float closedDb = 66.0f;              // the full-band stage below its knee: shut
    static constexpr float mostLiftDb = 12.0f;            // the noise raises the user's threshold by no more than this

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
    /** For tests: how many channels it works out, 1 while the second one would only be a copy. */
    int getChannels() const noexcept { return both ? 2 : 1; }

    /** in / out / reduction / detector levels for the display (every 4 ms); the detector is over the user's threshold when the
        gate takes what comes in for playing. */
    st::LevelHistory history;

private:
    static constexpr int numChannels = 2, numBuckets = 5, numPast = 40, numSlots = 11;
    using Stages = std::array<float, numStages>;
    using Flags = std::array<bool, numStages>;
    struct HighPass { double b0 = 0.0, a1 = 0.0, a2 = 0.0; };              // b1 = -2 b0, b2 = b0

    struct Channel
    {
        double blocker = 0.0;                                              // the full-band detector's DC blocker
        std::array<std::array<double, 4>, numStages> detector {};          // the other detectors' filters (stages 1..)
        std::array<double, numStages> low {};                              // the shelves' one-pole low-passes
        std::array<std::array<float, numBuckets>, numStages> buckets {};   // detector peaks, ~5 ms each
        std::array<std::array<float, numPast>, numStages> past {};         // the buckets before those
        Stages level {}, lately {};                                        // the loudest of the buckets, and of the past ones
        Stages gain {}, target {}, shut {};                                // shut: how far into the knee, 0..1
        Flags stopped {}, creeping {};                                     // a hand on the strings; opening without a new note
        Stages noiseDb {}, thresholdDb {};
        std::array<Stages, numSlots> slots {};                             // the levels' means (dB), 100 ms each
        Stages slotSum {};
        int slotIndex = 0, slotCount = 0, bucketsInSlot = 0;
        std::array<float, numBuckets> recentDb {};                         // full-band level over the last 25 ms
        float shown = 1.0f;                                                // its level against the user's threshold, not the lifted one
        int attackBuckets = 0;                                             // > 0: a pick attack holds every stage open
        bool learned = false;
        int quietMs = 0;
    };

    double fs = 48000.0;
    GateParams settings;
    std::array<Channel, numChannels> ch;
    circuit::Twins twins;
    bool both = false;                                                     // the second channel runs too, or follows the first
    std::array<std::array<HighPass, 2>, numStages> detectors {};           // 24 dB/oct (stages 1..)
    std::array<double, numStages> lowG {};
    double blockerG = 0.0;
    float openCoeff = 1.0f, closeCoeff = 1.0f;
    float downCoeff = 0.0f;
    float creepCoeff = 1.0f, fade = 1.0f;
    int bucketLength = 240, bucketCount = 0, bucketIndex = 0, pastIndex = 0;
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
    enum Restored : uint8_t { nothing, waits, beingTaken };
    std::atomic<uint8_t> restored { nothing };      // until the shared ones have it, the restored ones are the profile
    std::array<std::atomic<float>, numStages> sharedGain {};
    std::atomic<float> open { 0.0f };

    void take (const GateParams&) noexcept;
    bool agree() const noexcept;
    float run (Channel&, float x) noexcept;
    void endBucket (int channels) noexcept;
    void endFrame() noexcept;
    void updateThresholds (Channel&) noexcept;
    void updateTarget (Channel&, int stage) noexcept;
    void detectAttack (Channel&) noexcept;
    void openAll (Channel&) noexcept;
    void learnDown (int channel) noexcept;
    void learnSteady (int channel) noexcept;
    void publish (int channel) noexcept;
};

} // namespace stg
