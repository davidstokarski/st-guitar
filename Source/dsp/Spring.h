#pragma once
#include "AmpBlocks.h"

namespace stg
{

/** A spring tank for an amp's reverb: four springs of different lengths, each a loop through a long chain of allpasses that
    holds the high notes back more than the low ones (the drip of a pick), losing its top a little on every round. It works
    at about 23 kHz whatever the rate around it is; springs carry nothing above 4 kHz. One per channel. Real-time safe after
    prepare(). */
class Spring
{
public:
    /** What is the same for every channel: made on the message thread. */
    struct Design
    {
        static constexpr int lanes = 4, stages = 72;
        int divide = 8;                                                     // samples outside per sample inside
        std::array<float, lanes> a1 {}, a2 {};                              // the allpasses'
        std::array<int, lanes> delay {};                                    // one way, in samples inside
        std::array<float, lanes> gain {}, loss {};
        double gIn = 0.0, gLow = 0.0, gOut = 0.0;
        /** `right`: another set of springs, for the other side of a stereo tank. */
        void prepare (double fs, bool right = false);

        // for a tank with knobs (SpringTank); audio thread
        bool other = false;
        double inside = 24000.0;                                            // the rate
        /** One way of a spring `scale` times as long. */
        int delayFor (size_t lane, double scale) const noexcept;
        /** How long a round takes at `hz` with the delay it has now (s): the allpasses hold high notes back for longer. */
        double roundAt (size_t lane, double hz) const noexcept;
    };
    static constexpr int kLine = 2048;                                      // 85 ms and more inside
    static constexpr double decaySeconds = 2.3;                             // to -60 dB

    /** Springs that move while they ring (SpringTank): how much longer each one's way back is (samples inside), and one spring
        at a time that takes a new length by a crossfade. */
    struct Motion
    {
        std::array<float, Design::lanes> sway {};
        int lane = -1, delay = 0;
        float fade = 0.0f;
    };

    void reset() noexcept;
    /** One sample at the outer rate. */
    double run (double x, const Design&, const Motion* = nullptr) noexcept;
    /** True once nothing rings any more. */
    bool isQuiet() const noexcept { return quiet > 20000; }

private:
    using Lane = std::array<float, Design::lanes>;
    using Line = std::array<Lane, (size_t) kLine>;
    std::array<circuit::OnePole, 5> in, out;
    std::array<Lane, (size_t) Design::stages> s1 {}, s2 {};
    Line there {}, back {};
    Lane dull {};
    int at = 0, phase = 0, quiet = 0;
    double last = 0.0, next = 0.0;

    float moving (const Line&, size_t lane, const Design&, const Motion&, float sway) const noexcept;
};

} // namespace stg
