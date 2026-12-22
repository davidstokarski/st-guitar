#include "Harness.h"
#include "Guitar.h"
#include <dsp/Rack.h>
#include <dsp/Gate.h>
#include <dsp/Doubler.h>
#include <dsp/Tuner.h>
#include <map>

// The gate, the doubler, the tuner and the units of the rack, measured: what they do to a guitar, to tones and to abuse.
// Every number here is one the interface shows, docs/SPEC.md promises, or a player would hear. Much of it as ST AG measures
// the effects these come from.
namespace
{
using namespace stg;
using namespace st::dsp;
using stg::Reverb;                       // not the shell's, which it is made from
using stg::Delay;
using stg::Compressor;
using stg::Gate;
using stg::Doubler;
using stg::Tuner;
using test::check;
using Buf = juce::AudioBuffer<float>;

juce::String num (double v, int places = 2) { return juce::String (v, places); }
constexpr double fs = 48000.0;
const char* roomNames[] { "Room", "Hall", "Plate" };

//==============================================================================
// Sounds
//==============================================================================
Buf strummed (double rate, double seconds, float noiseDb = -72.0f)
{
    TestGuitar g (11, noiseDb);
    Buf b (2, (int) (rate * seconds));
    g.render (b, rate);
    return b;
}

Buf silence (double rate, double seconds) { Buf b (2, (int) (rate * seconds)); b.clear(); return b; }

Buf tone (double rate, double seconds, double hz, float peakDb)
{
    Buf b (2, (int) (rate * seconds));
    const double a = dbToGain (peakDb);
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto v = (float) (a * std::sin (kTwoPi * hz * i / rate));
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

/** A chord that is strummed every `every` seconds and rings out, from damped partials: the same at every sample rate. */
Buf chord (double rate, double seconds, double first, double every, double ring = 1.0)
{
    static constexpr int notes[4][6] { { 40, 47, 52, 56, 59, 64 }, { 45, 45, 52, 57, 61, 64 }, { 38, 45, 50, 57, 62, 66 }, { 43, 47, 50, 55, 59, 67 } };
    Buf b (2, (int) (rate * seconds));
    b.clear();
    int count = 0;
    for (double at = first; at < seconds; at += every, ++count)
        for (int s = 0; s < 6; ++s)
            for (int k = 1; k < 30; ++k)
            {
                const double hz = 440.0 * std::exp2 ((notes[count % 4][s] - 69) / 12.0) * k * std::sqrt (1.0 + 0.00006 * k * k);
                if (hz > 9000.0) break;
                const double t60 = ring * 5.0 / (1.0 + 0.25 * k), level = 0.07 / k * std::abs (std::sin (k * 0.4)), start = at + 0.012 * s;
                const double r = std::exp (-6.9078 / (t60 * rate)), w = kTwoPi * hz / rate, phase = 0.7 * k + s;
                const int from = (int) std::ceil (start * rate), to = juce::jmin (b.getNumSamples(), from + (int) (1.4 * t60 * rate));
                const double t0 = from / rate - start;
                std::complex<double> z = std::polar (level, phase + kTwoPi * hz * t0);
                const std::complex<double> turn = std::polar (r, w);
                for (int i = from; i < to; ++i)
                {
                    const double in = juce::jmin (1.0, (i / rate - start) * 1500.0);
                    b.addSample (0, i, (float) (in * z.imag()));
                    z *= turn;
                }
            }
    b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    return b;
}

Buf noise (double rate, double seconds, float peakDb, int seed = 7)
{
    juce::Random r (seed);
    Buf b (2, (int) (rate * seconds));
    const float a = dbToGain (peakDb);
    for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, a * (r.nextFloat() * 2.0f - 1.0f));
    return b;
}

void add (Buf& to, const Buf& b, float gain = 1.0f) { for (int c = 0; c < 2; ++c) to.addFrom (c, 0, b, c, 0, juce::jmin (to.getNumSamples(), b.getNumSamples()), gain); }

Buf both (const std::vector<float>& x)
{
    Buf b (2, (int) x.size());
    for (int c = 0; c < 2; ++c) std::copy (x.begin(), x.end(), b.getWritePointer (c));
    return b;
}

/** Plucked stiff strings with decaying partials (and a pickup's colour): what the tuner has to read. */
struct PickupGuitar
{
    double rate;
    std::vector<float> clean;
    juce::Random rng { 5 };
    double inharmonicity = 6.0e-5;
    PickupGuitar (double sampleRate, double seconds) : rate (sampleRate), clean ((size_t) (sampleRate * seconds), 0.0f) {}

    void pluck (double at, double hz, double strength, double seconds = 3.0, double position = 0.18)
    {
        const auto start = (size_t) (at * rate);
        for (int n = 1; n <= 90; ++n)
        {
            const double f = hz * n * std::sqrt (1.0 + inharmonicity * n * n);
            if (f > juce::jmin (14000.0, rate * 0.45)) break;
            const double soft = 1.0 / (1.0 + std::pow (f / (4000.0 + 12000.0 * strength), 2.0));
            const double a = strength * 0.5 * std::sin (kPi * n * position) / std::pow (n, 0.55) * soft;
            const double t60 = seconds / (1.0 + std::pow (f / 2200.0, 1.1));
            const auto turn = std::polar (std::pow (0.001, 1.0 / (t60 * rate)), kTwoPi * f / rate);
            std::complex<double> z = a * std::polar (1.0, rng.nextDouble() * 0.6 - 1.5);
            for (size_t i = start; i < clean.size(); ++i)
            {
                const double in = juce::jmin (1.0, (double) (i - start) / (0.0008 * rate));
                clean[i] += (float) (z.real() * in);
                z *= turn;
                if (std::norm (z) < 1.0e-14) break;
            }
        }
    }
    Buf sound (double hissDb = -80.0)
    {
        Biquad a;
        a.prepare (1);
        a.setParameters (BiquadType::peak, rate, 1900.0, 0.9, 5.0);
        std::vector<float> y (clean.size());
        const float hiss = (float) std::pow (10.0, hissDb / 20.0);
        for (size_t i = 0; i < y.size(); ++i) y[i] = a.processSample (0, clean[i]) + hiss * (rng.nextFloat() * 2.0f - 1.0f);
        return both (y);
    }
};

//==============================================================================
// Measures
//==============================================================================
/** Runs a sound through something, in chunks like the engine does. */
template <class F> Buf through (const Buf& in, F&& effect, int chunk = kMaxChunk)
{
    Buf out;
    out.makeCopyOf (in);
    for (int s = 0; s < in.getNumSamples(); s += chunk)
    {
        const int n = juce::jmin (chunk, in.getNumSamples() - s);
        float* x[2] { out.getWritePointer (0, s), out.getWritePointer (1, s) };
        effect (x, n, s);
    }
    return out;
}

float level (const Buf& b, int c, double from, double to, double rate)
{
    const int a = (int) (from * rate), e = juce::jmin (b.getNumSamples(), (int) (to * rate));
    return e > a ? gainToDb (b.getRMSLevel (c, a, e - a)) : kMinusInfDb;
}

Buf banded (const Buf& in, double rate, double low, double high)
{
    Buf b;
    b.makeCopyOf (in);
    for (int k = 0; k < 2; ++k)
    {
        Biquad l, h;
        l.prepare (2);
        h.prepare (2);
        if (low > 0.0)          { l.setParameters (BiquadType::highPass, rate, low, k == 0 ? 0.541 : 1.307); l.process (b, b.getNumSamples()); }
        if (high < 0.45 * rate) { h.setParameters (BiquadType::lowPass, rate, high, k == 0 ? 0.541 : 1.307); h.process (b, b.getNumSamples()); }
    }
    return b;
}

bool same (const Buf& a, const Buf& b, int from, int to)
{
    for (int c = 0; c < 2; ++c) for (int i = from; i < juce::jmin (to, a.getNumSamples()); ++i) if (! juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i))) return false;
    return true;
}

