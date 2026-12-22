#pragma once
#include "HeadKit.h"

namespace stg
{

/** Chime's circuit, in volts: two channels played together. Normal is one stage and its volume; Brilliant is a stage, a volume
    that stays bright when it is turned down, a second stage and a bass and treble network that scoops little and rings on top.
    Both meet at the phase splitter; Cut takes the top off between its two plates. Four small power tubes, biased by their own
    current and with no feedback around them, drive the cab: they give early, and the cab's impedance stays in the sound. */
class ChimeCircuit
{
public:
    enum Knob { normal, brilliant, low, high, cut, volume };
    static constexpr size_t numKnobs = 6;
    enum Gain { gNormal, gNormalPole, gBrilliant, gBrilliantTop, gBrilliantPole, gCutPole, gCutTop, gVolume };
    static constexpr size_t numGains = 8;
    struct Set { std::array<double, numGains> g {}; circuit::ToneStack stack; };
    struct Channel
    {
        circuit::Inner::State inner;
        circuit::OnePole in, coupleA, coupleB, normalPot, brilliantPot, coupleMix, cutPole, dc, leakage;
        std::array<circuit::OnePole, 3> grids;               // what the tubes' own capacitance rounds off in front of each
        circuit::Triode::State normalStage, brilliantStage, second;
        circuit::ToneStack::State stack;
        circuit::Splitter::State splitter;
        circuit::PushPull::State power;
        circuit::SpeakerLoad::State load;
        circuit::Curve::State plate;
        double sag = 0.0;
    };

    void prepare (double fs);
    void restart() noexcept {}
    void reset (Channel&) const noexcept;
    void knobs (const AmpParams&, std::array<double, numKnobs>&) const noexcept;
    void set (const std::array<double, numKnobs>&, Set&) const noexcept;
    bool block (double, Set&) noexcept { return false; }
    double tick (Channel&, double x, const Set&) const noexcept;
    void flush (Channel&) const noexcept;

private:
    struct Tubes;
    static const Tubes& sharedTubes();
    const Tubes* tubes = nullptr;
    double fs = 192000.0;
    circuit::Triode::Rate firstRate, secondRate;
    circuit::PushPull::Rate powerRate;
    circuit::SpeakerLoad cab;
    double gGrid = 0.0, gCoupleA = 0.0, gCoupleB = 0.0, gMix = 0.0, gDc = 0.0, gLeakage = 0.0, gGrids = 0.0, sagRate = 0.0;
};

/** Chime, the copper head: bright, open and quick to answer; clean when it is played softly, singing when it is pushed. Normal
    and Brilliant are its two channels' volumes, Low and High the Brilliant channel's tone, Cut darkens the power amp (0 = open),
    Volume is how loud it leaves (6 dB a step), after everything. Power is the engine's switch, standby handled here, as in Amp.
    Owner: `build/amp`. */
class Chime : public circuit::Head<ChimeCircuit> {};

} // namespace stg
