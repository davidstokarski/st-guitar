#include "Harness.h"
#include "Loudness.h"
#include "Phrases.h"
#include <dsp/Rack.h>
#include <numeric>

// Cloud, Shimmer and Spring, Hold, ducking and the change from one type to another: how a space comes up, rings and dies, and
// that nothing a player does to it clicks. Room, Hall and Plate by themselves are in FxTests.cpp.
namespace
{
using namespace stg;
using namespace st::dsp;
using stg::Reverb;                       // not the shell's
using test::check;
using Buf = juce::AudioBuffer<float>;

constexpr double fs = 48000.0;
const char* names[] { "Room", "Hall", "Plate", "Cloud", "Spring", "Shimmer" };
juce::String num (double v, int places = 2) { return places > 0 ? juce::String (v, places) : juce::String (juce::roundToInt (v)); }

Buf silence (double rate, double seconds) { Buf b (2, (int) (rate * seconds)); b.clear(); return b; }

/** A few notes at once from `from` to `to` (s), each side alike. */
Buf notes (double rate, double seconds, std::initializer_list<double> hz, float peak, double from = 0.0, double to = 1.0e9)
{
    auto b = silence (rate, seconds);
    const double end = juce::jmin (to, seconds);
    for (int i = (int) (from * rate); i < juce::jmin (b.getNumSamples(), (int) (end * rate)); ++i)
    {
        const double t = i / rate, in = juce::jmin (1.0, (t - from) / 0.01, (end - t) / 0.01);
        double v = 0.0;
        for (double f : hz) v += std::sin (kTwoPi * f * t + f);
        for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (peak * juce::jmax (0.0, in) * v / (double) hz.size()));
    }
    return b;
}

Buf noise (double rate, double seconds, float peak, int seed = 7)
{
    juce::Random r (seed);
    Buf b (2, (int) (rate * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, peak * (r.nextFloat() * 2.0f - 1.0f));
    return b;
}

/** `settings (seconds)` gives the unit's for each chunk. */
template <class F> Buf through (const Buf& in, double rate, F&& settings, Reverb& r, int chunk = kMaxChunk)
{
    Buf out (in);
    juce::ScopedNoDenormals quick;
    for (int s = 0; s < in.getNumSamples(); s += chunk)
    {
        float* x[2] { out.getWritePointer (0, s), out.getWritePointer (1, s) };
        r.process (x, juce::jmin (chunk, in.getNumSamples() - s), settings (s / rate));
    }
    return out;
}
template <class F> Buf through (const Buf& in, double rate, F&& settings, int chunk = kMaxChunk)
{
    const auto r = std::make_unique<Reverb>();
    r->prepare (rate);
    return through (in, rate, settings, *r, chunk);
}

ReverbParams wet (ReverbType type, float decay = 2.4f)
{
    ReverbParams p;
    p.type = type;
    p.decaySeconds = decay;
    p.preDelayMs = 0.0f;
    p.mix = 1.0f;
    return p;
}

/** What comes of a click on both sides (or on the left alone) once the unit is on. */
Buf click (const ReverbParams& p, double seconds, double rate = fs)
{
    const auto r = std::make_unique<Reverb>();
    r->prepare (rate);
    through (silence (rate, 0.1), rate, [&] (double) { return p; }, *r);
    auto in = silence (rate, seconds);
    for (int c = 0; c < 2; ++c) in.setSample (c, 0, 1.0f);
    return through (in, rate, [&] (double) { return p; }, *r);
}

Buf band (const Buf& b, double rate, double lo, double hi)
{
    Buf y (b);
    for (int c = 0; c < y.getNumChannels(); ++c)
        for (int pass = 0; pass < 2; ++pass)
        {
            auto low = juce::IIRFilter(), high = juce::IIRFilter();
            low.setCoefficients (juce::IIRCoefficients::makeHighPass (rate, lo));
            high.setCoefficients (juce::IIRCoefficients::makeLowPass (rate, hi));
            low.processSamples (y.getWritePointer (c), y.getNumSamples());
            high.processSamples (y.getWritePointer (c), y.getNumSamples());
        }
    return y;
}

float level (const Buf& b, double rate, double from, double to)
{
    const int a = (int) (from * rate), n = juce::jmin (b.getNumSamples(), (int) (to * rate)) - a;
    return gainToDb (std::sqrt (0.5f * (juce::square (b.getRMSLevel (0, a, n)) + juce::square (b.getRMSLevel (1, a, n)))));
}

/** Seconds to -60 dB: a line through the energy that is still to come, from 8 to 30 dB below what it is at `from`. */
double decayOf (const Buf& b, double rate, double from)
{
    const int start = (int) (from * rate), n = b.getNumSamples();
    std::vector<double> left ((size_t) (n - start) + 1, 0.0);
    for (int i = n - 1; i >= start; --i) left[(size_t) (i - start)] = left[(size_t) (i - start) + 1] + juce::square ((double) b.getSample (0, i)) + juce::square ((double) b.getSample (1, i));
    const auto when = [&] (double db) { size_t i = 0; while (i + 1 < left.size() && left[i] > left[0] * std::pow (10.0, 0.1 * db)) ++i; return (double) i / rate; };
    return 60.0 / 22.0 * (when (-30.0) - when (-8.0));
}

/** Milliseconds until the sound's level over 20 ms comes within 10 dB of its highest. */
double comesUp (const Buf& b, double rate)
{
    const int hop = (int) (0.001 * rate), ms = b.getNumSamples() / hop - 20;
    std::vector<float> e ((size_t) ms);
    for (int k = 0; k < ms; ++k) e[(size_t) k] = juce::square (b.getRMSLevel (0, k * hop, 20 * hop)) + juce::square (b.getRMSLevel (1, k * hop, 20 * hop));
    const float top = *std::max_element (e.begin(), e.end());
    for (int k = 0; k < ms; ++k) if (e[(size_t) k] > 0.1f * top) return k + 10.0;
    return 0.0;
}

/** The share of samples outside one standard deviation, 1 = as in noise: how closely the echoes stand. */
double density (const Buf& b, double rate, double at)
{
    const int n = (int) (0.02 * rate), a = (int) (at * rate) - n / 2;
    const float sigma = b.getRMSLevel (0, a, n);
    int outside = 0;
    for (int i = 0; i < n; ++i) outside += std::abs (b.getSample (0, a + i)) > sigma ? 1 : 0;
    return outside / (0.3173 * n);
}

double correlation (const Buf& b, double rate, double from, double to)
{
    double l = 0.0, r = 0.0, both = 0.0;
    for (int i = (int) (from * rate); i < (int) (to * rate); ++i)
    {
        const double x = b.getSample (0, i), y = b.getSample (1, i);
        l += x * x;
        r += y * y;
        both += x * y;
    }
    return both / std::sqrt (l * r);
}

/** The loudest millisecond above 6 kHz (dB): a click under sounds that have nothing up there. */
float loudestTop (const Buf& b, double from, double to)
{
    auto h = band (b, fs, 6000.0, 20000.0);
    h = band (h, fs, 6000.0, 20000.0);
    float top = 0.0f;
    for (int i = (int) (from * fs); i + 48 <= (int) (to * fs); i += 48) top = juce::jmax (top, h.getRMSLevel (0, i, 48), h.getRMSLevel (1, i, 48));
    return gainToDb (top);
}

/** The power in the left side's spectrum from `from` seconds on, under a Hann window of 2^order samples. */
std::vector<float> spectrum (const Buf& b, double from, int order)
{
    const int size = 1 << order;
    std::vector<float> data (2 * (size_t) size, 0.0f);
    for (int i = 0; i < size; ++i) data[(size_t) i] = b.getSample (0, (int) (from * fs) + i) * (float) (0.5 - 0.5 * std::cos (kTwoPi * i / size));
    juce::dsp::FFT (order).performFrequencyOnlyForwardTransform (data.data());
    data.resize ((size_t) size / 2);
    for (auto& v : data) v *= v;
    return data;
}

bool same (const Buf& a, const Buf& b, double rate, double from, double to)
{
    for (int c = 0; c < 2; ++c)
        for (int i = (int) (from * rate); i < (int) (to * rate); ++i)
            if (! juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i))) return false;
    return true;
}