float difference (const Buf& a, const Buf& b, int from, int to)
{
    float most = 0.0f;
    for (int c = 0; c < 2; ++c) for (int i = from; i < juce::jmin (to, a.getNumSamples()); ++i) most = juce::jmax (most, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return most;
}

/** Largest step from one sample to the next. */
float step (const Buf& b, double from, double rate, double to = 1.0e9)
{
    float most = 0.0f;
    const int end = juce::jmin (b.getNumSamples(), (int) juce::jmin (1.0e9, to * rate));
    for (int c = 0; c < 2; ++c) for (int i = juce::jmax (1, (int) (from * rate)); i < end; ++i) most = juce::jmax (most, std::abs (b.getSample (c, i) - b.getSample (c, i - 1)));
    return most;
}

/** Third-octave levels, 63 Hz .. 12.5 kHz. */
std::vector<double> thirds (const std::vector<float>& x, double rate)
{
    const int order = 13, size = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<double> power ((size_t) size / 2, 0.0);
    std::vector<float> b ((size_t) size * 2);
    for (size_t s = 0; s + (size_t) size <= x.size(); s += (size_t) size / 2)
    {
        std::fill (b.begin(), b.end(), 0.0f);
        for (int i = 0; i < size; ++i) b[(size_t) i] = x[s + (size_t) i] * (float) (0.5 - 0.5 * std::cos (kTwoPi * i / size));
        fft.performFrequencyOnlyForwardTransform (b.data());
        for (size_t i = 0; i < power.size(); ++i) power[i] += (double) b[i] * b[i];
    }
    std::vector<double> out;
    for (int k = -12; k <= 11; ++k)
    {
        const double hz = 1000.0 * std::exp2 (k / 3.0);
        double e = 1.0e-20;
        for (int i = (int) std::ceil (hz * std::exp2 (-1.0 / 6.0) * size / rate); i <= (int) (hz * std::exp2 (1.0 / 6.0) * size / rate) && i < size / 2; ++i) e += power[(size_t) i];
        out.push_back (10.0 * std::log10 (e));
    }
    return out;
}

/** The first sample of a stretch that reaches `share` of its loudest. */
int onset (const Buf& b, int c, int from, int to, float share)
{
    const float top = b.getMagnitude (c, from, to - from);
    int at = from;
    while (at < to && std::abs (b.getSample (c, at)) < share * top) ++at;
    return at;
}

struct Decay { double time, early; };
/** RT60 (from -5 .. -35 dB) and the share of the first 50 ms (dB against the rest), in a band. */
Decay decayOf (const Buf& response, double rate, double low, double high, int start)
{
    const auto b = banded (response, rate, low, high);
    const int size = b.getNumSamples();
    std::vector<double> left ((size_t) size + 1, 0.0);
    for (int i = size - 1; i >= 0; --i) left[(size_t) i] = left[(size_t) i + 1] + juce::square ((double) b.getSample (0, i)) + juce::square ((double) b.getSample (1, i));
    const auto at = [&] (double db) { const double goal = left[0] * std::pow (10.0, 0.1 * db); int i = 0; while (i < size && left[(size_t) i] > goal) ++i; return i / rate; };
    const double rest = left[(size_t) (start + (int) (0.05 * rate))];
    return { 2.0 * (at (-35.0) - at (-5.0)), 10.0 * std::log10 ((left[0] - rest) / rest) };
}

/** Seconds of processing per second of audio, the fastest of a few rounds (other programs run too). */
template <class F> double costOf (const Buf& in, double rate, F&& process)
{
    double best = 1.0e9;
    Buf b (2, kMaxChunk);
    juce::ScopedNoDenormals quick;
    const int blocks = in.getNumSamples() / kMaxChunk;
    for (int round = 0; round < 6; ++round)
    {
        const auto start = juce::Time::getHighResolutionTicks();
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, k * kMaxChunk, kMaxChunk);
            float* x[2] { b.getWritePointer (0), b.getWritePointer (1) };
            process (x, kMaxChunk);
        }
        best = juce::jmin (best, juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start));
    }
    return best * rate / (blocks * kMaxChunk);
}

//==============================================================================
// Off, or on with nothing to do: the input, bit for bit
//==============================================================================
/** Plays with it at rest, working, and at rest again. `wait`: seconds until it must be gone. `switchable`: the unit itself
    knows "off" (the delay and the reverb ring out); the compressor is only ever switched by the engine. */
template <class Fx, class P> void restIsExact (const char* name, P working, double wait, std::function<void (P&)> nothing, bool switchable)
{
    auto in = chord (fs, 1.0 + wait, 0.05, 0.4);
    for (bool byAmount : { false, true })
    {
        if (! byAmount && ! switchable) continue;
        Fx fx;
        fx.prepare (fs);
        P rest = working;
        if (byAmount) nothing (rest); else rest.on = false;
        const int on = (int) (0.3 * fs), back = (int) (0.8 * fs), gone = (int) ((0.8 + wait) * fs), end = in.getNumSamples();
        auto out = through (in, [&] (float** x, int n, int s) { fx.process (x, n, s >= on && s < back ? working : rest); });
        const juce::String how = juce::String (name) + (byAmount ? ", nothing to do" : ", off");
        check (same (out, in, 0, on - kMaxChunk), how + ": exact before it was used");
        check (difference (out, in, on, back) > 0.001f, how + ": does something when on");
        check (same (out, in, gone, end), how + ": exact again after it");
    }
}

test::Suite sRest ("fx: at rest the input comes through bit for bit", []
{
    CompParams c;
    c.thresholdDb = -40.0f;
    restIsExact<Compressor, CompParams> ("compressor, mix 0", c, 1.5, [] (auto& q) { q.mix = 0.0f; }, false);
    restIsExact<Compressor, CompParams> ("compressor, ratio 1", c, 1.5, [] (auto& q) { q.ratio = 1.0f; }, false);
    DelayParams d;
    d.mix = 0.5f;
    d.seconds = 0.12f;
    restIsExact<Delay, DelayParams> ("delay", d, 1.8, [] (auto& q) { q.mix = 0.0f; }, true);
    for (int t = 0; t < 3; ++t)
    {
        ReverbParams r;
        r.type = (ReverbType) t;
        r.mix = 0.5f;
        r.decaySeconds = 0.4f;
        restIsExact<Reverb, ReverbParams> (roomNames[t], r, 2.0, [] (auto& q) { q.mix = 0.0f; }, true);
    }
    // the compressor, on but with nothing to do from the start: not one sample differs
    Compressor comp;
    comp.prepare (fs);
    CompParams idle;
    idle.ratio = 1.0f;
    const auto in = strummed (fs, 2.0);
    check (same (through (in, [&] (float** x, int n, int) { comp.process (x, n, idle); }), in, 0, in.getNumSamples()), "compressor at 1:1");
});

test::Suite sAbsent ("fx: in the plug-in, a unit switched off (or at mix 0) is as if it weren't in the rack", []
{
    const auto play = [] (StGuitarProcessor& p)
    {
        p.prepareToPlay (48000.0, 512);                      // afresh, with these settings
        TestGuitar g (3);
        Buf b (2, 512), all (2, 512 * 300);
        juce::MidiBuffer midi;
        for (int k = 0; k < 300; ++k)
        {
            g.render (b, 48000.0);
            p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, k * 512, b, c, 0, 512);
        }
        return all;
    };
    const RackId units[] { RackId::comp, RackId::delay, RackId::reverb };
    const juce::String mixes[] { ids::compMix, ids::delayMix, ids::reverbMix };
    for (int k = 0; k < 3; ++k)
    {
        auto without = test::prepared();
        auto order = without->getRack();
        order.remove (units[k]);
        without->setRack (order);
        const auto reference = play (*without);
        for (bool byMix : { false, true })
        {
            auto p = test::prepared();
            if (byMix) test::set (*p, mixes[k], 0.0f); else test::set (*p, rackSwitch (units[k]), 0.0f);
            const auto out = play (*p);
            check (same (out, reference, 0, out.getNumSamples()), juce::String (rackName (units[k])) + (byMix ? " at mix 0" : " switched off") + " differs from the rack without it: "
                   + juce::String (difference (out, reference, 0, out.getNumSamples())));
        }
        check (reference.getMagnitude (0, reference.getNumSamples()) > 0.01f, "it plays");
    }
});

