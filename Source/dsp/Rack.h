#pragma once
#include "Cloud.h"
#include "DelayTypes.h"
#include "Ducker.h"
#include "RackTools.h"
#include "SpringTank.h"

namespace stg
{

/** The units of the rack. The engine runs them in the rack's order (top to bottom), calls process() only while a unit is on
    (it fades the switch itself) and reset() when it comes back on. Each unit: in place, two channels, n <= kMaxChunk.
    Compressor in RackComp.cpp, Chorus in RackChorus.cpp, Delay in RackDelay.cpp, Reverb in RackReverb.cpp, what they share in
    RackTools.h. */

/** ST AG's Dynamics (from ST Vox's compressor) in one style: threshold, ratio (6 dB soft knee), attack, release, makeup,
    mix. It listens to the louder side, mostly to its peaks and a little to its average, above a gentle low cut, and moves
    one gain for both sides. With ratio 1, no makeup and full mix it gives back its input bit for bit; mix 0 likewise.

    Switched on in the middle of a note it takes at once what it would have taken by then: the attack would let the note through
    with the whole makeup on it. */
class Compressor
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    /** After a reset, when nothing at all has sounded yet: the first note gets the attack like any other. */
    void startOpen() noexcept { catching = 0; }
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
    int count = 0, catching = 0;                         // samples since that step; for how many more it catches up with a note
    bool fresh = true;
    std::atomic<float> reduction { 0.0f };
};

/** The delay: the time (or the note at the host's tempo: the processor resolves Sync into `seconds`), feedback, tone (each
    repeat a little darker), mix, ping-pong, and five types round one line (DelayTypes.h): Clean, ST AG's Space delay as it was;
    Tape, Analog (`bucket`), Smear and Reverse. A new time is reached like by a moving head or a motor: the pitch bends on the way
    and nothing clicks. A new type fades in over 30 ms and plays on with what is in the line. Duck holds the repeats back while
    the guitar is played, and what goes round a little too, so the gap opens on the last notes and not on a heap of old ones. */
class Delay
{
    fx::CleanEcho clean;
    fx::TapeEcho tape;
    fx::BucketEcho bucket;
    fx::SmearEcho smear;
    fx::ReverseEcho reverse;

    /** Calls fn with a type. */
    template <typename Self, typename Fn>
    static auto with (Self& self, DelayType t, Fn&& fn) noexcept
    {
        switch (t)
        {
            case DelayType::tape:    return fn (self.tape);
            case DelayType::bucket:  return fn (self.bucket);
            case DelayType::smear:   return fn (self.smear);
            case DelayType::reverse: return fn (self.reverse);
            case DelayType::clean: case DelayType::count: default: return fn (self.clean);
        }
    }

public:
    static constexpr float kMaxSeconds = 2.0f;
    void prepare (double sampleRate);
    void reset() noexcept;
    /** After a reset, when nothing at all has sounded yet: the first note gets its echoes in full (Insert). */
    void startOpen() noexcept { insert.startOpen(); }
    void process (float* const* x, int n, const DelayParams&) noexcept;

    /** The high cut in the clean loop for a Tone (0..10), Hz. */
    static float toneHz (float tone) noexcept { return fx::CleanEcho::toneHz (tone); }
    /** How long it goes on (to -60 dB) after the last note; infinity while the type sings by itself. */
    static double tailSeconds (const DelayParams&) noexcept;
    /** How far Duck holds the repeats down right now, 0..1. Any thread. */
    float getDucking() const noexcept { return ducking.load (std::memory_order_relaxed); }
    /** Audio thread, while it isn't run: nothing is ducked. */
    void idle() noexcept { ducking.store (0.0f, std::memory_order_relaxed); }

private:
    std::atomic<float> ducking { 0.0f };
    double fs = 48000.0;
    fx::Insert insert;
    fx::EchoLine line, history;                          // what goes round; what came in, for Reverse
    fx::Ducker ducker;
    DelayType now = DelayType::clean, next = DelayType::clean;                 // `next` fades in (the same: nothing does)
    float fade = 0.0f, fadeStep = 0.001f;
    float feedback = 0.0f, bounce = 0.0f, held = 1.0f;   // what goes round again: by the knob; across; while ducked
};

/** The space: ST AG's Room, Hall and Plate (the shell's reverb), Cloud and its Shimmer (Cloud.h), and Spring (SpringTank.h).
    Pre-delay, size, decay (what 1 kHz takes to fall 60 dB), damping (the highs die sooner, and a high cut follows), low (the lows'
    share: a low cut, in Cloud also how long they ring), mod, mix. Diffusion is Cloud's and Shimmer's, Shimmer how much of the octave
    above comes back, Dwell the springs'. For Room, Hall and Plate Mod 4 and Low 5 are what they always were.

    A new type takes over what is played from now on (30 ms); what the old one has heard rings out.

    Hold keeps the tail for good, and nothing new goes into it: Cloud and Shimmer only (one tank: the tail stays from one to the
    other), the other types pay no attention to it. It takes a press (`hold` going on, or press()) and something that rings: a press
    into silence holds nothing. Switching the unit off, a type without Hold or a reset lets go until the next press. While nothing is
    held the space plays as if `hold` were off, so it is never silent for no reason to be seen. While a tail is held the dry sound
    is there at every Mix, to be played over it.

    Duck turns the wet sound down while the guitar is played (Ducker.h); the space itself goes on being filled. */