//==============================================================================
test::Suite sSpaces ("reverb: Cloud, Spring and Shimmer ring as long as they say", []
{
    for (auto type : { ReverbType::cloud, ReverbType::spring, ReverbType::shimmer })
    {
        const juce::String name (names[(int) type]);
        juce::String line;
        for (float decay : { 0.3f, 0.8f, 2.4f, 6.0f })
        {
            auto p = wet (type, decay);
            p.shimmer = 0.0f;                                                    // the octaves ring longer
            const auto r = click (p, 0.6 + 1.2 * decay);
            const double t = decayOf (band (r, fs, 600.0, 1600.0), fs, type == ReverbType::spring ? 0.1 : juce::jmin (0.35, 0.5 * (double) decay));
            line << "  " << num (decay, 1) << " s: " << num (t) << " s";
            check (std::abs (t / decay - 1.0) < 0.2, name + ": decays in " + num (t) + " s, set " + num (decay));
        }
        std::cout << "  " << name << line << std::endl;
    }
    // Damping and Low turn the ends of the tail, not its middle
    double highs[2] {}, lows[2] {}, mids[4] {};
    for (int k = 0; k < 2; ++k)
    {
        auto p = wet (ReverbType::cloud, 3.0f);
        p.damping = k == 0 ? 0.0f : 10.0f;
        auto r = click (p, 4.0);
        highs[k] = decayOf (band (r, fs, 3000.0, 6000.0), fs, 0.35);
        mids[k] = decayOf (band (r, fs, 600.0, 1600.0), fs, 0.35);
        p = wet (ReverbType::cloud, 3.0f);
        p.low = k == 0 ? 0.0f : 10.0f;
        r = click (p, 5.0);
        lows[k] = decayOf (band (r, fs, 60.0, 130.0), fs, 0.35);
        mids[2 + k] = decayOf (band (r, fs, 600.0, 1600.0), fs, 0.35);
    }
    std::cout << "  Cloud, 3 s: 3-6 kHz in " << num (highs[0]) << " s without damping, " << num (highs[1]) << " s with all of it; 60-130 Hz in " << num (lows[0]) << " s at Low 0, "
              << num (lows[1]) << " s at 10; the mids " << num (mids[0]) << " / " << num (mids[1]) << " and " << num (mids[2]) << " / " << num (mids[3]) << std::endl;
    check (highs[1] < 0.4 * highs[0], "Cloud: Damping takes the highs");
    check (lows[1] > 2.0 * lows[0], "Cloud: Low lengthens the lows");
    check (std::abs (mids[3] / mids[2] - 1.0) < 0.15 && mids[1] > 0.6 * mids[0], "Cloud: Low and Damping leave the mids");
    // (the largest size takes longest to ring out, and every octave climbs through it again)
    for (const auto& [type, decay, size, octaves] : { std::tuple { ReverbType::hall, 1.0f, 5.0f, 5.0f }, { ReverbType::cloud, 1.0f, 5.0f, 5.0f }, { ReverbType::shimmer, 1.0f, 5.0f, 5.0f }, { ReverbType::spring, 1.0f, 5.0f, 5.0f },
                                                      { ReverbType::cloud, 0.2f, 10.0f, 0.0f }, { ReverbType::shimmer, 0.2f, 10.0f, 0.0f }, { ReverbType::shimmer, 0.2f, 10.0f, 2.0f }, { ReverbType::shimmer, 0.2f, 10.0f, 10.0f },
                                                      { ReverbType::shimmer, 4.0f, 10.0f, 10.0f } })
    {
        auto p = wet (type, decay);
        p.size = size;
        p.shimmer = octaves;
        const double said = Reverb::tailSeconds (p);
        const auto b = through (notes (fs, 0.6 + said, { 110.0, 247.0, 660.0 }, 0.3f, 0.0, 0.5), fs, [&] (double) { return p; });
        const float left = level (b, fs, 0.5 + said, 0.6 + said) - level (b, fs, 0.3, 0.6);
        check (left < -55.0f, juce::String (names[(int) type]) + ", " + num (decay, 1) + " s, Shimmer " + num (octaves, 0) + ": still " + num (left, 1) + " dB after the " + num (said, 1) + " s it says it rings");
    }
});