//==============================================================================
// Compressor
//==============================================================================
test::Suite sCompCurve ("fx: compressor, the curve is the sound and the needle", []
{
    float worst = 0.0f, worstNeedle = 0.0f;
    for (float threshold : { -36.0f, -18.0f, -6.0f })
        for (float ratio : { 2.0f, 4.0f, 10.0f })
            for (float db = -48.0f; db <= 0.0f; db += 6.0f)
            {
                CompParams p;
                p.thresholdDb = threshold;
                p.ratio = ratio;
                p.makeupDb = 3.0f;
                Compressor c;
                c.prepare (fs);
                const auto in = tone (fs, 1.0, 800.0, db);
                const auto out = through (in, [&] (float** x, int n, int) { c.process (x, n, p); });
                const float got = level (out, 0, 0.7, 1.0, fs) - level (in, 0, 0.7, 1.0, fs), shown = Compressor::staticGainDb (p, db) + p.makeupDb;
                const float needle = c.getGainReductionDb() - Compressor::staticGainDb (p, db);
                worst = juce::jmax (worst, std::abs (got - shown));
                worstNeedle = juce::jmax (worstNeedle, std::abs (needle));
                const auto name = num (ratio, 0) + ":1 at " + num (threshold, 0) + " dB, tone at " + num (db, 0) + " dB";
                check (std::abs (got - shown) < 0.3f, name + ": " + num (got) + " dB, drawn " + num (shown));
                check (std::abs (needle) < 0.3f, name + ": the needle is off by " + num (needle));
                check (c.getGainReductionDb() <= 0.0f, "the needle never shows a boost");
            }
    std::cout << "  a steady tone against the drawn curve: within " << num (worst) << " dB, the needle within " << num (worstNeedle) << " dB" << std::endl;
    CompParams p;
    p.ratio = 4.0f;
    p.thresholdDb = -30.0f;
    const float slope = 1.0f + (Compressor::staticGainDb (p, -2.0f) - Compressor::staticGainDb (p, -10.0f)) / 8.0f;
    check (std::abs (slope - 0.25f) < 0.001f, "4:1 is 4:1: " + num (1.0 / slope));
    check (Compressor::staticGainDb (p, -40.0f) == 0.0f && Compressor::staticGainDb (p, -30.0f) < 0.0f && Compressor::staticGainDb (p, -30.0f) > -1.0f, "the knee");
});

test::Suite sCompTimes ("fx: compressor, attack and release are what the knobs say", []
{
    float worstIn = 0.0f, worstOut = 0.0f;
    juce::String line;
    for (float attack : { 1.0f, 10.0f, 40.0f })
        for (float release : { 50.0f, 120.0f, 500.0f })
        {
            CompParams p;
            p.thresholdDb = -40.0f;
            p.ratio = 10.0f;
            p.attackMs = attack;
            p.releaseMs = release;
            Compressor c;
            c.prepare (fs);
            const double loud = 0.5, quiet = 2.5, end = 2.5 + 8.0 * release * 0.001;
            auto in = tone (fs, end, 2000.0, -12.0f);
            in.applyGain (0, (int) (loud * fs), 0.01f);
            in.applyGain ((int) (quiet * fs), in.getNumSamples() - (int) (quiet * fs), 0.01f);
            std::vector<float> gr;
            through (in, [&] (float** x, int n, int) { c.process (x, n, p); gr.push_back (c.getGainReductionDb()); }, 8);
            const auto at = [&] (double s) { return gr[(size_t) juce::jmin ((double) gr.size() - 1.0, s * fs / 8.0)]; };
            const auto time = [&] (double from, float a, float b)
            {
                const float goal = a + 0.632f * (b - a);
                for (size_t i = (size_t) (from * fs / 8.0); i < gr.size(); ++i) if ((b > a) == (gr[i] >= goal)) return (float) (((double) i * 8.0 / fs - from) * 1000.0);
                return -1.0f;
            };
            const float in63 = time (loud, at (loud - 0.01), at (quiet - 0.01)), out63 = time (quiet, at (quiet - 0.01), at (end - 0.01));
            const float offIn = std::abs (in63 - attack) / juce::jmax (2.0f, attack), offOut = std::abs (out63 - release) / release;
            worstIn = juce::jmax (worstIn, offIn);
            worstOut = juce::jmax (worstOut, offOut);
            if (juce::exactlyEqual (release, 120.0f) || juce::exactlyEqual (attack, 10.0f)) line << " " << num (attack, 0) << "/" << num (release, 0) << ": " << num (in63, 1) << "/" << num (out63, 0);
            const auto name = "attack " + num (attack, 0) + " ms, release " + num (release, 0) + " ms";
            check (offIn < 0.25f, name + ": the attack takes " + num (in63) + " ms");
            check (offOut < 0.25f, name + ": the release takes " + num (out63, 0) + " ms");
        }
    std::cout << "  set / measured (ms):" << line << "\n  attack within " << num (100.0f * worstIn, 0) << " %, release within " << num (100.0f * worstOut, 0) << " %" << std::endl;
});

test::Suite sCompMix ("fx: compressor, makeup and mix", []
{
    const auto run = [] (CompParams p)
    {
        Compressor c;
        c.prepare (fs);
        const auto in = tone (fs, 1.0, 800.0, -12.0f);
        const auto out = through (in, [&] (float** x, int n, int) { c.process (x, n, p); });
        return level (out, 0, 0.7, 1.0, fs) - level (in, 0, 0.7, 1.0, fs);
    };
    CompParams p;
    p.thresholdDb = -30.0f;
    p.ratio = 4.0f;
    const float squeezed = run (p);
    p.makeupDb = 6.0f;
    const float lifted = run (p);
    p.makeupDb = 0.0f;
    p.mix = 0.5f;
    const float parallel = run (p);
    const float wanted = gainToDb (0.5f + 0.5f * dbToGain (squeezed));
    std::cout << "  -12 dB tone, 4:1 at -30 dB: " << num (squeezed) << " dB, with 6 dB makeup " << num (lifted) << " dB, at mix 50 % " << num (parallel) << " dB (expected " << num (wanted) << ")" << std::endl;
    check (std::abs (squeezed + 13.5f) < 0.3f, "the squeeze");
    check (std::abs (lifted - squeezed - 6.0f) < 0.05f, "makeup adds what it says");
    check (std::abs (parallel - wanted) < 0.1f, "mix blends with what came in (in time with it)");
});

