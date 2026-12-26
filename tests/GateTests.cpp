#include "Harness.h"
#include "Phrases.h"
#include <dsp/Gate.h>
#include <dsp/Shifter.h>
#include <atomic>
#include <thread>

// The gate on a guitar that dies away, is played softly, is stopped, or only hums; and how the shifter hears a pick and keeps a
// chord's notes. The gate's plain numbers (how much, how fast, Release, Delta) are in FxTests.cpp.
namespace
{
using namespace stg;
using test::check;
using test::Phrase;
using Samples = std::vector<float>;

juce::String num (double v, int places = 1) { return juce::String (v, places); }
double db (double power) { return 10.0 * std::log10 (power + 1.0e-20); }

/** The loudest sample of every 25 ms, dB: long enough not to follow the wave. */
std::vector<double> envelope (const Samples& x, double fs, double ms = 25.0)
{
    std::vector<double> e;
    const auto n = (size_t) (fs * ms * 0.001);
    for (size_t i = 0; i + n <= x.size(); i += n)
    {
        float top = 0.0f;
        for (size_t k = 0; k < n; ++k) top = juce::jmax (top, std::abs (x[i + k]));
        e.push_back (20.0 * std::log10 (top + 1.0e-9));
    }
    return e;
}

double power (const Samples& x, double from, double to, double fs)
{
    double sum = 0.0;
    const auto a = (size_t) (from * fs), e = juce::jmin (x.size(), (size_t) (to * fs));
    for (size_t i = a; i < e; ++i) sum += (double) x[i] * x[i];
    return sum / (double) (e - a);
}

struct Gated
{
    Samples out;
    float floorDb = 0.0f, detectorDb = 0.0f;                                // what it has learned; what the display's lamp goes by, at the end
    std::vector<float> open;                                                // after every chunk
    double perSecond = 1000.0;                                              // chunks
    float openAt (double seconds) const { return open[(size_t) (seconds * perSecond)]; }
};
Gated gated (const Samples& in, double fs, float threshold, float releaseMs = 15.0f)
{
    Gate g;
    g.prepare (fs);
    GateParams p;
    p.thresholdDb = threshold;
    p.releaseMs = releaseMs;
    Gated r;
    r.out = in;
    auto right = in;
    const int chunk = juce::jmin (kMaxChunk, (int) (fs * 0.001));
    r.perSecond = fs / chunk;
    juce::ScopedNoDenormals quick;
    for (size_t at = 0; at < in.size(); at += (size_t) chunk)
    {
        float* x[2] { r.out.data() + at, right.data() + at };
        g.process (x, (int) juce::jmin ((size_t) chunk, in.size() - at), p);
        r.open.push_back (g.getOpen());
    }
    r.floorDb = g.getNoiseFloorDb();
    r.detectorDb = g.history.read (g.history.getWritten() - 1).detDb;
    return r;
}

/** How often the gate's own gain rises again by `rise` dB after it has fallen by as much. */
int swells (const std::vector<double>& gainDb, double rise)
{
    int count = 0;
    double high = gainDb.front(), low = high;
    bool falling = false;
    for (double v : gainDb)
    {
        if (! falling)
        {
            high = juce::jmax (high, v);
            if (v < high - rise) { falling = true; low = v; }
        }
        else
        {
            low = juce::jmin (low, v);
            if (v > low + rise) { ++count; falling = false; high = v; }
        }
    }
    return count;
}

test::Suite sDying ("gate: a chord that dies away fades once", []
{
    juce::String line;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (auto* notes : { &test::openE, &test::openAm, &test::powerE })
        {
            if (fs > 50000.0 && notes != &test::openE) continue;            // the same detector, only slower to play
            Phrase g (fs, 7.0);
            g.strum (0.6, *notes);
            const auto in = g.played (-20.0, -72.0, -96.0);                 // a single coil: quiet, and it hums
            const auto r = gated (in, fs, -50.0f);
            const auto before = envelope (in, fs), after = envelope (r.out, fs);
            std::vector<double> gain;
            for (size_t i = 26; i < before.size(); ++i) gain.push_back (juce::jmax (-40.0, after[i] - before[i]));
            const int count = swells (gain, 4.0);
            const auto shut = (double) (std::find_if (gain.begin(), gain.end(), [] (double v) { return v < -20.0; }) - gain.begin()) * 0.025;
            if (notes == &test::openE) line << num (fs / 1000.0) << " kHz " << num (shut, 2) << " s  ";
            check (count == 0, juce::String ((int) notes->size()) + " strings at " + num (fs / 1000.0) + " kHz: the sound comes back " + juce::String (count) + " times");
            check (shut > 1.0 && shut < 6.0, "it closes after " + num (shut, 2) + " s");
            double steepest = 0.0;
            for (size_t i = 4; i < gain.size(); ++i) steepest = juce::jmax (steepest, gain[i - 4] - gain[i]);
            check (steepest < 14.0, "it fades, it isn't cut off: " + num (steepest) + " dB in 100 ms");
        }
    std::cout << "  an E chord is 20 dB down after: " << line << std::endl;
});

test::Suite sSoft ("gate: what is played softly comes through", []
{
    constexpr double fs = 48000.0;
    constexpr float threshold = -62.0f;
    // a hammer-on over a note that has died away to where the gate begins to shut
    for (double softly : { -56.0, -50.0 })
    {
        Phrase first (fs, 6.0), second (fs, 6.0, 4), noise (fs, 6.0);
        first.pluck (0.5, 57, 0.6, 4.0);
        second.pluck (4.5, 59, 0.3);
        auto in = first.played (-32.0, -200.0, -200.0);
        const auto on = second.played (softly, -200.0, -200.0), hum = noise.hum (-84.0, -98.0);
        for (size_t i = 0; i < in.size(); ++i) in[i] += on[i] + hum[i];
        const auto r = gated (in, fs, threshold);
        const double start = db (power (r.out, 4.505, 4.54, fs) / power (in, 4.505, 4.54, fs)), whole = db (power (r.out, 4.5, 5.0, fs) / power (in, 4.5, 5.0, fs));
        std::cout << "  a hammer-on at " << num (softly, 0) << " dBFS, threshold " << num (threshold, 0) << ": " << num (start, 2) << " dB in its first 40 ms, " << num (whole, 2) << " dB in all" << std::endl;
        check (start > -1.0 && whole > -0.5, "a soft legato note is eaten");
    }
    // quiet picking
    {
        Phrase g (fs, 5.0);
        int i = 0;
        for (int note : { 40, 52, 56, 59, 64, 59, 56, 52, 45, 57, 61, 64 }) g.pluck (0.5 + 0.33 * i++, note, 0.3);
        const auto in = g.played (-48.0, -84.0, -98.0);
        const auto r = gated (in, fs, threshold);
        const double lost = db (power (r.out, 0.5, 4.5, fs) / power (in, 0.5, 4.5, fs));
        std::cout << "  an arpeggio at -48 dBFS loses " << num (-lost, 2) << " dB" << std::endl;
        check (lost > -0.3, "a soft arpeggio");
    }
    // the volume knob turned up under a chord: it is there from near the threshold on, without a click
    for (double seconds : { 0.3, 1.0, 3.0 })
    {
        Phrase g (fs, seconds + 1.5);
        g.strum (0.0, test::openE);
        auto in = g.played (-12.0, -200.0, -200.0);
        const auto hum = g.hum (-84.0, -98.0);
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double at = juce::jlimit (0.0, 1.0, ((double) i / fs - 0.5) / seconds);
            in[i] = (at > 0.0 ? in[i] * (float) std::pow (10.0, (at - 1.0) * 70.0 / 20.0) : 0.0f) + hum[i];
        }
        const auto r = gated (in, fs, threshold);
        const auto before = envelope (in, fs), after = envelope (r.out, fs);
        size_t i = 24;
        while (i < before.size() && after[i] < before[i] - 3.0) ++i;
        check (i < before.size() && before[i] < threshold + 8.0, "a swell of " + num (seconds) + " s is heard from " + num (before[juce::jmin (i, before.size() - 1)]) + " dBFS on");
        bool stays = true;
        for (; i < before.size(); ++i) stays = stays && after[i] > before[i] - 3.0;
        check (stays, "a swell of " + num (seconds) + " s has a hole in it");
    }
});

