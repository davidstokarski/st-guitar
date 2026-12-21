#include "Amp.h"

#include <cstring>

namespace stg
{

/*  Tight, stage by stage (our own design; levels in "clip units": a stage bends at about 1):

      in -> High / Low (-6 dB) -> DC block
         -> V1: grid low-pass 16 kHz, x1.6, triode
         -> tight coupling high-pass 100 Hz -> Bright (treble shelf, stronger the lower the Gain) -> Gain (the pre-gain pot)
         -> V2: grid low-pass 10 kHz, cathode shelf (-7 dB below ~110 Hz), x20, triode          (bias shifts with grid current)
         -> coupling 50 Hz -> V3: grid low-pass 7.5 kHz, cathode shelf (-9 dB below ~210 Hz), x12, triode   (Crunch: left out)
         -> coupling 40 Hz -> V4: grid low-pass 6.5 kHz, cathode shelf (-6 dB below ~90 Hz), x10, triode -> plate low-pass 8 kHz
         -> the passive bass / mid / treble stack
         -> Master -> Resonance (low peak at 95 Hz) and Presence (treble shelf), the power amp's feedback taken out where they
            turn it down -> push-pull pentodes (symmetric, harder knee), headroom sagging with the output
         -> output transformer (35 Hz .. 12 kHz) -> out

    Every triode inverts and clips asymmetrically (soft where the grid draws current, harder into cutoff); its grid current
    charges the coupling cap and shifts the bias for a moment. Every curve is antialiased (first-order antiderivative), the
    filters between the stages keep each one from feeding the next with fizz. Knobs ease over ~25 ms; switches crossfade. */

namespace
{
    constexpr int kBlock = 8;                          // knobs ease and coefficients follow per block of this many samples

    constexpr double kV1 = 1.6, kV2 = 20.0, kV3 = 12.0, kV4 = 10.0;           // the stages' gains
    constexpr double kCathode2 = 0.45, kCathode3 = 0.35, kCathode4 = 0.5;      // their low-frequency gain (partly bypassed cathodes)
    constexpr double kPreGainFloor = 3.0e-4;           // what the pre-gain pot passes at 0 (-70 dB: Gain 0 plays clean)
    constexpr double kPreGainTaper = 4.5;              // Gain 2 is about clean, 5 crunch, 7 and up high gain
    constexpr double kBrightHz = 5000.0;               // the bright cap's shelf is full above this
    constexpr double kBiasOnset = 0.15;                // grid current starts here (positive side)
    constexpr double kBiasCharge = 3.0, kBiasRecover = 0.05;                   // per second of excess / seconds
    constexpr double kMasterMax = 4.0;                 // Master 10 drives the power amp well past its knee, 4.5 just into it
    constexpr double kSag = 0.2;                       // the headroom at full output: 1 / (1 + kSag)
    constexpr double kOutput = 0.5;                    // the transformer's output into the cab

