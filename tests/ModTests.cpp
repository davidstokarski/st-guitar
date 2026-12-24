#include "Harness.h"
#include <dsp/Pedals.h>
#include <dsp/Phaser.h>
#include <dsp/Rack.h>

using namespace stg;
using test::check;

// What sways: Swirl (the phaser pedal) and the rack's Chorus. The holes and the voices are where they should be and move as
// fast as the knobs say, nothing clicks, and nothing that comes in upsets them.
namespace
{
using Buf = juce::AudioBuffer<float>;
constexpr double kTurn = juce::MathConstants<double>::twoPi;
juce::String num (double v, int places = 1) { return juce::String (v, places); }

Buf sine (double fs, double seconds, double hz, float peak)
{
    Buf b (2, (int) (fs * seconds));
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, peak * (float) std::sin (kTurn * hz * i / fs));
    return b;
}

/** Two sides of noise that have nothing to do with each other. */
Buf noise (double fs, double seconds, float peak)
{
    Buf b (2, (int) (fs * seconds));
    juce::Random random (7);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, peak * (random.nextFloat() * 2.0f - 1.0f));
    return b;
}

/** A chord picked twice a second. */
Buf chord (double fs, double seconds, float peak)
{
    Buf b (2, (int) (fs * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / fs, since = std::fmod (t, 0.5);
        double x = 0.0;
        for (double f : { 110.0, 164.8, 220.0, 277.2, 329.6 })
            for (int h = 1; h <= 10; ++h) x += std::sin (kTurn * f * h * since) * std::exp (-since * (1.5 + 0.6 * h)) / h;
        for (int c = 0; c < 2; ++c) b.setSample (c, i, peak / 5.0f * (float) (x * juce::jmin (1.0, since * 1000.0) * juce::jmin (1.0, (0.5 - since) * 300.0)));
    }
    return b;
}

/** Runs a part over a sound in chunks; `each (params, sample)` may move its knobs on the way. */
template <class Part, class Params, class Each>
Buf through (Part& part, const Buf& in, Params params, int chunk, Each&& each)
{
    Buf out;
    out.makeCopyOf (in);
    for (int s = 0; s < out.getNumSamples(); s += chunk)
    {
        each (params, s);
        float* x[2] { out.getWritePointer (0, s), out.getWritePointer (1, s) };
        part.process (x, juce::jmin (chunk, out.getNumSamples() - s), params);
    }
    return out;
}

Buf swirl (double fs, const Buf& in, PhaserParams p, int chunk = 64)
{
    Phaser part;
    part.prepare (fs, 256);
    return through (part, in, p, chunk, [] (PhaserParams&, int) {});
}

Buf chorus (double fs, const Buf& in, ChorusParams p, int chunk = kMaxChunk)
{
    Chorus part;
    part.prepare (fs);
    return through (part, in, p, chunk, [] (ChorusParams&, int) {});
}

double rmsDb (const Buf& b, int channel, int from, int n) { return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (channel, from, n), -200.0); }
bool same (const Buf& a, int ca, const Buf& b, int cb, int from = 0)
{
    return std::memcmp (a.getReadPointer (ca, from), b.getReadPointer (cb, from), sizeof (float) * (size_t) (a.getNumSamples() - from)) == 0;
}
bool finite (const Buf& b)
{
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

/** The loudest moment above `hz` (48 dB/oct) from sample `from` on, dB under a peak of `against`: clicks and zipper noise show
    there under a low tone. */
double above (const Buf& b, double fs, double hz, int from, float against)
{
    const double w = kTurn * hz / fs, co = std::cos (w);
    std::vector<double> y (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    for (double q : { 0.5098, 0.6013, 0.9, 2.5629 })
    {
        const double al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (auto& v : y)
        {
            const double o = (0.5 * (1.0 + co) * (v - 2.0 * x1 + x2) + 2.0 * co * y1 - (1.0 - al) * y2) / a0;
            x2 = x1; x1 = v; y2 = y1; y1 = o;
            v = o;
        }
    }
    double peak = 0.0;
    for (size_t i = (size_t) from; i < y.size(); ++i) peak = juce::jmax (peak, std::abs (y[i]));
    return 20.0 * std::log10 (peak / against + 1.0e-10);
}

/** One frequency as it comes and goes: its strength and phase in windows of `window` samples (whole turns of it). */
std::vector<std::complex<double>> follow (const Buf& b, int channel, double fs, double hz, int window)
{
    std::vector<std::complex<double>> all;
    for (int s = 0; s + window <= b.getNumSamples(); s += window)
    {
        std::complex<double> sum;
        for (int i = s; i < s + window; ++i) sum += (double) b.getSample (channel, i) * std::polar (1.0, -kTurn * hz * i / fs);
        all.push_back (sum * (2.0 / window));
    }
    return all;
}
}

//==============================================================================
static test::Suite holes ("mod: Swirl's two holes are where the circuit has them, at every rate", []
{
    // a tone goes silent at the moment one of the holes passes it: where is the sweep then?
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0, 384000.0 })
        for (bool edge : { false, true })
        {
            juce::String told;
            bool right = true;
            double deepest = 0.0;
            for (auto [hz, hole] : { std::pair<double, double> { 300.0, edge ? 0.4554 : 0.4142 }, { 1500.0, edge ? 2.0381 : 2.4142 } })     // times the corner
            {
                const int window = juce::roundToInt (fs / 300.0);
                const auto in = sine (fs, 1.1, hz, 0.03f);
                Phaser part;
                part.prepare (fs, 256);
                std::vector<float> at;
                const auto y = follow (through (part, in, PhaserParams { true, 5.0f, edge }, window, [&] (PhaserParams&, int s) { if (s > 0) at.push_back (part.getSweep()); }), 0, fs, hz, window);
                size_t low = y.size() / 5;
                double top = 0.0;
                for (size_t i = low; i < y.size() - 1; ++i)
                {
                    if (std::abs (y[i]) < std::abs (y[low])) low = i;
                    top = juce::jmax (top, std::abs (y[i]));
                }
                const double corner = Phaser::cornerHz (0.5 * (at[low] + at[low - 1])), found = hole * corner / hz;
                told << num (hz, 0) << " Hz goes at " << num (hole * corner, 0) << ", ";
                right = right && found > 0.96 && found < 1.04;
                deepest = juce::jmin (deepest, 20.0 * std::log10 (std::abs (y[low]) / top));
            }
            check (right, num (fs / 1000.0) + "k" + (edge ? " with Edge: " : ": ") + told);
            check (deepest < (edge ? -15.0 : -20.0), num (fs / 1000.0) + "k" + (edge ? " with Edge" : "") + ": the holes are deep (" + num (deepest) + " dB)");
        }
});