test::Suite sStops ("gate: a hand on the strings shuts it at once, whatever it does for a dying chord", []
{
    juce::String line;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        Phrase g (fs, 4.0);
        for (int i = 0; i < 12; ++i) g.strum (0.5 + 0.25 * i, test::powerE, 0.1);
        const auto in = g.played (-12.0, -78.0, -98.0);
        const auto r = gated (in, fs, -56.0f);
        double slowest = 0.0, loudest = -200.0;
        for (int i = 2; i < 12; ++i)
        {
            const double stop = 0.5 + 0.25 * i + 0.1;
            for (int ms = 0; ms < 140; ++ms) if (r.openAt (stop + 0.001 * ms) > 0.1f) slowest = juce::jmax (slowest, (double) ms);
            loudest = juce::jmax (loudest, db (power (r.out, stop + 0.09, stop + 0.14, fs)));
        }
        line << num (fs / 1000.0) << " kHz " << num (slowest, 0) << " ms, " << num (loudest) << " dBFS  ";
        check (slowest < 75.0, "it shuts " + num (slowest, 0) + " ms after the hand at " + num (fs / 1000.0) + " kHz");
        check (loudest < -110.0, "between two chugs there is " + num (loudest, 0) + " dBFS left");
    }
    std::cout << "  20 dB down after the hand, and what is left between: " << line << std::endl;
});