test::Suite sBloom ("reverb: the Cloud comes up slowly, soft and wide", []
{
    const double hall = comesUp (click (wet (ReverbType::hall, 5.0f), 1.2), fs);
    double sizes[3] {};
    for (int k = 0; k < 3; ++k)
    {
        auto p = wet (ReverbType::cloud, 5.0f);
        p.size = k == 0 ? 0.0f : k == 1 ? 6.0f : 10.0f;
        const auto r = click (p, 2.0);
        sizes[k] = comesUp (r, fs);
        const double close = density (r, fs, 0.15), later = density (r, fs, 0.8), alike = correlation (r, fs, 0.0, 2.0);
        std::cout << "  Size " << num (p.size, 0) << ": within 10 dB of its loudest after " << num (sizes[k], 0) << " ms (Hall " << num (hall, 0) << "), echo density " << num (close) << " at 150 ms, "
                  << num (later) << " at 800 ms, left against right " << num (alike) << std::endl;
        if (k < 2) check (close > 0.85, "Cloud: single echoes at 150 ms, Size " + num (p.size, 0));
        check (later > 0.85, "Cloud: single echoes in the tail");
        check (std::abs (alike) < 0.15, "Cloud: the sides are alike, " + num (alike));
        const float mono = gainToDb (std::sqrt (0.5f * (1.0f + (float) alike)));
        check (std::abs (mono + 3.0f) < 0.7f, "Cloud: in mono it is " + num (mono, 1) + " dB");
    }
    check (sizes[1] > 3.0 * hall, "Cloud: comes up no slower than a Hall");
    check (sizes[1] > 1.5 * sizes[0] && sizes[2] > 1.3 * sizes[1], "Cloud: Size sets how slowly it comes up");

    auto grainy = wet (ReverbType::cloud, 5.0f);
    grainy.diffusion = 0.0f;
    check (density (click (grainy, 0.5), fs, 0.15) < 0.75, "Cloud: at Diffusion 0 the first echoes stand apart");

    // no tone stands out of the tail like metal: its strongest line against the third of an octave around it, without Mod
    auto still = wet (ReverbType::cloud, 12.0f);
    still.mod = 0.0f;
    const auto r = click (still, 5.0);
    const auto power = spectrum (r, 2.0, 17);                                    // 2.7 s
    float worst = 0.0f;
    for (double hz = 200.0; hz < 5000.0; hz *= std::exp2 (1.0 / 3.0))
    {
        const double bin = fs / (2.0 * (double) power.size());
        const auto from = (size_t) (hz / bin), to = (size_t) (hz * std::exp2 (1.0 / 3.0) / bin);
        float top = 0.0f, sum = 0.0f;
        for (size_t i = from; i < to; ++i) { top = juce::jmax (top, power[i]); sum += power[i]; }
        worst = juce::jmax (worst, 0.5f * gainToDb (top / (sum / (float) (to - from))));
    }
    std::cout << "  the strongest line of the late tail stands " << num (worst, 1) << " dB above its neighbours (noise: about 10)" << std::endl;
    check (worst < 16.0f, "Cloud: a line " + num (worst, 1) + " dB above its neighbours");
});