static test::Suite turns ("mod: Swirl turns as fast as Speed says and never jumps", []
{
    constexpr double fs = 48000.0;
    const auto silence = [] (double seconds) { Buf b (2, (int) (fs * seconds)); b.clear(); return b; };
    for (float speed : { 1.0f, 3.0f, 5.0f, 8.0f, 10.0f })
    {
        Phaser part;
        part.prepare (fs, 256);
        const double turn = Phaser::turnSeconds (speed);
        std::vector<int> tops;
        float before = 0.0f, last = 0.0f;
        through (part, silence (turn * 3.4), PhaserParams { true, speed, false }, 32, [&] (PhaserParams&, int s)
        {
            const float now = part.getSweep();
            if (last > before && now <= last && s > 64) tops.push_back (s);
            before = last;
            last = now;
        });
        const double took = tops.size() < 2 ? 0.0 : (double) (tops.back() - tops.front()) / fs / (double) (tops.size() - 1);
        check (std::abs (took / turn - 1.0) < 0.03, "Speed " + num (speed, 0) + ": " + num (took, 3) + " s a turn (" + num (turn, 3) + ")");
    }
    // the knob thrown from end to end: the sweep goes on from where it is
    Phaser part;
    part.prepare (fs, 256);
    float last = 0.0f, step = 0.0f;
    through (part, silence (3.0), PhaserParams { true, 0.0f, false }, 32, [&] (PhaserParams& p, int s)
    {
        if (s % 9600 == 0) p.speed = 10.0f - p.speed;
        step = juce::jmax (step, std::abs (part.getSweep() - last));
        last = part.getSweep();
    });
    check (step < 0.03f, "Speed thrown about: at most " + num (step, 3) + " of the sweep in 0.7 ms");
});