test::Suite sHum ("gate: it learns a hum over its threshold, and nothing else", []
{
    constexpr double fs = 48000.0;
    // a hum whose tops stand 3 dB over the threshold, after a chord: gone two seconds later, and the next note is there
    {
        Phrase g (fs, 9.0);
        g.strum (0.5, test::powerE, 1.5);
        g.pluck (7.0, 57, 0.5);
        auto in = g.played (-12.0, -72.0, -96.0);
        const auto tops = envelope (in, fs);
        const float threshold = (float) tops[(size_t) (6.0 / 0.025)] - 3.0f;
        const auto r = gated (in, fs, threshold);
        const double left = db (power (r.out, 4.5, 6.9, fs)), was = db (power (in, 4.5, 6.9, fs));
        const double note = db (power (r.out, 7.0, 7.5, fs) / power (in, 7.0, 7.5, fs));
        std::cout << "  a hum with its tops 3 dB over the threshold: " << num (was) << " dBFS goes to " << num (left) << ", the note after it changes by " << num (note, 2) << " dB; taken for "
                  << num (r.floorDb) << " dB" << std::endl;
        check (left < was - 40.0, "a hum over the threshold stays: " + num (left) + " dBFS");
        check (std::abs (note) < 0.3, "the note after it");
        check (gated ({ in.begin(), in.begin() + (std::ptrdiff_t) (6.0 * fs) }, fs, threshold).detectorDb < threshold, "the panel's lamp says Playing for a hum");
    }
    // a note held for long, and the tail of a dying one, are not noise
    {
        Samples in ((size_t) (6.0 * fs));
        for (size_t i = 0; i < in.size(); ++i) in[i] = 0.01f * (float) std::sin (0.0288 * (double) i);
        const auto held = gated (in, fs, -62.0f);
        check (held.floorDb < -100.0f && db (power (held.out, 4.0, 6.0, fs) / power (in, 4.0, 6.0, fs)) > -1.0, "a steady tone 22 dB over the threshold is taken for noise");
    }
    double most = -200.0;
    for (int seed : { 3, 4, 5 })
        for (auto* notes : { &test::openE, &test::openAm })
        {
            Phrase g (fs, 10.0, seed);
            g.strum (0.2, *notes);
            const auto noise = envelope (g.hum (-84.0, -98.0), fs);
            const auto r = gated (g.played (-6.0, -84.0, -98.0), fs, -62.0f);
            most = juce::jmax (most, (double) r.floorDb - *std::max_element (noise.begin(), noise.end()));
        }
    std::cout << "  the tails of six chords raise what it takes for the noise by " << num (juce::jmax (0.0, most)) << " dB at most" << std::endl;
    check (most < 2.0, "a chord's tail is taken for noise: " + num (most) + " dB");
});