//==============================================================================
// Delay
//==============================================================================
test::Suite sDelay ("fx: delay", []
{
    // a short, soft-edged burst, then its repeats (after the fades of the switch: a unit that has just come in fades its
    // input in)
    auto in = tone (fs, 2.6, 1000.0, -12.0f);
    in.clear (960, in.getNumSamples() - 960);
    for (int i = 0; i < 960; ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, in.getSample (c, i) * (float) (0.5 - 0.5 * std::cos (kTwoPi * (i + 0.5) / 960.0)));
    in.applyGain (dbToGain (-12.0f) / in.getMagnitude (0, 0, 960));
    const int start = onset (in, 0, 0, 960, 0.5f);
    const auto settled = [] (Delay& d, const DelayParams& p) { through (silence (fs, 0.1), [&] (float** x, int n, int) { d.process (x, n, p); }); };
    float worstMs = 0.0f, worstDb = 0.0f;
    for (float seconds : { 0.05f, 0.2f, 0.437f })
    {
        DelayParams p;
        p.mix = 0.5f;
        p.seconds = seconds;
        p.feedback = 0.5f;
        p.tone = 10.0f;
        Delay d;
        d.prepare (fs);
        settled (d, p);
        const auto out = through (in, [&] (float** x, int n, int) { d.process (x, n, p); });
        for (int k = 1; k < 5; ++k)
        {
            const int from = (int) ((k * (double) seconds - 0.002) * fs), to = from + 2400;
            if (to > out.getNumSamples()) break;
            const int at = onset (out, 0, from, to, 0.5f);
            const double ms = 1000.0 * ((at - start) / fs - k * (double) seconds), db = gainToDb (out.getMagnitude (0, from, to - from)) + 12.0 - (double) (k - 1) * (double) gainToDb (0.5f * 0.98f);
            worstMs = juce::jmax (worstMs, (float) std::abs (ms));
            worstDb = juce::jmax (worstDb, (float) std::abs (db));
            check (std::abs (ms) < 0.25, num (seconds, 3) + " s, repeat " + juce::String (k) + " is " + num (ms) + " ms off");
            check (std::abs (db) < 0.2, num (seconds, 3) + " s, repeat " + juce::String (k) + " is " + num (db) + " dB off");
        }
    }
    std::cout << "  repeats where they belong within " << num (worstMs, 3) << " ms, as loud as the feedback says within " << num (worstDb) << " dB" << std::endl;

    // Tone: each repeat darker
    auto bright = tone (fs, 1.0, 4000.0, -12.0f);
    bright.clear (2400, bright.getNumSamples() - 2400);
    const auto repeatDb = [&] (float toneKnob, int k)
    {
        DelayParams p;
        p.mix = 0.5f;
        p.seconds = 0.2f;
        p.feedback = 0.5f;
        p.tone = toneKnob;
        Delay d;
        d.prepare (fs);
        settled (d, p);
        const auto out = through (bright, [&] (float** x, int n, int) { d.process (x, n, p); });
        return gainToDb (out.getMagnitude (0, (int) ((0.2 * k - 0.01) * fs), 3400));
    };
    const float open1 = repeatDb (10.0f, 1), dark1 = repeatDb (0.0f, 1), dark2 = repeatDb (0.0f, 2), mid1 = repeatDb (5.0f, 1);
    std::cout << "  a 4 kHz burst, first repeat: tone 10 " << num (open1) << " dB, tone 5 " << num (mid1) << " dB, tone 0 " << num (dark1) << " dB (second " << num (dark2) << " dB)" << std::endl;
    check (dark1 < open1 - 15.0f && mid1 < open1 - 1.0f && mid1 > dark1 && dark2 < dark1 - 6.0f, "the tone darkens every repeat");

    // ping-pong: left, right, left
    {
        DelayParams p;
        p.pingPong = true;
        p.mix = 0.5f;
        p.seconds = 0.3f;
        p.feedback = 0.6f;
        Delay d;
        d.prepare (fs);
        settled (d, p);
        const auto out = through (in, [&] (float** x, int n, int) { d.process (x, n, p); });
        juce::String line;
        for (int k = 1; k < 6; ++k)
        {
            const double a = k * 0.3 + 0.005, b = a + 0.04, apart = level (out, 0, a, b, fs) - level (out, 1, a, b, fs);
            line << " " << num (apart, 0);
            check (k % 2 == 1 ? apart > 20.0 : apart < -20.0, "ping-pong, repeat " + juce::String (k) + ": " + num (apart) + " dB to the left");
        }
        std::cout << "  ping-pong, left against right (dB):" << line << std::endl;
    }
    // a new time glides there: no click, and it arrives
    auto hum = tone (fs, 3.0, 220.0, -12.0f);
    for (auto [a, b] : { std::pair { 0.1f, 0.6f }, { 0.6f, 0.1f }, { 0.3f, 0.31f }, { 0.002f, 0.4f }, { 1.5f, 0.05f } })
    {
        DelayParams p;
        p.mix = 1.0f;
        p.feedback = 0.0f;
        p.tone = 10.0f;
        Delay moving;
        moving.prepare (fs);
        const auto y = through (hum, [&] (float** x, int n, int s) { p.seconds = s < 96000 ? a : b; moving.process (x, n, p); });
        const float got = step (y, 1.6, fs), own = step (hum, 0.1, fs);
        check (got < 2.3f * own, "from " + num (a, 3) + " to " + num (b, 3) + " s: a step of " + num (got / own) + " times the tone's own");
        through (silence (fs, 1.7), [&] (float** x, int n, int) { p.seconds = b; moving.process (x, n, p); });    // what the hum left
        const auto end = through (in, [&] (float** x, int n, int) { p.seconds = b; moving.process (x, n, p); });
        const int at = onset (end, 0, (int) ((b - 0.01) * fs), (int) ((b - 0.01) * fs) + 4800, 0.5f);
        check (std::abs (1000.0 * ((at - start) / fs - b)) < 0.5, "and the repeats are where they should be: " + num (1000.0 * ((at - start) / fs - b)) + " ms off");
    }
});

/** A host's tempo. */
struct Tempo : juce::AudioPlayHead
{
    double bpm = 120.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        return p;
    }
};

test::Suite sDelaySync ("fx: delay, the note follows the tempo", []
{
    auto p = test::prepared();
    Tempo head;
    p->setPlayHead (&head);
    Buf b (2, 512);
    juce::MidiBuffer midi;
    const auto secondsAt = [&] (double bpm, const juce::String& note)
    {
        head.bpm = bpm;
        test::set (*p, ids::delayNote, (float) getNoteValueNames().indexOf (note));
        b.clear();
        p->processBlock (b, midi);
        return p->readSettings().delay.seconds;
    };
    test::set (*p, ids::delaySync, 1.0f);
    struct Case { double bpm; const char* note; float seconds; };
    for (const auto& c : { Case { 120.0, "1/8 dotted", 0.375f }, Case { 90.0, "1/8 dotted", 0.5f }, Case { 100.0, "1/4", 0.6f }, Case { 140.0, "1/16 triplet", 60.0f / 140.0f / 6.0f },
                           Case { 40.0, "1/2 dotted", 1.125f } /* 4.5 s, halved until it fits */ })
    {
        const float got = secondsAt (c.bpm, c.note);
        check (std::abs (got - c.seconds) < 1.0e-5f, juce::String (c.note) + " at " + num (c.bpm, 0) + " bpm: " + num (got, 4) + " s instead of " + num (c.seconds, 4));
    }
    test::set (*p, ids::delaySync, 0.0f);
    test::set (*p, ids::delayTime, 250.0f);
    check (std::abs (secondsAt (77.0, "1/4") - 0.25f) < 1.0e-4f, "without sync, the time");
    p->setPlayHead (nullptr);
});

//==============================================================================
// Reverb
//==============================================================================
Buf reverbResponse (ReverbParams p, double rate, double seconds)
{
    p.on = true;
    p.mix = 1.0f;
    Reverb r;
    r.prepare (rate);
    through (silence (rate, 0.1), [&] (float** x, int n, int) { r.process (x, n, p); });      // past the fades of its switch
    auto in = silence (rate, seconds);
    for (int c = 0; c < 2; ++c) in.setSample (c, 100, 1.0f);
    return through (in, [&] (float** x, int n, int) { r.process (x, n, p); });
}

test::Suite sReverb ("fx: reverb", []
{
    std::map<int, Buf> at24;
    for (int t = 0; t < 3; ++t)
    {
        juce::String line;
        for (float decay : { 0.8f, 2.4f, 6.0f })
        {
            ReverbParams p;
            p.type = (ReverbType) t;
            p.decaySeconds = decay;
            p.preDelayMs = 0.0f;
            const auto r = reverbResponse (p, fs, 0.4 + 1.3 * decay);
            const auto mid = decayOf (r, fs, 600.0, 1600.0, 100), high = decayOf (r, fs, 4000.0, 8000.0, 100);
            line << "  " << num (decay, 1) << " s: " << num (mid.time) << " s (highs " << num (high.time) << ", first 50 ms " << num (mid.early, 1) << " dB)";
            check (std::abs (mid.time / decay - 1.0) < 0.2, juce::String (roomNames[t]) + ": decays in " + num (mid.time) + " s, set " + num (decay));
            check (high.time < mid.time * 1.02, juce::String (roomNames[t]) + ": the highs go first");
            if (juce::exactlyEqual (decay, 2.4f)) at24[t] = r;
        }
        std::cout << "  " << roomNames[t] << line << std::endl;
    }
    // three different rooms: their responses are far apart, and a Room is nearer (more of it early) than a Hall
    const auto apart = [&] (int a, int b)
    {
        double d = 0.0, e = 0.0;
        for (int i = 0; i < (int) (0.5 * fs); ++i) { d += juce::square ((double) at24[a].getSample (0, i) - at24[b].getSample (0, i)); e += juce::square ((double) at24[a].getSample (0, i)); }
        return 10.0 * std::log10 (d / e);
    };
    const auto earlyOf = [&] (int t) { return decayOf (at24[t], fs, 300.0, 4000.0, 100).early; };
    std::cout << "  apart (dB): Room-Hall " << num (apart (0, 1), 1) << ", Room-Plate " << num (apart (0, 2), 1) << ", Hall-Plate " << num (apart (1, 2), 1)
              << "; first 50 ms: Room " << num (earlyOf (0), 1) << ", Hall " << num (earlyOf (1), 1) << ", Plate " << num (earlyOf (2), 1) << " dB" << std::endl;
    check (apart (0, 1) > -1.0 && apart (0, 2) > -1.0 && apart (1, 2) > -1.0, "the types sound alike");
    check (earlyOf (0) > earlyOf (1) + 1.0, "a Room is no nearer than a Hall");

    // pre-delay
    int first[2] {};
    for (int k = 0; k < 2; ++k)
    {
        ReverbParams p;
        p.type = ReverbType::plate;
        p.preDelayMs = k == 0 ? 0.0f : 100.0f;
        p.decaySeconds = 1.0f;
        const auto r = reverbResponse (p, fs, 1.0);
        first[k] = onset (r, 0, 0, r.getNumSamples(), 0.1f);
    }
    const double moved = 1000.0 * (first[1] - first[0]) / fs;
    std::cout << "  pre-delay 100 ms moves the response by " << num (moved, 1) << " ms (it starts " << num (1000.0 * (first[0] - 100) / fs, 1) << " ms after the click without)" << std::endl;
    check (std::abs (moved - 100.0) < 5.0, "pre-delay: " + num (moved) + " ms");

    // Damping: the highs die sooner
    double highs[2] {};
    for (int k = 0; k < 2; ++k)
    {
        ReverbParams p;
        p.decaySeconds = 2.0f;
        p.damping = k == 0 ? 0.0f : 10.0f;
        highs[k] = decayOf (reverbResponse (p, fs, 3.0), fs, 3000.0, 6000.0, 100).time;
    }
    std::cout << "  highs (3-6 kHz) decay in " << num (highs[0]) << " s without damping, " << num (highs[1]) << " s with all of it" << std::endl;
    check (highs[1] < 0.75 * highs[0], "damping");
});