static test::Suite swirlSound ("mod: Swirl is as loud on as off, clean when played softly, and quiet about its knobs", []
{
    constexpr double fs = 96000.0;
    const auto guitar = chord (fs, 2.05, 0.8f);
    for (float gain : { 0.1f, 1.0f, 4.0f })
        for (bool edge : { false, true })
        {
            Buf in;
            in.makeCopyOf (guitar);
            in.applyGain (gain);
            const double change = rmsDb (swirl (fs, in, { true, 3.0f, edge }), 0, 0, in.getNumSamples()) - rmsDb (in, 0, 0, in.getNumSamples());
            check (std::abs (change) < 1.5, "a chord x" + num (gain) + (edge ? " with Edge" : "") + ": " + num (change, 2) + " dB");
        }
    // its warmth: a second harmonic that grows with the level
    const auto second = [] (float peak)
    {
        const auto y = swirl (fs, sine (fs, 1.0, 300.0, peak), { true, 0.0f, false });
        double first = 0.0, other = 0.0;
        for (auto v : follow (y, 0, fs, 300.0, 960)) first += std::norm (v);
        for (auto v : follow (y, 0, fs, 600.0, 960)) other += std::norm (v);
        return 10.0 * std::log10 (other / first);
    };
    const double soft = second (0.03f), loud = second (0.5f);
    check (soft < -38.0 && loud > soft + 14.0 && loud < -18.0, "the second harmonic: " + num (soft) + " dB played softly, " + num (loud) + " dB loudly");
    // what folds back at the lowest rate it ever runs at
    {
        const double low = 44100.0;
        const auto y = swirl (low, sine (low, 0.5, 5000.0, 0.25f), { true, 0.0f, true });
        double worst = 0.0;
        for (double hz : { 900.0, 4100.0, 5900.0, 9100.0 })     // where the 7th to the 10th harmonic of 5 kHz land
        {
            double sum = 0.0;
            const auto all = follow (y, 0, low, hz, 4410);
            for (size_t i = 1; i < all.size(); ++i) sum = juce::jmax (sum, std::abs (all[i]));
            worst = juce::jmax (worst, sum);
        }
        check (worst < 0.25 * 0.003, "5 kHz at 44.1k: what folds back is " + num (20.0 * std::log10 (worst / 0.25 + 1.0e-9)) + " dB");
    }
    // Speed and Edge thrown about under a tone
    Phaser part;
    part.prepare (fs, 256);
    const auto thrown = through (part, sine (fs, 1.5, 300.0, 0.25f), PhaserParams { true, 3.0f, false }, 128, [] (PhaserParams& p, int s) { if (s % 5120 == 0) { p.feedback = ! p.feedback; p.speed = 10.0f - p.speed; } });
    const double click = above (thrown, fs, 4000.0, 9600, 0.25f);
    check (click < -58.0, "Edge and Speed thrown every 50 ms: " + num (click) + " dB above 4 kHz");
});

static test::Suite swirlLoud ("mod: Swirl with Edge keeps the note, however loud the pedal in front of it", []
{
    // high notes through Growl turned right up: as loud as anything on the board gets
    constexpr double fs = 96000.0;
    GrowlParams g;
    g.on = true;
    g.amount = g.level = 10.0f;
    for (double hz : { 1046.5, 1108.7, 1174.7, 1318.5 })
    {
        Buf in (2, (int) (fs * 3.0));
        for (int i = 0; i < in.getNumSamples(); ++i)
        {
            const double since = std::fmod (i / fs, 0.5);           // six picks, each on another place of the sweep
            double x = 0.0;
            for (int h = 1; h <= 6; ++h) x += std::sin (kTurn * hz * h * since) * std::exp (-since * (2.0 + h)) / h;
            for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.25f * (float) (x * juce::jmin (1.0, since * 1000.0, (0.5 - since) * 300.0)));
        }
        Growl growl;
        growl.prepare (fs, 256);
        const auto loud = through (growl, in, g, 64, [] (GrowlParams&, int) {});
        const auto y = swirl (fs, loud, { true, 3.0f, true });
        const int window = juce::roundToInt (20.0 * fs / hz) * 2;     // whole turns of the note and of the octave below
        const auto note = follow (loud, 0, fs, hz, window), below = follow (y, 0, fs, 0.5 * hz, window);
        double worst = -200.0;
        for (size_t i = 0; i < note.size(); ++i)
        {
            const double since = std::fmod ((double) (i * (size_t) window) / fs, 0.5);
            if (since > 0.05 && since + window / fs < 0.45) worst = juce::jmax (worst, 20.0 * std::log10 (std::abs (below[i]) / std::abs (note[i]) + 1.0e-10));
        }
        std::cout << "  " << num (hz, 0) << " Hz: the octave below it is at " << num (worst) << " dB" << std::endl;
        check (worst < -40.0, num (hz, 0) + " Hz: the octave below it is at " + num (worst) + " dB");
    }
});

