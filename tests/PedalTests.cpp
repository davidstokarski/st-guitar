#include "Harness.h"
#include <dsp/Engine.h>

using namespace stg;
using test::check;

// The board's pedals besides the Drive: what each does to a sound, and what none may do (click, add latency, cost much).
namespace
{
using Buf = juce::AudioBuffer<float>;
constexpr double fs = 48000.0;
juce::String num (double v, int places = 1) { return juce::String (v, places); }

/** A plucked string (or several): decaying harmonics, a new pick every `every` seconds. */
Buf plucked (double rate, double seconds, std::initializer_list<double> hz, double every, double ring, float peak = 0.3f)
{
    Buf b (2, (int) (rate * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double t = i / rate, since = std::fmod (t, every);
        double x = 0.0;
        for (double f : hz)
            for (int h = 1; h <= 10; ++h)
                x += std::sin (juce::MathConstants<double>::twoPi * f * h * since) * std::exp (-since / ring * (0.6 + 0.25 * h)) / h;
        x *= peak / (1.6 * (double) hz.size()) * juce::jmin (1.0, since * 2000.0) * juce::jmin (1.0, (every - since) * 500.0);
        b.setSample (0, i, (float) x);
        b.setSample (1, i, (float) x);
    }
    return b;
}

Buf sine (double rate, double seconds, double hz, float peak)
{
    Buf b (2, (int) (rate * seconds));
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, peak * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / rate));
    return b;
}

template <class P> Buf through (const Buf& in, P&& process)
{
    Buf out;
    out.makeCopyOf (in);
    for (int s = 0; s < out.getNumSamples(); s += kMaxChunk)
    {
        float* x[2] { out.getWritePointer (0, s), out.getWritePointer (1, s) };
        process (x, juce::jmin (kMaxChunk, out.getNumSamples() - s), s);
    }
    return out;
}

double levelDb (const Buf& b, double rate, double from, double to) { return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (0, (int) (from * rate), (int) ((to - from) * rate)), -160.0); }

/** The strength of one frequency (peak, dB). */
double partial (const Buf& b, double rate, double hz, double from, double to)
{
    const int a = (int) (from * rate), n = (int) ((to - from) * rate);
    double re = 0.0, im = 0.0, w = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / n), ph = juce::MathConstants<double>::twoPi * hz * i / rate;
        re += win * b.getSample (0, a + i) * std::cos (ph);
        im += win * b.getSample (0, a + i) * std::sin (ph);
        w += win;
    }
    return 20.0 * std::log10 (2.0 * std::sqrt (re * re + im * im) / w + 1.0e-9);
}

/** The largest second difference: a click stands out of a smooth sound. */
float bend (const Buf& b, int from = 2)
{
    float most = 0.0f;
    for (int i = juce::jmax (2, from); i < b.getNumSamples(); ++i) most = juce::jmax (most, std::abs (b.getSample (0, i) - 2.0f * b.getSample (0, i - 1) + b.getSample (0, i - 2)));
    return most;
}

bool finite (const Buf& b, float limit)
{
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) if (! (std::abs (b.getSample (c, i)) < limit)) return false;
    return true;
}
bool same (const Buf& a, const Buf& b) { for (int c = 0; c < 2; ++c) for (int i = 0; i < a.getNumSamples(); ++i) if (! juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i))) return false; return true; }

