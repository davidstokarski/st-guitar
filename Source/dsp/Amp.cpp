#include "Amp.h"

#include <cstring>

namespace stg
{

/*  Tight, stage by stage, in volts:

      in -> High / Low (-6 dB) -> V1 -> tight coupling (130 Hz) -> Bright -> Gain
         -> V2 -> V3, the cold one: 33k under its cathode leave it almost shut, so it cuts one half of the wave off early and
                  lets the other through
         -> V4                                                        (Crunch: V3 and V4 left out)
         -> a loss of 24 dB -> V5 -> the passive bass / mid / treble stack -> Master
         -> the power amp's loop: (in - feedback) -> phase splitter and four tubes in push-pull, idling cold
                                  -> the cab's impedance: its resonance near 100 Hz, the voice coils' rise from 1 kHz
                                  -> the plates' own limit -> the transformer's leakage -> out
                                  -> back through Presence (less feedback in the highs) and Resonance (less in the lows)
         -> transformer -> out

    Between two stages stand a coupling cap, a divider and the next grid with its capacitance: a low-pass each. That is why
    so much gain doesn't hiss: every stage clips what the one before it has already rounded. The power amp behaves by itself
    as its loop does: while it is clean the feedback holds the speaker, when it clips the hold is gone. The whole amp runs at
    176 kHz or more inside, its curves antialiased. Knobs ease over ~25 ms; switches crossfade. */

namespace
{
    constexpr int kBlock = 8;                          // knobs ease and coefficients follow per block of this many samples

    constexpr double kPreGainFloor = 3.0e-4;           // what the pre-gain pot passes at 0 (-70 dB: Gain 0 plays clean)
    constexpr double kPreGainTaper = 5.0;              // Gain 2 is about clean, 5 crunch, 7 and up high gain
    constexpr double kBrightHz = 3800.0;               // the bright cap's shelf is full above this

    /** What stands in front of each stage: the share of the last plate's voltage that gets through, the coupling cap's
        corner, the low-pass its grid makes with the resistance in front of it. */
    struct Coupling { double share, lowHz, highHz; };
    constexpr std::array<Coupling, 5> kCouplings { { { 1.0, 7.0, 12000.0 },
                                                     { 0.68, 26.0, 5000.0 },
                                                     { 0.48, 25.0, 10800.0 },
                                                     { 0.72, 50.0, 4900.0 },
                                                     { 0.064, 14.0, 5600.0 } } };

    constexpr double kLowTaper = 1.65, kHighTaper = 0.86;                       // how the Low and High pots open; Mid is linear
    constexpr double kMasterMax = 0.0227;              // what Master 10 passes on of the stack's volts, in the power amp's units
    constexpr double kPlateHz = 9000.0, kSplitterHz = 7000.0;                   // the last plate with its cap; Master's pot into the splitter
    constexpr double kFeedback = 1.1;                  // of the output comes back into the loop. Times the coils' rise and the
                                                       // leakage's corner it has to stay under about 37 kHz, or the loop
                                                       // whistles at Presence 0
    constexpr double kConeHz = 102.0, kConeQ = 3.0, kConePeak = 3.0;           // the cab's impedance around its resonance: 1 + this
    constexpr double kCoilHz = 1130.0, kCoilRise = 3.3;                        // and where the voice coils' inductance takes over
    constexpr double kLeakageHz = 9200.0;
    constexpr double kSag = 0.25;                      // the headroom at full output: 1 / (1 + kSag)
    constexpr double kOutput = 0.58;                   // the transformer's output into the cab