static test::Suite swirlSides ("mod: Swirl's sides: one guitar stays one, two are each on their own, and nothing upsets it", []
{
    constexpr double fs = 96000.0;
    const PhaserParams p { true, 4.0f, true };
    const auto two = noise (fs, 0.5, 0.3f);
    const auto y = swirl (fs, two, p);
    Buf one;
    one.makeCopyOf (two);
    for (int c = 0; c < 2; ++c)
    {
        one.copyFrom (0, 0, two, c, 0, two.getNumSamples());
        one.copyFrom (1, 0, two, c, 0, two.getNumSamples());
        const auto alone = swirl (fs, one, p);
        check (same (alone, 0, alone, 1), "the same on both sides stays the same, bit for bit");
        check (same (alone, 0, y, c), "a side sounds as it does alone, bit for bit");
    }
    // one guitar first, two from the middle on: the second side goes on from what both have been until then
    Buf later;
    later.makeCopyOf (one);
    const int half = 64 * 375;
    later.copyFrom (0, half, two, 0, half, two.getNumSamples() - half);
    const auto parted = swirl (fs, later, p);
    check (same (parted, 1, swirl (fs, one, p), 1), "and goes on without a seam when the other side changes");

    // chunks of any size
    check (same (swirl (fs, two, p, 1), 0, swirl (fs, two, p, 256), 0), "in chunks of 1 and of 256: the same");

    // whatever comes in: it stays in bounds and is itself again after
    for (float peak : { 1.0e3f, 1.0e20f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN() })
    {
        Phaser part;
        part.prepare (fs, 256);
        auto wild = noise (fs, 1.5, 1.0f);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < wild.getNumSamples(); ++i) wild.setSample (c, i, i < 9600 ? (std::isfinite (peak) || i % 7 == 0 ? wild.getSample (c, i) * peak : 0.0f) : 0.0f);
        const auto out = through (part, wild, p, 64, [] (PhaserParams&, int) {});
        check (finite (out) && out.getMagnitude (0, out.getNumSamples()) < 20.0f, "noise of " + juce::String (peak) + ": stays in bounds");
        check (out.getMagnitude (out.getNumSamples() - 9600, 9600) < 1.0e-6f, "and is silent again after");
    }
});

//==============================================================================
static test::Suite chorusRest ("mod: the Chorus is not there at Mix 0, and its lows stay where they are", []
{
    constexpr double fs = 48000.0;
    const auto in = noise (fs, 1.0, 0.3f);
    for (int m = 0; m < (int) ChorusMode::count; ++m)
    {
        const auto name = chorusModeNames[m];
        ChorusParams p;
        p.mode = (ChorusMode) m;
        p.mix = 0.0f;
        const auto rest = chorus (fs, in, p);
        check (same (rest, 0, in, 0) && same (rest, 1, in, 1), name + ", Mix 0: bit for bit what came in");
        // turned down on the way: it lets go and is bit for bit again
        p.mix = 0.5f;
        Chorus part;
        part.prepare (fs);
        const auto down = through (part, in, p, kMaxChunk, [] (ChorusParams& q, int s) { if (s > 12000) q.mix = 0.0f; });
        check (! same (down, 0, in, 0) && same (down, 0, in, 0, 40000), name + ": turned down, it lets go");
        // the lows
        const auto y = chorus (fs, sine (fs, 1.0, 70.0, 0.3f), { true, (ChorusMode) m, 0.5f, 5.0f, 6.0f, 1.0f, 0.5f });
        Buf apart;
        apart.makeCopyOf (y);
        apart.addFrom (0, 0, y, 1, 0, y.getNumSamples(), -1.0f);
        const double level = rmsDb (y, 0, 24000, 24000) - juce::Decibels::gainToDecibels (0.3 / std::sqrt (2.0));
        check (std::abs (level) < 1.0 && rmsDb (apart, 0, 24000, 24000) < rmsDb (y, 0, 24000, 24000) - 20.0, name + ": 70 Hz stays in the middle (" + num (level, 2) + " dB)");
    }
    // after reset() nothing of before is left
    Chorus part;
    part.prepare (fs);
    through (part, in, ChorusParams {}, kMaxChunk, [] (ChorusParams&, int) {});
    part.reset();
    Buf silence (2, 9600);
    silence.clear();
    check (juce::exactlyEqual (through (part, silence, ChorusParams {}, kMaxChunk, [] (ChorusParams&, int) {}).getMagnitude (0, 9600), 0.0f), "switched on again: nothing of before is heard");
});