test::Suite sNothing ("gate: Strength 0 gives back the guitar bit for bit; moving its knobs in a hum doesn't click", []
{
    constexpr double fs = 48000.0;
    Phrase g (fs, 3.0);
    g.strum (0.3, test::openE, 1.2);
    const auto in = g.played (-20.0, -66.0, -90.0);
    Gate gate;
    gate.prepare (fs);
    GateParams p;
    p.strength = 0.0f;
    auto left = in, right = in;
    for (size_t at = 0; at + 64 <= in.size(); at += 64)
    {
        float* x[2] { left.data() + at, right.data() + at };
        gate.process (x, 64, p);
    }
    check (std::equal (in.begin() + 4800, in.end() - 64, left.begin() + 4800), "Strength 0");

    p.strength = 1.0f;
    const auto hum = g.hum (-60.0, -80.0);
    left = right = hum;
    float own = 0.0f, made = 0.0f;
    for (size_t at = 0; at + 64 <= hum.size(); at += 64)
    {
        p.thresholdDb = (at / 6400) % 2 == 0 ? -40.0f : -80.0f;
        p.releaseMs = (at / 9600) % 2 == 0 ? 1.0f : 300.0f;
        float* x[2] { left.data() + at, right.data() + at };
        gate.process (x, 64, p);
    }
    for (size_t i = 1; i < hum.size(); ++i)
    {
        own = juce::jmax (own, std::abs (hum[i] - hum[i - 1]));
        made = juce::jmax (made, std::abs (left[i] - left[i - 1]));
    }
    check (made < 1.3f * own, "a click of " + num (made / own, 2) + " times the hum's own steps");
});

test::Suite sSides ("gate: each side has its own, and broken samples leave nothing behind", []
{
    constexpr double fs = 48000.0;
    Phrase a (fs, 4.0), b (fs, 4.0, 4);
    a.strum (0.3, test::openE, 1.0);
    b.pluck (2.0, 57);
    const auto one = a.played (-14.0, -78.0, -96.0), two = b.played (-20.0, -70.0, -90.0);
    const auto both = [&] (bool broken)
    {
        Gate g;
        g.prepare (fs);
        std::pair<Samples, Samples> r { one, two };
        if (broken) for (size_t i = 0; i < 300; ++i) { r.first[i] = std::numeric_limits<float>::quiet_NaN(); r.second[i] = i % 2 == 0 ? 1.0e30f : -std::numeric_limits<float>::infinity(); }
        juce::ScopedNoDenormals quick;
        for (size_t at = 0; at + 64 <= one.size(); at += 64)
        {
            float* x[2] { r.first.data() + at, r.second.data() + at };
            g.process (x, 64, {});
        }
        return r;
    };
    const auto fine = both (false), broken = both (true);
    const auto left = gated (one, fs, GateParams().thresholdDb), right = gated (two, fs, GateParams().thresholdDb);
    float apart = 0.0f;
    bool finite = true;
    for (size_t i = 0; i + 64 <= one.size(); ++i)
    {
        apart = juce::jmax (apart, std::abs (fine.first[i] - left.out[i]), std::abs (fine.second[i] - right.out[i]));
        finite = finite && std::isfinite (broken.first[i]) && std::isfinite (broken.second[i]);
    }
    check (apart < 1.0e-6f, "two different sides are not gated as each would be alone: " + num (apart, 7));
    check (finite, "NaN comes out");
    check (db (power (broken.first, 0.3, 1.0, fs) / power (fine.first, 0.3, 1.0, fs)) > -0.5, "broken samples keep the gate shut");
});