class Reverb
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    /** After a reset, when nothing at all has sounded yet: the first note gets its space in full (Insert). */
    void startOpen() noexcept { insert.startOpen(); }
    void process (float* const* x, int n, const ReverbParams&) noexcept;

    /** The high cut after the reverb for a Damping (0..10), Hz; Cloud and Shimmer have one in front (Cloud.cpp). */
    static float dampingHz (float damping) noexcept;
    /** The low cut after Room, Hall, Plate and Spring for a Low (0..10), Hz. */
    static float lowCutHz (float low) noexcept;
    /** How long it rings (to -60 dB) after the last note, as long as nothing is held. */
    static double tailSeconds (const ReverbParams&) noexcept;
    /** The types that have Hold. */
    static bool canHold (ReverbType t) noexcept { return spaceOf (t) == cloud; }
    /** Holds what rings now though `hold` is on already. Any thread. */
    void press() noexcept { again.store (true, std::memory_order_relaxed); }
    /** How far Duck holds the space down right now, 0..1. Any thread. */
    float getDucking() const noexcept { return ducking.load (std::memory_order_relaxed); }
    /** Whether a tail is held right now: `hold` alone does not say so (see above). Any thread. */
    bool isHolding() const noexcept { return holding.load (std::memory_order_relaxed); }
    /** Audio thread, while it isn't run: nothing is ducked or held. */
    void idle() noexcept;

private:
    /** What the types are made by. Each runs while it is the one that plays, or until it has rung out. */
    enum Space { rooms, cloud, springs, numSpaces };
    struct Voice
    {
        float gate = 0.0f;                               // how much of the guitar goes in
        int quiet = 0;                                   // samples since anything went in or came out
        bool runs = false;
    };
    static Space spaceOf (ReverbType) noexcept;
    /** Samples a space may be silent before its last echo has come out. */
    int waitFor (Space, const ReverbParams&) const noexcept;
    /** What goes into a space in this chunk; false: it has nothing to do. */
    bool feed (Space, const float* const* in, float* const* out, int n, const ReverbParams&) noexcept;
    /** Counts how long it has been silent, and stops it when it has rung out. */
    void rest (Space, const float* const* in, const float* const* out, int n, const ReverbParams&) noexcept;
    void playRooms (const float* const* in, float* const* out, int n, const ReverbParams&, bool starts) noexcept;

    std::atomic<float> ducking { 0.0f };
    std::atomic<bool> holding { false }, again { false };
    double fs = 48000.0;
    fx::Insert insert;
    fx::Ducker ducker;
    std::array<Voice, numSpaces> voices;
    bool held = false, wasOn = true;                     // a tail is held; `hold` in the last chunk

    st::dsp::Reverb engine;
    st::dsp::Reverb::Params last;
    st::dsp::Biquad wood;                                // Room: the colour of boards and shelves
    float woodDb = 0.0f;
    Cloud mist;
    SpringTank tank;
    fx::Cut low, high;                                   // after the rooms and the springs
};

/** A stereo chorus. What is above 220 Hz goes into a short delay on each side whose length sways, so the lows stay where they
    are; the high cut (Tone) lies in front of them. Its sides sway against each other: the pitch as a whole stands still.

        Classic   one voice a side, one slow oscillator: the rich, turning kind
        Ensemble  three voices a third of a turn apart, with a quick shimmer on top: a section of players
        Wide      each side hears its own voice without the other side's: hardly moves, opens up; the guitar itself always stays

    Rate is how fast, Depth how far; above about 1 Hz the way shrinks, so that a fast one bends the pitch no further. In mono
    the voices' sides fall away and no hole is left. Mix 0 gives back the input bit for bit and costs nothing. */
class Chorus
{
public:
    void prepare (double sampleRate);
    /** Forgets the sound; the voices go on swaying from where they were. */
    void reset() noexcept;
    /** The host's reset: the voices start again, too, so a bounce repeats. */
    void restart() noexcept;
    void process (float* const* x, int n, const ChorusParams&) noexcept;
    /** How far apart the Doubler has already set the two sides (its Width; 0: it is off): Wide adds less of its own to that. */
    void setTakesWidth (float width) noexcept { takes = width; }

    /** The high cut in front of the voices for a Tone (0..10), Hz. */
    static float toneHz (float tone) noexcept;
    /** How far a voice's delay goes to each side of its middle, ms. */
    static float swayMs (ChorusMode, float depth, float rateHz) noexcept;
    /** Where the slow oscillator is in its turn, 0..1, for the window. Any thread. */
    float getTurn() const noexcept { return shownTurn.load (std::memory_order_relaxed); }

private:
    static constexpr int numVoices = 3;
    double fs = 48000.0;
    fx::Cut lowCut, steeper, high;                       // in front of the lines
    std::array<std::vector<float>, 2> lines;
    int pos = 0, mask = 0, filled = 0;                   // filled: samples since they were last started
    std::array<double, 2> low {};                        // what is below the voices: it doesn't make way for them
    double lowG = 0.0;
    double turn = 0.0, shimmer = 0.0;                    // the two oscillators, 0..1
    std::array<double, numVoices> delays {};             // samples, now
    ChorusMode mode = ChorusMode::classic;
    float voices = 0.0f;                                 // how far they are in, 0..1: out while the mode changes
    bool fresh = true;
    float takes = 0.0f;
    /** The knobs as they glide. */
    struct Knobs { float rate = 0.5f, depth = 5.0f, width = 1.0f, dry = 1.0f, wet = 0.0f; };
    Knobs knobs;
    std::atomic<float> shownTurn { 0.0f };

    Knobs aim (const ChorusParams&) const noexcept;
};

} // namespace stg