test::Suite sShift ("pedals: Transpose and Bend move a note by exactly that much, at once", []
{
    juce::String line;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int semi : { -24, -12, -5, -1, 3, 7, 12, 24 })
        {
            Transpose t;
            t.prepare (rate, kMaxChunk);
            TransposeParams p;
            p.on = true;
            p.semitones = (float) semi;
            const auto in = sine (rate, 1.0, 196.0, 0.3f);
            const auto out = through (in, [&] (float** x, int n, int) { t.process (x, n, p); });
            const double want = 196.0 * std::pow (2.0, semi / 12.0);
            const double there = partial (out, rate, want, 0.4, 0.95), before = partial (out, rate, 196.0, 0.4, 0.95);
            const auto name = num (rate / 1000.0) + " kHz, " + juce::String (semi) + " semitones";
            check (std::abs (there + 10.5) < 1.5, name + ": the new note is at " + num (there) + " dB");
            check (before < there - 25.0, name + ": the old one still sounds at " + num (before) + " dB");
            // sound within a few milliseconds of the pick
            int first = 0;
            while (first < out.getNumSamples() && std::abs (out.getSample (0, first)) < 0.05f) ++first;
            check (1000.0 * first / rate < 8.0, name + ": it starts after " + num (1000.0 * first / rate) + " ms");
        }
    // 0 semitones: the guitar itself
    Transpose t;
    t.prepare (fs, kMaxChunk);
    TransposeParams p;
    p.on = true;
    p.semitones = 0;
    const auto in = plucked (fs, 1.0, { 82.4, 123.6 }, 0.5, 0.4);
    check (same (through (in, [&] (float** x, int n, int) { t.process (x, n, p); }), in), "0 semitones changes something");

    // the treadle: half way is half the range, and it glides there without a click
    Bend b;
    b.prepare (fs, kMaxChunk);
    BendParams q;
    q.on = true;
    q.range = 12;
    q.position = 0.0f;
    const auto held = sine (fs, 3.0, 196.0, 0.3f);
    const auto out = through (held, [&] (float** x, int n, int s) { q.position = s < fs ? 0.0f : s < 2 * fs ? 0.5f : 1.0f; b.process (x, n, q); });
    check (std::abs (partial (out, fs, 196.0, 0.3, 0.9) + 10.5) < 0.5, "heel down: the note itself");
    check (partial (out, fs, 196.0 * std::sqrt (2.0), 1.4, 1.95) > -12.5, "half way: six semitones up");
    check (partial (out, fs, 392.0, 2.4, 2.95) > -12.5, "toe down: an octave up");
    check (bend (out, 4800) < 10.0f * bend (held), "moving the treadle clicks: " + num (bend (out, 4800) / bend (held), 2) + " times the note's own");
});

test::Suite sThicken ("pedals: Thicken adds the octave below", []
{
    const auto in = sine (fs, 1.5, 110.0, 0.3f);
    double last = -200.0;
    for (float amount : { 0.0f, 3.0f, 6.0f, 10.0f })
    {
        Thicken t;
        t.prepare (fs, kMaxChunk);
        ThickenParams p;
        p.on = true;
        p.amount = amount;
        p.highCut = 200.0f;
        const auto out = through (in, [&] (float** x, int n, int) { t.process (x, n, p); });
        const double below = partial (out, fs, 55.0, 0.5, 1.4), own = partial (out, fs, 110.0, 0.5, 1.4);
        if (amount <= 0.0f) { check (same (out, in), "Amount 0 changes something"); continue; }
        check (below > last + 1.5, "more Amount, more octave: " + num (below) + " dB");
        if (amount < 10.0f) check (own > -20.0, "the guitar itself stays: " + num (own) + " dB");
        last = below;
    }
    // Cut: how high the octave reaches
    double high[2] {};
    for (int k = 0; k < 2; ++k)
    {
        Thicken t;
        t.prepare (fs, kMaxChunk);
        ThickenParams p;
        p.on = true;
        p.amount = 5.0f;
        p.highCut = k == 0 ? 100.0f : 5000.0f;
        high[k] = partial (through (sine (fs, 1.5, 880.0, 0.3f), [&] (float** x, int n, int) { t.process (x, n, p); }), fs, 440.0, 0.5, 1.4);
    }
    check (high[1] > high[0] + 15.0, "Cut takes the octave's highs away: " + num (high[0]) + " and " + num (high[1]) + " dB");
});

test::Suite sChug ("pedals: Chug tightens the pick, not the ring", []
{
    // one hard pick of a low note after a rest
    Buf in = plucked (fs, 2.0, { 65.4 }, 1.0, 0.9);
    const auto run = [&] (float amount, float freq)
    {
        Chug c;
        c.prepare (fs, kMaxChunk);
        ChugParams p;
        p.on = true;
        p.amount = amount;
        p.frequency = freq;
        return through (in, [&] (float** x, int n, int) { c.process (x, n, p); });
    };
    const auto out = run (10.0f, 250.0f);
    const double early = levelDb (out, fs, 1.0, 1.05) - levelDb (in, fs, 1.0, 1.05), late = levelDb (out, fs, 1.6, 1.9) - levelDb (in, fs, 1.6, 1.9);
    std::cout << "  at 10 and 250 Hz: " << num (early) << " dB in a pick's first 50 ms, " << num (late) << " dB while it rings" << std::endl;
    check (early < -3.0, "the pick's lows go down: " + num (early) + " dB");
    check (std::abs (late) < 1.0, "the ringing note comes back: " + num (late) + " dB");
    const double gentle = levelDb (run (3.0f, 250.0f), fs, 1.0, 1.05) - levelDb (in, fs, 1.0, 1.05);
    check (gentle > early + 1.0 && gentle < 0.0, "less Amount, less of it: " + num (gentle) + " dB");
    const double low = levelDb (run (10.0f, 60.0f), fs, 1.0, 1.05) - levelDb (in, fs, 1.0, 1.05);
    check (low > early + 1.0, "a lower Freq leaves more: " + num (low) + " dB");
    // at Amount 0 only the crossover's phase is left: every level stays
    check (std::abs (levelDb (run (0.0f, 250.0f), fs, 0.0, 2.0) - levelDb (in, fs, 0.0, 2.0)) < 0.1, "Amount 0 changes the level");
});

