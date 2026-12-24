#pragma once
#include "Ducker.h"

/** The types of the delay. They share one long line, which always holds plain sound; each has its own way of reading it (how the
    time moves) and its own colour, a part of it on the way onto the line and a part on the way off. So any type can play what
    another one recorded, and the Delay crossfades from one to the next while they run side by side (RackDelay.cpp). Audio
    thread, everything is allocated in prepare(). */
namespace stg::fx
{

/** What a type gets to know about a chunk. */
struct EchoChunk
{
    const EchoLine& line;                                // what goes round
    const EchoLine& history;                             // only what came in, this chunk included
    int n = 0;
    double seconds = 0.38;                               // the time that is set, within its limits
    const DelayParams& p;
};

/** Where the line is read during a chunk, per side, gliding from sample to sample. */
class ReadHead
{
public:
    /** The next aim is where it starts. */
    void reset() noexcept { fresh = true; }
    /** Goes to these delays (samples) over the next n samples. */
    void aim (double left, double right, int n, const EchoLine&) noexcept;
    /** Samples done .. done + m of the chunk, before any of them is written. */
    void read (const EchoLine&, int done, int m, float* l, float* r) const noexcept;
    /** The most samples that can be read before the first of them is written, 1 .. kMaxChunk. */
    int reach() const noexcept;

private:
    std::array<double, 2> at {}, from {}, step {};
    bool fresh = true;
};

/** The time of a delay whose head is moved to a new place: it glides there, so the pitch bends on the way, by up to an octave up
    to a shorter time and two octaves down to a longer one, and nothing clicks. */
class GlidingTime
{
public:
    void prepare (double sampleRate) noexcept { fs = sampleRate; }
    void start (double seconds) noexcept { time = seconds; }
    double move (double goal, int n) noexcept;
    double get() const noexcept { return time; }

private:
    double fs = 48000.0, time = 0.38;
};

/** What moves a tape past its heads, or clocks a sound from cell to cell through a chip. Both carry it over a fixed distance, so
    what is heard now was recorded exactly one length ago, however the speed has changed since:
        P (t) = integral of the speed,  delay D from  P (t) - P (t - D) = 1
    A new time, wow and flutter are all changes of the speed. The pitch of what is heard is the speed now against the speed then:
    a new time bends the repeats like a motor does and leaves them in tune afterwards, and the wobble of a repeat never adds up to
    more than twice the machine's own, however often it has gone round. */
class Transport
{
public:
    enum class Kind { tape, clock };
    void prepare (double sampleRate, Kind);
    /** As if it had always run at this time. The wobble starts the same way every time. */
    void start (double seconds) noexcept;
    /** n samples on; returns the delay then, seconds. mod 0..10: how much the speed wobbles. */
    double move (double goal, float mod, int n) noexcept;
    double delay() const noexcept { return now; }
    /** The time it is set to right now, without the wobble. */
    double steady() const noexcept { return 1.0 / speed; }

private:
    void turn (double goal, float mod) noexcept;
    double wobble (float mod) noexcept;