test::Suite sOneAgain ("gate: one channel again once both sides are the same, but not in a stereo guitar's pause", []
{
    constexpr double fs = 48000.0;
    // the guitar on both sides, but until `split` the right one has only its socket's hiss
    const auto play = [&] (double seconds, double split, auto&& right, auto&& each)
    {
        Phrase phrase (fs, seconds), hiss (fs, seconds, 3);
        for (double t = 1.5; t < seconds - 2.0; t += 3.5) phrase.strum (t, test::openE, 0.7);
        Samples x[2] { phrase.played (-14.0, -72.0, -90.0), hiss.played (-120.0, -90.0, -100.0) };
        for (size_t i = (size_t) (split * fs); i < x[0].size(); ++i) x[1][i] = right (x[0][i], x[1][i], (double) i / fs);
        Gate g;
        g.prepare (fs);
        juce::ScopedNoDenormals quick;
        for (size_t at = 0; at + 64 <= x[0].size(); at += 64)
        {
            float* now[2] { x[0].data() + at, x[1].data() + at };
            g.process (now, 64, {});
            each (g, now, (double) at / fs);
        }
    };
    for (double split : { 0.01, 1.4 })
    {
        double since = -1.0;
        float step = 0.0f, after = 0.0f;
        int wasRunning = 0;
        std::array<float, 64> last {};
        play (9.0, split, [] (float left, float, double) { return left; }, [&] (Gate& g, float** x, double t)
        {
            float apart = 0.0f;
            for (int i = 0; i < 64; ++i) apart = juce::jmax (apart, std::abs (x[0][i] - x[1][i]));
            if (g.getChannels() == 1 && wasRunning == 2) { since = t; step = last[0]; }
            if (since >= 0.0) after = juce::jmax (after, apart);
            last[0] = apart;
            wasRunning = g.getChannels();
        });
        std::cout << "  the same from " << num (split, 2) << " s on: one channel from " << num (since, 2) << " s, the sides " << num (20.0 * std::log10 (step + 1.0e-9)) << " dBFS apart just before" << std::endl;
        check (since > 0.0 && since < 6.0, "the same from " + num (split, 2) + " s on, and it goes on working out two channels");
        check (step < 1.0e-4f && juce::exactlyEqual (after, 0.0f), "a step where the second channel is let go");
    }

    // two sides with their own noise, and a pause of nothing at all in both
    double before = 0.0, later = 0.0;                                       // the right one's, dB
    const auto rightNoise = [] (const Gate& g) { return g.getProfile().fromFirstOccurrenceOf ("|", false, false).getDoubleValue(); };
    int fewest = 2;
    Phrase quiet (fs, 8.0), loud (fs, 8.0, 5);
    Samples x[2] { quiet.played (-120.0, -80.0, -84.0), loud.played (-120.0, -62.0, -74.0) };
    for (auto& side : x) std::fill (side.begin() + (int) (4.0 * fs), side.begin() + (int) (7.0 * fs), 0.0f);
    Gate g;
    g.prepare (fs);
    for (size_t at = 0; at + 64 <= x[0].size(); at += 64)
    {
        float* now[2] { x[0].data() + at, x[1].data() + at };
        g.process (now, 64, {});
        const double t = (double) at / fs;
        if (t < 3.9) before = rightNoise (g);
        if (t > 4.0) fewest = juce::jmin (fewest, g.getChannels());
        if (t < 7.05) later = rightNoise (g);
    }
    std::cout << "  the right side's own noise is " << num (before) << " dB, after a pause " << num (later) << std::endl;
    check (before < 0.0 && std::abs (later - before) < 0.5 && fewest == 2, "after a pause the right side has forgotten its own noise: " + num (later) + " dB instead of " + num (before));
    // nor when the host starts again, or a session opens, with nothing on the track yet
    const auto learned = g.getProfile();
    const double own = rightNoise (g);
    Gate opened;
    opened.prepare (fs);
    opened.setProfile (learned);
    g.reset();
    for (auto* one : { &g, &opened })
    {
        float nothing[2][64] {};
        float* now[2] { nothing[0], nothing[1] };
        for (int k = 0; k < 750; ++k) one->process (now, 64, {});
        check (one->getProfile() == learned, juce::String (one == &g ? "the host's reset" : "a new session") + " and a second of silence: the right side's noise is " + num (rightNoise (*one)) + " dB instead of " + num (own));
    }
});

