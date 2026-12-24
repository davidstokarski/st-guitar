#pragma once
#include "AmpBlocks.h"
#include "OctaveUp.h"
#include "ReverbTools.h"

namespace stg
{

/** A huge, soft space that comes up slowly and rings for a long time: the Reverb's Cloud; with `octave` up its Shimmer.

        in -> pre-delay -> low and high cut -> eight moving allpasses a side, the sides turned into each other on the way -+-> out
               ^ octave above (Shimmer)                                                                                  |    ^
               |                                                                                                         v    |
               +------------------------------------------------------------------------------------------------------- tank -+

    The allpasses make the bloom: in series they spread a pick over a few hundred milliseconds, so the tank fills slowly. Size
    sets how long that takes, Diffusion how smooth it is (at 0 the first echoes stand apart), Mod how far their taps wander: at
    random, never in step, and the first and the third of each four against each other, so a note grows into an ensemble and
    keeps its pitch.

    The tank: 16 delays of whole samples (83 to 241 ms), an allpass in each, mixed by a matrix that keeps all energy. Eight pairs
    of its lines turn slowly into each other: that spreads the resonances, so nothing rings like metal, and moves no pitch. Every
    line loses its lows, mids and highs at the rate its length asks for; with Hold on it loses nothing at all, and nothing new
    goes in: the tail stays for good, as loud as it is, and one can play over it.

    It runs at 44.1 or 48 kHz whatever the rate around it is, in steps of 16 samples it counts itself: the size of the chunks
    changes nothing. Real-time safe after prepare(). */
class Cloud
{
public:
    struct Params
    {
        float preDelayMs = 20.0f, decaySeconds = 2.4f;
        float size = 6.0f, diffusion = 7.0f, mod = 4.0f, low = 5.0f, damping = 4.4f;      // 0..10
        float octave = 0.0f;                                                              // 0..10
        bool hold = false;
    };
    static constexpr float kLeastDecay = 0.2f;           // the knob's end; the diffusers get shorter with it (aimStages)

    void prepare (double sampleRate);
    /** Forgets everything, at next to no cost; the next chunk starts at its settings. */
    void reset() noexcept;
    /** The wet sound only. n <= kMaxChunk. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params&) noexcept;

    /** How long after a sound ends the last of it may still be on its way through the delays (s), pre-delay not counted. */
    static constexpr double kLongestWay = 0.8;

private:
    static constexpr int kLines = 16, kStages = 8, kTick = 16;
    using Lines = std::array<float, (size_t) kLines>;

    /** A value that goes straight to its next goal within a step. */
    struct Ramp
    {
        float now = 0.0f, step = 0.0f, goal = 0.0f;
        void aim (float to) noexcept { now = goal; goal = to; step = (goal - now) / (float) kTick; }
        void snap (float to) noexcept { now = goal = to; step = 0.0f; }
        float next() noexcept { return now += step; }
    };
    /** Where in a block of memory a delay has its samples: mask + 1 of them, a power of two. */
    struct Ring { int start = 0, mask = 0; };
    /** Rate conversion of one side: two or four samples outside for one inside. */
    struct Converter
    {
        circuit::HalfBand::State downFar, downNear, upFar, upNear;
        std::array<float, 4> in {}, out {};
    };

    void run (float* l, float* r, int n, const Params&) noexcept;
    void control (const Params&) noexcept;
    void aimStages (const Params&) noexcept;
    void moveStages() noexcept;
    void designTank() noexcept;
    void aimTank() noexcept;
    void diffuse (float* l, float* r, int n) noexcept;
    void allpass (int side, int stage, float* x, int n) noexcept;
    void tank (float* l, float* r, int n) noexcept;

    double outer = 48000.0;
    float fs = 48000.0f;                                 // inside
    int factor = 1, come = 0;                            // samples outside for one inside; how many of them have come in
    circuit::HalfBand near, far;
    std::array<Converter, 2> converters;

    space::PreDelay preDelay;
    fx::Cut lowCut, highCut;
    int at = 0, wrap = 0, tick = 0;                      // where everything is written; samples into the step
    int age = 0;                                         // samples since reset(): what lies further back reads as silence
    bool fresh = true;
    float ease = 0.0f;                                   // per step: settings are followed in about 50 ms
    Ramp open;                                           // 1 .. 0 = held

    // The diffusers. A stage gets a new length by a crossfade between two taps, one stage after the other: gliding there would
    // bend the pitch of everything on its way through.
    using Stages = std::array<std::array<float, (size_t) kStages>, 2>;
    using StageRamps = std::array<std::array<Ramp, (size_t) kStages>, 2>;
    std::vector<float> stages;
    std::array<std::array<Ring, (size_t) kStages>, 2> stageRing {};
    int turn = 0;
    float progress = 0.0f;                               // of the crossfade of stage `turn`, 0 = none
    Ramp fade;
    Stages length {}, next {}, goal {}, gainGoal {};     // samples; the allpasses' gain
    StageRamps stageGain {}, sway {};                    // sway: -1..1
    std::array<space::Wander, 4> drift;
    Ramp depth;                                          // samples
    float lastSize = -1.0f, lastDiffusion = -1.0f, lastDecay = -1.0f;

    // The tank
    std::vector<float> lines, inners;
    std::array<Ring, (size_t) kLines> lineRing {}, innerRing {};
    std::array<int, (size_t) kLines> lineLength {}, innerLength {};
    float decay = 0.0f, damping = 0.0f, low = 0.0f;      // where the knobs have got to (decay: log2 of the seconds)
    Lines lnMid {}, lnLow {}, lnHigh {};                 // what a round leaves of the mids, and of the lows and highs beside them
    alignas (16) Lines keep {}, lowAdd {}, highAdd {}, keepStep {}, lowStep {}, highStep {}, keepGoal {}, lowGoal {}, highGoal {};
    alignas (16) Lines lowG {}, highG {}, lowState {}, highState {};
    bool ramping = false;                                // the nine above are on their way
    Ramp level;
    std::array<space::Wander, 8> turns;
    std::array<Ramp, 8> cosine, sine;

    // The octave above (Shimmer)
    std::array<OctaveUp, 2> above;
    fx::Cut aboveLow, aboveHigh, aboveHigher;
    float octave = 0.0f;
    Ramp climb;                                          // how much of it comes back
    bool climbs = false;
};

} // namespace stg
