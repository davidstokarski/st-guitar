#pragma once
#include "Settings.h"
#include "AmpBlocks.h"

#include <cstring>

namespace stg::circuit
{

/** Two power tubes (or two pairs) pulling against each other through the transformer, driven by a splitter's two plates: each
    side has the coupling cap that charges when its grid is driven past its cathode (the pair then idles colder, which is what
    makes a pushed amp give and come back), and the pair's cathode either holds still (a fixed bias) or follows the current
    (its own bias, softer still). Voltages at the grids, currents as shares of one side's most. */
class PushPull
{
public:
    struct Parts
    {
        double bias = 11.0, cutoff = 19.3;             // volts: the grid below its cathode at rest, and where the current ends
        double follow = 0.0, seconds = 0.0125;         // volts of bias per unit of current (0: fixed), and how fast
        double source = 45.0e3, coupling = 100.0e-9, leak = 220.0e3;
    };
    void make (const Parts& p)
    {
        parts = p;
        // the grid against its cathode: once it conducts, what is in front of it can hardly push it further
        curve.make (-4.0 * p.cutoff, 4.0 * p.cutoff, [&p] (double v)
        {
            const double soft = 0.05 * p.cutoff, held = v - 0.97 * soft * softplus (v / soft);
            return std::pow (juce::jmax (0.0, softplus ((held + p.cutoff) / (0.02 * p.cutoff)) * 0.02), 1.5);
        });
        rest = p.follow > 0.0 ? solveFalling ([this, &p] (double k) { return 2.0 * p.follow * curve.value (-k) - k; }, 0.0, p.cutoff) : p.bias;
        idle = 2.0 * curve.value (-rest);
    }
    struct Rate { double cathode = 0.0, charge = 0.0, recover = 0.0; };
    Rate rateFor (double fs) const noexcept
    {
        return { parts.follow > 0.0 ? 1.0 - std::exp (-1.0 / (parts.seconds * fs)) : 0.0, 1.0 / (parts.source * parts.coupling * fs), 1.0 / (parts.leak * parts.coupling * fs) };
    }
    struct State { double cathode = 0.0, biasA = 0.0, biasB = 0.0, draw = 0.0; Curve::State a, b; };
    void reset (State& s) const noexcept
    {
        s = {};
        s.cathode = rest;
        s.draw = idle;
        curve.reset (s.a, -rest);
        curve.reset (s.b, -rest);
    }
    /** What the two sides send through the transformer, -1 .. 1; s.draw is what they take from the supply together. */
    double run (double a, double b, State& s, const Rate& r) const noexcept
    {
        const double u = a - s.biasA - s.cathode, v = b - s.biasB - s.cathode;
        const double i = curve.run (u, s.a), j = curve.run (v, s.b);
        s.biasA += r.charge * juce::jmax (0.0, u) - r.recover * s.biasA;
        s.biasB += r.charge * juce::jmax (0.0, v) - r.recover * s.biasB;
        s.draw = i + j;
        s.cathode += r.cathode * (parts.follow * s.draw - s.cathode);
        return i - j;
    }
    double idleDraw() const noexcept { return idle; }

private:
    Parts parts;
    Curve curve;
    double rest = 0.0, idle = 0.0;
};

/** The cab as the tubes see it: more voltage where its impedance is higher, at the speakers' resonance and up where the voice
    coils take over. */
struct SpeakerLoad
{
    double coilRise = 3.3, peak = 1.0, gCoil = 0.0, c1 = 0.0, c2 = 0.0, c3 = 0.0;
    void prepare (double coneHz, double q, double conePeak, double coilHz, double rise, double fs) noexcept
    {
        const double w = std::tan (kPi * coneHz / fs);
        c1 = 1.0 / (1.0 + w * (w + 1.0 / q));
        c2 = w * c1;
        c3 = w * c2;
        peak = conePeak / q;
        coilRise = rise;
        gCoil = onePoleGain (coilHz * rise, fs);
    }
    struct State { double a = 0.0, b = 0.0; OnePole coil; };
    double run (double current, State& s) const noexcept
    {
        const double v = current - s.b, band = c1 * s.a + c2 * v, body = s.b + c2 * s.a + c3 * v;
        s.a = 2.0 * band - s.a;
        s.b = 2.0 * body - s.b;
        return s.coil.highShelf (current, gCoil, coilRise) + peak * band;
    }
};

/** What a plate can still swing: straight up to `knee`, then rounding towards `ceiling`. */
inline double rounded (double v, double knee, double ceiling) noexcept
{
    const double a = std::abs (v);
    if (a <= knee) return v;
    const double r = ceiling - knee, z = (a - knee) / r;
    return std::copysign (knee + r * z / std::sqrt (1.0 + z * z), v);
}

//==============================================================================
/** What every head does around its circuit: knobs that ease, everything they set gliding sample by sample, standby's fade, a
    mono guitar worked out once, the extra oversampling inside.

    `Circuit` gives: numKnobs, numGains; struct Channel (with `Inner::State inner`); struct Set { std::array<double, numGains> g;
    ToneStack stack; }; prepare (fs); reset (Channel&); knobs (AmpParams, array&); set (knobs, Set&), what the knobs make of it;
    block (seconds, Set&), called every few samples for what moves by itself (true: it moved); tick (Channel&, x, Set); flush (Channel&). */
template <typename Circuit>
class Head
{
public:
    /** Message thread. `sampleRate` is the oversampled rate; it changes with the oversampling. */
    void prepare (double sampleRate, int)
    {
        fs = inner.prepare (sampleRate);
        circuit.prepare (fs);
        ease = follow (0.025, sampleRate / kBlock);
        blockSeconds = 1.0 / sampleRate;
        standbyStep = (float) (1.0 / (sampleRate * 0.02));
        reset();
    }
    void reset() noexcept
    {
        restart();
        fresh = true;
        silent = false;
    }
    /** In place, two channels, n <= maxBlock samples at the oversampled rate. */
    void process (float* const* x, int n, const AmpParams& p) noexcept
    {
        juce::ScopedNoDenormals noDenormals;
        const float wanted = p.standby ? 0.0f : 1.0f;
        std::array<double, Circuit::numKnobs> target {};
        circuit.knobs (p, target);
        for (size_t i = 0; i < target.size(); ++i) knobs[i].target = juce::jlimit (0.0, 10.0, target[i]);
        if (fresh)
        {
            fresh = false;
            for (auto& k : knobs) k.snap (k.target);
            standbyGain = wanted;
            circuit.set (values(), now);
        }

        // standby: silent once it has faded; the circuit starts afresh when it comes back
        if (standbyGain <= 0.0f && wanted <= 0.0f)
        {
            std::fill_n (x[0], n, 0.0f);
            std::fill_n (x[1], n, 0.0f);
            if (! silent) { restart(); silent = true; }
            lamp.store (0.0f, std::memory_order_relaxed);
            return;
        }
        silent = false;

        if (linked && std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) != 0) { channels[1] = channels[0]; linked = false; }

