#pragma once
#include "Settings.h"

/** What the engine does with its two channels before and around the parts: which side of the input the guitar is on, and when
    one channel will do. */
namespace stg
{

/** Which side of the input is played (`in_channel`). A guitar on one side of a stereo input would come out of the cab 6 dB
    quieter, together with whatever is on the other side; so one side is copied to both.

    Automatic: the louder side, once the other one has been at least 30 dB under it for a second of playing; both again as soon
    as the other one comes within 20 dB. After a reset the first note decides, in its first 5 ms. Until then the louder side
    plays on both while the other one is 20 dB under it, so the first pick is as loud as the next one; and if the other side has
    been digital silence, from the very first sample: a bounce is the same as what was heard. The same sound on both sides passes
    as it is, bit for bit. */
class InputSide
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** In place, n <= kMaxChunk. */
    void process (float* const* x, int n, InputChannel wanted) noexcept;
    /** Left, right or stereo, never automatic. */
    InputChannel playing() const noexcept { return now; }

private:
    double fs = 48000.0;
    InputChannel now = InputChannel::stereo;
    bool fresh = true, decided = false;
    std::array<bool, 2> heard {};                           // whether anything but zeros has come in since the reset
    std::array<double, 2> power {}, most {};                // of the last 10 ms; the most of the last notes
    double follow = 0.01, fallLoud = 1.0, fallQuiet = 1.0;
    int alone = 0, played = 0;                              // samples: one side by itself; anything at all since the reset
    std::array<st::dsp::LinearSmoother, 2> other;           // how much of each channel is the other side

    /** Automatic: which side plays from this sample on. */
    InputChannel listen (float left, float right) noexcept;
    void go (InputChannel, double ms) noexcept;
};

/** Where the two channels run through parts that work out one of them while both are the same (circuit::Twins). When both get
    the same again after they have differed (the Doubler has gone off, the input's other side), the parts in between still
    remember the difference in the second one. hear() stands in front of them, join() behind them: after 0.3 s of the same the
    second channel fades over to the first one's sound, and from then on it is its copy (settled(): between the parts, too), so
    each part can let its second channel go without being heard. When they differ again the second one is itself at once, if by then
    it had come to the same: a second take must not begin with the first one's pick. */
class Shadow
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    void hear (const float* const* x, int n) noexcept;
    void join (float* const* x, int n) noexcept;
    bool settled() const noexcept { return same >= wait && share >= 1.0f; }

private:
    int same = 0, wait = 14400;                             // samples both have been the same, and how many it takes
    float share = 1.0f, step = 0.001f, off = 0.0f;          // off: how far the second one was from the first behind the parts
};

} // namespace stg