test::Suite sGrowl ("pedals: Growl grinds the lows and keeps the guitar's level", []
{
    const auto in = plucked (fs, 2.0, { 73.4, 110.0 }, 0.5, 0.4);
    const auto run = [&] (float amount, float level)
    {
        Growl g;
        g.prepare (fs, kMaxChunk);
        GrowlParams p;
        p.on = true;
        p.amount = amount;
        p.level = level;
        return through (in, [&] (float** x, int n, int) { g.process (x, n, p); });
    };
    check (std::abs (levelDb (run (0.0f, 5.0f), fs, 0.2, 2.0) - levelDb (in, fs, 0.2, 2.0)) < 0.3, "Amount 0, Level 5: the guitar's own level");
    const double half = levelDb (run (5.0f, 5.0f), fs, 0.2, 2.0), loud = levelDb (run (5.0f, 10.0f), fs, 0.2, 2.0);
    check (std::abs (loud - half - 12.04) < 0.2, "Level 10 is four times Level 5: " + num (loud - half, 2) + " dB");
    // harmonics of a low note that the guitar did not have
    Growl g;
    g.prepare (fs, kMaxChunk);
    GrowlParams p;
    p.on = true;
    p.amount = 10.0f;
    p.level = 5.0f;
    const auto pure = sine (fs, 1.0, 80.0, 0.2f);
    const auto dirty = through (pure, [&] (float** x, int n, int) { g.process (x, n, p); });
    check (partial (dirty, fs, 240.0, 0.4, 0.95) > partial (dirty, fs, 80.0, 0.4, 0.95) - 20.0, "no third harmonic: " + num (partial (dirty, fs, 240.0, 0.4, 0.95)) + " dB");
});

test::Suite sSqueeze ("pedals: Squeeze holds what is loud, grabs in under a millisecond, lets go slowly", []
{
    const double rate = 96000.0;                                    // the engine's at 2x
    auto run = [&] (const Buf& in, SqueezeParams p) { Squeeze q; q.prepare (rate, kMaxChunk); return through (in, [&] (float** x, int n, int) { q.process (x, n, p); }); };
    const auto steady = [&] (double db, SqueezeParams p, double hz = 1000.0)
    {
        return partial (run (sine (rate, 1.0, 1000.0, (float) std::pow (10.0, db / 20.0)), p), rate, hz, 0.5, 0.95);
    };
    SqueezeParams p;
    // quiet notes pass by, louder all the same; loud ones are held at the ratio
    const double makeup = steady (-50.0, p) + 50.0;
    check (makeup > 4.0 && makeup < 7.0 && std::abs (steady (-40.0, p) + 40.0 - makeup) < 0.1, "below the threshold nothing is squeezed: " + num (makeup) + " dB louder");
    for (auto [ratio, most] : { std::pair { 4.0f, 0.32 }, std::pair { 8.0f, 0.20 }, std::pair { 20.0f, 0.13 } })
    {
        p.ratio = ratio;
        const double slope = (steady (-7.0, p) - steady (-13.0, p)) / 6.0;
        check (slope > 0.6 / ratio && slope < most, "ratio " + num (ratio, 0) + ": 6 dB more in, " + num (6.0 * slope, 2) + " dB more out");
    }
    // its lights say what it does
    p = {};
    Squeeze lit;
    lit.prepare (rate, kMaxChunk);
    through (sine (rate, 1.0, 1000.0, 0.5f), [&] (float** x, int n, int) { lit.process (x, n, p); });
    const double down = makeup - 6.02 - steady (-6.02, p);
    check (std::abs (lit.getGainReductionDb() - down) < 1.0, "the lights show " + num (lit.getGainReductionDb()) + " dB, it takes " + num (down) + " dB");
    // its colour grows with what it does
    check (steady (-6.0, p, 2000.0) > steady (-6.0, p) - 60.0 && steady (-30.0, p, 2000.0) < steady (-30.0, p) - 80.0, "the second harmonic comes with the squeeze");

    // a burst: how long the loud start gets through, and how long the quiet after it stays down
    auto burst = [&] (float attackMs, float releaseMs)
    {
        SqueezeParams q;
        q.attackMs = attackMs;
        q.releaseMs = releaseMs;
        auto in = sine (rate, 6.0, 4000.0, 0.5f);
        for (int i = 0; i < in.getNumSamples(); ++i) if (i < (int) rate || i >= (int) (2.0 * rate)) for (int c = 0; c < 2; ++c) in.setSample (c, i, 0.01f * in.getSample (c, i));
        const auto out = run (in, q);
        const auto level = [&] (double at, double width) { return levelDb (out, rate, at, at + width); };
        const double held = level (1.9, 0.05), free = level (0.9, 0.05);
        double grab = 0.0, back = 0.0;
        while (grab < 0.05 && level (1.0 + grab, 0.0005) > held + 3.0) grab += 0.00025;
        while (back < 3.9 && level (2.001 + back, 0.005) < free - 3.0) back += 0.005;
        return std::pair { 1000.0 * grab, 1000.0 * back };
    };
    const auto [fastGrab, fastBack] = burst (0.02f, 50.0f);
    const auto [slowGrab, slowBack] = burst (0.8f, 1100.0f);
    check (fastGrab < 1.0 && slowGrab > fastGrab && slowGrab < 6.0, "it grabs within " + num (fastGrab, 2) + " .. " + num (slowGrab, 2) + " ms");
    check (fastBack > 80.0 && fastBack < 900.0 && slowBack > 2.0 * fastBack, "it has let go after " + num (fastBack, 0) + " .. " + num (slowBack, 0) + " ms");

    // Dry puts the guitar back under it; a guitar comes out about as loud as it went in, more even
    const auto guitar = plucked (rate, 4.0, { 110.0, 164.8 }, 0.5, 0.25, 0.4f);
    const auto out = run (guitar, {});
    const double change = levelDb (out, rate, 0.5, 4.0) - levelDb (guitar, rate, 0.5, 4.0);
    const double before = levelDb (guitar, rate, 1.0, 1.05) - levelDb (guitar, rate, 1.4, 1.45), after = levelDb (out, rate, 1.0, 1.05) - levelDb (out, rate, 1.4, 1.45);
    check (std::abs (change) < 4.0 && after < before - 3.0, "a guitar: " + num (change) + " dB louder, from pick to ring " + num (before) + " -> " + num (after) + " dB");
    p.dry = 10.0f;
    check (steady (-6.0, p) > steady (-6.0, {}) + 4.0, "Dry adds the guitar as it came in");
});

