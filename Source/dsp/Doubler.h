#pragma once
#include "AmpBlocks.h"
#include "TapTools.h"

namespace stg
{

/** The Doubler: the same part played twice, a take on each side.

    split(), in front of the pedals, makes a second take out of the clean guitar. Each take then has its own channel of pedals,
    amp and cab, and place(), behind the cab, puts them left and right. An ear only ever hears one take: a copy added to its own
    original is a comb filter, whatever is done to it, and one that moves is a chorus.

    What makes it another performance is drawn anew at every pick: how far apart the two are (`timeMs` on average), the note's
    tuning, the phases between its strings and partials (allpasses in front of the amp, which then distorts another wave), how
    hard and where the pick hits. The first take is the guitar as it was played, never late. So it would always lead, and the ear
    would put everything on its side: between the picks the two therefore change sides, behind the amps, where nothing is cut.
    Below kMonoBelowHz only the first take plays, on both sides.

    Off, both leave their channels as they are, bit for bit. The switch fades over 20 ms. */
class Doubler
{
public:
    static constexpr float kMonoBelowHz = 120.0f;
    static constexpr float kMostMs = 30.0f;             // dbl_time's top

    /** For the panel: the last note's distance between the two takes (ms), which side had it first (0 left, 1 right), and how
        many notes it has heard. Any thread. */
    struct Look { float distanceMs = 0.0f; int first = 0; uint32_t notes = 0; };
    Look getLook() const noexcept { return { lookDistance.load (std::memory_order_relaxed), lookFirst.load (std::memory_order_relaxed), lookNotes.load (std::memory_order_relaxed) }; }

    /** How far apart the two takes of a note are (ms) for what it draws: `draw` is between kLeast and kMost, 1 the average. */
    static double distanceMs (double timeMs, double loose, double draw) noexcept;
    static constexpr double kLeast = 0.45, kMost = 2.2;

    /** Message thread. Allocates. */
    void prepare (double sampleRate);
    /** The random numbers start again, too: a bounce repeats exactly. */
    void reset() noexcept;
    /** Every chunk, on or off (the guitar's last moments are there when it comes on). In place, n <= kMaxChunk: the guitar in
        the middle of both channels becomes the first one, the second take the second one. */
    void split (float* const* x, int n, const DoublerParams&) noexcept;
    /** Behind the cab, after split() and with the same n: the takes in x, and what they send to the room, go to their sides. */
    void place (float* const* x, float* const* room, int n) noexcept;
    /** Whether the channels are two takes in this chunk, or still fading between that and the guitar alone. */
    bool hasTwoTakes() const noexcept { return share > 0.0; }
    /** Audio thread, after split(): how far the second take is behind the first now (s). */
    double getDistance() const noexcept { return distance / fs; }

private:
    /** Two integrators (trapezoidal), so its corner can move at any speed: the band around it, or the parts above and below. */
    struct Section
    {
        double g = 0.0, k = 1.0, a1 = 1.0, a2 = 0.0, a3 = 0.0, s1 = 0.0, s2 = 0.0;
        void set (double newG, double damping) noexcept { g = newG; k = damping; a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
        double band (double x) noexcept { double low; return split (x, low); }
        double split (double x, double& low) noexcept
        {
            const double v = x - s2, b = a1 * s1 + a2 * v;
            low = s2 + a2 * s1 + a3 * v;
            s1 = 2.0 * b - s1;
            s2 = 2.0 * low - s2;
            return b;
        }
        void clear() noexcept { s1 = s2 = 0.0; }
        void flush() noexcept { s1 = st::dsp::flushDenormal (s1); s2 = st::dsp::flushDenormal (s2); }
    };

    double fs = 48000.0, ms = 48.0;                     // the rate, and samples in a millisecond
    bool fresh = true, running = false, on = false;
    juce::Random random, drift;                         // for the notes, for what wanders between them

    // the guitar's last moments, and where the second take is read from it: `was` fades out while `fade` runs 0 -> 1
    std::shared_ptr<const SincTable> between;
    std::vector<float> line;
    int mask = 0, newest = 0;
    double distance = 0.0, was = 0.0, next = 0.0, fade = 1.0, fadeStep = 1.0, nextStep = 1.0;
    int nextIn = -1;                                    // samples until it goes to `next`
    double slope = 0.0, bend = 0.0;                     // samples per sample: the note's detuning, and where it is on the way to it

    PickDetector picks;
    int hop = 8, hopLeft = 0;                           // the slow things move every `hop` samples
    double easeBend = 0.0, easeHand = 0.0, easeCorner = 0.0, wanderKeep = 0.0, wanderStep = 0.0, easeWander = 0.0;

    // the second player's hand: phases (allpasses that jump with each pick and wander a little between them), then two bells, a
    // tilt and the level
    static constexpr int kPhasers = 3, kBells = 2;
    struct Place { double hz = 0.0, k = 1.0; };         // hz: log2
    std::array<Section, kPhasers + kBells> sections;
    std::array<Place, kPhasers + kBells> places, wanted;
    struct Wander { double raw = 0.0, first = 0.0, second = 0.0; };
    std::array<Wander, kPhasers> wanders;
    std::array<double, 4> gains {}, gainsWanted {};     // of the bells (minus one, times their damping), the lows, the highs
    double tiltG = 0.0;
    circuit::OnePole tilt;

    // the two sides: 0 = the first take is left, 1 = right
    double side = 0.0, sideStep = 1.0;
    int sideWanted = 0, stays = 0, swapIn = -1;         // how often in a row they have stayed; samples until they change
    std::array<float, kMaxChunk> sides {};

    // the switch: the second take's share of its channel, and how far place() has got
    double share = 0.0, placing = 0.0, switchStep = 1.0;
    st::dsp::LinearSmoother width { 1.0f };
    // The takes without their lows, and the first one's lows: Butterworth filters of the third order. Their two halves add up to
    // the whole both for one sound (as it is, only turned) and for two different ones (as powers), and an ear has both cases.
    std::array<Section, 2> splits;
    std::array<circuit::OnePole, 2> highs;
    circuit::OnePole lows;
    double lowsG = 0.0;
    double opened = -1.0, turned = -1.0, spread = -1.0;         // what the corner and the gains were last worked out for
    double own = 1.0, others = 0.0;                     // of a take on its own side and on the other one

    std::atomic<float> lookDistance { 0.0f };
    std::atomic<int> lookFirst { 0 };
    std::atomic<uint32_t> lookNotes { 0 };

    void start (const DoublerParams&) noexcept;
    void strike (const DoublerParams&) noexcept;
    void move (const DoublerParams&) noexcept;
    double read (double back) const noexcept { return between->read (line, mask, newest - back); }
    double normal() noexcept;
    double normal (double most) noexcept { return juce::jlimit (-most, most, normal()); }
    double drawDistance (const DoublerParams&) noexcept;
    double shortest (const DoublerParams&) const noexcept;
    double longest (const DoublerParams&) const noexcept;
};

} // namespace stg