//==============================================================================
// Gate
//==============================================================================
test::Suite sGate ("fx: gate", []
{
    const auto level = [] (const Buf& b, double from, double to) { return gainToDb (b.getRMSLevel (0, (int) (from * fs), (int) ((to - from) * fs))); };
    // well above the threshold a note goes on as it is; 8 dB below it is turned down by more than 30 dB; at Strength 0 nothing is
    for (float threshold : { -70.0f, -50.0f, -30.0f })
        for (float hz : { 82.0f, 220.0f, 1000.0f })
            for (float off : { 6.0f, -8.0f })
            {
                GateParams p;
                p.thresholdDb = threshold;
                Gate g;
                g.prepare (fs);
                const auto in = tone (fs, 0.6, hz, threshold + off);
                const auto out = through (in, [&] (float** x, int n, int) { g.process (x, n, p); });
                const float change = level (out, 0.3, 0.6) - level (in, 0.3, 0.6);
                const auto name = num (hz, 0) + " Hz at " + num (off, 1) + " dB from a threshold of " + num (threshold, 0) + " dB";
                if (off > 0.0f) check (std::abs (change) < 0.8f && g.getOpen() >= 1.0f, name + ": changed by " + num (change) + " dB");
                else check (change < -30.0f && g.getOpen() < 0.05f, name + ": only " + num (change) + " dB");
                p.strength = 0.0f;
                g.reset();
                check (same (through (in, [&] (float** x, int n, int) { g.process (x, n, p); }), in, (int) (0.1 * fs), in.getNumSamples()), name + ": Strength 0 changes it");
            }
    // Release: how long the noise takes to go down once the note has faded
    {
        double took[2] {};
        for (int k = 0; k < 2; ++k)
        {
            GateParams p;
            p.thresholdDb = -50.0f;
            p.releaseMs = k == 0 ? 5.0f : 150.0f;
            Gate g;
            g.prepare (fs);
            auto in = tone (fs, 1.5, 150.0, -40.0f);
            in.applyGain ((int) (0.5 * fs), in.getNumSamples() - (int) (0.5 * fs), dbToGain (-22.0f));
            through (in, [&] (float** x, int n, int s) { g.process (x, n, p); if (took[k] <= 0.0 && s > 0.5 * fs && g.getOpen() < 0.1f) took[k] = 1000.0 * (s / fs - 0.5); }, 8);
        }
        std::cout << "  20 dB down after " << num (took[0], 0) << " ms at Release 5 ms, " << num (took[1], 0) << " ms at 150 ms" << std::endl;
        check (took[0] > 20.0 && took[0] < 60.0 && took[1] > took[0] + 100.0, "release");
    }
    // attack: from nothing, a note gets through within a millisecond
    {
        GateParams p;
        Gate g;
        g.prepare (fs);
        auto in = silence (fs, 0.2);
        add (in, tone (fs, 0.2, 330.0, -20.0f));
        in.clear (0, 4800);
        const auto out = through (in, [&] (float** x, int n, int) { g.process (x, n, p); });
        float early = 0.0f, late = 0.0f;
        for (int i = 4800; i < 4800 + 480; ++i)
        {
            const float lost = std::abs (in.getSample (0, i) - out.getSample (0, i));
            (i < 4800 + 48 ? early : late) = juce::jmax (i < 4800 + 48 ? early : late, lost);
        }
        std::cout << "  of a note's attack it takes " << num (gainToDb (early)) << " dBFS in the first millisecond, " << num (gainToDb (late)) << " dBFS after it" << std::endl;
        check (late < dbToGain (-60.0f), "attack");
    }
    // a chord dying away through the threshold: nothing clicks, and it opens for each new one
    for (float threshold : { -40.0f, -50.0f, -60.0f })
    {
        GateParams p;
        p.thresholdDb = threshold;
        Gate g;
        g.prepare (fs);
        auto in = chord (fs, 9.0, 0.1, 3.0, 0.6);
        add (in, noise (fs, 9.0, -80.0f));
        int opened = 0;
        bool was = false;
        const auto out = through (in, [&] (float** x, int n, int)
        {
            g.process (x, n, p);
            const bool now = was ? g.getOpen() > 0.2f : g.getOpen() > 0.95f;
            opened += now && ! was ? 1 : 0;
            was = now;
        }, 8);
        const float own = step (in, 0.0, fs), made = step (out, 0.0, fs);
        std::cout << "  three chords through a threshold of " << num (threshold, 0) << " dB: opened " << opened << " times; largest step " << num (made / own, 3) << " of the chord's own" << std::endl;
        check (opened == 3, "chatters: opened " + juce::String (opened) + " times");
        check (made <= own * 1.001f, "a click");
        check (level (out, 8.6, 9.0) < level (in, 8.6, 9.0) - 30.0f, "the noise after the last chord stays");
    }
    // what the threshold leaves open keeps only the range the note needs: the hiss above a ringing low note goes down
    {
        GateParams p;
        p.thresholdDb = -55.0f;
        Gate g;
        g.prepare (fs);
        auto in = noise (fs, 6.0, -62.0f);
        auto note = tone (fs, 6.0, 110.0, -30.0f);
        note.clear (0, (int) (3.0 * fs));                                 // three seconds of noise alone: it learns it
        add (in, note);
        const auto out = through (in, [&] (float** x, int n, int) { g.process (x, n, p); });
        const auto hiss = [&] (const Buf& b)
        {
            juce::IIRFilter hp1, hp2;
            hp1.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, 5000.0));
            hp2.setCoefficients (juce::IIRCoefficients::makeHighPass (fs, 5000.0));
            double e = 0.0;
            for (int i = (int) (4.0 * fs); i < b.getNumSamples(); ++i) e += juce::square (hp2.processSingleSampleRaw (hp1.processSingleSampleRaw (b.getSample (0, i))));
            return 10.0 * std::log10 (e);
        };
        const double down = hiss (out) - hiss (in);
        const float kept = level (out, 4.5, 6.0) - level (in, 4.5, 6.0);
        std::cout << "  over a ringing 110 Hz note the hiss above 5 kHz goes down by " << num (-down, 1) << " dB, the note changes by " << num (kept, 2) << " dB; it takes the noise for "
                  << num (g.getNoiseFloorDb(), 1) << " dB" << std::endl;
        check (down < -10.0 && std::abs (kept) < 0.3f, "the hiss above a ringing note");
        check (g.getNoiseFloorDb() > -72.0f && g.getNoiseFloorDb() < -58.0f, "the noise floor it has learned");

        // what it has learned survives a save and a reset
        const auto profile = g.getProfile();
        Gate other;
        other.prepare (fs);
        check (other.getProfile().isEmpty() && profile.isNotEmpty(), "a new gate has learned nothing");
        other.setProfile (profile);
        auto quietly = silence (fs, 0.05);
        through (quietly, [&] (float** x, int n, int) { other.process (x, n, p); });
        check (std::abs (other.getNoiseFloorDb() - g.getNoiseFloorDb()) < 0.5f, "the saved noise profile comes back");
    }
    // Delta: exactly what is missing
    {
        GateParams p, d;
        d.listen = true;
        Gate g, h;
        g.prepare (fs);
        h.prepare (fs);
        auto in = chord (fs, 3.0, 0.1, 3.0, 0.4);
        add (in, noise (fs, 3.0, -66.0f));
        const auto out = through (in, [&] (float** x, int n, int) { g.process (x, n, p); }), missing = through (in, [&] (float** x, int n, int) { h.process (x, n, d); });
        float worst = 0.0f;
        for (int i = (int) (0.1 * fs); i < in.getNumSamples(); ++i) worst = juce::jmax (worst, std::abs (in.getSample (0, i) - out.getSample (0, i) - missing.getSample (0, i)));
        check (worst < 1.0e-6f, "Delta is not what is taken away: " + num (worst, 8));
    }
    // a mono guitar (two equal channels) runs once, and is what each of two channels would be
    {
        GateParams p;
        p.thresholdDb = -50.0f;
        Gate once, twice;
        once.prepare (fs);
        twice.prepare (fs);
        auto in = chord (fs, 2.0, 0.1, 1.0, 0.4), other = in;
        other.setSample (1, 0, 1.0e-6f);                                  // from here on they are two
        const auto a = through (in, [&] (float** x, int n, int) { once.process (x, n, p); }), b = through (other, [&] (float** x, int n, int) { twice.process (x, n, p); });
        bool left = true;
        for (int i = 0; i < a.getNumSamples(); ++i) left = left && juce::exactlyEqual (a.getSample (0, i), b.getSample (0, i));
        check (left && difference (a, b, 480, a.getNumSamples()) < 1.0e-5f, "one channel copied differs from two worked out");
    }
    Gate g;
    g.prepare (fs);
    g.reset();
    check (g.getOpen() < 0.05f, "reset closes it");
});