//==============================================================================
struct All
{
    Growl growl; Chug chug; Transpose transpose; Thicken thicken; Bend bend; Squeeze squeeze; SoftDrive soft;
    GrowlParams g; ChugParams c; TransposeParams t; ThickenParams k; BendParams b; SqueezeParams s; SoftParams e;
    void prepare (double rate) { growl.prepare (rate, kMaxChunk); chug.prepare (rate, kMaxChunk); transpose.prepare (rate, kMaxChunk); thicken.prepare (rate, kMaxChunk); bend.prepare (rate, kMaxChunk); squeeze.prepare (rate, kMaxChunk); soft.prepare (rate, kMaxChunk); g.on = c.on = t.on = k.on = b.on = s.on = true; }
    void process (int which, float* const* x, int n)
    {
        if (which == 0) growl.process (x, n, g);
        else if (which == 1) chug.process (x, n, c);
        else if (which == 2) transpose.process (x, n, t);
        else if (which == 3) thicken.process (x, n, k);
        else if (which == 4) bend.process (x, n, b);
        else if (which == 5) squeeze.process (x, n, s);
        else soft.process (x, n, e);
    }
};
const char* pedalNames[] = { "Growl", "Chug", "Transpose", "Thicken", "Bend", "Squeeze", "Ember" };