    double pregain (double gain) noexcept
    {
        const double g = juce::jlimit (0.0, 1.0, gain / 10.0);
        return kPreGainFloor + (1.0 - kPreGainFloor) * std::pow (g, kPreGainTaper);
    }
}

struct Amp::Tubes
{
    std::array<circuit::Triode, numStages> stages;
    circuit::Curve push, plate;                         // the power tubes against their grids; what their plates can swing
    Tubes()
    {
        //              supply  plate    load     cathode bypass    source   coupling leak    divider
        stages[0].make ({ 320.0, 100.0e3, 700.0e3, 2.2e3,  1.0e-6,   68.0e3,  22.0e-9, 1.0e6,  1.0 });
        stages[1].make ({ 320.0, 100.0e3, 900.0e3, 1.8e3,  0.1e-6,   220.0e3, 4.7e-9,  1.47e6, 0.68 });
        stages[2].make ({ 320.0, 100.0e3, 700.0e3, 33.0e3, 0.0,      235.0e3, 22.0e-9, 940.0e3, 0.48 });
        stages[3].make ({ 320.0, 100.0e3, 500.0e3, 1.8e3,  0.42e-6,  330.0e3, 22.0e-9, 1.4e6,  0.72 });
        stages[4].make ({ 320.0, 100.0e3, 150.0e3, 1.8e3,  2.7e-6,   33.0e3,  22.0e-9, 500.0e3, 0.064 });

        // two pairs of power tubes, each drawing current for its half and, idling cold, only a little around the middle
        auto pair = [] (double v)
        {
            constexpr double idle = 0.04, soft = 0.05;
            const double z = (v + idle) / soft;
            return std::pow (z > 30.0 ? v + idle : soft * std::log1p (std::exp (z)), 1.35);
        };
        // their grids can't be driven past the cathode for long
        auto held = [] (double v)
        {
            constexpr double knee = 0.75, ceiling = 1.15;
            const double a = std::abs (v);
            if (a <= knee) return v;
            const double r = ceiling - knee, z = (a - knee) / r;
            return std::copysign (knee + r * z / std::sqrt (1.0 + z * z), v);
        };
        const double unit = 1.0 / (pair (1.0) - pair (-1.0));
        push.make (-4.0, 4.0, [&] (double v) { const double g = held (v); return unit * (pair (g) - pair (-g)); });
        plate.make (-6.0, 6.0, [] (double v)
        {
            constexpr double knee = 0.8, ceiling = 1.35;
            const double a = std::abs (v);
            if (a <= knee) return v;
            const double r = ceiling - knee, z = (a - knee) / r;
            return std::copysign (knee + r * z / std::sqrt (1.0 + z * z), v);
        });
    }
};

const Amp::Tubes& Amp::sharedTubes()
{
    static const Tubes tubes;                           // first asked for in prepare(), on the message thread
    return tubes;
}

circuit::ToneStack::Analog Amp::toneStack (float lowKnob, float midKnob, float highKnob) noexcept
{
    return circuit::ToneStack::analog (circuit::audioTaper (highKnob / 10.0, kHighTaper), midKnob / 10.0, circuit::audioTaper (lowKnob / 10.0, kLowTaper));
}

void Amp::prepare (double sampleRate, int)
{
    tubes = &sharedTubes();
    fs = inner.prepare (sampleRate);
    for (size_t i = 0; i < (size_t) numStages; ++i)
    {
        stageRates[i] = tubes->stages[i].rateFor (fs);
        gCouple[i] = circuit::onePoleGain (kCouplings[i].lowHz, fs);
        gGrid[i] = circuit::onePoleGain (kCouplings[i].highHz, fs);
    }
    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gTight = g (130.0);
    gBright = g (kBrightHz);
    gCoil = g (kCoilHz * kCoilRise);
    gLeakage = g (kLeakageHz);
    gFeedbackHigh = g (1900.0);
    gFeedbackLow = g (250.0);
    gPlate = g (kPlateHz);
    gSplitter = g (kSplitterHz);
    gTransformer = g (14000.0);
    gDcOut = g (28.0);
    const double w = std::tan (circuit::kPi * kConeHz / fs);
    cone1 = 1.0 / (1.0 + w * (w + 1.0 / kConeQ));
    cone2 = w * cone1;
    cone3 = w * cone2;

    ease = circuit::follow (0.025, sampleRate / kBlock);
    sagAttack = circuit::follow (0.015, fs);
    sagRelease = circuit::follow (0.15, fs);
    standbyStep = 1.0 / (sampleRate * 0.02);
    reset();
}

void Amp::reset() noexcept
{
    for (auto& c : channels)
    {
        c = {};
        if (tubes == nullptr) continue;
        for (size_t i = 0; i < (size_t) numStages; ++i) tubes->stages[i].reset (c.stages[i]);
        tubes->push.reset (c.push);
        tubes->plate.reset (c.plate);
    }
    fresh = true;
    silent = false;
    linked = true;
}

//==============================================================================
void Amp::updateGains() noexcept
{
    set.input = 1.0 - 0.5 * input.value;
    set.pre = pregain (gain.value);
    const double g = juce::jlimit (0.0, 1.0, gain.value / 10.0);
    set.bright = std::pow (10.0, bright.value * (3.0 + 12.0 * std::pow (1.0 - g, 1.5)) / 20.0);   // +15 dB at Gain 0 .. +3 dB at 10
    set.crunch = crunch.value;
    const double m = master.value / 10.0;
    set.master = kMasterMax * m * m;
    set.presence = std::pow (1.0 - 0.09 * presence.value, 2.5);         // what is left of the feedback in the highs,
    set.resonance = std::pow (1.0 - 0.097 * resonance.value, 2.4);       // and in the lows
}

void Amp::updateStack() noexcept
{
    set.stack.design (toneStack ((float) low.value, (float) mid.value, (float) high.value), fs);
}

double Amp::stage (Channel& c, int index, double v) const noexcept
{
    const auto i = (size_t) index;
    v = c.grid[i].lp (c.couple[i].hp (kCouplings[i].share * v, gCouple[i]), gGrid[i]);
    return tubes->stages[i].run (v, c.stages[i], stageRates[i]);
}

double Amp::power (Channel& c, double v, const Glide& g) const noexcept
{
    const double headroom = 1.0 / (1.0 + kSag * c.sag);
    // the splitter and the tubes give a current ...
    const double current = tubes->push.run (((1.0 + kFeedback) * v - c.feedback) / headroom, c.push);
    // ... into the cab: more voltage where its impedance is higher
    const double v3 = current - c.cone2, band = cone1 * c.cone1 + cone2 * v3, body = c.cone2 + cone2 * c.cone1 + cone3 * v3;
    c.cone1 = 2.0 * band - c.cone1;
    c.cone2 = 2.0 * body - c.cone2;
    const double load = c.coil.highShelf (current, gCoil, kCoilRise) + kConePeak / kConeQ * band;
    const double out = headroom * c.leakage.lp (tubes->plate.run (load, c.plate), gLeakage);

    // back into the splitter; what Presence and Resonance take out of it, the tubes give in full
    const double lows = c.feedbackLow.lowShelf (out, gFeedbackLow, g.resonance);
    c.feedback = kFeedback * c.feedbackHigh.highShelf (lows, gFeedbackHigh, g.presence);
    const double level = std::abs (out);
    c.sag += (level > c.sag ? sagAttack : sagRelease) * (level - c.sag);
    return out;
}

double Amp::tick (Channel& c, double x, const Glide& g) const noexcept
{
    double v = stage (c, 0, g.input * circuit::kFullScaleVolts * x);
    v = g.pre * c.bright.highShelf (c.tight.hp (v, gTight), gBright, g.bright);
    const double two = stage (c, 1, v);
    double four = 0.0;
    if (g.crunch < 1.0) four = stage (c, 3, stage (c, 2, two));
    v = stage (c, 4, four + g.crunch * (two - four));

    v = power (c, c.splitter.lp (g.master * g.stack.run (c.plateTop.lp (v, gPlate), c.stack), gSplitter), g);
    return kOutput * c.transformer.lp (c.dcOut.hp (v, gDcOut), gTransformer);
}

void Amp::process (float* const* x, int n, const AmpParams& p) noexcept
{
    juce::ScopedNoDenormals noDenormals;
    const float wanted = p.standby ? 0.0f : 1.0f;

    gain.target = juce::jlimit (0.0, 10.0, (double) p.gain);
    low.target = juce::jlimit (0.0, 10.0, (double) p.low);
    mid.target = juce::jlimit (0.0, 10.0, (double) p.mid);
    high.target = juce::jlimit (0.0, 10.0, (double) p.high);
    presence.target = juce::jlimit (0.0, 10.0, (double) p.presence);
    resonance.target = juce::jlimit (0.0, 10.0, (double) p.resonance);
    master.target = juce::jlimit (0.0, 10.0, (double) p.master);
    input.target = p.input == AmpInput::low ? 1.0 : 0.0;
    bright.target = p.bright ? 1.0 : 0.0;
    crunch.target = p.crunch ? 1.0 : 0.0;

    if (fresh)
    {
        fresh = false;
        for (auto* e : { &gain, &low, &mid, &high, &presence, &resonance, &master, &input, &bright, &crunch }) e->snap (e->target);
        standbyGain = wanted;
        updateGains();
        updateStack();
    }

    // standby: silent once it has faded; the circuit starts afresh when it comes back
    if (silent || (standbyGain <= 0.0f && wanted <= 0.0f))
    {
        if (wanted <= 0.0f)
        {
            std::fill_n (x[0], n, 0.0f);
            std::fill_n (x[1], n, 0.0f);
            if (! silent) { reset(); fresh = false; silent = true; }
            lamp.store (0.0f, std::memory_order_relaxed);
            return;
        }
        silent = false;
    }

    // a mono guitar comes in as two equal channels: then one runs and the other is a copy (bit for bit what it would be)
    if (linked && std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) != 0)
    {
        channels[1] = channels[0];
        linked = false;
    }