//==============================================================================
// Doubler
//==============================================================================
test::Suite sDoubler ("fx: doubler", []
{
    for (double rate : { 48000.0, 96000.0 })
    {
        const auto in = strummed (rate, 8.0);
        const int from = (int) (0.5 * rate), to = in.getNumSamples();
        for (float ms : { 2.0f, 8.0f, 30.0f })
        {
            DoublerParams p;
            p.on = true;
            p.timeMs = ms;
            Doubler d;
            d.prepare (rate);
            const auto out = through (in, [&] (float** x, int n, int) { d.process (x, n, p); });
            double lr = 0.0, ll = 0.0, rr = 0.0;
            std::vector<float> sum, was, side;
            for (int i = from; i < to; ++i)
            {
                const float l = out.getSample (0, i), r = out.getSample (1, i);
                lr += l * r;
                ll += l * l;
                rr += r * r;
                sum.push_back (l + r);
                side.push_back (l - r);
                was.push_back (in.getSample (0, i) + in.getSample (1, i));
            }
            const double alike = lr / std::sqrt (ll * rr), balance = 10.0 * std::log10 (ll / rr);
            const auto a = thirds (sum, rate), b = thirds (was, rate), c = thirds (side, rate);
            double lost = 0.0, gained = 0.0;
            for (size_t k = 0; k < a.size(); ++k) { lost = juce::jmin (lost, a[k] - b[k]); gained = juce::jmax (gained, a[k] - b[k]); }
            const double lows = juce::jmax (c[0] - b[0], c[1] - b[1]);              // 63 and 80 Hz
            const auto name = num (ms, 0) + " ms at " + num (rate / 1000.0, 0) + " kHz";
            std::cout << "  " << name << ": correlation " << num (alike) << ", sides " << num (balance) << " dB apart, mono sum " << num (lost) << " .. +" << num (gained)
                      << " dB in thirds, sides at 63-80 Hz " << num (lows, 0) << " dB" << std::endl;
            check (alike > 0.05 && alike < 0.7, name + ": no clear image, " + num (alike));
            check (std::abs (balance) < 0.5, name + ": lopsided by " + num (balance) + " dB");
            check (lows < -20.0, name + ": the lows leave the middle, " + num (lows, 0) + " dB");
            check (lost > -3.0 && gained < 3.0, name + ": in mono a third-octave changes by " + num (lost) + " / +" + num (gained) + " dB");
        }
    }
});

//==============================================================================
// Tuner
//==============================================================================
struct TunerLog
{
    std::vector<Tuner::Reading> readings;
    std::vector<double> times;
};

TunerLog listen (const Buf& sound, double rate, float ref = 440.0f)
{
    Tuner t;
    t.prepare (rate);
    TunerLog log;
    through (sound, [&] (float** x, int n, int at) { t.process (x, n, ref); log.readings.push_back (t.read()); log.times.push_back ((at + n) / rate); });
    return log;
}

/** The worst error (cents) between two times, -1 if a wrong note (or none) shows. */
double tunerError (const TunerLog& log, double from, double to, int note, double cents)
{
    double worst = 0.0;
    for (size_t i = 0; i < log.readings.size(); ++i)
        if (log.times[i] >= from && log.times[i] <= to)
        {
            if (log.readings[i].note != note) return -1.0;
            worst = juce::jmax (worst, std::abs (log.readings[i].cents - cents));
        }
    return worst;
}

test::Suite sTunerTones ("fx: tuner reads tones from 55 Hz to 1 kHz", []
{
    const double hzs[] { 55.0, 58.27, 61.735, 65.4, 73.42, 82.41, 98.0, 123.47, 146.83, 196.0, 261.63, 329.63, 440.0, 587.33, 783.99, 1000.0 };
    juce::Random rng (12);
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        double worst = 0.0, slowest = 0.0;
        int wrong = 0;
        for (double base : hzs)
        {
            const double hz = base * std::pow (2.0, (rng.nextDouble() * 60.0 - 30.0) / 1200.0);
            const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
            const int note = (int) std::lround (midi);
            const auto log = listen (tone (rate, 1.2, hz, -24.0f), rate);
            const double error = tunerError (log, 0.45, 1.2, note, 100.0 * (midi - note));
            double first = -1.0;
            for (size_t i = 0; i < log.readings.size() && first < 0.0; ++i) if (log.readings[i].note == note) first = log.times[i];
            if (error < 0.0) ++wrong; else worst = juce::jmax (worst, error);
            slowest = juce::jmax (slowest, first);
            check (error >= 0.0 && error <= 2.0, num (hz) + " Hz at " + num (rate, 0) + ": " + (error < 0.0 ? juce::String ("the wrong note") : "off by " + num (error) + " cents"));
        }
        std::cout << "  " << juce::roundToInt (rate) << " Hz: worst " << num (worst, 3) << " cents, wrong notes " << wrong << ", shown within " << juce::roundToInt (slowest * 1000.0) << " ms" << std::endl;
    }
});

test::Suite sTunerStrings ("fx: tuner reads plucked strings, a seven-string's low B too", []
{
    struct Case { const char* name; double hz, cents, stiffness, position; };
    const Case cases[] = { { "A1 (baritone)", 55.0, 9.4, 2.2e-4, 0.15 }, { "B1 (7-string)", 61.735, -13.7, 2.0e-4, 0.15 }, { "E2", 82.407, 7.3, 1.3e-4, 0.18 },
                           { "A2", 110.0, -3.1, 1.0e-4, 0.12 }, { "D3", 146.83, 18.4, 8.0e-5, 0.2 }, { "G3", 196.0, -24.6, 6.0e-5, 0.18 }, { "B3", 246.94, 2.2, 5.0e-5, 0.25 },
                           { "E4", 329.63, -9.9, 4.0e-5, 0.18 }, { "A4", 440.0, 31.0, 3.0e-5, 0.1 }, { "E5", 659.26, -5.5, 3.0e-5, 0.3 }, { "B5", 987.77, 11.0, 3.0e-5, 0.2 } };
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        double worst = 0.0;
        juce::String table;
        for (const auto& c : cases)
        {
            PickupGuitar g (rate, 2.2);
            g.inharmonicity = c.stiffness;
            const double hz = c.hz * std::pow (2.0, c.cents / 1200.0);
            g.pluck (0.1, hz, 0.25, 2.5, c.position);
            const auto log = listen (g.sound (-75.0), rate);
            // what a tuner should read: the first partial, which the stiffness raises a little
            const double midi = 69.0 + 12.0 * std::log2 (hz * std::sqrt (1.0 + c.stiffness) / 440.0);
            const int note = (int) std::lround (midi);
            const double end = 0.1 + 0.75 * 2.5 / (1.0 + std::pow (hz / 2200.0, 1.1));
            const double error = tunerError (log, 0.55, juce::jmin (2.2, end), note, 100.0 * (midi - note));
            worst = juce::jmax (worst, error);
            if (rate == 48000.0) table << " " << c.name << " " << (error < 0.0 ? juce::String ("WRONG") : num (error)) << ",";
            check (error >= 0.0 && error <= 2.0, juce::String (c.name) + " at " + num (rate, 0) + ": " + (error < 0.0 ? juce::String ("the wrong note") : "off by " + num (error) + " cents"));
        }
        std::cout << "  " << juce::roundToInt (rate) << " Hz: worst " << num (worst) << " cents" << std::endl;
        if (table.isNotEmpty()) std::cout << "   " << table.dropLastCharacters (1) << std::endl;
    }
});

