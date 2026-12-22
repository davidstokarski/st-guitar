#pragma once
#include "Settings.h"

namespace stg
{

/** Hears a pick attack: the highs jump to more than twice what they were. Follows the playing, not the level. */
class PickDetector
{
public:
    void prepare (double sampleRate) noexcept;
    void reset() noexcept;
    /** One sample; true at the attack (within about half a millisecond of it), then not again for 35 ms. */
    bool next (float x) noexcept
    {
        const double v = (x - state) * g, low = v + state;
        state = low + v;
        const float high = (float) std::abs (x - low);
        fast = high > fast ? high : fast * fall;
        if (since < longAgo) ++since;
        const bool picked = fast > 2.2f * slow + 1.0e-4f && since > pause;
        if (picked) since = 0;
        slow = fast > slow ? slow + rise * (fast - slow) : slow * slowFall;
        return picked;
    }
    /** Samples since the last one. */
    int sinceLast() const noexcept { return since; }

private:
    static constexpr int longAgo = 1 << 28;
    double state = 0.0, g = 0.0;
    float fast = 0.0f, slow = 0.0f, fall = 0.0f, slowFall = 0.0f, rise = 0.0f;
    int since = longAgo, pause = 0;
};

/** Shifts the pitch of a guitar, chords included, without waiting: the pitch pedals' shared core.

    A tap reads the sound from a short delay line at another speed, so its distance to the present grows (down) or shrinks
    (up). Before it runs out it jumps to a place where the wave looks the same, found by correlation with what it has just
    played: about one period of a note away, or the common period of a chord. It looks every millisecond and takes the first
    really good match, so a steady note is never further behind than it has to be; the two places are crossfaded, level by how
    alike they are. A pick attack pulls a tap that shifts down straight to the present, so the attack is on time.

    At 0 semitones the input passes bit for bit. Both channels share one tap, so a stereo picture stays as it is.
    No latency is reported: the attack comes through within about a millisecond, like a pedal's. */
class Shifter
{
public:
    /** Message thread. May allocate. */
    void prepare (double sampleRate);
    /** Audio thread: empties the line; the next chunk starts at its own pitch. */
    void reset() noexcept;
    /** `x` in place, two channels (`mono`: both are the same, only the first is worked out and copied). -24..24 semitones. */
    void process (float* const* x, int n, float semitones, bool mono) noexcept;

    /** For tests: how far behind the tap is now (ms), and how often it has jumped. */
    double getDelayMs() const noexcept { return engaged ? 1000.0 * tap / fs : 0.0; }
    int getJumps() const noexcept { return jumps; }

private:
    static constexpr int kTaps = 8, kPhases = 256;                          // the interpolator
    static constexpr double kReach = 4.0;                                   // samples it needs beyond the tap
    double fs = 48000.0;
    std::array<std::array<float, kTaps>, kPhases + 1> kernel {};
    std::array<std::vector<float>, 2> line;
    int mask = 0, write = 0;                                                // write: the newest sample's index

    // the tap(s): distance to the newest sample, in samples; `old` fades out while `fade` runs 0 -> 1
    double tap = kReach, old = kReach;
    float fade = 1.0f, fadeStep = 0.0f, alike = 1.0f;
    int jumps = 0;
    double semis = 0.0;                                                     // glides to what is asked for
    double glide = 0.0;
    bool engaged = false, fresh = true;
    float wet = 0.0f, wetStep = 0.0f;                                       // from the input itself to the shifted sound

    // the slow copy it compares (about 8 kHz, both channels together)
    int every = 6, sinceSlow = 0, slowWrite = 0, sinceLook = 0, lookEvery = 8;
    std::array<double, 8> slowState {};
    std::array<st::dsp::BiquadCoeffs, 2> slowFilter;
    std::array<float, 1024> slow {};
    double slowRate = 8000.0;

    PickDetector pick;
    bool attackWaiting = false;

    float readAt (const std::vector<float>&, double distance) const noexcept;
    float slowAt (double distance) const noexcept;
    void listen (float mid) noexcept;
    void look (double drift) noexcept;
    void jumpTo (double distance, double ms, float likeness) noexcept;
};

} // namespace stg