test::Suite sShimmer ("reverb: Shimmer climbs in octaves and never runs away", []
{
    float first[2] {};
    for (int k = 0; k < 2; ++k)
    {
        // over four notes: a single one depends on where it falls between the resonances
        float note = 0.0f, above = 0.0f;
        for (double hz : { 262.0, 330.0, 440.0, 494.0 })
        {
            auto p = wet (ReverbType::shimmer, 5.0f);
            p.shimmer = k == 0 ? 0.0f : 5.0f;
            const auto power = spectrum (through (notes (fs, 2.8, { hz }, 0.3f, 0.0, 1.0), fs, [&] (double) { return p; }), 1.3, 16);
            const auto around = [&] (double f) { const double bin = fs / (2.0 * (double) power.size()); return std::accumulate (power.begin() + (int) (0.95 * f / bin), power.begin() + (int) (1.05 * f / bin), 0.0f); };
            note += around (hz);
            above += around (2.0 * hz);
        }
        first[k] = 0.5f * gainToDb (above / note);
    }
    std::cout << "  the octave above in the tail: " << num (first[0], 1) << " dB at 0, " << num (first[1], 1) << " dB at 5" << std::endl;
    check (first[0] < -25.0f, "Shimmer 0 is a Cloud");
    check (first[1] > -7.0f && first[1] < 1.0f, "Shimmer 5: the octave above is at " + num (first[1], 1) + " dB");

    auto most = wet (ReverbType::shimmer, 12.0f);
    most.shimmer = most.low = 10.0f;
    most.damping = 0.0f;
    const auto held = through (notes (fs, 40.0, { 180.0, 220.0, 277.0, 330.0 }, 0.5f), fs, [&] (double) { return most; });
    const float before = level (held, fs, 20.0, 30.0), after = level (held, fs, 30.0, 40.0);
    std::cout << "  a chord held for 40 s, everything up: " << num (level (held, fs, 10.0, 20.0), 1) << ", " << num (before, 1) << ", " << num (after, 1) << " dB (10 s each), the chord "
              << num (level (notes (fs, 1.0, { 180.0, 220.0, 277.0, 330.0 }, 0.5f), fs, 0.1, 0.9), 1) << std::endl;
    check (std::abs (after - before) < 1.0f && held.getMagnitude (0, held.getNumSamples()) < 2.0f, "Shimmer: it grows");
});

test::Suite sHold ("reverb: Hold keeps the tail", []
{
    for (auto type : { ReverbType::cloud, ReverbType::shimmer })
    {
        const juce::String name (names[(int) type]);
        auto p = wet (type, 1.5f);
        p.shimmer = 10.0f;
        const auto r = std::make_unique<Reverb>();
        r->prepare (fs);
        auto in = notes (fs, 30.0, { 110.0, 247.0, 660.0, 1500.0, 3100.0 }, 0.4f, 0.0, 1.5);
        for (int c = 0; c < 2; ++c) in.copyFrom (c, (int) (20.0 * fs), notes (fs, 1.0, { 523.0 }, 0.4f), c, 0, (int) fs);      // played over it
        const auto out = through (in, fs, [&] (double t) { auto q = p; q.hold = t > 1.4 && t < 26.0; return q; }, *r);
        const float whole = level (out, fs, 14.0, 20.0) - level (out, fs, 3.0, 9.0), top = level (band (out, fs, 2000.0, 8000.0), fs, 14.0, 20.0) - level (band (out, fs, 2000.0, 8000.0), fs, 3.0, 9.0);
        const float over = level (out, fs, 21.1, 26.0) - level (out, fs, 14.0, 20.0), note = level (out, fs, 20.2, 20.9) - level (out, fs, 14.0, 20.0), gone = level (out, fs, 29.0, 30.0) - level (out, fs, 14.0, 20.0);
        std::cout << "  " << name << ": the held tail moves by " << num (whole) << " dB in 11 s, 2-8 kHz by " << num (top) << " dB; " << num (over) << " dB with a note played over it, which stands " << num (note, 1) << " dB above it; "
                  << num (gone, 0) << " dB 3 s after it is let go" << std::endl;
        check (std::abs (whole) < 1.0f && std::abs (top) < 1.0f, name + ": the held tail does not stay as it is");
        check (std::abs (over) < 1.0f, name + ": new notes get into the held tail");
        check (note > 3.0f, name + ": what is played over the held tail is not heard at Mix 100 %");
        check (gone < -30.0f, name + ": the tail is not let go");
    }

    // it takes a press, and another type or the switch lets go
    const auto r = std::make_unique<Reverb>();
    r->prepare (fs);
    auto p = wet (ReverbType::cloud, 1.0f);
    const auto play = [&] (double seconds) { return through (notes (fs, seconds, { 220.0, 550.0 }, 0.3f), fs, [&] (double) { return p; }, *r); };
    p.hold = true;
    check (level (play (1.0), fs, 0.5, 1.0) > -40.0f && ! r->isHolding(), "Hold on from the start: nothing is heard");
    p.hold = false;
    play (0.5);
    p.hold = true;
    play (0.1);
    check (r->isHolding(), "Hold");
    p.type = ReverbType::shimmer;
    play (0.1);
    check (r->isHolding(), "Shimmer is the same space: it stays held");
    p.type = ReverbType::hall;
    play (0.1);
    check (! r->isHolding(), "a type without Hold does not let go");
    p.type = ReverbType::cloud;
    play (0.5);
    check (! r->isHolding(), "back in the Cloud it holds without a press");
    r->press();
    play (0.1);
    check (r->isHolding(), "a press while hold is on");
    p.on = false;
    play (0.1);
    p.on = true;
    play (0.1);
    check (! r->isHolding(), "switching off does not let go");
    for (auto type : { ReverbType::room, ReverbType::hall, ReverbType::plate, ReverbType::spring })
    {
        auto q = wet (type, 1.0f);
        const auto in = notes (fs, 1.5, { 220.0, 550.0 }, 0.3f, 0.0, 0.5);
        const auto with = through (in, fs, [&] (double t) { auto h = q; h.hold = t > 0.3; return h; }), without = through (in, fs, [&] (double) { return q; });
        check (same (with, without, fs, 0.0, 1.5), juce::String (names[(int) type]) + " pays attention to Hold");
    }

    // a press into silence holds nothing
    r->reset();
    p.hold = false;
    const auto silence = [&] (double seconds) { through (notes (fs, seconds, { 220.0 }, 0.0f), fs, [&] (double) { return p; }, *r); };
    silence (0.2);
    p.hold = true;
    silence (0.2);
    check (! r->isHolding() && level (play (1.0), fs, 0.5, 1.0) > -40.0f, "a press into silence shuts the space");
});

