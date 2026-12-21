#pragma once
#include "RackTools.h"

namespace stg
{

/** The units of the rack. The engine runs them in the rack's order (top to bottom), calls process() only while a unit is on
    (it fades the switch itself) and reset() when it comes back on. Each unit: in place, two channels, n <= kMaxChunk.
    Owner: `build/fx`. Compressor in RackComp.cpp, Delay in RackDelay.cpp, Reverb in RackReverb.cpp, what they share in
    RackTools.h. */

/** ST AG's Dynamics (from ST Vox's compressor) in one style: threshold, ratio (6 dB soft knee), attack, release, makeup,
    mix. It listens to the louder side, mostly to its peaks and a little to its average, above a gentle low cut, and moves
    one gain for both sides. With ratio 1, no makeup and full mix it gives back its input bit for bit; mix 0 likewise. */
class Compressor
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* const* x, int n, const CompParams&) noexcept;
    /** What it takes away right now, dB (<= 0), for the needle. Any thread. */
    float getGainReductionDb() const noexcept { return reduction.load (std::memory_order_relaxed); }

    /** Its static curve for a display: the gain change (dB, <= 0, without makeup) at a level (the peak of a steady tone). */
    static float staticGainDb (const CompParams&, float levelDb) noexcept;
    static constexpr float kKneeDb = 6.0f;

private:
    /** Low cut of the detector, and what it has heard since the last step of the gain. */
    struct Ear
    {
        std::array<double, 2> low {};
        std::array<float, 2> sum {}, square {};
        float peak = 0.0f;
        void hear (const float* l, const float* r, int n, double g) noexcept;
        /** Mean square of the louder side, over a window. */
        float power (int samples, float window) noexcept;
    };

    double fs = 48000.0;
    int tick = 4;                                        // samples between two steps of the gain (about 0.08 ms)
    Ear ear;
    st::dsp::LinearSmoother makeup { 1.0f }, blend { 1.0f };
    float threshold = -18.0f, slope = -0.75f;            // glide after the knobs
    float peak = 0.0f, amount = 0.0f;                    // detector; dB taken away
    float gain = 1.0f, step = 0.0f;
    int count = 0;
    bool fresh = true;
    std::atomic<float> reduction { 0.0f };
};

/** ST AG's Space delay, clean: the time (or the note at the host's tempo: the processor resolves Sync into `seconds`),
    feedback, tone (each repeat a little darker: a high cut in the loop, 1 kHz .. 20 kHz), mix, ping-pong. A new time is
    reached like a moving tape head: it glides there (about 90 ms), the pitch bends a little on the way and nothing clicks. */
class Delay
{
public:
    static constexpr float kMaxSeconds = 2.0f;
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* const* x, int n, const DelayParams&) noexcept;

    /** The high cut in the loop for a Tone (0..10), Hz. */
    static float toneHz (float tone) noexcept;

private:
    double fs = 48000.0;
    fx::Insert insert;
    fx::EchoLine line;
    fx::Cut low, high;                                   // in the loop: each repeat loses a little more
    double time = 0.0;                                   // seconds, gliding
    std::array<double, 2> reads {};
    float feedback = 0.0f, bounce = 0.0f;
};

/** ST AG's Space reverb (the shell's reverb): Room, Hall, Plate; pre-delay, size, decay (RT60 at 1 kHz), damping (the highs
    die sooner, and a high cut follows), mix. */
class Reverb
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void process (float* const* x, int n, const ReverbParams&) noexcept;

    /** The high cut after the reverb for a Damping (0..10), Hz. */
    static float dampingHz (float damping) noexcept;

private:
    double fs = 48000.0;
    fx::Insert insert;
    st::dsp::Reverb engine;
    st::dsp::Reverb::Params last;
    fx::Cut low, high;
    st::dsp::Biquad wood;                                // Room: the colour of boards and shelves
    float woodDb = 0.0f;
};

} // namespace stg
