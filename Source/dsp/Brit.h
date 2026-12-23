#pragma once
#include "HeadKit.h"

namespace stg
{

/** The divider in front of the second tube, as it is wired: a resistor with a treble cap across it into the gain pot, and a second,
    larger cap from the pot's top to its wiper. Turned down it lets little but treble through, turned up it is flat. The three
    caps (the grid's own is the third) are solved together, so the pot may move while it plays. */
struct TrebleDivider
{
    double y4 = 0.0, g4 = 0.0, g5 = 0.0, gg = 0.0;
    void prepare (double series, double seriesCap, double potCap, double gridCap, double fs) noexcept
    {
        g4 = 2.0 * seriesCap * fs;
        g5 = 2.0 * potCap * fs;
        gg = 2.0 * gridCap * fs;
        y4 = 1.0 / series + g4;
    }
    struct State
    {
        double a = 0.0, b = 0.0, c = 0.0;
        void flush() noexcept { for (auto* v : { &a, &b, &c }) if (std::abs (*v) < 1.0e-30) *v = 0.0; }
    };
    /** `upper`, `lower`: the conductance of the pot above and below its wiper. */
    double run (double x, double upper, double lower, State& s) const noexcept
    {
        const double ya = upper + g5, yb = lower + gg, i = x * y4 - g4 * s.a + g5 * s.b, k = gg * s.c - g5 * s.b;
        const double wiper = ((y4 + ya) * k + ya * i) / ((y4 + ya) * (ya + yb) - ya * ya), top = (i + ya * wiper) / (y4 + ya);
        s.a = 2.0 * (x - top) - s.a;
        s.b = 2.0 * (top - wiper) - s.b;
        s.c = 2.0 * wiper - s.c;
        return wiper;
    }
};

/** Storm's circuit, in volts: a stage with a small cathode cap, which leaves the lows behind; the gain pot with its two treble
    caps; a stage biased so cold that it cuts one side of the wave off; a divider that is bright too; a third stage whose plate drives
    the tone network through a cathode follower, and that one's grid rounds the other side; the master volume; the phase splitter
    and four pentodes with a fixed bias inside a feedback loop that is loose, and looser still in the highs with Presence. The Low
    input skips the first stage. */
class BritCircuit
{
public:
    enum Knob { input, gain, low, mid, high, presence, master };
    static constexpr size_t numKnobs = 7;
    enum Gain { gInput, gUpper, gLower, gMaster, gMasterPole, gPresence, gPresencePole };
    static constexpr size_t numGains = 7;
    struct Set { std::array<double, numGains> g {}; circuit::ToneStack stack; };
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole in, coupleA, coupleB, second, coupleC, masterPot, dc, leakage, transformer, presence;
        std::array<circuit::OnePole, 3> grids;               // what the tubes' own capacitance rounds off in front of each
        TrebleDivider::State divider;
        circuit::Triode::State one, two, three;
        circuit::Curve::State follower, plate;
        circuit::ToneStack::State stack;
        circuit::Splitter::State splitter;
        circuit::PushPull::State power;
        circuit::SpeakerLoad::State load;
        double feedback = 0.0, sag = 0.0;
    };

    void prepare (double fs);
    void restart() noexcept {}
    void reset (Channel&) const noexcept;
    void knobs (const AmpParams&, std::array<double, numKnobs>&) const noexcept;
    void set (const std::array<double, numKnobs>&, Set&) const noexcept;
    bool block (double, Set&) noexcept { return false; }
    double tick (Channel&, double x, const Set&) const noexcept;
    void flush (Channel&) const noexcept;

    /** The tone network at three knobs (0..10), for tests. */
    static circuit::ToneStack::Analog toneStack (double low, double mid, double high) noexcept;

private:
    struct Tubes;
    static const Tubes& sharedTubes();
    const Tubes* tubes = nullptr;
    double fs = 192000.0;
    std::array<circuit::Triode::Rate, 3> rates;
    circuit::PushPull::Rate powerRate;
    circuit::SpeakerLoad cab;
    TrebleDivider divider;
    circuit::Pot second;
    double gGrid = 0.0, gCouple = 0.0, gCoupleC = 0.0, gDc = 0.0, gLeakage = 0.0, gGrids = 0.0, gTransformer = 0.0, sagRate = 0.0;
};

/** Storm, the violet head: a barking, cutting crunch between Chime and Tight. It answers the pick, cleans up from the guitar's
    volume and takes a pedal in front well. Gain is its preamp volume (bright when it is low), Low, Mid and High the passive tone
    network, Presence opens the power amp's top, and Master is what the power tubes get: up to about the middle it sets the level,
    beyond that they give in, too. Low input: one stage less. Power is the engine's switch, standby handled here, as in Amp.
    (The code and the parameters call it `brit`, whatever its name is on screen.) Owner: `build/amp`. */
class Brit : public circuit::Head<BritCircuit> {};

} // namespace stg