test::Suite sTurns ("reverb: nothing clicks, and a change of type rings out", []
{
    // held notes with nothing above 1 kHz in them: what is up there comes from the change alone
    const auto in = notes (fs, 2.4, { 110.0, 165.0, 220.0 }, 0.4f);
    const auto turn = [&] (const juce::String& what, const ReverbParams& a, const ReverbParams& b, float allowed = -72.0f)
    {
        const float top = loudestTop (through (in, fs, [&] (double t) { return t > 1.0 && t < 1.7 ? b : a; }), 0.95, 2.4);
        check (top < allowed, what + ": a click of " + num (top, 1) + " dB");
        return top;
    };
    float worst = -200.0f;
    for (auto type : { ReverbType::cloud, ReverbType::spring })
    {
        const auto a = wet (type);
        const juce::String name (names[(int) type]);
        const auto with = [&] (const char* what, auto change) { auto b = a; change (b); worst = juce::jmax (worst, turn (name + ", " + what, a, b)); };
        with ("Size", [] (auto& p) { p.size = 0.0f; });
        with ("Decay", [] (auto& p) { p.decaySeconds = 12.0f; });
        with ("Damping", [] (auto& p) { p.damping = 10.0f; });
        with ("Low", [] (auto& p) { p.low = 10.0f; });
        with ("Mod", [] (auto& p) { p.mod = 10.0f; });
        with ("Pre-delay", [] (auto& p) { p.preDelayMs = 200.0f; });
        if (type == ReverbType::cloud) with ("Diffusion", [] (auto& p) { p.diffusion = 0.0f; });
        if (type == ReverbType::cloud) with ("Hold", [] (auto& p) { p.hold = true; });
        if (type == ReverbType::spring) with ("Dwell", [] (auto& p) { p.dwell = 10.0f; });
    }
    std::cout << "  Cloud and Spring, every knob from its default to an end and back: at most " << num (worst, 1) << " dB above 6 kHz" << std::endl;
    worst = -200.0f;
    for (int a = 0; a < (int) ReverbType::spring; ++a)
        for (int b : { a + 1, (int) ReverbType::spring })
            worst = juce::jmax (worst, turn (juce::String (names[a]) + " to " + names[b] + " and back", wet ((ReverbType) a), wet ((ReverbType) b)));
    std::cout << "  from type to type: at most " << num (worst, 1) << " dB" << std::endl;

    // what the old type has heard rings on, in its own time
    const auto played = notes (fs, 3.0, { 220.0, 550.0 }, 0.3f, 0.0, 1.0);
    for (int a : { 1, 3, 4 })
    {
        const auto from = wet ((ReverbType) a, 3.0f), to = wet (a == 1 ? ReverbType::cloud : ReverbType::hall, 3.0f);
        const auto left = through (played, fs, [&] (double) { return from; }), turned = through (played, fs, [&] (double t) { return t < 1.02 ? from : to; });
        const float off = level (turned, fs, 1.5, 2.5) - level (left, fs, 1.5, 2.5);
        check (std::abs (off) < 0.7f, juce::String (names[a]) + ": cut off by another type, " + num (off, 1) + " dB");
    }
});

