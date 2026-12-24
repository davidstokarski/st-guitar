#pragma once
#include "ReverbTools.h"
#include "Spring.h"

namespace stg
{

/** The Reverb's Spring: a tank for each side, like the Glass amp's but with other springs on the right, and with knobs. Decay is
    what 1 kHz takes to fall 60 dB; Damping how soon the highs go; Low how deep the driver reaches; Size how long the springs are;
    Mod lets them sway, each on its own; Dwell drives the tank: no louder, but denser and dirtier, as what is played softly comes
    up to what is played hard. The wet sound only. Real-time safe after prepare(). */
class SpringTank
{
public:
    struct Params
    {
        float preDelayMs = 20.0f, decaySeconds = 2.4f;
        float size = 6.0f, damping = 4.4f, low = 5.0f, mod = 4.0f, dwell = 3.0f;          // 0..10
    };
    void prepare (double sampleRate);
    void reset() noexcept;
    /** n <= kMaxChunk. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n, const Params&) noexcept;

private:
    static constexpr int kLanes = Spring::Design::lanes;
    using Lane = std::array<float, (size_t) kLanes>;
    struct Side
    {
        Spring spring;
        Spring::Design design;
        Spring::Motion motion;
        Lane gainStep {}, lossStep {}, gainGoal {}, lossGoal {}, swayStep {};
        std::array<space::Wander, (size_t) kLanes> sway;
        std::array<circuit::OnePole, 2> top;             // springs carry no highs: what they never get can't fold back in the driver
        double driven = 0.0, root = 1.0;                 // the driver's last input, and what came of it on the way
    };
    double fs = 48000.0;
    space::PreDelay preDelay;
    std::array<Side, 2> sides;
    double gTop = 0.0;
    int step = 16, count = 0;                            // samples from one move of everything that glides to the next; into this one
    float ease = 0.0f;                                   // per step
    bool fresh = true;
    float decay = 0.0f, damping = 0.0f, low = 0.0f, mod = 0.0f, dwell = 0.0f;            // where the knobs have got to (decay: log2 of the seconds)
    float size = 0.0f;                                   // the springs' lengths, times; reached one spring after the other
    int turn = 0, left = 0;                              // the spring whose turn it is, and how many still have the old length
    double push = 1.0, pull = 1.0, level = 0.0;
    double pushStep = 0.0, pullStep = 0.0, levelStep = 0.0;
    double pushGoal = 1.0, pullGoal = 1.0, levelGoal = 0.0;

    void control (const Params&) noexcept;
    void design() noexcept;
    void arrive() noexcept;
};

} // namespace stg
