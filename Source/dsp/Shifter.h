#pragma once
#include "TapTools.h"

namespace stg
{

/** Shifts the pitch of a guitar, chords included, without waiting: the pitch pedals' shared core.

    A tap reads the sound from a short delay line at another speed, so its distance to the present grows (down) or shrinks
    (up). Before it runs out it jumps to a place where the wave looks the same, found by correlation with what it has just
    played: about one period of a note away, or the common period of a chord. It looks every millisecond and takes the first
    really good match, so a steady note is never further behind than it has to be; the two places are crossfaded, level by how
    alike they are. A chord is told by a window long enough to hear its strings beat; the furthest place in reach is a chord's
    longest common period, and only a chord that has nothing nearer goes there.

    A pick attack pulls the tap to it: shifting down straight to the present, so the attack is on time; shifting up a few
    milliseconds before, so there is something of the new note to go on with. A hand on the strings pulls it there too.

    At 0 semitones the input passes bit for bit. Both channels share one tap, so a stereo picture stays as it is. The Doubler's
    two takes have one each, which goes by the take's own picks: with a tap that goes by the first take's, the second one would
    come as much later as it is lower, and shifting up its picks would be played twice. Its picks are the first take's, as much
    later as the Doubler says: in the second take itself some are lost to the ear, over a chord that rings.
    No latency is reported: the attack comes through within about a millisecond, shifting up within about five, like a pedal's. */
class Shifter
{
public:
    /** Message thread. May allocate. */
    void prepare (double sampleRate);
    /** Audio thread: empties the line; the next chunk starts at its own pitch. */
    void reset() noexcept;
    /** `x` in place, two channels (`mono`: both are the same, only the first is worked out and copied). -24..24 semitones. */
    void process (float* const* x, int n, float semitones, bool mono) noexcept;
    /** Before each chunk: whether the channels are the Doubler's two takes, and how far the second one is behind the first. */
    void setTwoTakes (bool two, double seconds) noexcept { apart = two; behind = two ? juce::roundToInt (seconds * fs) : 0; }

    /** For tests: how far behind the tap of a take is now (ms), and how often the first one has jumped. */
    double getDelayMs (int take = 0) const noexcept { return engaged ? 1000.0 * taps[split > 0.0f ? (size_t) take : 0].back / fs : 0.0; }
    int getJumps() const noexcept { return taps[0].jumps; }

private:
    static constexpr double kReach = 0.5 * SincTable::taps;                 // samples the reading needs beyond the tap
    double fs = 48000.0;
    std::shared_ptr<const SincTable> between;
    std::array<std::vector<float>, 2> line;
    int mask = 0, write = 0;                                                // write: the newest sample's index

    double semis = 0.0;                                                     // glides to what is asked for
    double glide = 0.0;
    bool engaged = false, fresh = true, apart = false;
    int behind = 0;                                                         // the second take, in samples
    float wet = 0.0f, wetStep = 0.0f;                                       // from the input itself to the shifted sound

    PickDetector pick;                                                      // on the first take, or both channels' middle
    bool coming = false;                                                    // a pick the second take has yet to play

    // the slow copy a tap compares: about 8 kHz
    int every = 6, lookEvery = 8;
    std::array<st::dsp::BiquadCoeffs, 2> slowFilter;
    double slowRate = 8000.0;

    struct Tap
    {
        // distance to the newest sample, in samples; `old` fades out while `fade` runs 0 -> 1
        double back = kReach, old = kReach;
        float fade = 1.0f, fadeStep = 0.0f, alike = 1.0f;
        float in = 1.0f, out = 0.0f;                                        // how loud the two are at this sample
        int jumps = 0;

        int sinceSlow = 0, slowWrite = 0, sinceLook = 0;
        int quietFor = 0;                                                   // how many samples of the slow copy have been silent
        std::array<double, 4> slowState {};
        std::array<float, 1024> slow {};

        int sincePick = PickDetector::longAgo;
        bool attackWaiting = false;

        void reset() noexcept;
        void start() noexcept { back = old = kReach; fade = 1.0f; sinceLook = 0; }
        float slowAt (double distance) const noexcept;
    };
    std::array<Tap, 2> taps;                                                // the first take's or both channels', the second take's
    float split = 0.0f, splitStep = 0.0f;                                   // how much of the second channel its own tap plays

    void listen (Tap&, float) const noexcept;
    void move (Tap&, double drift) const noexcept;
    bool hasStopped (const float* past) const noexcept;
    void look (Tap&, double drift) const noexcept;
    void jumpTo (Tap&, double distance, double ms, float likeness) const noexcept;
    float play (const Tap&, size_t channel) const noexcept;
};

} // namespace stg