test::Suite sTunerQuiet ("fx: tuner shows nothing for silence, noise or chords", []
{
    const auto shown = [] (const TunerLog& log, double from, double to)
    {
        int count = 0;
        for (size_t i = 0; i < log.readings.size(); ++i) if (log.times[i] >= from && log.times[i] <= to) count += log.readings[i].note >= 0 ? 1 : 0;
        return count;
    };
    check (shown (listen (silence (fs, 2.0), fs), 0.0, 2.0) == 0, "silence shows a note");
    for (float db : { -70.0f, -40.0f, -12.0f }) check (shown (listen (noise (fs, 2.0, db), fs), 0.0, 2.0) == 0, "noise at " + num (db, 0) + " dB shows a note");
    const double chords[3][6] = { { 82.4, 123.5, 164.8, 207.7, 246.9, 329.6 }, { 61.7, 92.5, 123.5, 164.8, 185.0, 246.9 }, { 98.0, 123.5, 146.8, 196.0, 293.7, 392.0 } };
    for (const auto& c : chords)
    {
        PickupGuitar g (fs, 2.5);
        int s = 0;
        for (double hz : c) g.pluck (0.1 + 0.012 * s++, hz, 0.22, 2.2);
        const int n = shown (listen (g.sound(), fs), 0.1, 2.0);
        check (n == 0, "a chord from " + num (c[0], 1) + " Hz shows a note " + juce::String (n) + " times");
    }
});

//==============================================================================
// Everything, everywhere
//==============================================================================
test::Suite sRates ("fx: the same at every sample rate", []
{
    juce::String line;
    // compressor: the needle for the same tone; delay: where the repeat is; gate: when it shuts; reverb: its decay;
    // doubler: how wide
    std::map<int, std::array<double, 5>> got;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto& v = got[(int) rate];
        {
            CompParams p;
            p.thresholdDb = -30.0f;
            Compressor c;
            c.prepare (rate);
            through (tone (rate, 0.5, 700.0, -10.0f), [&] (float** x, int n, int) { c.process (x, n, p); });
            v[0] = c.getGainReductionDb();
        }
        {
            DelayParams p;
            p.seconds = 0.25f;
            p.mix = 1.0f;
            p.tone = 10.0f;
            Delay d;
            d.prepare (rate);
            through (silence (rate, 0.1), [&] (float** x, int n, int) { d.process (x, n, p); });
            auto in = tone (rate, 0.4, 500.0, -12.0f);
            const int length = (int) (0.05 * rate);
            in.clear (length, in.getNumSamples() - length);
            const int start = onset (in, 0, 0, length, 0.5f);
            const auto out = through (in, [&] (float** x, int n, int) { d.process (x, n, p); });
            v[1] = 1000.0 * (onset (out, 0, (int) (0.24 * rate), (int) (0.3 * rate), 0.5f) - start) / rate;
        }
        {
            GateParams p;
            p.thresholdDb = -50.0f;
            Gate g;
            g.prepare (rate);
            auto in = tone (rate, 0.6, 200.0, -40.0f);
            in.clear ((int) (0.3 * rate), in.getNumSamples() - (int) (0.3 * rate));
            int shut = -1, k = 0;
            through (in, [&] (float** x, int n, int s) { g.process (x, n, p); if (shut < 0 && s > 0.3 * rate && g.getOpen() < 0.05f) shut = s + n; ++k; }, 8);
            v[2] = 1000.0 * (shut / rate - 0.3);
        }
        {
            ReverbParams p;
            p.decaySeconds = 1.5f;
            p.preDelayMs = 0.0f;
            v[3] = decayOf (reverbResponse (p, rate, 2.4), rate, 600.0, 1600.0, 100).time;
        }
        {
            DoublerParams p;
            Doubler d;
            d.prepare (rate);
            const auto out = through (strummed (rate, 4.0), [&] (float** x, int n, int) { d.process (x, n, p); });
            double s = 0.0, m = 0.0;
            for (int i = (int) (0.5 * rate); i < out.getNumSamples(); ++i) { s += juce::square (out.getSample (0, i) - out.getSample (1, i)); m += juce::square (out.getSample (0, i) + out.getSample (1, i)); }
            v[4] = 10.0 * std::log10 (s / m);
        }
        line << "\n    " << num (rate / 1000.0, 1) << " kHz: compressor " << num (v[0]) << " dB, repeat after " << num (v[1], 2) << " ms, gate shut after " << num (v[2], 1)
             << " ms, reverb " << num (v[3]) << " s, doubler's sides " << num (v[4]) << " dB";
    }
    std::cout << " " << line << std::endl;
    const auto& r = got[48000];
    for (auto& [rate, v] : got)
    {
        const auto name = num (rate / 1000.0, 1) + " kHz";
        check (std::abs (v[0] - r[0]) < 0.2, name + ": the compressor differs");
        check (std::abs (v[1] - r[1]) < 0.1, name + ": the delay's time differs");
        check (std::abs (v[2] - r[2]) < 6.0, name + ": the gate's times differ");
        check (std::abs (v[3] / r[3] - 1.0) < 0.1, name + ": the reverb's decay differs");
        check (std::abs (v[4] - r[4]) < 1.0, name + ": the doubler's width differs");
    }
});

/** Jumps between settings every 41 ms over a low tone. A click would be a step far larger than the tone's own at any of them. */
template <class Fx, class P> void jumps (const juce::String& name, std::vector<P> settings, float allowed = 1.3f)
{
    auto in = tone (fs, 1.6, 110.0, -14.0f);
    add (in, tone (fs, 1.6, 220.0, -20.0f));
    float own = step (in, 0.1, fs);
    const auto go = [&] (auto&& which)
    {
        Fx fx;
        fx.prepare (fs);
        return through (in, [&] (float** x, int n, int s) { fx.process (x, n, settings[which (s)]); });
    };
    for (size_t k = 0; k < settings.size(); ++k) own = juce::jmax (own, step (go ([k] (int) { return k; }), 0.02, fs));
    const auto out = go ([&] (int s) { return (size_t) (s / 1984) % settings.size(); });
    const float got = step (out, 0.02, fs);
    check (got < allowed * own, name + ": a step of " + num (got, 4) + " where the sound's own are " + num (own, 4));
}

test::Suite sJumps ("fx: no clicks when a setting jumps", []
{
    const auto vary = [] (auto base, auto... changes) { std::vector<decltype (base)> v { base }; (..., [&] { auto p = base; changes (p); v.push_back (p); }()); return v; };
    CompParams c;
    c.thresholdDb = -30.0f;
    jumps<Compressor> ("compressor threshold, ratio", vary (c, [] (auto& q) { q.thresholdDb = -60.0f; }, [] (auto& q) { q.thresholdDb = 0.0f; }, [] (auto& q) { q.ratio = 20.0f; }, [] (auto& q) { q.ratio = 1.0f; }));
    jumps<Compressor> ("compressor times", vary (c, [] (auto& q) { q.attackMs = 0.1f; q.ratio = 20.0f; }, [] (auto& q) { q.releaseMs = 10.0f; }, [] (auto& q) { q.attackMs = 100.0f; q.releaseMs = 1000.0f; }));
    jumps<Compressor> ("compressor makeup, mix", vary (c, [] (auto& q) { q.makeupDb = 24.0f; }, [] (auto& q) { q.mix = 0.0f; }, [] (auto& q) { q.mix = 0.5f; }));
    DelayParams d;
    d.mix = 0.5f;
    d.seconds = 0.05f;
    jumps<Delay> ("delay switch, mix", vary (d, [] (auto& q) { q.on = false; }, [] (auto& q) { q.mix = 1.0f; }, [] (auto& q) { q.mix = 0.0f; }));
    jumps<Delay> ("delay feedback, tone, ping-pong", vary (d, [] (auto& q) { q.feedback = 0.95f; }, [] (auto& q) { q.tone = 0.0f; }, [] (auto& q) { q.pingPong = true; }), 1.6f);
    jumps<Delay> ("delay time", vary (d, [] (auto& q) { q.seconds = 0.001f; }, [] (auto& q) { q.seconds = 0.5f; }, [] (auto& q) { q.seconds = 0.02f; }), 2.2f);
    for (int t = 0; t < 3; ++t)
    {
        ReverbParams r;
        r.type = (ReverbType) t;
        r.mix = 0.5f;
        const juce::String room (roomNames[t]);
        jumps<Reverb> (room + " switch, mix", vary (r, [] (auto& q) { q.on = false; }, [] (auto& q) { q.mix = 1.0f; }, [] (auto& q) { q.mix = 0.0f; }), 1.5f);
        jumps<Reverb> (room + " decay, size, pre-delay, damping", vary (r, [] (auto& q) { q.decaySeconds = 12.0f; }, [] (auto& q) { q.size = 0.0f; }, [] (auto& q) { q.size = 10.0f; },
                                                                     [] (auto& q) { q.preDelayMs = 200.0f; }, [] (auto& q) { q.damping = 10.0f; }), 1.8f);
        jumps<Reverb> (room + " to the others", vary (r, [t] (auto& q) { q.type = (ReverbType) ((t + 1) % 3); }, [t] (auto& q) { q.type = (ReverbType) ((t + 2) % 3); }), 1.6f);
    }
    GateParams g;
    jumps<Gate> ("gate threshold, below the sound", vary (g, [] (auto& q) { q.thresholdDb = -90.0f; }, [] (auto& q) { q.thresholdDb = -30.0f; }), 1.7f);   // it opens as fast as for a pick
    DoublerParams w;
    jumps<Doubler> ("doubler time", vary (w, [] (auto& q) { q.timeMs = 2.0f; }, [] (auto& q) { q.timeMs = 30.0f; }), 1.5f);
});