static test::Suite chorusMono ("mod: both sides of the Chorus together leave no holes", []
{
    constexpr double fs = 48000.0;
    for (int m = 0; m < (int) ChorusMode::count; ++m)
    {
        double worst = 0.0, at = 0.0, most = 0.0;
        for (double hz = 100.0; hz < 12000.0; hz *= 1.26)
        {
            // one turn of the slow wave, after a quarter to come in
            const auto y = chorus (fs, sine (fs, 1.25, std::round (hz), 0.2f), { true, (ChorusMode) m, 1.0f, 5.0f, 6.0f, 1.0f, 0.5f });
            Buf mono (1, 48000);
            mono.clear();
            for (int c = 0; c < 2; ++c) mono.addFrom (0, 0, y, c, 12000, 48000, 0.5f);
            const double level = rmsDb (mono, 0, 0, 48000) - juce::Decibels::gainToDecibels (0.2 / std::sqrt (2.0));
            if (level < worst) { worst = level; at = hz; }
            most = juce::jmax (most, level);
        }
        check (worst > -3.6 && most < 2.5, juce::String (chorusModeNames[m]) + ": " + num (worst) + " dB at the most (" + num (at, 0) + " Hz), +" + num (most) + " dB at the loudest");
    }
});

static test::Suite chorusSway ("mod: the Chorus sways as far and as fast as its knobs say, at every rate", []
{
    // the voice alone (Mix 100 %): how sharp and flat it gets
    const auto bend = [] (double fs, ChorusMode m, float rate, float depth)
    {
        const int window = juce::roundToInt (fs / 100.0);
        const auto y = follow (chorus (fs, sine (fs, 0.2 + 1.0 / rate, 1000.0, 0.2f), { true, m, rate, depth, 10.0f, 1.0f, 1.0f }), 0, fs, 1000.0, window);
        double most = 0.0;
        for (size_t i = 6; i < y.size(); ++i) most = juce::jmax (most, std::abs (std::arg (y[i] * std::conj (y[i - 1]))) / (kTurn * 1000.0 * window / fs));
        return 1200.0 * std::log2 (1.0 + most);
    };
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        const double b = bend (fs, ChorusMode::classic, 0.5f, 5.0f);
        check (b > 6.0 && b < 11.0, "Classic as it comes, " + num (fs / 1000.0) + "k: " + num (b) + " cents");
    }
    for (float rate : { 0.2f, 2.0f, 8.0f })
    {
        const double none = bend (48000.0, ChorusMode::classic, rate, 0.0f), full = bend (48000.0, ChorusMode::classic, rate, 10.0f);
        check (none < 0.1 && full > 2.0 && full < 45.0, "Rate " + num (rate) + ": Depth goes from " + num (none) + " to " + num (full) + " cents");
    }
    check (Chorus::toneHz (0.0f) < 2000.0f && Chorus::toneHz (10.0f) > 11000.0f, "Tone goes from dark to open");

    // what the window draws goes round as fast as the voices do
    Chorus part;
    part.prepare (48000.0);
    through (part, sine (48000.0, 0.5, 300.0, 0.1f), ChorusParams { true, ChorusMode::classic, 0.5f, 5.0f, 6.0f, 1.0f, 0.5f }, 64, [] (ChorusParams&, int) {});
    check (std::abs (part.getTurn() - 0.25f) < 0.01f, "Rate 0.5 Hz: a quarter turn in half a second");
});

