#pragma once
#include "HeadKit.h"
#include "Spring.h"

namespace stg
{

/** Glass's circuit. A stage that clips only when it is hit hard; the passive tone network right behind it, with the source it
    is driven by and the load it sees; the volume with its Bright switch; and a second stage, the one that gives first: softly to
    one side, all at once to the other. Behind it the springs join the dry sound, and the tremolo, a lamp and a cell, shades both.
    The power amp stays clean for long: its tubes round what is louder than they like, the speaker answers with more voltage where
    its impedance is high, and the plates end it, holding the speaker's own resonance with them. Levels: 1 is full scale at the
    input; behind the volume, what the second stage's grid takes; in the power amp, what the plates can swing. */
class GlassCircuit
{
public:
    enum Knob { gain, bright, low, mid, high, reverb, speed, depth, volume };
    static constexpr size_t numKnobs = 9;
    enum Gain { gVolume, gVolumeTop, gVolumePole, gBelow, gReverb, gTremolo, gOut };
    static constexpr size_t numGains = 7;
    struct Set { std::array<double, numGains> g {}; circuit::ToneStack stack; double speed = 0.0, depth = 0.0; };
    /** The output transformer's bottom end: a corner of the second order that may ring a little (`damping` below 1.41). */
    struct Corner
    {
        double damping = 1.0, first = 0.0, second = 0.0, third = 0.0;
        void prepare (double hz, double loss, double rate) noexcept
        {
            const double w = std::tan (circuit::kPi * hz / rate);
            damping = loss;
            first = 1.0 / (1.0 + w * (w + damping));
            second = w * first;
            third = w * second;
        }
        struct State
        {
            double a = 0.0, b = 0.0;
            double hp (double x, const Corner& k) noexcept
            {
                const double v = x - b, band = k.first * a + k.second * v, body = b + k.second * a + k.third * v;
                a = 2.0 * band - a;
                b = 2.0 * body - b;
                return x - k.damping * band - body;
            }
        };
    };
    /** The speaker as the tubes see it, with the plates' limit across it: what they can't swing they take from the speaker's
        current, and its cone, held that much more firmly, doesn't ring on behind the clipped sound. */
    struct Output
    {
        circuit::SpeakerLoad load;
        double direct = 1.0, coil = 0.0;                     // the voltage a sample's current gives at once; what the coil's state takes off it
        double grip = 1.0;                                   // how much more firmly than the coil the cone is held
        void prepare (const circuit::SpeakerLoad& impedance, double coneGrip) noexcept
        {
            load = impedance;
            grip = coneGrip;
            direct = load.coilRise - (load.coilRise - 1.0) * load.gCoil + load.peak * load.c2;
            coil = (load.coilRise - 1.0) * (1.0 - load.gCoil);
        }
        struct State { circuit::SpeakerLoad::State load; circuit::Curve::State plates; };
        double run (double current, const circuit::Curve& plates, State& s) const noexcept
        {
            auto& l = s.load;
            const double free = direct * current - coil * l.coil.s + load.peak * (load.c1 * l.a - load.c2 * l.b);
            const double before = s.plates.x, v = plates.run (free, s.plates);
            const double taken = (0.5 * (free + before) - v) / direct;               // the curve averages over a sample: so does this
            l.coil.lp (current - taken, load.gCoil);
            const double push = current - grip * taken - l.b, band = load.c1 * l.a + load.c2 * push, body = l.b + load.c2 * l.a + load.c3 * push;
            l.a = 2.0 * band - l.a;
            l.b = 2.0 * body - l.b;
            return v;
        }
    };
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole in, bodyIn, bodyOut, coupleA, below, volumePot, cathode, air, coupleB;       // up to the second stage
        circuit::OnePole coupleC, presence, grids, coupleD, top, cabinet, leakage;                    // and from there out
        circuit::Curve::State one, two, power;
        circuit::ToneStack::State stack;
        Corner::State core;
        Output::State out;
        Spring spring;
        double bias = 0.0;                                   // how far the first stage has drifted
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
    /** A shelf made of one pole: what it lifts its end of the spectrum by. */
    struct Shelf { double g = 0.0, gain = 1.0; };
    double fs = 192000.0;
    Shelf bodyIn, bodyOut, cathode, air, presence, top;
    Corner core;
    Output speaker;
    Spring::Design springs;
    double gIn = 0.0, gCoupleA = 0.0, gBelowHz = 0.0, gCoupleB = 0.0, gCoupleC = 0.0, gGrids = 0.0, gCoupleD = 0.0, gCabinet = 0.0, gLeakage = 0.0;
    double charge = 0.0, recover = 0.0;                                     // the first stage's drift, per sample
    double phase = 0.0, cell = 0.0;                                         // the tremolo: its lamp's turn, what the cell shows
};

/** Glass, the ice-blue head: clean, deep and glittering, with a spring reverb and a tremolo of its own; it breaks up late and
    all at once. Gain is the one volume such an amp has; Bright keeps the top when Gain is low; Low, Mid and High are the
    passive network (the mids are scooped until Mid is turned up, and some of the top comes with them); Reverb is how much comes
    back from the springs; Speed and Depth are the tremolo's; Volume is how loud it leaves (6 dB a step), after everything.
    Power is the engine's switch, standby handled here, as in Amp. */
class Glass : public circuit::Head<GlassCircuit> {};

} // namespace stg