test::Suite sSaved ("gate: a noise that a session brings is saved whole, also while the audio thread is taking it", []
{
    Gate g;
    g.prepare (48000.0);
    std::atomic<bool> stop { false };
    std::atomic<int> blocks { 0 };
    std::thread audio ([&]
    {
        juce::ScopedNoDenormals quick;
        float quiet[2][32] {};
        for (; ! stop.load(); ++blocks) { float* x[2] { quiet[0], quiet[1] }; g.process (x, 32, {}); }
    });
    while (blocks.load() == 0) std::this_thread::yield();
    // each a noise of its own: another's, half of one and none are all wrong
    const juce::String profiles[] { "-73.7 -80.0 -81.0 -82.0 -83.0 -84.0|-73.7 -80.0 -81.0 -82.0 -83.0 -84.0", "", "-55.5 -60.0 -61.0 -62.0 -63.0 -64.0|-55.5 -60.0 -61.0 -62.0 -63.0 -64.0" };
    int wrong = 0;
    juce::String first;
    for (int i = 0; i < 60000; ++i)
    {
        const auto& given = profiles[i % 3];
        g.setProfile (given);
        for (int k = 0; k < 3; ++k)
            if (const auto now = g.getProfile(); now != given) { if (++wrong == 1) first = now + " instead of " + given; }
    }
    stop = true;
    audio.join();
    check (wrong == 0, juce::String (wrong) + " of 180000 are another one's, or half of it: " + first);

    // and once it has it, what it learns from then on is saved
    Gate later;
    later.prepare (48000.0);
    later.setProfile (profiles[0]);
    juce::Random random (1);
    for (int i = 0; i < 48000 * 3 / 32; ++i)
    {
        float l[32], r[32];
        for (int k = 0; k < 32; ++k) l[k] = r[k] = 0.0008f * (random.nextFloat() - 0.5f) + 0.0006f * std::sin (6.2831853f * 50.0f * (float) (i * 32 + k) / 48000.0f);
        float* x[2] { l, r };
        later.process (x, 32, {});
    }
    check (later.getProfile() != profiles[0] && later.getProfile().isNotEmpty(), "3 s of another hum, and it still says the session's: " + later.getProfile());
});

//==============================================================================
// Picks, and a chord's notes shifted
//==============================================================================
Samples shifted (const Samples& in, double fs, float semitones)
{
    Shifter s;
    s.prepare (fs);
    auto left = in, right = in;
    juce::ScopedNoDenormals quick;
    for (size_t at = 0; at < in.size(); at += (size_t) kMaxChunk)
    {
        float* x[2] { left.data() + at, right.data() + at };
        s.process (x, (int) juce::jmin ((size_t) kMaxChunk, in.size() - at), semitones, true);
    }
    return left;
}

std::vector<int> picks (const Samples& in, double fs)
{
    PickDetector d;
    d.prepare (fs);
    std::vector<int> at;
    for (size_t i = 0; i < in.size(); ++i) if (d.next (in[i])) at.push_back ((int) i - d.sinceLast());
    return at;
}