test::Suite sAbuse ("pedals: knobs thrown around, noise, silence: nothing breaks, two equal channels stay equal", []
{
    juce::Random r (11);
    juce::ScopedNoDenormals quick;
    for (double rate : { 44100.0, 96000.0, 192000.0 })
        for (int which = 0; which < 7; ++which)
        {
            auto a = std::make_unique<All>();
            a->prepare (rate);
            const auto name = juce::String (pedalNames[which]) + " at " + num (rate / 1000.0) + " kHz: ";
            auto in = plucked (rate, 3.0, { 61.7, 92.5, 123.5 }, 0.13, 0.2, 0.9f);
            for (int i = (int) (2.0 * rate); i < (int) (2.2 * rate); ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i, (i * 7919) % 97 > 48 ? 1.5f : -1.5f);
            const auto out = through (in, [&] (float** x, int n, int s)
            {
                if ((s / kMaxChunk) % 37 == 0)
                {
                    a->g.amount = r.nextFloat() * 10.0f; a->g.level = r.nextFloat() * 10.0f;
                    a->c.amount = r.nextFloat() * 10.0f; a->c.frequency = 20.0f * std::pow (125.0f, r.nextFloat());
                    a->t.semitones = (float) (r.nextInt (49) - 24);
                    a->k.amount = r.nextFloat() * 10.0f; a->k.highCut = 20.0f * std::pow (1000.0f, r.nextFloat());
                    a->s.input = r.nextFloat() * 10.0f; a->s.output = r.nextFloat() * 6.0f; a->s.ratio = 4.0f + 16.0f * r.nextFloat(); a->s.dry = r.nextFloat() * 10.0f;
                    a->s.attackMs = 0.02f + 0.78f * r.nextFloat(); a->s.releaseMs = 50.0f + 1050.0f * r.nextFloat();
                    a->e.gain = r.nextFloat() * 10.0f; a->e.tone = r.nextFloat() * 10.0f; a->e.volume = r.nextFloat() * 10.0f;
                    a->b.range = (float) (r.nextInt (49) - 24); a->b.position = r.nextFloat();
                }
                a->process (which, x, n);
            });
            check (finite (out, 40.0f), name + "runs away");
            bool equal = true;
            for (int i = 0; i < out.getNumSamples(); ++i) equal = equal && juce::exactlyEqual (out.getSample (0, i), out.getSample (1, i));
            check (equal, name + "a mono guitar comes out as two different channels");
            const auto rest = through (sine (rate, 3.0, 100.0, 0.0f), [&] (float** x, int n, int) { a->process (which, x, n); });
            check (levelDb (rest, rate, 2.5, 3.0) < -140.0, name + "silence doesn't come back: " + num (levelDb (rest, rate, 2.5, 3.0)) + " dB");
        }
});

test::Suite sCost ("pedals: what each costs", []
{
    juce::ScopedNoDenormals quick;
    double total = 0.0;
    for (int which = 0; which < 7; ++which)
    {
        auto a = std::make_unique<All>();
        a->prepare (96000.0);                                               // the engine's rate at 2x
        a->t.semitones = -5;
        a->b.position = 0.7f;
        const auto in = plucked (96000.0, 2.0, { 61.7, 92.5, 123.5 }, 0.3, 0.3);
        double best = 1.0e9;
        for (int k = 0; k < 3; ++k)
        {
            const double from = test::threadMs();
            through (in, [&] (float** x, int n, int) { a->process (which, x, n); });
            best = juce::jmin (best, (test::threadMs() - from) / 2.0);
        }
        std::cout << "  " << pedalNames[which] << " " << num (best, 2) << " ms per second" << std::endl;
        total += best;
    }
   #if ! JUCE_DEBUG
    check (total < 70.0, "the seven together: " + num (total) + " ms per second of sound");
   #endif
});

test::Suite sBoard ("pedals: on the board, in the plug-in", []
{
    auto p = test::prepared();
    p->setBoard (boardFromText ("transpose,bend,thicken,squeeze,chug,growl,soft,drive"));
    check (p->getBoard().pack() == boardFromText (toText (p->getBoard())).pack(), "the board as text and back");
    const int latency = p->getLatencySamples();
    const juce::String switches[] = { ids::transposeOn, ids::bendOn, ids::thickenOn, ids::squeezeOn, ids::chugOn, ids::growlOn, ids::softOn, ids::driveOn };
    juce::MidiBuffer midi;
    const auto play = [&] (int blocks)
    {
        const auto in = plucked (fs, blocks * 512 / fs, { 82.4, 123.6 }, 0.25, 0.3);
        Buf out (2, blocks * 512), b (2, 512);
        for (int k = 0; k < blocks; ++k)
        {
            for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, in, c, k * 512, 512);
            p->processBlock (b, midi);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, k * 512, b, c, 0, 512);
        }
        return out;
    };
    for (auto& id : switches) test::set (*p, id, 1.0f);
    test::set (*p, ids::transposeSemitones, -2.0f);
    test::set (*p, ids::bendPosition, 50.0f);
    check (finite (play (120), 8.0f), "all of them at once");
    check (p->getLatencySamples() == latency, "the pedals add latency");
    // each one in and out while a chord rings: audible, and no broken samples
    for (auto& id : switches)
    {
        test::set (*p, id, 0.0f);
        const auto off = play (40);
        test::set (*p, id, 1.0f);
        const auto on = play (40);
        check (finite (off, 8.0f) && finite (on, 8.0f), id + ": switching");
    }
});
} // namespace