test::Suite sSame ("reverb: any chunk size, any rate", []
{
    for (auto type : { ReverbType::cloud, ReverbType::spring, ReverbType::shimmer })
    {
        const juce::String name (names[(int) type]);
        const auto p = wet (type);
        const auto in = noise (fs, 1.2, 0.2f);
        const auto whole = through (in, fs, [&] (double) { return p; });
        for (int chunk : { 1, 13, 48 }) check (same (through (in, fs, [&] (double) { return p; }, chunk), whole, fs, 0.0, 1.2), name + ": chunks of " + juce::String (chunk) + " sound different");
        float loud[4] {};
        double rings[4] {}, comes[4] {};
        int k = 0;
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            loud[k] = level (through (notes (rate, 2.0, { 110.0, 165.0, 208.0, 247.0, 330.0, 660.0, 880.0, 1320.0 }, 0.5f, 0.0, 1.0), rate, [&] (double) { return p; }), rate, 0.0, 2.0);
            const auto r = click (p, 2.6, rate);
            rings[k] = decayOf (band (r, rate, 600.0, 1600.0), rate, 0.35);
            comes[k++] = comesUp (r, rate);
        }
        std::cout << "  " << name << ", 44.1 / 48 / 96 / 192 kHz: " << num (loud[0], 1) << " " << num (loud[1], 1) << " " << num (loud[2], 1) << " " << num (loud[3], 1) << " dB, " << num (rings[0]) << " "
                  << num (rings[1]) << " " << num (rings[2]) << " " << num (rings[3]) << " s, up in " << num (comes[0], 0) << " " << num (comes[1], 0) << " " << num (comes[2], 0) << " " << num (comes[3], 0) << " ms" << std::endl;
        for (int i : { 0, 2, 3 })
        {
            check (std::abs (loud[i] - loud[1]) < 1.5f, name + ": another loudness at another rate");
            check (std::abs (rings[i] / rings[1] - 1.0) < 0.12, name + ": another decay at another rate");
            check (std::abs (comes[i] - comes[1]) < 20.0, name + ": comes up at another speed at another rate");
        }
    }
});

test::Suite sOff ("reverb: the new types off, at rest and overdriven", []
{
    for (auto type : { ReverbType::cloud, ReverbType::spring, ReverbType::shimmer })
    {
        const juce::String name (names[(int) type]);
        auto p = wet (type, 0.8f);
        p.mix = 0.5f;
        p.shimmer = 3.0f;
        const auto in = noise (fs, 7.0, 0.2f);
        const auto out = through (in, fs, [&] (double t) { auto q = p; q.on = t > 0.2 && t < 0.6; return q; });
        check (same (out, in, fs, 0.0, 0.19), name + ": off, it changes the sound");
        check (! same (out, in, fs, 0.3, 0.6), name + ": on, it does nothing");
        check (same (out, in, fs, 6.0, 7.0), name + ": switched off, it never comes to rest");

        // silence in, silence out, and nothing of what is too loud or broken stays
        juce::Random any (3);
        const auto r = std::make_unique<Reverb>();
        r->prepare (fs);
        auto wild = noise (fs, 2.0, 20.0f);
        const auto abused = through (wild, fs, [&] (double)
        {
            auto q = p;
            const auto knob = [&any] { return any.nextFloat() * 14.0f - 2.0f; };
            q.size = knob(); q.damping = knob(); q.mod = knob(); q.low = knob(); q.diffusion = knob(); q.shimmer = knob(); q.dwell = knob();
            q.decaySeconds = any.nextFloat() * 14.0f;
            q.preDelayMs = any.nextFloat() * 250.0f;
            q.hold = any.nextInt (4) == 0;
            return q;
        }, *r);
        const float top = abused.getMagnitude (0, abused.getNumSamples());
        check (std::isfinite (top) && top < 300.0f, name + ": abused, it reaches " + num (top));
        const auto after = through (silence (fs, 8.0), fs, [&] (double) { return p; }, *r);
        check (after.getMagnitude ((int) (7.5 * fs), (int) (0.5 * fs)) < 1.0e-4f, name + ": abused, it never comes to rest");
    }
});

test::Suite sDuck ("reverb: Duck makes room and gives it back", []
{
    for (auto type : { ReverbType::hall, ReverbType::cloud, ReverbType::spring })
    {
        const juce::String name (names[(int) type]);
        const auto in = notes (fs, 4.0, { 220.0, 550.0 }, 0.3f, 0.0, 1.5);
        const auto r = std::make_unique<Reverb>();
        r->prepare (fs);
        auto p = wet (type, 3.0f);
        const auto plain = through (in, fs, [&] (double) { return p; });
        float down = 0.0f;
        const auto ducked = through (in, fs, [&] (double t) { auto q = p; q.duck = 1.0f; q.playing = t < 1.5 ? 1.0f : 0.0f; down = juce::jmax (down, r->getDucking()); return q; }, *r);
        const float during = level (ducked, fs, 0.5, 1.5) - level (plain, fs, 0.5, 1.5), after = level (ducked, fs, 2.5, 4.0) - level (plain, fs, 2.5, 4.0);
        std::cout << "  " << name << ", Duck 100 %: " << num (juce::jmax (-99.0f, during), 0) << " dB while played, " << num (after, 1) << " dB a second later" << std::endl;
        check (during < -40.0f && down > 0.99f, name + ": Duck does not make room");
        check (std::abs (after) < 1.0f, name + ": ducked for long, the space has gone to sleep");
        check (r->getDucking() < 0.01f, name + ": the lamp stays on");
        p.playing = 1.0f;
        check (same (through (in, fs, [&] (double) { return p; }), plain, fs, 0.0, 4.0), name + ": at Duck 0 the playing changes the sound");
    }
});