test::Suite sPicks ("picks: they are heard, on time, and a ringing chord has none", []
{
    juce::String line;
    for (double fs : { 44100.0, 48000.0, 192000.0 })
    {
        // played: strums, mutes, a line; ringing: chords whose strings beat against each other
        Phrase g (fs, 5.0);
        std::vector<double> times;
        for (int i = 0; i < 10; ++i) { times.push_back (0.1 + 0.11 * i); g.strum (times.back(), { 40, 47 }, 0.1, 0.9, false, true); }
        for (int i = 0; i < 4; ++i) { times.push_back (1.4 + 0.4 * i); g.strum (times.back(), i % 2 == 0 ? test::openE : test::openA, 0.38, 0.9); }
        for (int i = 0; i < 8; ++i) { times.push_back (3.1 + 0.2 * i); g.pluck (times.back(), 57 + 3 * (i % 5), 0.8, 0.21); }
        int missed = 0, extra = 0;
        double latest = 0.0;
        const auto heard = picks (g.played (-12.0, -72.0, -96.0), fs);
        for (double t : times)
        {
            const auto found = std::find_if (heard.begin(), heard.end(), [&] (int at) { return at > (t - 0.004) * fs && at < (t + 0.035) * fs; });   // a strum takes 28 ms
            if (found == heard.end()) ++missed;
            else latest = juce::jmax (latest, 1000.0 * (*found / fs - t));
        }
        for (int at : heard) if (at > 0.05 * fs && std::none_of (times.begin(), times.end(), [&] (double t) { return at > (t - 0.004) * fs && at < (t + 0.06) * fs; })) ++extra;
        int ringing = 0;
        for (auto& notes : { std::vector<int> { 52, 56 }, std::vector<int> { 52, 55 }, std::vector<int> { 60, 64 }, test::openE, test::openAm })
        {
            if (fs > 50000.0) break;
            Phrase r (fs, 3.0);
            r.strum (0.1, notes);
            for (int at : picks (r.played (-12.0, -72.0, -96.0), fs)) if (at > 0.2 * fs) ++ringing;
        }
        line << num (fs / 1000.0) << " kHz: " << missed << " of " << (int) times.size() << " missed, " << extra << " too many, " << ringing << " in the ringing chords, begun " << num (latest, 1) << " ms late at most;  ";
        check (missed <= 1, "misses " + juce::String (missed) + " picks at " + num (fs / 1000.0) + " kHz");
        check (extra <= 1 && ringing <= 1, "hears picks nobody played at " + num (fs / 1000.0) + " kHz: " + juce::String (extra) + " and " + juce::String (ringing));
    }
    std::cout << "  " << line << std::endl;
});

/** The power of a sound by frequency, 0.4 to 1.76 s (a window that shuts out a tone's neighbours). */
struct Spectrum
{
    static constexpr int order = 16;
    std::vector<float> bins;
    double width;
    Spectrum (const Samples& x, double fs) : bins (2u << order, 0.0f), width (fs / (1 << order))
    {
        for (int i = 0; i < 1 << order; ++i)
        {
            const double t = juce::MathConstants<double>::twoPi * i / (1 << order);
            bins[(size_t) i] = x[(size_t) (0.4 * fs) + (size_t) i] * (float) (0.42 - 0.5 * std::cos (t) + 0.08 * std::cos (2.0 * t));
        }
        juce::dsp::FFT (order).performFrequencyOnlyForwardTransform (bins.data());
    }
    /** A tone, wherever it stands within 4 Hz (dB). */
    double tone (double hz) const
    {
        double sum = 0.0;
        for (auto i = (size_t) ((hz - 4.0) / width); i < (size_t) ((hz + 4.0) / width); ++i) sum += juce::square ((double) bins[i]);
        return db (sum);
    }
};