    double pregain (double gain) noexcept
    {
        const double g = juce::jlimit (0.0, 1.0, gain / 10.0);
        return kPreGainFloor + (1.0 - kPreGainFloor) * std::pow (g, kPreGainTaper);
    }
}

circuit::ToneStack::Analog Amp::toneStack (float lowKnob, float midKnob, float highKnob) noexcept
{
    return circuit::ToneStack::analog (circuit::audioTaper (highKnob / 10.0, 2.5), midKnob / 10.0, circuit::audioTaper (lowKnob / 10.0, 3.6));
}

void Amp::prepare (double sampleRate, int maxBlock)
{
    fs = sampleRate;
    maxBlockSize = maxBlock;

    triode.pos = { 0.6, 0.0 };                         // grid current: soft from the start
    triode.neg = { 1.3, 0.5 };                         // cutoff: straight longer, then a firmer bend
    pentode.pos = pentode.neg = { 1.0, 0.6 };

    auto g = [this] (double hz) { return circuit::onePoleGain (hz, fs); };
    gDcIn = g (10.0);
    gGrid1 = g (16000.0);
    gTight = g (100.0);
    gBright = g (kBrightHz);
    gGrid2 = g (10000.0);
    gCathode2 = g (250.0);
    gCouple3 = g (50.0);
    gGrid3 = g (7500.0);
    gCathode3 = g (600.0);
    gCouple4 = g (40.0);
    gGrid4 = g (6500.0);
    gCathode4 = g (180.0);
    gPlate4 = g (8000.0);
    gTransformerLow = g (35.0);
    gTransformerHigh = g (12000.0);

    ease = circuit::follow (0.025, fs / kBlock);
    sagAttack = circuit::follow (0.004, fs);
    sagRelease = circuit::follow (0.12, fs);
    biasCharge = kBiasCharge / fs;
    biasRecover = circuit::follow (kBiasRecover, fs);
    standbyStep = 1.0 / (fs * 0.02);
    reset();
}

void Amp::reset() noexcept
{
    for (auto& c : channels)
    {
        c = {};
        for (auto& s : c.stages) s.reset (triode);
        c.power.reset (pentode);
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
}

void Amp::updateStack() noexcept
{
    set.stack.design (toneStack ((float) low.value, (float) mid.value, (float) high.value), fs);
}

void Amp::updateFeedback() noexcept
{
    using st::dsp::SvfMode;
    set.resonance = st::dsp::SvfCoeffs::design (SvfMode::bell, fs, 95.0, 0.9, 0.9 * resonance.value);            // 0 .. +9 dB
    set.presence = st::dsp::SvfCoeffs::design (SvfMode::highShelf, fs, 3000.0, 0.6, 0.9 * presence.value - 1.0);  // -1 .. +8 dB
}

double Amp::tick (Channel& c, double x, const Glide& g) noexcept
{
    double y = c.dcIn.hp (g.input * x, gDcIn);

    // V1, then the tight coupling, Bright and the pre-gain
    y = stage (c, 0, kV1 * c.grid1.lp (y, gGrid1));
    y = g.pre * c.bright.highShelf (c.tight.hp (y, gTight), gBright, g.bright);

    // V2
    y = kV2 * c.cathode2.lowShelf (c.grid2.lp (y, gGrid2), gCathode2, kCathode2);
    const double two = c.couple3.hp (stage (c, 1, y), gCouple3);

    // V3, which Crunch leaves out (keeping the polarity of the full chain)
    y = kV3 * c.cathode3.lowShelf (c.grid3.lp (two, gGrid3), gCathode3, kCathode3);
    const double three = stage (c, 2, y);
    y = three + g.crunch * (-two - three);

    // V4
    y = kV4 * c.cathode4.lowShelf (c.grid4.lp (c.couple4.hp (y, gCouple4), gGrid4), gCathode4, kCathode4);
    y = c.plate4.lp (stage (c, 3, y), gPlate4);

    // tone stack, Master, the power amp's feedback shaping, the power tubes with their sagging supply
    y = g.master * g.stack.run (y, c.stack);
    y = c.presence.run (c.resonance.run (y, g.resonance), g.presence);
    const double headroom = 1.0 / (1.0 + kSag * c.sag);
    const double out = headroom * c.power.run (y / headroom, pentode);
    const double level = std::abs (out);
    c.sag += (level > c.sag ? sagAttack : sagRelease) * (level - c.sag);

    return kOutput * c.transformerHigh.lp (c.transformerLow.hp (out, gTransformerLow), gTransformerHigh);
}

double Amp::stage (Channel& c, int index, double u) noexcept
{
    auto& bias = c.bias[(size_t) index];
    const double v = u + bias;
    const double y = c.stages[(size_t) index].run (v, triode);
    // grid current charges the coupling cap: the bias moves toward cutoff, then the grid leak lets it back
    bias -= biasRecover * bias + biasCharge * juce::jmax (0.0, v - kBiasOnset);
    return -y;                                          // a triode inverts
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
        updateFeedback();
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
        bool gains = false, tone = false, feedback = false;
        for (auto* e : { &gain, &master, &input, &bright, &crunch }) gains = e->step (ease) || gains;
        for (auto* e : { &low, &mid, &high }) tone = e->step (ease) || tone;
        for (auto* e : { &presence, &resonance }) feedback = e->step (ease) || feedback;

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
        }
        if (tone)
        {
            updateStack();
            step.stack = circuit::ToneStack::step (now.stack, set.stack, inv);
        }
        if (feedback)
        {
            updateFeedback();
            step.resonance = circuit::svfStep (now.resonance, set.resonance, inv);
            step.presence = circuit::svfStep (now.presence, set.presence, inv);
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
            }
            if (tone) now.stack.add (step.stack);
            if (feedback)
            {
                circuit::svfAdd (now.resonance, step.resonance);
                circuit::svfAdd (now.presence, step.presence);
            }
            if (linked)
            {
                x[0][i] = x[1][i] = (float) tick (channels[0], (double) x[0][i], now);
            }
            else
            {
                const double left = tick (channels[0], (double) x[0][i], now);   // the two chains overlap in the processor
                const double right = tick (channels[1], (double) x[1][i], now);
                x[0][i] = (float) left;
                x[1][i] = (float) right;
            }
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
        for (auto* f : { &c.dcIn, &c.grid1, &c.tight, &c.bright, &c.grid2, &c.cathode2, &c.couple3, &c.grid3, &c.cathode3, &c.couple4,
                         &c.grid4, &c.cathode4, &c.plate4, &c.transformerLow, &c.transformerHigh })
            f->flush();
        c.stack.flush();
        c.resonance.flush();
        c.presence.flush();
        for (auto& b : c.bias) if (std::abs (b) < 1.0e-30) b = 0.0;
        if (c.sag < 1.0e-30) c.sag = 0.0;
    }
}

} // namespace stg
