#pragma once
#include "RackTools.h"

/** Ducking for the Delay and the Reverb: the wet sound makes room while the guitar is played and swells back in the gaps.
    The Listener hears the guitar itself, after the gate and before the pedals and the amp: a saturated amp keeps a note at one
    level until it is gone (26 dB of decay become 1 dB), so nothing after it can tell playing from ringing. One Listener for the
    engine; each unit has its own Ducker. Audio thread, nothing allocates. */
namespace stg::fx
{

/** How much the guitar is being played, 0..1: 1 from a pick on, falling as the note dies away against its own peak. No
    threshold in dBFS: each pick starts a new reference, so soft and hard playing, hot and weak pickups read the same. */
class Listener
{
public:
    void prepare (double sampleRate) noexcept { fs = sampleRate > 0.0 ? sampleRate : 48000.0; reset(); }
    void reset() noexcept;
    /** Once per chunk, two channels. Returns the new reading. */
    float hear (const float* const* x, int n) noexcept;

private:
    double fs = 48000.0;
    float low[2] {};                                     // the detector's low cut
    float level = -140.0f, slow = -140.0f, note = -140.0f, noise = -60.0f, usual = -26.0f;     // dBFS
    float lifted = 0.0f, age = 0.0f;                     // seconds: above a moment ago; since anything was picked
    float reading = 0.0f;
    bool rising = false;
};

/** One unit's wet gain. At amount 0 it is not in the path at all (bit for bit). */
class Ducker
{
public:
    void prepare (double sampleRate) noexcept { fs = sampleRate > 0.0 ? sampleRate : 48000.0; reset(); }
    void reset() noexcept;
    /** The unit has just come in: no glide from where it was. */
    void snap (float playing, float amount) noexcept;
    /** In place on the wet sound. amount 0..1; holdMs: how long it stays down after the last note, releaseMs: one of the two
        poles it comes back with. */
    void process (float* l, float* r, int n, float amount, float playing, float holdMs, float releaseMs) noexcept;
    /** For the loop of a delay: while ducked the repeats build up less. 1 at rest. */
    float feedback() const noexcept { return 1.0f - 0.4f * depth * down; }
    /** How far it is down, 0..1, for a lamp. */
    float reduction() const noexcept { return 1.0f - gain; }
    static float floorGain (float amount) noexcept { return std::pow (juce::jlimit (0.0f, 1.0f, 1.0f - amount), 1.5f); }

private:
    double fs = 48000.0;
    float held = 0.0f, wait = 0.0f, first = 0.0f, down = 0.0f, depth = 0.0f, gain = 1.0f;
};

} // namespace stg::fx