test::Suite sChords ("picks: a shifted chord keeps all of its notes", []
{
    constexpr double fs = 48000.0;
    const std::pair<const char*, std::vector<int>> chords[] { { "E3 G#3", { 52, 56 } }, { "E3 G3", { 52, 55 } }, { "C4 E4", { 60, 64 } }, { "E major", test::openE }, { "A minor", test::openAm }, { "G major", test::openG },
                                                               { "power chord", test::powerE } };
    for (auto& [name, notes] : chords)
    {
        Phrase g (fs, 1.9);
        g.strum (0.02, notes);
        const auto in = g.played (-12.0, -200.0, -200.0);
        const Spectrum before (in, fs);
        juce::String line;
        for (int by : { -12, -5, -2, 2, 5, 12 })
        {
            const Spectrum after (shifted (in, fs, (float) by), fs);
            double weakest = 100.0;
            for (int n : notes)
            {
                const auto hz = [] (double midi) { return 440.0 * std::exp2 ((midi - 69.0) / 12.0); };
                weakest = juce::jmin (weakest, after.tone (hz (n + by)) - before.tone (hz (n)));
            }
            line << juce::String (by).paddedLeft (' ', 6) << ": " << num (weakest).paddedLeft (' ', 5);
            // an open A minor only comes round after 73 ms
            check (weakest > (notes == test::openAm ? -9.0 : -2.0), juce::String (name) + " by " + juce::String (by) + " semitones: a note is " + num (-weakest) + " dB down");
        }
        std::cout << "  " << juce::String (name).paddedRight (' ', 12) << " the weakest note, dB" << line << std::endl;
    }
});

test::Suite sOnTime ("picks: a shifted attack is on time, and a stopped string stops", []
{
    constexpr double fs = 48000.0;
    Phrase g (fs, 4.2);
    std::vector<double> times;
    for (int i = 0; i < 16; ++i)
    {
        times.push_back (0.1 + 0.25 * i);
        g.strum (times.back(), i % 2 == 0 ? test::powerE : std::vector<int> { 57 + i % 5 }, 0.15, 0.9);
    }
    const auto in = g.played (-12.0, -84.0, -98.0);
    // when the highs of the attack are there (a fifth of their top: an octave down they rise half as fast), and when the note is 20 dB down after the hand
    const auto rises = [&] (const Samples& x, double t)
    {
        float low = 0.0f, top = 0.0f;
        std::vector<float> e;
        for (size_t i = (size_t) ((t - 0.01) * fs); i < (size_t) ((t + 0.06) * fs); ++i)
        {
            low += 0.18f * (x[i] - low);
            e.push_back (std::abs (x[i] - low));
            top = juce::jmax (top, e.back());
        }
        return 1000.0 * ((double) (std::find_if (e.begin(), e.end(), [&] (float v) { return v > 0.2f * top; }) - e.begin()) / fs - 0.01);
    };
    const auto falls = [&] (const Samples& x, double stop)
    {
        const auto peak = [&] (double from, double to) { float p = 0.0f; for (size_t i = (size_t) (from * fs); i < (size_t) (to * fs); ++i) p = juce::jmax (p, std::abs (x[i])); return p; };
        const float before = peak (stop - 0.05, stop);
        int ms = 0;
        while (ms < 90 && peak (stop + 0.001 * ms, stop + 0.001 * ms + 0.008) > 0.1f * before) ++ms;
        return (double) ms;
    };
    for (int by : { -12, -5, -2, 2, 5, 12 })
    {
        const auto out = shifted (in, fs, (float) by);
        std::vector<double> late, over;
        for (double t : times)
        {
            late.push_back (rises (out, t) - rises (in, t));
            over.push_back (falls (out, t + 0.15) - falls (in, t + 0.15));
        }
        std::sort (late.begin(), late.end());
        std::sort (over.begin(), over.end());
        std::cout << "  " << juce::String (by).paddedLeft (' ', 3) << " semitones: attacks " << num (late[8]) << " ms late, all but one in eight under " << num (late[13]) << "; stopped notes end " << num (over[8], 0) << " ms later, "
                  << num (over.back(), 0) << " at most" << std::endl;
        check (late[8] < (by < 0 ? 2.5 : 7.0) && late[13] < 12.0, "the attacks by " + juce::String (by) + " are late");
        check (over.back() < 24.0, "a stopped note by " + juce::String (by) + " semitones goes on for " + num (over.back(), 0) + " ms");
    }
});
}