    Kind kind = Kind::tape;
    double fs = 48000.0, tickSeconds = 0.0;
    int tick = 32, into = 0;                             // the speed changes every tick (about 0.7 ms)
    std::vector<double> past;                            // P at the start of each tick, 2.7 s and more of them
    int64_t last = 0, at = 0;                            // the newest one; the one before what is heard now
    double speed = 1.0, rate = 1.0, before = 1.0;        // lengths per second: set, with the wobble, before the start
    double now = 0.38;
    std::array<double, 2> turns {};                      // phases of the wobble
    std::array<double, 2> drift {};
    double corner = 0.0, pull = 0.0;
    juce::Random random;
};

//==============================================================================
/*  Every type has the same members:
      start    it comes in: nothing is left in it, and it begins at this time (that of the type before it)
      aim      the next n samples: where it reads; returns how many it can play at once
      play     what comes off the line for samples done .. done + m: as it goes round again (l, r) and as it is heard (wet)
      record   its colour on the way onto the line, in place
      settling   how long it must run before it sounds like itself, seconds: only then it fades in
      time     where it is right now, seconds
      longestGap   the longest silence that may lie between two sounds of its tail
      kLoop    how much of the sound goes round again at a feedback of 1
      kLevel   what makes it as loud as the clean one  */

/** Every repeat is the last one, a little darker. Mod: a slow chorus on what is heard; what goes round stays steady. */
class CleanEcho
{
public:
    static constexpr float kLoop = 0.98f, kLevel = 1.0f;
    void prepare (double sampleRate);
    void start (double seconds) noexcept;
    int aim (const EchoChunk&) noexcept;
    void play (const EchoChunk&, int done, int m, float* const* loop, float* const* wet) noexcept;
    void record (float* const*, int) noexcept {}
    double settling() const noexcept { return 0.0; }
    double time() const noexcept { return glide.get(); }
    double longestGap() const noexcept { return time() + 0.1; }
    static float toneHz (float tone) noexcept;

private:
    double fs = 48000.0;
    GlidingTime glide;
    ReadHead head, chorus;
    Cut low, high, wetLow, wetHigh;
    double phase = 0.0, depth = 0.0;                     // of the chorus: turns; seconds
    int rest = 0;                                        // samples for which the chorus's own filters still run
};

/** A tape machine: it holds the peaks back softly, loses a little of both ends on every pass and rounds the lows off where it is
    heard. Mod is its age: wow, flutter and drift. With much feedback it sings by itself, held by the tape. */
class TapeEcho
{
public:
    static constexpr float kLoop = 1.12f, kLevel = 1.21f;
    void prepare (double sampleRate);
    void start (double seconds) noexcept;
    int aim (const EchoChunk&) noexcept;
    void play (const EchoChunk&, int done, int m, float* const* loop, float* const* wet) noexcept;
    void record (float* const* x, int m) noexcept;
    double settling() const noexcept { return 0.0; }
    double time() const noexcept { return transport.delay(); }
    double longestGap() const noexcept { return time() + 0.1; }

private:
    double fs = 48000.0;
    Transport transport;
    ReadHead head;
    Cut in, low, high;
    st::dsp::Biquad bump;
};

/** A bucket brigade: a chain of cells that pass the sound on, clocked slower for a longer time, so longer repeats are darker. A
    compressor in front of the chip and an expander behind it keep its noise down (it has none here) and give it its breath: the
    chip is always driven, picks come out rounded, and the last repeats bow out. Mod: the clock swings, a chorus. */
class BucketEcho
{
public:
    static constexpr float kLoop = 1.12f, kLevel = 1.42f;
    void prepare (double sampleRate);
    void start (double seconds) noexcept;
    int aim (const EchoChunk&) noexcept;
    void play (const EchoChunk&, int done, int m, float* const* loop, float* const* wet) noexcept;
    void record (float* const* x, int m) noexcept;
    double settling() const noexcept { return 0.0; }
    double time() const noexcept { return transport.delay(); }
    double longestGap() const noexcept { return time() + 0.1; }
    /** The filters' corner for a Tone (0..10) and a time. */
    static float toneHz (float tone, double seconds) noexcept;

private:
    struct Chip { float in = 0.0f, out = 0.0f, dc = 0.0f; };                   // followers of compressor and expander
    double fs = 48000.0;
    Transport transport;
    ReadHead head;
    Cut in, first, second, low;
    std::array<Chip, 2> chips {};
    float follow = 0.0f, drain = 0.0f, hz = 3000.0f;
};

/** Repeats that dissolve: allpasses in the loop spread each one round its place in time, a little further every time. Mod is how
    far. */
class SmearEcho
{
public:
    static constexpr float kLoop = 0.98f, kLevel = 1.05f;
    static constexpr int kStages = 10;
    void prepare (double sampleRate);
    void start (double seconds) noexcept;
    int aim (const EchoChunk&) noexcept;
    void play (const EchoChunk&, int done, int m, float* const* loop, float* const* wet) noexcept;
    void record (float* const*, int) noexcept {}
    double settling() const noexcept;
    /** How far one pass spreads a repeat (one standard deviation), seconds. */
    static double spread (float mod, double seconds) noexcept;
    double time() const noexcept { return glide.get(); }
    double longestGap() const noexcept { return time() + 0.2; }

private:
    /** An allpass's length over the chunk, samples. */
    struct Length { double from = 0.0, step = 0.0, at = 0.0; };
    double fs = 48000.0;
    GlidingTime glide;
    ReadHead head;
    Cut low, high;
    std::array<std::array<Length, kStages>, 2> lengths {};
    std::vector<float> cells;                            // one short line per allpass and side
    int size = 0, mask = 0, pos = 0;
    float gain = 0.0f, gainFrom = 0.0f, gainStep = 0.0f;
    float warm = 0.0f, warmStep = 0.0f;                  // they are filled softly: no edge comes out of them
    std::array<double, 2> turns {};                      // of the two allpasses that move
    double behind = 0.0;                                 // how far a repeat's middle is behind its beat, samples
    bool fresh = true;
};

/** What was played comes back backwards, in pieces as long as the time, with soft edges. The repeats go round forwards, so each is
    the same backward phrase again. The first pick after a pause starts a new piece, so a phrase comes back whole. Mod: how softly
    one piece passes into the next. */
class ReverseEcho
{
public:
    static constexpr float kLoop = 0.98f, kLevel = 1.05f;
    static constexpr double kLeastSeconds = 0.06;                              // the shortest piece
    static constexpr double kLeastFade = 0.01, kMostFade = 0.25;               // its edges
    /** The length of a piece and of its edges, seconds. */
    static double pieceSeconds (double seconds) noexcept { return juce::jmax (kLeastSeconds, seconds); }
    static double edgeSeconds (float mod, double seconds) noexcept;
    void prepare (double sampleRate);
    void start (double seconds) noexcept;
    int aim (const EchoChunk&) noexcept;
    void play (const EchoChunk&, int done, int m, float* const* loop, float* const* wet) noexcept;
    void record (float* const*, int) noexcept {}
    double settling() const noexcept { return 0.0; }
    double time() const noexcept { return glide.get(); }
    double longestGap() const noexcept { return 2.0 * pieceSeconds (time()) + kMostFade + 0.1; }

private:
    enum class Side { middle, left, right };
    void readBack (const EchoChunk&) noexcept;

    double fs = 48000.0;
    GlidingTime glide;
    ReadHead head;                                       // the repeats
    Cut low, high;
    std::array<int, 2> age {};                           // samples each of the two heads that read backwards has read
    std::array<Side, 2> sides {};                        // where it plays
    int newest = 0, faded = 1, fade = 1;                 // the head that came in last, and its crossfade, samples
    int still = 0;                                       // samples since the guitar was last played
    bool again = false;                                  // a new piece is due
    std::array<std::array<float, kMaxChunk>, 2> piece {};
};

} // namespace stg::fx