test::Suite sSprings ("reverb: the springs drip, Dwell drives them, and the amp keeps its own", []
{
    // a high chirp takes longer through a spring than a low one: that is the drip
    const auto half = [] (double hz)                                             // of what comes of 10 ms of a tone in the first 75 (ms)
    {
        auto in = silence (fs, 0.2);
        const int length = (int) (0.01 * fs), first = (int) (0.1 * fs), n = (int) (0.075 * fs);
        for (int i = 0; i < length; ++i)
            for (int c = 0; c < 2; ++c) in.setSample (c, first + i, (float) (0.5 * (0.5 - 0.5 * std::cos (kTwoPi * i / length)) * std::sin (kTwoPi * hz * i / fs)));
        const auto p = wet (ReverbType::spring);
        const auto out = through (in, fs, [&] (double) { return p; });
        double all = 0.0, sum = 0.0;
        for (int i = 0; i < n; ++i) all += juce::square ((double) out.getSample (0, first + i));
        int i = 0;
        while (sum < 0.5 * all) sum += juce::square ((double) out.getSample (0, first + i++));
        return 1000.0 * i / fs;
    };
    const double low = half (500.0), high = half (3300.0);
    std::cout << "  500 Hz takes " << num (low, 1) << " ms through the springs, 3.3 kHz " << num (high, 1) << std::endl;
    check (high > low + 5.0, "the springs hold the highs back no longer than the lows");

    // Dwell: as loud, but it evens soft and loud notes out and adds harmonics
    float loud[2] {}, soft[2] {}, dirt[2] {};
    for (int k = 0; k < 2; ++k)
    {
        auto p = wet (ReverbType::spring);
        p.dwell = k == 0 ? 0.0f : 10.0f;
        const auto out = through (notes (fs, 1.5, { 500.0 }, 0.35f), fs, [&] (double) { return p; });
        loud[k] = level (out, fs, 0.8, 1.5);
        dirt[k] = level (band (band (out, fs, 1350.0, 1650.0), fs, 1350.0, 1650.0), fs, 0.8, 1.5) - loud[k];
        soft[k] = level (through (notes (fs, 1.5, { 500.0 }, 0.035f), fs, [&] (double) { return p; }), fs, 0.8, 1.5);
    }
    std::cout << "  Dwell 0 and 10: a loud note " << num (loud[0], 1) << " and " << num (loud[1], 1) << " dB, one 20 dB softer " << num (soft[0], 1) << " and " << num (soft[1], 1) << " dB; its third harmonic "
              << num (dirt[0], 0) << " and " << num (dirt[1], 0) << " dB" << std::endl;
    check (std::abs (loud[1] - loud[0]) < 4.0f, "Dwell is a volume knob");
    check (loud[0] - soft[0] > 17.0f && loud[1] - soft[1] < 14.0f, "Dwell does not even the notes out");
    check (dirt[1] > dirt[0] + 10.0f, "Dwell adds no harmonics");

    // the springs in the Glass amp ring as they did before there was a Spring in the rack
    Spring::Design d;
    d.prepare (fs);
    Spring s;
    double sum = 0.0;
    for (int i = 0; i < 9600; ++i) { const double y = s.run (i == 0 ? 1.0 : 0.0, d); sum += std::abs (y) * (1.0 + 0.001 * (i % 977)); }
    check (std::abs (sum - 23.565856) < 1.0e-3, "the Glass amp's springs have changed: " + juce::String (sum, 12));
});

