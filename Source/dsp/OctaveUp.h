#pragma once
#include "RackTools.h"

namespace stg
{

/** The octave above a dense, steady sound: the tail of a reverb (one side of it). Two heads read a line at double speed, each for
    two hops, under a window that opens over one and closes over the other. A new one starts where the line looks most like what
    the other goes on with, so the notes of a chord carry through instead of cancelling, and the crossfade knows how alike the two
    are. (The pitch pedals' Shifter is made for the opposite, one guitar with sharp picks: on a tail it jumps two hundred times a
    second.)

    It is a quarter of a second behind, which nobody can tell in a tail. What goes in must hold nothing above a quarter of the
    rate. Real-time safe after prepare(). */
class OctaveUp
{
public:
    /** `hopMs`: how long one head takes over from the other. The two sides of a reverb take different ones, so they never move
        together. */
    void prepare (double sampleRate, double hopMs);
    /** Forgets everything, at no cost. */
    void reset() noexcept;
    /** What was written before now, an octave up. */
    void read (float* out, int n) noexcept;
    /** The next n samples of the sound: as many as were read just before. */
    void write (const float* x, int n) noexcept;

private:
    static constexpr int kStep = 16, kSteps = 16;        // it looks for the next start in 16 steps of 16 samples, so no chunk pays for all of it
    struct Head { int64_t at = 0; std::array<float, 4> tap {}; float between = 0.0f; bool plays = false; };

    std::vector<float> line, slow;                       // the sound; the same at about 8 kHz, for looking
    std::vector<float> rise, ahead, around, match;
    int mask = 0, slowMask = 0;
    int hop = 3840, every = 6, points = 640, margin = 280;       // samples; samples per value of `slow`; values compared; samples kept clear of the present
    int64_t written = 0, start = 0;                      // samples since reset(); where the next head may start at the latest
    int count = 0;                                       // samples into the hop
    float sum = 0.0f, alike = 1.0f, aheadPower = 0.0f;
    Head opening, closing;

    void prepareLook() noexcept;
    void look (int step) noexcept;
    void startHead() noexcept;
    float sampleAt (const Head&) const noexcept;
};

} // namespace stg
