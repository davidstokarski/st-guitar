#pragma once
#include "AmpBlocks.h"

namespace stg
{

/** A spring tank for an amp's reverb: four springs of different lengths, each a loop through a long chain of allpasses that
    holds the high notes back more than the low ones (the drip of a pick), losing its top a little on every round. It works
    at about 23 kHz whatever the rate around it is; springs carry nothing above 4 kHz. One per channel. Real-time safe after
    prepare(). Owner: `build/amp`. */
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
        void prepare (double fs);
    };
    static constexpr int kLine = 2048;                                      // 85 ms and more inside

    void reset() noexcept;
    /** One sample at the outer rate. */
    double run (double x, const Design&) noexcept;
    /** True once nothing rings any more. */
    bool isQuiet() const noexcept { return quiet > 20000; }

private:
    using Lane = std::array<float, Design::lanes>;
    std::array<circuit::OnePole, 5> in, out;
    std::array<Lane, (size_t) Design::stages> s1 {}, s2 {};
    std::array<Lane, (size_t) kLine> there {}, back {};
    Lane dull {};
    int at = 0, phase = 0, quiet = 0;
    double last = 0.0, next = 0.0;
};

} // namespace stg