        for (int start = 0; start < n; start += kBlock)
        {
            const int end = juce::jmin (n, start + kBlock);
            const double inv = 1.0 / (double) (end - start);
            bool moves = false;
            for (auto& k : knobs) moves = k.step (ease) || moves;
            auto to = now;
            if (moves) circuit.set (values(), to);
            const bool alone = circuit.block (blockSeconds * (end - start), to);
            std::array<double, Circuit::numGains> step {};
            ToneStack turn;
            if (moves || alone) for (size_t i = 0; i < step.size(); ++i) step[i] = (to.g[i] - now.g[i]) * inv;
            if (moves) turn = ToneStack::step (now.stack, to.stack, inv);
            for (int i = start; i < end; ++i)
            {
                if (moves || alone) for (size_t k = 0; k < step.size(); ++k) now.g[k] += step[k];
                if (moves) now.stack.add (turn);
                for (int ch = 0; ch < (linked ? 1 : 2); ++ch)
                {
                    auto& c = channels[(size_t) ch];
                    x[ch][i] = settled (inner.run ((double) x[ch][i], c.inner, [this, &c] (double v) { return circuit.tick (c, v, now); }));
                }
                if (linked) x[1][i] = x[0][i];
            }
            now = to;
        }

        if (! juce::exactlyEqual (standbyGain, wanted))
            for (int i = 0; i < n; ++i)
            {
                standbyGain = wanted > standbyGain ? juce::jmin (wanted, standbyGain + standbyStep) : juce::jmax (wanted, standbyGain - standbyStep);
                x[0][i] *= standbyGain;
                x[1][i] *= standbyGain;
            }
        lamp.store (standbyGain, std::memory_order_relaxed);
        for (auto& c : channels) { c.inner.flush(); circuit.flush (c); }
    }
    /** Latency at the oversampled rate (0: a head has none). */
    int latencySamples() const noexcept { return 0; }
    /** The lamp, 0 (standby / dark) .. 1 (playing), eased; for the views. Any thread. */
    float getLamp() const noexcept { return lamp.load (std::memory_order_relaxed); }

private:
    static constexpr int kBlock = 8;
    Circuit circuit;
    std::array<typename Circuit::Channel, 2> channels;
    std::array<Eased, Circuit::numKnobs> knobs;
    typename Circuit::Set now;                          // where the knobs are
    Inner inner;
    double fs = 192000.0, ease = 0.0, blockSeconds = 0.0;
    bool fresh = true, silent = false;
    bool linked = true;                                 // both channels have only ever had the same input: run one, copy it
    float standbyGain = 1.0f, standbyStep = 0.001f;
    std::atomic<float> lamp { 1.0f };

    void restart() noexcept
    {
        circuit.restart();
        for (auto& c : channels) { c = {}; circuit.reset (c); }
        linked = true;
    }
    std::array<double, Circuit::numKnobs> values() const noexcept
    {
        std::array<double, Circuit::numKnobs> v {};
        for (size_t i = 0; i < v.size(); ++i) v[i] = knobs[i].value;
        return v;
    }
};

/** A Volume knob after everything: 6 dB a step, 5 = 1, 0 = silent. */
inline double volumeGain (double knob) noexcept { return knob <= 0.0 ? 0.0 : std::pow (2.0, knob - 5.0) * juce::jmin (1.0, knob); }

} // namespace stg::circuit
