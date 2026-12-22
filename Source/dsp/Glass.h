#pragma once
#include "HeadKit.h"
#include "Spring.h"

namespace stg
{

/** Glass's circuit, in volts: a stage, the tone network right behind it, the volume with its Bright switch, a second stage; from
    there the dry sound through a large resistor and the spring tank's side by side into a third stage; the tremolo, a lamp and a
    cell that shades the signal; the phase splitter; and four large tubes with a fixed bias, a stiff supply and feedback round
    the lot, which is why it stays clean so long. */
class GlassCircuit
{
public:
    enum Knob { gain, bright, low, mid, high, reverb, speed, depth, volume };
    static constexpr size_t numKnobs = 9;
    enum Gain { gVolume, gVolumeTop, gVolumePole, gReverb, gTremolo, gOut };
    static constexpr size_t numGains = 6;
    struct Set { std::array<double, numGains> g {}; circuit::ToneStack stack; double speed = 0.0, depth = 0.0, reverb = 0.0; };
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole in, coupleA, volumePot, coupleB, mixPole, coupleC, splitterIn, dc, leakage, transformer;
        std::array<circuit::OnePole, 4> grids;               // what the tubes' own capacitance rounds off in front of each
        circuit::Triode::State one, two, three;
        circuit::ToneStack::State stack;
        circuit::Splitter::State splitter;
        circuit::PushPull::State power;
        circuit::SpeakerLoad::State load;
        circuit::Curve::State plate;
        Spring spring;
        double feedback = 0.0, sag = 0.0;
    };

    void prepare (double fs);
    void restart() noexcept { phase = 0.0; cell = 0.0; }
    void reset (Channel&) const noexcept;
    void knobs (const AmpParams&, std::array<double, numKnobs>&) const noexcept;
    void set (const std::array<double, numKnobs>&, Set&) const noexcept;
    /** The tremolo. */
    bool block (double seconds, Set&) noexcept;
    double tick (Channel&, double x, const Set&) const noexcept;
    void flush (Channel&) const noexcept;

    /** The tremolo's speed (Hz) for its knob. */
    static double tremoloHz (double knob) noexcept { return 2.4 * std::pow (4.0, 0.1 * knob); }

private:
    struct Tubes;
    static const Tubes& sharedTubes();
    const Tubes* tubes = nullptr;
    double fs = 192000.0;
    std::array<circuit::Triode::Rate, 3> rates;
    circuit::PushPull::Rate powerRate;
    circuit::SpeakerLoad cab;
    circuit::Pot mix;
    Spring::Design springs;
    double gGrid = 0.0, gCoupleA = 0.0, gCoupleB = 0.0, gCoupleC = 0.0, gSplitter = 0.0, gDc = 0.0, gLeakage = 0.0, gGrids = 0.0, gTransformer = 0.0, sagRate = 0.0;
    double phase = 0.0, cell = 0.0;                                         // the tremolo: its lamp's turn, what the cell shows
};

/** Glass, the ice-blue head: clean, deep and glittering, with a spring reverb and a tremolo of its own; it breaks up late and
    all at once. Gain is the one volume such an amp has; Bright keeps the top when Gain is low; Low, Mid and High are the
    passive network (the mids are scooped until Mid is turned up); Reverb is how much comes back from the springs; Speed and
    Depth are the tremolo's; Volume is how loud it leaves (6 dB a step), after everything. Power is the engine's switch, standby
    handled here, as in Amp. Owner: `build/amp`. */
class Glass : public circuit::Head<GlassCircuit> {};

} // namespace stg