static test::Suite chorusClicks ("mod: the Chorus's knobs and modes make no noise of their own", []
{
    constexpr double fs = 48000.0;
    constexpr float peak = 0.3f;
    const auto in = sine (fs, 1.8, 330.0, peak);
    const auto run = [&] (auto&& each)
    {
        Chorus part;
        part.prepare (fs);
        return above (through (part, in, ChorusParams { true, ChorusMode::classic, 0.5f, 5.0f, 6.0f, 1.0f, 0.5f }, kMaxChunk, each), fs, 5000.0, 480, peak);
    };
    const double start = run ([] (ChorusParams&, int) {});
    check (start < -60.0, "it comes in under a tone: " + num (start) + " dB above 5 kHz");
    const double modes = run ([] (ChorusParams& p, int s) { p.mode = (ChorusMode) ((s / 9600) % 3); });
    check (modes < -55.0, "from mode to mode: " + num (modes) + " dB");
    // a hand on each knob, from end to end and back in a second, as a host's automation says it
    struct Knob { const char* name; void (*set) (ChorusParams&, float); };
    for (const auto& k : { Knob { "Rate", [] (ChorusParams& p, float v) { p.rateHz = 0.05f + 7.95f * v; } }, { "Depth", [] (ChorusParams& p, float v) { p.depth = 10.0f * v; } },
                           { "Tone", [] (ChorusParams& p, float v) { p.tone = 10.0f * v; } }, { "Width", [] (ChorusParams& p, float v) { p.width = v; } }, { "Mix", [] (ChorusParams& p, float v) { p.mix = v; } } })
    {
        const double heard = run ([&k] (ChorusParams& p, int s) { const float t = 2.0f * (float) std::fmod (std::floor (s / 800.0) / 60.0, 1.0); k.set (p, t < 1.0f ? t : 2.0f - t); });
        check (heard < -65.0, juce::String (k.name) + " turned by hand: " + num (heard) + " dB");
    }
    // the sides of two guitars, very loud: in bounds
    check (finite (chorus (fs, noise (fs, 0.5, 1.0e6f), ChorusParams {})), "very loud: stays a number");
});

//==============================================================================
static test::Suite inPlugin ("mod: in the plug-in, Swirl and the Chorus are not there while they are off, and come and go without a click", []
{
    constexpr double fs = 48000.0;
    // only the part itself: the sections besides, the gate and the doubler are off
    const auto plain = []
    {
        auto p = test::prepared();
        for (auto* id : { &ids::ampPower, &ids::cabOn, &ids::gateOn, &ids::doublerOn }) test::set (*p, *id, 0.0f);
        p->setBoard ({});
        p->setRack ({});
        return p;
    };
    const auto in = sine (fs, 1.6, 330.0, 0.2f);
    const auto play = [&in] (StGuitarProcessor& p, std::function<void (int)> each)
    {
        p.prepareToPlay (fs, 512);
        Buf b (2, 512), all (2, in.getNumSamples() / 512 * 512);
        juce::MidiBuffer midi;
        for (int s = 0; s < all.getNumSamples(); s += 512)
        {
            each (s / 512);
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, s, 512);
            p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, s, b, c, 0, 512);
        }
        return all;
    };
    const auto without = play (*plain(), [] (int) {});
    for (bool pedal : { true, false })
    {
        const juce::String name = pedal ? "Swirl" : "the Chorus", id = pedal ? ids::phaserOn : ids::chorusOn;
        auto p = plain();
        if (pedal) p->setBoard (boardFromText ("phaser")); else p->setRack (rackFromText ("chorus"));
        test::set (*p, id, 0.0f);
        check (same (play (*p, [] (int) {}), 0, without, 0), name + " switched off: as if it weren't there");
        test::set (*p, id, 1.0f);
        const auto y = play (*p, [&] (int k) { if (k > 0 && k % 12 == 0) test::set (*p, id, (k / 12) % 2 == 0 ? 1.0f : 0.0f); });
        check (! same (y, 0, without, 0), name + " is heard");
        const double click = above (y, fs, 5000.0, 4800, 0.2f);
        check (click < -45.0, name + " switched on and off under a tone: " + num (click) + " dB above 5 kHz");
    }
});