test::Suite sStress ("fx: stress, extremes and abuse", []
{
    juce::Random r (5);
    const auto any = [&] (float a, float b) { const int k = r.nextInt (5); return k == 0 ? a : k == 1 ? b : a + r.nextFloat() * (b - a); };
    struct Chain { Gate gate; Doubler doubler; Compressor comp; Delay delay; Reverb reverb; };
    struct Settings { GateParams gate; DoublerParams doubler; CompParams comp; DelayParams delay; ReverbParams reverb; };
    const auto settings = [&]
    {
        Settings s;
        s.gate = { true, any (-90, -20), any (0, 1), any (1, 300), r.nextInt (5) == 0 };
        s.doubler = { true, any (2, 30) };
        s.comp = { true, any (-60, 0), any (1, 20), any (0.1f, 100), any (10, 1000), any (0, 24), any (0, 1) };
        s.delay = { r.nextInt (4) > 0, r.nextBool(), any (0.001f, 2), any (0, 0.95f), any (0, 10), any (0, 1) };
        s.reverb = { r.nextInt (4) > 0, (ReverbType) r.nextInt (3), any (0, 200), any (0, 10), any (0.2f, 12), any (0, 10), any (0, 1) };
        return s;
    };
    float most = 0.0f;
    bool finite = true, quiet = true;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        auto chain = std::make_unique<Chain>();
        chain->gate.prepare (rate);
        chain->doubler.prepare (rate);
        chain->comp.prepare (rate);
        chain->delay.prepare (rate);
        chain->reverb.prepare (rate);
        auto s = settings();
        juce::ScopedNoDenormals quick;                                   // like the processor
        double phase = 0.0;
        for (int block = 0, until = (int) (8.0 * rate / kMaxChunk), next = 0, kind = 0; block < until; ++block)
        {
            if (block >= next) { next = block + 1 + r.nextInt (r.nextBool() ? 20 : (int) (0.5 * rate / kMaxChunk)); s = settings(); kind = r.nextInt (7); }
            float a[2][kMaxChunk];
            float* x[2] { a[0], a[1] };
            const int n = r.nextInt (3) == 0 ? 1 + r.nextInt (kMaxChunk) : kMaxChunk;
            for (int i = 0; i < n; ++i)
            {
                phase += 0.013;
                for (int c = 0; c < 2; ++c)
                    a[c][i] = kind == 0 ? 2.0f * (r.nextFloat() * 2.0f - 1.0f)                   // noise above full scale
                            : kind == 1 ? 1.0f                                                    // DC
                            : kind == 2 ? 0.0f
                            : kind == 3 ? 1.0e-39f                                                // denormals
                            : kind == 4 ? (r.nextInt (500) == 0 ? (c == 0 ? 1.0f : -1.0f) : 0.0f) // clicks, out of phase
                            : kind == 5 ? (std::sin (phase) > 0.0 ? 1.0f : -1.0f)
                                        : 0.3f * (float) std::sin (phase);
            }
            chain->gate.process (x, n, s.gate);
            chain->doubler.process (x, n, s.doubler);
            chain->comp.process (x, n, s.comp);
            chain->delay.process (x, n, s.delay);
            chain->reverb.process (x, n, s.reverb);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
            {
                finite = finite && std::isfinite (a[c][i]);
                most = juce::jmax (most, std::abs (a[c][i]));
            }
            finite = finite && std::isfinite (chain->comp.getGainReductionDb()) && std::isfinite (chain->gate.getOpen());
        }
        // all at rest: silence comes back, bit for bit
        Settings rest;
        rest.comp.ratio = 1.0f;
        rest.delay.mix = rest.reverb.mix = 0.0f;
        const auto out = through (silence (rate, 16.0), [&] (float** x, int n, int)
        {
            chain->gate.process (x, n, rest.gate);
            chain->comp.process (x, n, rest.comp);
            chain->delay.process (x, n, rest.delay);
            chain->reverb.process (x, n, rest.reverb);
        });
        quiet = quiet && out.getMagnitude ((int) (15.5 * rate), (int) (0.4 * rate)) <= 0.0f && chain->comp.getGainReductionDb() >= 0.0f;
    }
    std::cout << "  highest sample: " << num (gainToDb (most), 1) << " dB" << std::endl;
    check (finite, "finite");
    check (most < 100.0f, "stays below a sane level");
    check (quiet, "silent again at rest");
});

test::Suite sCost ("fx: cost", []
{
    juce::String line;
    double total = 0.0;
    for (double rate : { 48000.0, 96000.0 })
    {
        const auto in = strummed (rate, 4.0);
        line << "\n    " << num (rate / 1000.0, 0) << " kHz (% of one core):";
        const auto one = [&] (const char* name, auto&& process)
        {
            const double c = 100.0 * costOf (in, rate, process);
            line << " " << name << " " << num (c, 3);
            if (rate == 48000.0) total += c;
            return c;
        };
        Gate gate;
        gate.prepare (rate);
        GateParams gp;
        one ("gate", [&] (float** x, int n) { gate.process (x, n, gp); });
        Doubler doubler;
        doubler.prepare (rate);
        DoublerParams dp;
        one ("doubler", [&] (float** x, int n) { doubler.process (x, n, dp); });
        Compressor comp;
        comp.prepare (rate);
        CompParams cp;
        cp.thresholdDb = -30.0f;
        cp.mix = 0.7f;
        one ("compressor", [&] (float** x, int n) { comp.process (x, n, cp); });
        Delay delay;
        delay.prepare (rate);
        DelayParams lp;
        lp.pingPong = true;
        one ("delay", [&] (float** x, int n) { delay.process (x, n, lp); });
        Reverb reverb;
        reverb.prepare (rate);
        ReverbParams rp;
        const double rev = one ("reverb", [&] (float** x, int n) { reverb.process (x, n, rp); });
        Tuner tuner;
        tuner.prepare (rate);
        one ("tuner", [&] (float** x, int n) { tuner.process (x, n, 440.0f); });
        DelayParams lr;
        lr.mix = 0.0f;
        ReverbParams rr;
        rr.mix = 0.0f;
        Delay idleDelay;
        idleDelay.prepare (rate);
        Reverb idleReverb;
        idleReverb.prepare (rate);
        const double idle = one ("delay + reverb at mix 0", [&] (float** x, int n) { idleDelay.process (x, n, lr); idleReverb.process (x, n, rr); });
        check (idle < 0.01, "at mix 0 they cost next to nothing: " + num (idle, 3) + " %");
       #if ! JUCE_DEBUG
        check (rev < 3.0, "the reverb is expensive: " + num (rev) + " %");
       #endif
    }
    std::cout << " " << line << "\n    all of them at 48 kHz: " << num (total, 2) << " % (" << num (10.0 * total, 2) << " ms per second of audio)" << std::endl;
   #if ! JUCE_DEBUG
    check (total < 5.0, "too expensive: " + num (total) + " %");
   #endif
});
} // namespace