    for (int start = 0; start < n; start += kBlock)
    {
        const int end = juce::jmin (n, start + kBlock);
        const double inv = 1.0 / (double) (end - start);
        bool gains = false, tone = false;
        for (auto* e : { &gain, &master, &input, &bright, &crunch, &presence, &resonance }) gains = e->step (ease) || gains;
        for (auto* e : { &low, &mid, &high }) tone = e->step (ease) || tone;

        // everything the knobs set glides sample by sample from where the last block left it (a step per block would buzz)
        Glide now = set, step;
        if (gains)
        {
            updateGains();
            step.input = (set.input - now.input) * inv;
            step.pre = (set.pre - now.pre) * inv;
            step.bright = (set.bright - now.bright) * inv;
            step.crunch = (set.crunch - now.crunch) * inv;
            step.master = (set.master - now.master) * inv;
            step.presence = (set.presence - now.presence) * inv;
            step.resonance = (set.resonance - now.resonance) * inv;
        }
        if (tone)
        {
            updateStack();
            step.stack = circuit::ToneStack::step (now.stack, set.stack, inv);
        }
        for (int i = start; i < end; ++i)
        {
            if (gains)
            {
                now.input += step.input;
                now.pre += step.pre;
                now.bright += step.bright;
                now.crunch += step.crunch;
                now.master += step.master;
                now.presence += step.presence;
                now.resonance += step.resonance;
            }
            if (tone) now.stack.add (step.stack);
            for (int ch = 0; ch < (linked ? 1 : 2); ++ch)
            {
                auto& c = channels[(size_t) ch];
                x[ch][i] = circuit::settled (inner.run ((double) x[ch][i], c.inner, [this, &c, &now] (double v) { return tick (c, v, now); }));
            }
            if (linked) x[1][i] = x[0][i];
        }
    }

    // standby fades
    if (! juce::exactlyEqual (standbyGain, wanted))
    {
        const float step = (float) standbyStep;
        for (int i = 0; i < n; ++i)
        {
            standbyGain = wanted > standbyGain ? juce::jmin (wanted, standbyGain + step) : juce::jmax (wanted, standbyGain - step);
            x[0][i] *= standbyGain;
            x[1][i] *= standbyGain;
        }
    }
    else if (standbyGain <= 0.0f)
    {
        std::fill_n (x[0], n, 0.0f);
        std::fill_n (x[1], n, 0.0f);
    }
    lamp.store (standbyGain, std::memory_order_relaxed);

    for (auto& c : channels)
    {
        c.inner.flush();
        for (auto* f : { &c.tight, &c.bright, &c.plateTop, &c.splitter, &c.dcOut, &c.transformer, &c.coil, &c.leakage, &c.feedbackHigh, &c.feedbackLow }) f->flush();
        for (auto& f : c.couple) f.flush();
        for (auto& f : c.grid) f.flush();
        c.stack.flush();
        for (auto* v : { &c.cone1, &c.cone2, &c.feedback, &c.sag }) if (std::abs (*v) < 1.0e-30) *v = 0.0;
    }
}

} // namespace stg