test::Suite sAlike ("reverb: a Spring is about as loud as a Hall behind every amp", []
{
    // an amp's sound is not a test tone: springs carry little of its presence and more of its low mids
    test::Phrase g (fs, 4.0);
    const std::vector<int>* chords[] { &test::openE, &test::openA, &test::openD, &test::openG };
    for (int i = 0; i < 8; ++i) g.strum (0.1 + 0.45 * i, *chords[i / 2], 0.43, i % 2 == 0 ? 1.0 : 0.7, i % 2 == 1);
    const auto in = g.played (-12.0);
    juce::ScopedNoDenormals quick;
    juce::String line;
    for (int m = 0; m < (int) AmpModel::count; ++m)
    {
        auto p = test::prepared (fs, 512, 1);
        const auto cab = (float) (int) matchingCab ((AmpModel) m);
        for (const auto& [id, value] : std::initializer_list<std::pair<juce::String, float>> { { ids::ampModel, (float) m }, { ids::cab (0), cab }, { ids::cab (1), cab }, { ids::compOn, 0.0f },
                                                                                               { ids::delayOn, 0.0f }, { ids::reverbOn, 1.0f }, { ids::reverbDecay, 2.4f }, { ids::reverbPre, 20.0f } })
            test::set (*p, id, value);
        const auto loud = [&] (ReverbType type, float mix)
        {
            test::set (*p, ids::reverbType, (float) (int) type);
            test::set (*p, ids::reverbMix, mix);
            p->reset();
            p->getEngine().cab.waitForDesigns (5000);
            Buf b (2, 512), out (2, (int) in.size() / 512 * 512);
            juce::MidiBuffer midi;
            for (int at = -20 * 512; at < out.getNumSamples(); at += 512)
            {
                b.clear();
                if (at >= 0) b.copyFrom (0, 0, in.data() + at, 512);
                p->processBlock (b, midi);
                if (at >= 0) for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, 512);
            }
            return test::Loudness (out, fs).integrated();
        };
        const float dry = loud (ReverbType::hall, 0.0f), hall = loud (ReverbType::hall, 100.0f) - dry, spring = loud (ReverbType::spring, 100.0f) - dry;
        line << "  " << ampName ((AmpModel) m) << " " << num (hall, 1) << " / " << num (spring, 1);
        check (std::abs (spring - hall) < 3.0f, juce::String (ampName ((AmpModel) m)) + ": the Spring at " + num (spring - hall, 1) + " dB against the Hall");
    }
    std::cout << "  Hall / Spring at Mix 100 % against the dry amp, LU:" << line << std::endl;
});

test::Suite sOld ("reverb: Room, Hall and Plate as they were, with Mod and Low added", []
{
    // what they gave for a click before they had a Mod and a Low: a sum in which every sample has its own weight
    constexpr double was[] { 148.930796, 160.515891, 201.998936 };
    for (int t = 0; t < 3; ++t)
    {
        const juce::String name (names[t]);
        auto p = wet ((ReverbType) t);
        const auto r = click (p, 0.5);
        double sum = 0.0;
        for (int i = 0; i < r.getNumSamples(); ++i) sum += (1.0 + 0.001 * (i % 977)) * (std::abs ((double) r.getSample (0, i)) + std::abs ((double) r.getSample (1, i)));
        check (std::abs (sum / was[t] - 1.0) < 1.0e-3, name + ": not what it was at the default settings, " + num (sum, 6));

        const auto lows = [&] (float low) { auto q = p; q.low = low; return level (band (click (q, 1.0), fs, 40.0, 90.0), fs, 0.0, 1.0); };
        const float less = lows (0.0f) - lows (5.0f), more = lows (10.0f) - lows (5.0f);
        // how far a held note's line spreads: all that is not right at its frequency
        const auto spread = [&] (float mod)
        {
            auto q = p;
            q.mod = mod;
            const auto power = spectrum (through (notes (fs, 4.5, { 880.0 }, 0.3f), fs, [&] (double) { return q; }), 1.5, 17);
            const auto at = (size_t) (880.0 * 2.0 * (double) power.size() / fs);
            const float line = std::accumulate (power.begin() + (long) at - 3, power.begin() + (long) at + 5, 0.0f), all = std::accumulate (power.begin(), power.end(), 0.0f);
            return 0.5f * gainToDb (juce::jmax (1.0e-12f, 1.0f - line / all));
        };
        const float calm = spread (0.0f), usual = spread (4.0f);
        std::cout << "  " << name << ": 40-90 Hz " << num (less, 1) << " dB at Low 0, +" << num (more, 1) << " dB at 10; beside a held note " << num (calm, 1) << " dB at Mod 0, " << num (usual, 1) << " dB at 4" << std::endl;
        check (less < -3.0f && more > 3.0f, name + ": Low does not move the lows");
        check (calm < usual - 10.0f, name + ": Mod 0 does not calm it");
        // and it goes on to the end of the knob
        const auto at = [&] (float mod) { auto q = p; q.mod = mod; return through (notes (fs, 1.5, { 220.0, 277.0, 330.0 }, 0.3f), fs, [&] (double) { return q; }); };
        auto apart = at (8.0f);
        const auto end = at (10.0f);
        for (int c = 0; c < 2; ++c) apart.addFrom (c, 0, end, c, 0, end.getNumSamples(), -1.0f);
        const float off = level (apart, fs, 0.5, 1.5) - level (end, fs, 0.5, 1.5);
        check (off > -25.0f, name + ": Mod 8 and 10 are " + num (off, 1) + " dB apart");
    }
});

test::Suite sCost ("reverb: what the new types cost", []
{
    const auto in = noise (fs, 1.0, 0.2f);
    for (auto type : { ReverbType::cloud, ReverbType::shimmer, ReverbType::spring })
    {
        const auto r = std::make_unique<Reverb>();
        r->prepare (fs);
        const auto p = wet (type, 5.0f);
        const double best = 0.1 * test::leastMs ([&] { through (in, fs, [&] (double) { return p; }, *r); });
        std::cout << "  " << names[(int) type] << ": " << num (best) << " % of a core at 48 kHz" << std::endl;
        check (test::within (best, 5.0), juce::String (names[(int) type]) + " is expensive: " + num (best) + " %");
    }
});
}
