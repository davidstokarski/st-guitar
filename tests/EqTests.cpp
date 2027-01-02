#include "Harness.h"
#include "Guitar.h"
#include <dsp/Eq.h>
#include <dsp/EqFilter.h>

// The EQ after the cab, measured: what is drawn is what is heard, its dynamics, depth, placement, spectral stage, that nothing
// clicks or breaks, and what it costs. Most of it as ST AG measures its port of ST EQ's engine.
using namespace stg;

namespace
{
    using Stereo = std::array<std::vector<float>, 2>;

    /** Runs a sound through the EQ in chunks like the engine's. `before` may change the settings ahead of every chunk. */
    void run (Eq& eq, Stereo& x, EqParams& p, const std::function<void (int, EqParams&)>& before = {}, int chunk = kMaxChunk)
    {
        const int n = (int) x[0].size();
        for (int pos = 0; pos < n; pos += chunk)
        {
            if (before) before (pos, p);
            float* io[2] { x[0].data() + pos, x[1].data() + pos };
            eq.process (io, juce::jmin (chunk, n - pos), p);
        }
    }

    BandParams band (Shape shape, float hz, float gain, float q = 1.0f, int slope = 1)
    {
        BandParams b;
        b.used = true;
        b.shape = shape;
        b.freq = hz;
        b.gain = gain;
        b.q = q;
        b.slope = slope;
        return b;
    }

    BandParams dynamic (BandParams b, float range, float threshold, float attack = 10.0f, float release = 100.0f)
    {
        b.dynRange = range;
        b.dynAuto = false;
        b.threshold = threshold;
        b.attackMs = attack;
        b.releaseMs = release;
        return b;
    }

    /** Magnitude in dB at any frequency from an impulse response. */
    float responseDb (const std::vector<float>& ir, double fs, double hz, int from = 0)
    {
        const std::complex<double> step = std::polar (1.0, -2.0 * st::dsp::kPi * hz / fs);
        std::complex<double> w = 1.0, sum = 0.0;
        for (size_t i = (size_t) from; i < ir.size(); ++i)
        {
            sum += w * (double) ir[i];
            w *= step;
            if ((i & 1023) == 1023) w /= std::abs (w);
        }
        return (float) (20.0 * std::log10 (std::abs (sum) + 1.0e-9));
    }

    Stereo impulse (Eq& eq, EqParams& p, double fs, double seconds, float height = 1.0f)
    {
        Stereo x;
        for (auto& c : x) c.assign ((size_t) (fs * seconds), 0.0f);
        x[0][0] = x[1][0] = height;
        run (eq, x, p);
        return x;
    }

    std::vector<float> frequencies (int count, double from, double to)
    {
        std::vector<float> f;
        for (int i = 0; i < count; ++i) f.push_back ((float) (from * std::pow (to / from, i / (count - 1.0))));
        return f;
    }

    Stereo playing (double fs, double seconds, int seed = 11)
    {
        TestGuitar g (seed);
        juce::AudioBuffer<float> b (2, (int) (fs * seconds));
        g.render (b, fs);
        Stereo x;
        for (int c = 0; c < 2; ++c) x[(size_t) c].assign (b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
        return x;
    }

    Stereo tone (double fs, double seconds, double hz, float levelDb, double phaseRight = 0.0)
    {
        Stereo x;
        const float g = juce::Decibels::decibelsToGain (levelDb);
        for (size_t c = 0; c < 2; ++c)
        {
            x[c].resize ((size_t) (fs * seconds));
            for (size_t i = 0; i < x[c].size(); ++i) x[c][i] = g * (float) std::sin (2.0 * st::dsp::kPi * hz * (double) i / fs + (c == 1 ? phaseRight : 0.0));
        }
        return x;
    }

    /** Level of one frequency over a stretch, dB. */
    float toneDb (const std::vector<float>& x, double fs, double hz, double from, double seconds)
    {
        const auto a = (size_t) (from * fs), n = (size_t) (std::round (seconds * hz) / hz * fs);
        std::complex<double> sum = 0.0;
        for (size_t i = a; i < juce::jmin (x.size(), a + n); ++i) sum += (double) x[i] * std::polar (1.0, -2.0 * st::dsp::kPi * hz * (double) i / fs);
        return (float) (20.0 * std::log10 (2.0 * std::abs (sum) / (double) n + 1.0e-9));
    }

    /** The six bands of the picture, as the parameters give them. */
    EqParams defaults()
    {
        auto p = test::prepared();
        test::pictureEq (*p);
        return p->readSettings().eq;
    }
}

//==============================================================================
static test::Suite eqDrawn ("eq: every band sounds as drawn", []
{
    for (double fs : { 48000.0, 96000.0 })
    {
        Eq eq;
        float worst = 0.0f;
        juce::String where;
        int measured = 0;
        auto measure = [&] (const BandParams& b)
        {
            eq.prepare (fs, false);
            EqParams p;
            p.bands[2] = b;
            const auto ir = impulse (eq, p, fs, b.freq < 100.0f || b.q > 5.0f ? 1.0 : 0.25);
            for (int i = 0; i < 14; ++i)
            {
                const float hz = (float) (20.0 * std::pow (0.45 * fs / 20.0, i / 13.0));
                const float drawn = Eq::bandDb (b, 0.0f, fs, hz);
                if (drawn < -70.0f) continue;                            // nothing left to hear, and little to measure
                const float d = std::abs (responseDb (ir[0], fs, hz) - drawn);
                ++measured;
                if (d > worst) { worst = d; where = shapeNames[(int) b.shape] + " " + juce::String (b.freq) + " Hz, " + juce::String (b.gain) + " dB, Q " + juce::String (b.q) + ", slope " + juce::String (b.slope) + " at " + juce::String (hz); }
            }
        };
        for (int shape = 0; shape < shapeNames.size(); ++shape)
            for (float hz : { 60.0f, 900.0f, 12000.0f })
                for (int slope = 0; slope < slopeNames.size(); slope += st::dsp::eq::hasSlope ((Shape) shape) ? 1 : 100)
                    for (float gain : { -24.0f, -5.0f, 9.0f })
                    {
                        measure (band ((Shape) shape, hz, gain, slope % 2 == 0 ? 0.7071f : 1.6f, slope));
                        if (! st::dsp::eq::hasGain ((Shape) shape)) break;
                    }
        for (float q : { 0.1f, 0.7f, 6.0f, 30.0f }) measure (band (Shape::bell, 2000.0f, 12.0f, q));
        std::cout << "  " << fs << " Hz: " << measured << " points, largest difference to the drawn curve " << worst << " dB (" << where << ")" << std::endl;
        test::check (worst < 0.2f, "a band differs from its drawn curve: " + where);
    }
    test::check (shapeNames[(int) Shape::bell] == "Bell" && shapeNames[(int) Shape::lowShelf] == "Low Shelf" && shapeNames[(int) Shape::lowCut] == "Low Cut"
                 && shapeNames[(int) Shape::highShelf] == "High Shelf" && shapeNames[(int) Shape::highCut] == "High Cut" && shapeNames[(int) Shape::notch] == "Notch"
                 && shapeNames[(int) Shape::bandPass] == "Band Pass" && shapeNames[(int) Shape::tiltShelf] == "Tilt Shelf", "the choices don't fit the shapes");

    // a dynamic gain is drawn as it is heard, also between whole dB
    constexpr double fs = 48000.0;
    float most = 0.0f;
    for (float dyn : { -3.0f, -2.37f, 1.5f, 0.25f })
    {
        auto b = band (Shape::bell, 1500.0f, 2.0f, 1.3f);
        auto moved = b;
        moved.gain += dyn;
        for (auto hz : frequencies (40, 30.0, 18000.0)) most = juce::jmax (most, std::abs (Eq::bandDb (b, dyn, fs, hz) - Eq::bandDb (moved, 0.0f, fs, hz)));
    }
    test::check (most < 0.05f, "the dynamic gain between whole dB is drawn off by " + juce::String (most) + " dB");
});

static test::Suite eqStable ("eq: every design is stable", []
{
    // a steep, very resonant shelf far below the sample rate once left a pole outside the unit circle
    int designs = 0, unstable = 0;
    double largest = 0.0;
    juce::String where;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int shape = 0; shape < shapeNames.size(); ++shape)
            for (int slope = 0; slope < slopeNames.size(); ++slope)
                for (int f = 0; f < 24; ++f)
                    for (float q : { 0.1f, 0.4f, 0.7071f, 2.0f, 5.0f, 12.0f, 30.0f })
                        for (float gain : { -24.0f, -12.0f, -3.0f, 3.0f, 12.0f, 24.0f })
                        {
                            const double hz = 20.0 * std::pow (1000.0, f / 23.0);
                            const auto d = eqdsp::Design::make ((Shape) shape, slopeToOrder (slope), hz, q, gain, fs);
                            ++designs;
                            for (int k = 0; k < d.count; ++k)
                            {
                                const auto& c = d.sections[(size_t) k];
                                const auto root = std::sqrt (std::complex<double> (c.a1 * c.a1 - 4.0 * c.a2));
                                const double r = juce::jmax (std::abs ((-c.a1 + root) / 2.0), std::abs ((-c.a1 - root) / 2.0));
                                if (r > largest) { largest = r; where = shapeNames[shape] + " " + juce::String (hz, 1) + " Hz, slope " + juce::String (slope) + ", Q " + juce::String (q) + ", " + juce::String (gain) + " dB, " + juce::String (fs); }
                                if (r >= 1.0 || ! std::isfinite (r)) { ++unstable; break; }
                            }
                            if (! st::dsp::eq::hasGain ((Shape) shape)) break;
                        }
    std::cout << "  " << designs << " designs, largest pole radius " << juce::String (largest, 9) << " (" << where << ")" << std::endl;
    test::check (unstable == 0, juce::String (unstable) + " designs are unstable");
});

static test::Suite eqDefaults ("eq: the six bands of the picture sound as drawn, those of a new session are flat", []
{
    const auto p0 = defaults();
    int used = 0;
    for (auto& b : p0.bands) used += b.used ? 1 : 0;
    const auto& b = p0.bands;
    test::check (used == 6 && p0.on, "six bands are used: " + juce::String (used));
    test::check (b[0].shape == Shape::lowCut && std::abs (b[0].freq - 58.0f) < 0.5f && b[1].shape == Shape::bell && std::abs (b[1].freq - 155.0f) < 0.5f && std::abs (b[1].gain - 1.8f) < 0.01f
                 && std::abs (b[2].freq - 400.0f) < 1.0f && std::abs (b[2].gain - 4.5f) < 0.01f && std::abs (b[3].freq - 2350.0f) < 5.0f && std::abs (b[3].gain - 5.0f) < 0.01f
                 && std::abs (b[3].dynRange + 3.0f) < 0.01f && std::abs (b[4].freq - 3850.0f) < 10.0f && std::abs (b[4].q - 1.5f) < 0.01f && std::abs (b[4].gain + 4.5f) < 0.01f
                 && b[5].shape == Shape::highCut && std::abs (b[5].freq - 10000.0f) < 20.0f, "the bands of the picture");
    const auto fresh = test::prepared()->readSettings().eq;
    bool ready = fresh.on && ! fresh.needsSpectral() && fresh.bands[0].used && fresh.bands[0].shape == Shape::lowCut && std::abs (fresh.bands[0].freq - 58.0f) < 0.5f
              && fresh.bands[5].used && fresh.bands[5].shape == Shape::highCut && std::abs (fresh.bands[5].freq - 12000.0f) < 20.0f;
    for (int k = 1; k < 5; ++k) { const auto& bell = fresh.bands[(size_t) k]; ready = ready && bell.used && bell.shape == Shape::bell && ! bell.isDynamic() && std::abs (bell.gain) < 0.001f; }
    test::check (ready, "a new session's: a low cut, a high cut, four flat bells that stand ready");
    test::check (b[3].isDynamic() && ! p0.needsSpectral(), "the fourth is dynamic, nothing spectral (no latency)");

    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Eq eq;
        eq.prepare (fs, p0.needsSpectral());
        auto p = p0;
        // quiet enough that the dynamic band does nothing: then the curve is the sum of the bands at rest
        const auto ir = impulse (eq, p, fs, 0.5, 1.0e-3f);
        float worst = 0.0f, at = 0.0f;
        for (auto hz : frequencies (60, 25.0, juce::jmin (20000.0, 0.45 * fs)))
        {
            float drawn = 0.0f;
            for (int k = 0; k < limits::numBands; ++k) if (p.bands[(size_t) k].isActive()) drawn += Eq::bandDb (p.bands[(size_t) k], eq.dynamicDb (k), fs, hz);
            if (drawn < -60.0f) continue;
            const float d = std::abs (responseDb (ir[0], fs, hz) + 60.0f - drawn);
            if (d > worst) { worst = d; at = hz; }
        }
        std::cout << "  " << fs << " Hz: the defaults differ from their drawn curve by " << worst << " dB at most (" << at << " Hz), dynamic band at " << eq.dynamicDb (3) << " dB" << std::endl;
        test::check (worst < 0.1f, "the defaults differ from their curve by " + juce::String (worst) + " dB at " + juce::String (at) + " Hz, " + juce::String (fs) + " Hz");
        test::check (std::abs (eq.dynamicDb (3)) < 0.01f && eq.latencySamples() == 0, "at rest, and no latency");
    }
});

static test::Suite eqNothing ("eq: nothing to do changes nothing", []
{
    constexpr double fs = 48000.0;
    const auto in = playing (fs, 1.0);
    auto untouched = [&] (Eq& eq, EqParams p)
    {
        auto x = in;
        run (eq, x, p);
        for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < x[c].size(); ++i) if (! juce::exactlyEqual (x[c][i], in[c][i])) return false;
        return true;
    };
    Eq eq;
    eq.prepare (fs, false);
    test::check (untouched (eq, {}), "no band");
    EqParams p;
    p.bands[0] = band (Shape::bell, 500.0f, 0.0f);
    p.bands[1] = band (Shape::highShelf, 500.0f, 6.0f);
    p.bands[1].on = false;
    p.bands[2] = band (Shape::lowCut, 100.0f, 0.0f);
    p.bands[2].used = false;
    test::check (untouched (eq, p), "bands without gain, switched off or not used");
    p = {};
    p.bands[1] = band (Shape::bell, 500.0f, 6.0f);
    p.bands[2] = band (Shape::lowCut, 100.0f, 0.0f);
    p.bands[2].depth = 80.0f;
    test::check (! untouched (eq, p), "the EQ works");
    p.on = false;
    auto x = in;
    run (eq, x, p);                                      // leaves in here
    test::check (untouched (eq, p), "back to the untouched sound a second after it was switched off");
});

static test::Suite eqDynamics ("eq: dynamics reach their range in their time", []
{
    for (double fs : { 48000.0, 96000.0 })
    {
        Eq eq;
        eq.prepare (fs, false);
        EqParams p;
        // far above the threshold nearly the whole range, far below nothing; what is heard is what dynamicDb says
        float loudOff = 0.0f, quietOff = 0.0f, shownOff = 0.0f;
        for (float range : { -12.0f, 8.0f, -24.0f })
            for (Shape shape : { Shape::bell, Shape::lowShelf, Shape::highShelf })
            {
                const float hz = shape == Shape::bell ? 1000.0f : shape == Shape::lowShelf ? 150.0f : 6000.0f;
                p.bands[0] = dynamic (band (shape, 1000.0f, 3.0f, 1.0f), range, -50.0f);
                for (float level : { -12.0f, -75.0f })
                {
                    eq.reset();
                    auto x = tone (fs, 0.8, hz, level);
                    run (eq, x, p);
                    const float gain = toneDb (x[0], fs, hz, 0.6, 0.15) - level;
                    const float own = Eq::bandDb (p.bands[0], 0.0f, fs, hz), full = Eq::bandDb (p.bands[0], range, fs, hz);
                    (level > -20.0f ? loudOff : quietOff) = juce::jmax (level > -20.0f ? loudOff : quietOff, std::abs (gain - (level > -20.0f ? full : own)));
                    shownOff = juce::jmax (shownOff, std::abs (gain - Eq::bandDb (p.bands[0], eq.dynamicDb (0), fs, hz)));
                }
            }
        // attack and release: time to 63 % of the way, against the settings
        auto times = [&] (float attack, float release)
        {
            p = {};
            p.bands[3] = dynamic (band (Shape::bell, 1000.0f, 0.0f, 1.0f), -6.0f, -70.0f, attack, release);
            eq.prepare (fs, false);
            auto loud = tone (fs, 1.2, 1000.0, -60.0f);
            std::vector<float> level;
            auto record = [&] (int, EqParams&) { level.push_back (eq.detectorDb (3)); };
            run (eq, loud, p, record, 16);
            const float top = std::pow (10.0f, level.back() / 20.0f);
            size_t up = 0;
            while (up < level.size() && std::pow (10.0f, level[up] / 20.0f) < 0.632f * top) ++up;
            level.clear();
            Stereo off;
            for (auto& c : off) c.assign ((size_t) (fs * 3.0), 0.0f);
            run (eq, off, p, record, 16);
            size_t down = 0;
            while (down < level.size() && std::pow (10.0f, level[down] / 20.0f) > 0.368f * top) ++down;
            return std::pair { (double) up * 16000.0 / fs, (double) down * 16000.0 / fs };
        };
        const auto [a1, r1] = times (10.0f, 100.0f);
        const auto [a2, r2] = times (100.0f, 1000.0f);
        std::cout << "  " << fs << " Hz: range missed by " << loudOff << " dB when loud, " << quietOff << " dB when quiet; shown and heard differ by " << shownOff
                  << " dB; attack 10 / 100 ms takes " << a1 << " / " << a2 << " ms, release 100 / 1000 ms " << r1 << " / " << r2 << " ms" << std::endl;
        test::check (loudOff < 0.6f && quietOff < 0.1f && shownOff < 0.1f, "the range isn't reached");
        test::check (a2 > 6.0 * a1 && a1 < 25.0 && a2 < 200.0 && r1 > 85.0 && r1 < 125.0 && r2 > 850.0 && r2 < 1150.0, "attack and release are off");
    }
});

static test::Suite eqAuto ("eq: automatic threshold follows the playing", []
{
    constexpr double fs = 48000.0;
    const auto sound = playing (fs, 8.0);
    Eq eq;
    EqParams p;
    p.bands[0] = band (Shape::bell, 250.0f, 0.0f, 0.8f);
    p.bands[0].dynRange = -8.0f;
    float threshold[3], work[3], most = 0.0f;
    int at = 0;
    for (float level : { 0.0f, -20.0f, 10.0f })
    {
        eq.prepare (fs, false);
        auto x = sound;
        for (auto& c : x) for (auto& v : c) v *= juce::Decibels::decibelsToGain (level);
        double sum = 0.0;
        int count = 0;
        run (eq, x, p, [&] (int pos, EqParams&) { if (pos > 48000) { sum += eq.dynamicDb (0); most = juce::jmin (most, eq.dynamicDb (0)); ++count; } });
        threshold[at] = eq.thresholdDb (0) - level;
        work[at++] = (float) (sum / count);
    }
    std::cout << "  threshold at 0 / -20 / +10 dB input: " << threshold[0] << " / " << threshold[1] << " / " << threshold[2] << " dB relative to it, average change "
              << work[0] << " / " << work[1] << " / " << work[2] << ", largest " << most << " dB of -8" << std::endl;
    test::check (std::abs (threshold[1] - threshold[0]) < 0.3f && std::abs (threshold[2] - threshold[0]) < 0.3f && std::abs (work[1] - work[0]) < 0.2f, "depends on the level");
    test::check (most < -1.0f && work[0] > -4.0f, "works all the time or never: " + juce::String (work[0]));
    p.bands[0].dynAuto = false;
    p.bands[0].threshold = -33.0f;
    auto x = sound;
    run (eq, x, p);
    test::check (std::abs (eq.thresholdDb (0) + 33.0f) < 0.01f, "shows another threshold than its own");
});

static test::Suite eqDepth ("eq: depth", []
{
    constexpr double fs = 48000.0;
    auto measure = [&] (float gain, float amount)
    {
        Eq eq;
        eq.prepare (fs, false);
        EqParams p;
        p.bands[1] = band (Shape::bell, 1000.0f, gain, 0.7f);
        p.bands[1].depth = amount;
        Stereo x;
        juce::Random rng (3);
        for (auto& c : x) c.resize (96000);
        for (size_t i = 0; i < 96000; ++i) x[0][i] = x[1][i] = 0.2f * (rng.nextFloat() - 0.5f);
        run (eq, x, p);
        double mid = 0.0, side = 0.0;
        for (size_t i = 24000; i < 96000; ++i) { mid += std::pow (x[0][i] + x[1][i], 2.0); side += std::pow (x[0][i] - x[1][i], 2.0); }
        return std::pair { 10.0 * std::log10 (mid + 1.0e-12), 10.0 * std::log10 (side + 1.0e-12) };
    };
    const auto [m0, s0] = measure (9.0f, 0.0f);
    const auto [m1, s1] = measure (9.0f, 100.0f);
    const auto [m2, s2] = measure (-9.0f, 0.0f);
    const auto [m3, s3] = measure (-9.0f, 100.0f);
    std::cout << "  +9 dB: middle " << m1 - m0 << " dB, sides " << s1 - m1 << " dB below it; -9 dB: the middle gets " << m3 - m2 << " dB back" << std::endl;
    test::check (s0 < m0 - 60.0 && s1 > m1 - 20.0 && s1 < m1 - 3.0, "a boost doesn't get wide");
    test::check (m1 > m0 - 4.0 && m1 < m0 + 1.0, "a boost loses its level");
    test::check (m3 > m2 + 0.5 && s3 < m3 - 60.0, "a cut doesn't leave the middle");
});

static test::Suite eqPlacement ("eq: placement", []
{
    constexpr double fs = 48000.0;
    Eq eq;
    for (int place = 0; place < placementNames.size(); ++place)
    {
        eq.prepare (fs, false);
        EqParams p;
        p.bands[0] = band (Shape::bell, 1000.0f, 12.0f);
        p.bands[0].place = (Placement) place;
        // left and right differ by 1.3 rad, so that there is a middle and a side
        auto x = tone (fs, 0.5, 1000.0, -20.0f, 1.3);
        const auto in = x;
        run (eq, x, p);
        auto level = [&] (const Stereo& s, int what)
        {
            std::vector<float> v (s[0].size());
            for (size_t i = 0; i < v.size(); ++i) v[i] = what == 0 ? s[0][i] : what == 1 ? s[1][i] : 0.5f * (s[0][i] + (what == 2 ? 1.0f : -1.0f) * s[1][i]);
            return toneDb (v, fs, 1000.0, 0.3, 0.1);
        };
        const float l = level (x, 0) - level (in, 0), r = level (x, 1) - level (in, 1), m = level (x, 2) - level (in, 2), s = level (x, 3) - level (in, 3);
        auto is = [] (float v, float goal) { return std::abs (v - goal) < 0.05f; };
        const bool ok = place == 0 ? is (l, 12) && is (r, 12) : place == 1 ? is (l, 12) && is (r, 0) : place == 2 ? is (l, 0) && is (r, 12) : place == 3 ? is (m, 12) && is (s, 0) : is (m, 0) && is (s, 12);
        test::check (ok, placementNames[place] + " works elsewhere: " + juce::String (l) + " " + juce::String (r) + " " + juce::String (m) + " " + juce::String (s));
    }
});

//==============================================================================
static test::Suite eqSpectral ("eq: spectral dynamics", []
{
    for (double fs : { 48000.0, 96000.0 })
    {
        Eq eq;
        eq.prepare (fs, true);
        const int latency = eq.latencySamples();
        EqParams p;
        // prepared but not needed: the input, later, bit for bit
        auto x = playing (fs, 1.0);
        const auto in = x;
        run (eq, x, p);
        bool exact = true;
        for (size_t i = (size_t) latency; i < x[0].size(); ++i) exact = exact && juce::exactlyEqual (x[0][i], in[0][i - (size_t) latency]);
        test::check (exact && latency > 0, "the delay isn't exact");

        // a loud tone in a wide band is held back, a quiet one right next to it is left alone, and nothing moves in time
        p.bands[0] = dynamic (band (Shape::bell, 1500.0f, 0.0f, 0.5f), -10.0f, -40.0f, 5.0f, 100.0f);
        p.bands[0].spectral = true;
        p.bands[0].tilt = false;
        p.bands[0].density = 100.0f;
        test::check (p.needsSpectral(), "the settings don't ask for it");
        const auto loud = tone (fs, 1.0, 1200.0, -15.0f), quiet = tone (fs, 1.0, 2100.0, -55.0f);
        for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < x[c].size(); ++i) x[c][i] = loud[c][i] + quiet[c][i];
        eq.reset();
        run (eq, x, p);
        const float held = toneDb (x[0], fs, 1200.0, 0.7, 0.25) + 15.0f, left = toneDb (x[0], fs, 2100.0, 0.7, 0.25) + 55.0f;
        const float shown = Eq::bandDb (p.bands[0], eq.spectralDb (0, 1200.0f), fs, 1200.0f), between = eq.spectralDb (0, 2100.0f);
        auto phase = [&] (const std::vector<float>& s, double offset)
        {
            std::complex<double> sum = 0.0;
            for (size_t i = (size_t) (0.7 * fs); i < (size_t) (0.9 * fs); ++i) sum += (double) s[i] * std::polar (1.0, -2.0 * st::dsp::kPi * 2100.0 * ((double) i - offset) / fs);
            return std::arg (sum);
        };
        const double moved = std::remainder (phase (x[0], latency) - phase (quiet[0], 0.0), 2.0 * st::dsp::kPi) / (2.0 * st::dsp::kPi * 2100.0) * fs;
        std::cout << "  " << fs << " Hz: latency " << latency << ", loud tone " << held << " dB (shown " << shown << "), quiet one " << left << " dB (shown " << between
                  << "), average of the band " << eq.dynamicDb (0) << " dB, timing off by " << moved << " samples" << std::endl;
        test::check (held < -6.0f && std::abs (held - shown) < 0.7f, "the loud tone isn't held back as shown: " + juce::String (held) + " / " + juce::String (shown));
        test::check (std::abs (left) < 0.5f && std::abs (between) < 0.5f, "the quiet tone is touched: " + juce::String (left));
        test::check (std::abs (moved) < 0.05, "not aligned: " + juce::String (moved));
        test::check (eq.dynamicDb (0) < -0.1f && eq.dynamicDb (0) > -10.0f && std::abs (eq.detectorDb (0) + 15.0f) < 2.0f, "the meters");

        // Density at 0: the neighbourhood reacts together
        p.bands[0].density = 0.0f;
        eq.reset();
        x = loud;
        for (size_t c = 0; c < 2; ++c) for (size_t i = 0; i < x[c].size(); ++i) x[c][i] += quiet[c][i];
        run (eq, x, p);
        test::check (eq.spectralDb (0, 1400.0f) < -2.0f, "Density 0 works on single frequencies: " + juce::String (eq.spectralDb (0, 1400.0f)));
        // Tilt: the same tone an octave above the band's frequency counts 3 dB more
        p.bands[0].density = 100.0f;
        p.bands[0].tilt = true;
        p.bands[0].freq = 600.0f;
        eq.reset();
        x = loud;
        run (eq, x, p);
        test::check (std::abs (eq.detectorDb (0) + 12.0f) < 2.0f, "Tilt: " + juce::String (eq.detectorDb (0)));

        const int before = eq.latencySamples();
        p.bands[0].spectral = false;
        run (eq, x, p);
        test::check (eq.latencySamples() == before, "the latency changes with a band");
        eq.prepare (fs, false);
        test::check (eq.latencySamples() == 0 && ! eq.isSpectral(), "latency without the spectral stage");
        // asked for but not prepared yet: the whole band reacts, nothing is lost
        p.bands[0].spectral = true;
        p.bands[0].freq = 1200.0f;
        x = loud;
        run (eq, x, p);
        test::check (toneDb (x[0], fs, 1200.0, 0.7, 0.25) + 15.0f < -6.0f, "no dynamics until it is prepared");
    }
});

static test::Suite eqSpectralPlugin ("eq: a spectral band re-times the plug-in", []
{
    auto p = test::prepared();
    test::check (p->getLatencySamples() == p->getEngine().getLatencySamples(), "latency reported");
    const int before = p->getLatencySamples();
    test::set (*p, ids::band (3, "dyn_spectral"), 1.0f);
    p->applyPendingChanges();
    const int with = p->getLatencySamples();
    test::check (p->getEngine().eq.isSpectral() && with > before && with - before == p->getEngine().eq.latencySamples(), "the spectral stage's latency is reported: "
                 + juce::String (before) + " -> " + juce::String (with));
    test::runGuitar (*p, 20);

    // an impulse comes out at the reported latency (Init: nothing else moves the peak; the spectral band at rest)
    auto q = test::prepared();
    q->presets.loadPreset (0);
    test::set (*q, ids::band (0, "used"), 1.0f);
    test::set (*q, ids::band (0, "shape"), (float) Shape::bell);
    test::set (*q, ids::band (0, "gain"), 0.0f);
    test::set (*q, ids::band (0, "dyn_range"), -6.0f);
    test::set (*q, ids::band (0, "dyn_auto"), 0.0f);
    test::set (*q, ids::band (0, "dyn_thresh"), 0.0f);
    test::set (*q, ids::band (0, "dyn_spectral"), 1.0f);
    test::set (*q, ids::driveOn, 0.0f);            // the pedal and the amp move an impulse's peak (filters, clipping)
    test::set (*q, ids::ampPower, 0.0f);
    q->applyPendingChanges();
    test::set (*q, ids::cabOn, 0.0f);              // the sound needs a moment (0.3 ms) to reach the mics, and a cab has a peak of its own
    const int reported = q->getLatencySamples();
    juce::AudioBuffer<float> silent (2, 512), b (2, 8192);
    juce::MidiBuffer midi;
    for (int k = 0; k < 40; ++k) { silent.clear(); q->processBlock (silent, midi); }
    b.clear();
    b.setSample (0, 100, 1.0f);
    b.setSample (1, 100, 1.0f);
    q->processBlock (b, midi);
    int at = 0;
    for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > std::abs (b.getSample (0, at))) at = i;
    std::cout << "  with a spectral band the plug-in reports " << reported << " samples; an impulse comes out " << at - 100 << " samples later" << std::endl;
    test::check (reported > 0 && std::abs (at - 100 - reported) <= 1, "the latency is not what is reported");

    test::set (*p, ids::band (3, "dyn_spectral"), 0.0f);
    p->applyPendingChanges();
    test::check (! p->getEngine().eq.isSpectral() && p->getLatencySamples() == before, "and taken back");
});

static test::Suite eqRates ("eq: the same sound at every sample rate", []
{
    const auto f = frequencies (50, 30.0, 15000.0);
    struct Case { juce::String name; BandParams b; float most; };
    const Case cases[] = { { "bell 100", band (Shape::bell, 100.0f, 9.0f, 1.0f), 0.1f }, { "bell 12k", band (Shape::bell, 12000.0f, 9.0f, 1.0f), 0.5f },
                           { "bell 8k cut", band (Shape::bell, 8000.0f, -9.0f, 3.0f), 0.5f }, { "high shelf 10k", band (Shape::highShelf, 10000.0f, 6.0f, 0.7f), 0.5f },
                           { "tilt 1k", band (Shape::tiltShelf, 1000.0f, 6.0f, 0.7f, 0), 0.3f }, { "low cut 80", band (Shape::lowCut, 80.0f, 0.0f, 0.7f, 3), 0.1f },
                           { "high cut 5k", band (Shape::highCut, 5000.0f, 0.0f, 0.7f, 1), 99.0f } };
    juce::String text;
    for (auto& c : cases)
    {
        float worst = 0.0f;
        for (double fs : { 44100.0, 48000.0, 96000.0 })
            for (auto hz : f) worst = juce::jmax (worst, std::abs (Eq::bandDb (c.b, 0.0f, fs, hz) - Eq::bandDb (c.b, 0.0f, 192000.0, hz)));
        text << "  " << c.name << " " << juce::String (worst, 2);
        test::check (worst < c.most, c.name + " differs between sample rates by " + juce::String (worst) + " dB");
    }
    std::cout << "  largest difference to 192 kHz up to 15 kHz:" << text << " dB" << std::endl;

    // dynamics with depth: level of the result for the same tone
    float lowest = 99.0f, highest = -99.0f;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        Eq eq;
        eq.prepare (fs, false);
        EqParams p;
        p.bands[0] = dynamic (band (Shape::bell, 2700.0f, 3.4f, 1.1f), -5.0f, -30.0f);
        p.bands[0].depth = 35.0f;
        auto x = tone (fs, 0.6, 2500.0, -20.0f);
        run (eq, x, p);
        const float v = toneDb (x[0], fs, 2500.0, 0.4, 0.15);
        lowest = juce::jmin (lowest, v);
        highest = juce::jmax (highest, v);
    }
    std::cout << "  dynamic band with depth: " << highest - lowest << " dB between the rates" << std::endl;
    test::check (highest - lowest < 0.5f, "a dynamic band depends on the sample rate");
});

static test::Suite eqSolo ("eq: solo and listening to the trigger", []
{
    constexpr double fs = 48000.0;
    for (bool withSpectral : { false, true })
    {
        Eq eq;
        eq.prepare (fs, withSpectral);
        EqParams p;
        p.bands[0] = band (Shape::bell, 1000.0f, 12.0f, 2.0f);
        p.bands[1] = band (Shape::lowCut, 200.0f, 0.0f, 0.7f, 3);
        p.bands[2] = band (Shape::bell, 1000.0f, 6.0f, 2.0f);
        p.bands[2].place = Placement::left;
        auto level = [&] (int alone, bool trigger, double hz, size_t channel)
        {
            eq.reset();
            eq.soloBand = alone;
            eq.soloTrigger = trigger;
            auto x = tone (fs, 0.6, hz, -20.0f);
            run (eq, x, p);
            return toneDb (x[channel], fs, hz, 0.4, 0.15) + 20.0f;
        };
        test::check (std::abs (level (0, false, 1000.0, 0)) < 0.1f && level (0, false, 100.0, 0) < -15.0f && level (0, false, 8000.0, 0) < -15.0f, "a bell alone is its region, without its gain");
        test::check (std::abs (level (1, false, 50.0, 0)) < 0.2f && level (1, false, 2000.0, 0) < -30.0f, "a low cut alone is what it takes away");
        test::check (std::abs (level (2, true, 1000.0, 0)) < 0.1f && level (2, true, 1000.0, 1) < -60.0f, "the trigger of a band on the left is the left side");
        test::check (std::abs (level (5, false, 1000.0, 1) - level (-1, false, 1000.0, 1)) < 0.01f, "a band that isn't used can't be alone");
        eq.soloBand = -1;
    }
});

//==============================================================================
namespace
{
    /** The loudest thing in the part of the spectrum where a smoothly changing tone has nothing, dB relative to the tone. */
    float clickDb (const std::vector<float>& x, double fs, bool above, size_t from, float level)
    {
        eqdsp::Cascade<4> f;
        const auto d = eqdsp::Design::make (above ? Shape::lowCut : Shape::highCut, 8, above ? 4000.0 : 400.0, 0.7071, 0.0, fs);
        f.set (d.sections.data(), d.count, false);
        std::vector<eqdsp::Pair> y (x.size());
        for (size_t i = 0; i < x.size(); ++i) y[i] = eqdsp::Pair::both (x[i]);
        f.process (y.data(), (int) y.size());
        double most = 0.0;
        for (size_t i = from; i < y.size(); ++i) most = juce::jmax (most, std::abs (y[i].l()));
        return (float) (20.0 * std::log10 (most + 1.0e-9)) - level;
    }
}

static test::Suite eqClicks ("eq: nothing clicks when a setting jumps", []
{
    constexpr double fs = 48000.0;
    struct Case { const char* name; std::function<void (EqParams&)> setup, jump; };
    auto all = [] (EqParams& p)
    {
        p.bands[0] = band (Shape::bell, 300.0f, 9.0f, 1.0f);
        p.bands[1] = band (Shape::highShelf, 3000.0f, -6.0f, 0.7f);
    };
    auto dyn = [] (EqParams& p) { p.bands[0] = dynamic (band (Shape::bell, 300.0f, 6.0f, 0.7f), -12.0f, -30.0f, 1.0f, 50.0f); };
    const std::vector<Case> cases {
        { "band on",          all, [] (EqParams& p) { p.bands[0].on = false; } },
        { "band used",        {},  all },
        { "EQ switch",        all, [] (EqParams& p) { p.on = false; } },
        { "gain",             all, [] (EqParams& p) { p.bands[0].gain = -24.0f; } },
        { "gain to 0",        all, [] (EqParams& p) { p.bands[0].gain = 0.0f; } },
        { "frequency, near",  all, [] (EqParams& p) { p.bands[0].freq = 400.0f; } },
        { "frequency, far",   all, [] (EqParams& p) { p.bands[0].freq = 9000.0f; } },
        { "Q",                all, [] (EqParams& p) { p.bands[0].q = 20.0f; } },
        { "to low cut",       all, [] (EqParams& p) { p.bands[0].shape = Shape::lowCut; } },
        { "to high cut",      all, [] (EqParams& p) { p.bands[0].shape = Shape::highCut; p.bands[0].slope = 6; } },
        { "to notch",         all, [] (EqParams& p) { p.bands[0].shape = Shape::notch; } },
        { "to tilt",          all, [] (EqParams& p) { p.bands[0].shape = Shape::tiltShelf; } },
        { "slope",            [] (EqParams& p) { p.bands[0] = band (Shape::lowCut, 250.0f, 0.0f, 0.7f, 0); }, [] (EqParams& p) { p.bands[0].slope = 6; } },
        { "to mid",           all, [] (EqParams& p) { p.bands[0].place = Placement::mid; } },
        { "to the left",      all, [] (EqParams& p) { p.bands[0].place = Placement::left; } },
        { "depth",            all, [] (EqParams& p) { p.bands[0].depth = 100.0f; } },
        { "depth off",        [all] (EqParams& p) { all (p); p.bands[0].depth = 100.0f; }, [] (EqParams& p) { p.bands[0].depth = 0.0f; } },
        { "depth, gain sign", [all] (EqParams& p) { all (p); p.bands[0].depth = 100.0f; }, [] (EqParams& p) { p.bands[0].gain = -9.0f; } },
        { "dynamics on",      dyn, [] (EqParams& p) { p.bands[0].dynOn = false; } },
        { "range",            dyn, [] (EqParams& p) { p.bands[0].dynRange = 24.0f; } },
        { "threshold",        dyn, [] (EqParams& p) { p.bands[0].threshold = -5.0f; } },
        { "auto threshold",   dyn, [] (EqParams& p) { p.bands[0].dynAuto = true; } },
        { "attack, release",  dyn, [] (EqParams& p) { p.bands[0].attackMs = 0.1f; p.bands[0].releaseMs = 5.0f; } },
        { "dynamic, far",     dyn, [] (EqParams& p) { p.bands[0].freq = 2000.0f; } },
        { "dynamic, shape",   dyn, [] (EqParams& p) { p.bands[0].shape = Shape::lowShelf; } },
        { "a whole preset",   all, [dyn] (EqParams& p) { p = {}; dyn (p); p.bands[4] = band (Shape::lowCut, 120.0f, 0.0f, 1.2f, 4); } } };

    Eq eq;
    float worst = -200.0f;
    juce::String where, list;
    auto measure = [&] (const juce::String& name, bool withSpectral, const std::function<void (EqParams&)>& setup, const std::function<void (EqParams&)>& jump)
    {
        float most = -200.0f;
        for (bool high : { false, true })
        {
            const float level = -12.0f;
            eq.soloBand = -1;
            eq.soloTrigger = false;
            eq.prepare (fs, withSpectral);
            EqParams p;
            if (setup) setup (p);
            auto x = tone (fs, 0.9, high ? 5000.0 : 200.0, level, 0.7);
            for (auto& c : x) for (size_t i = 0; i < 4800; ++i) c[i] *= (float) (0.5 - 0.5 * std::cos (st::dsp::kPi * (double) i / 4800.0));
            run (eq, x, p, [&] (int pos, EqParams& q) { if (pos == 375 * 64) jump (q); });
            for (auto& c : x) most = juce::jmax (most, clickDb (c, fs, ! high, 350 * 64, level));
        }
        list << (list.isEmpty() ? "  " : ", ") << name << " " << juce::roundToInt (most);
        if (most > worst) { worst = most; where = name; }
        test::check (most < -60.0f, name + " clicks: " + juce::String (most) + " dB");
    };
    for (auto& c : cases) measure (c.name, false, c.setup, c.jump);
    measure ("solo on", false, all, [&] (EqParams&) { eq.soloBand = 1; });
    measure ("solo off", false, [&] (EqParams& p) { all (p); eq.soloBand = 0; }, [&] (EqParams&) { eq.soloBand = -1; });
    measure ("solo another", false, [&] (EqParams& p) { all (p); eq.soloBand = 0; }, [&] (EqParams&) { eq.soloBand = 1; });
    measure ("solo to the trigger", false, [&] (EqParams& p) { dyn (p); eq.soloBand = 0; }, [&] (EqParams&) { eq.soloTrigger = true; });
    measure ("solo, far", false, [&] (EqParams& p) { all (p); eq.soloBand = 0; }, [&] (EqParams& p) { p.bands[0].freq = 8000.0f; });
    auto spec = [dyn] (EqParams& p) { dyn (p); p.bands[0].spectral = true; };
    measure ("spectral on", true, dyn, spec);
    measure ("spectral off", true, spec, dyn);
    measure ("spectral range", true, spec, [] (EqParams& p) { p.bands[0].dynRange = 12.0f; });
    measure ("spectral, far", true, spec, [] (EqParams& p) { p.bands[0].freq = 2000.0f; });
    measure ("spectral solo", true, spec, [&] (EqParams&) { eq.soloBand = 0; });
    std::cout << list << "\n  worst " << worst << " dB (" << where << ")" << std::endl;
});

static test::Suite eqStress ("eq: survives anything", []
{
    juce::Random rng (20261220);
    auto any = [&rng] (EqParams& p)
    {
        auto pick = [&rng] (float lo, float hi) { return lo + (hi - lo) * rng.nextFloat(); };
        auto& b = p.bands[(size_t) rng.nextInt (limits::numBands)];
        switch (rng.nextInt (12))
        {
            case 0:  b.used = rng.nextInt (4) != 0; b.on = rng.nextInt (4) != 0; break;
            case 1:  b.shape = (Shape) rng.nextInt (shapeNames.size()); break;
            case 2:  b.freq = (float) (20.0 * std::pow (1000.0, rng.nextDouble())); break;
            case 3:  b.gain = pick (-24.0f, 24.0f); break;
            case 4:  b.q = (float) (0.1 * std::pow (300.0, rng.nextDouble())); break;
            case 5:  b.slope = rng.nextInt (slopeNames.size()); break;
            case 6:  b.place = (Placement) rng.nextInt (placementNames.size()); break;
            case 7:  b.depth = rng.nextBool() ? 0.0f : pick (0.0f, 100.0f); break;
            case 8:  b.dynRange = pick (-24.0f, 24.0f); b.dynOn = rng.nextInt (4) != 0; b.dynAuto = rng.nextBool(); break;
            case 9:  b.threshold = pick (-80.0f, 0.0f); b.attackMs = pick (0.1f, 500.0f); b.releaseMs = pick (5.0f, 3000.0f); break;
            case 10: b.spectral = rng.nextBool(); b.density = pick (0.0f, 100.0f); b.tilt = rng.nextBool(); break;
            default: p.on = rng.nextInt (6) != 0; break;
        }
    };
    int notFinite = 0, stuck = 0;
    float loudest = 0.0f;
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (bool withSpectral : { false, true })
        {
            Eq eq;
            eq.prepare (fs, withSpectral);
            EqParams p;
            for (int step = 0; step < 4000; ++step)
            {
                if (step % 3 == 0) any (p);
                if (step % 900 == 30) { eq.soloBand = rng.nextInt (10) - 1; eq.soloTrigger = rng.nextBool(); }
                if (step % 900 == 300) eq.soloBand = -1;
                float l[kMaxChunk], r[kMaxChunk];
                const int n = 1 + rng.nextInt (kMaxChunk), kind = (step / 100) % 6;
                for (int i = 0; i < n; ++i)
                {
                    const float noise = rng.nextFloat() * 2.0f - 1.0f;
                    l[i] = kind == 0 ? noise : kind == 1 ? 0.0f : kind == 2 ? 1.0f : kind == 3 ? 1.0e-39f * noise : kind == 4 ? 0.1f * noise : (float) (i % 2 == 0 ? 1.0 : -1.0);
                    r[i] = kind == 5 ? -l[i] : l[i];
                }
                if (step % 250 == 77) l[rng.nextInt (n)] = std::numeric_limits<float>::quiet_NaN();
                if (step % 250 == 78) r[rng.nextInt (n)] = std::numeric_limits<float>::infinity();
                if (step % 1000 == 79) r[rng.nextInt (n)] = 1.0e38f;
                float* io[2] { l, r };
                eq.process (io, n, p);
                for (int i = 0; i < n; ++i)
                {
                    if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) ++notFinite;
                    else if (step % 1000 < 79 || step % 1000 > 400) loudest = juce::jmax (loudest, std::abs (l[i]), std::abs (r[i]));
                }
                for (int b = 0; b < limits::numBands; ++b)
                    if (! std::isfinite (eq.dynamicDb (b) + eq.detectorDb (b) + eq.thresholdDb (b) + eq.spectralDb (b, 1000.0f))) ++notFinite;
            }
            // afterwards it works like a new one
            eq.soloBand = -1;
            Eq fresh;
            fresh.prepare (fs, withSpectral);
            p = {};
            p.bands[0] = band (Shape::bell, 700.0f, 5.0f, 2.0f);
            p.bands[0].depth = 40.0f;
            p.bands[6] = band (Shape::lowCut, 90.0f, 0.0f, 0.7f, 3);
            auto x = playing (fs, 1.5);
            auto y = x;
            run (eq, x, p);
            run (fresh, y, p);
            float d = 0.0f;
            for (size_t i = (size_t) (fs * 1.2); i < x[0].size(); ++i) d = juce::jmax (d, std::abs (x[0][i] - y[0][i]));
            if (d > 1.0e-4f) { ++stuck; std::cout << "  " << fs << (withSpectral ? " spectral" : "") << ": still " << d << " away from a new instance" << std::endl; }
        }
    std::cout << "  loudest sample " << loudest << std::endl;
    test::check (notFinite == 0, "values that are not numbers: " + juce::String (notFinite));
    test::check (stuck == 0, "something stays in the filters");
    test::check (loudest < 1.0e5f, "runs away: " + juce::String (loudest));
});

static test::Suite eqBlocks ("eq: chunk sizes", []
{
    // the size of the chunks doesn't change the sound
    constexpr double fs = 48000.0;
    auto p = defaults();
    p.bands[6] = band (Shape::bell, 700.0f, 5.0f, 2.0f);
    p.bands[7] = dynamic (band (Shape::bell, 2500.0f, 3.0f, 1.0f), -8.0f, -30.0f, 5.0f, 80.0f);
    Stereo out[3];
    int at = 0;
    for (int chunk : { 64, 32, 7 })
    {
        Eq eq;
        eq.prepare (fs, false);
        out[at] = playing (fs, 1.0);
        run (eq, out[at++], p, {}, chunk);
    }
    float d = 0.0f;
    for (int k = 1; k < 3; ++k) for (size_t i = 0; i < out[0][0].size(); ++i) d = juce::jmax (d, std::abs (out[k][0][i] - out[0][0][i]));
    std::cout << "  largest difference between chunks of 64, 32 and 7 samples: " << juce::Decibels::gainToDecibels (d) << " dBFS" << std::endl;
    test::check (d < 0.005f, "depends on the chunk size: " + juce::String (d));
});

static test::Suite eqCpu ("eq: cpu", []
{
    constexpr double fs = 48000.0;
    const auto sound = playing (fs, 4.0);
    auto cost = [&] (const char* name, bool withSpectral, EqParams p, bool moving = false)
    {
        double best = 1.0e9;                                                       // ms
        for (int round = 0; round < 3; ++round)
        {
            Eq eq;
            eq.prepare (fs, withSpectral);
            auto x = sound;
            const double start = test::threadMs();
            run (eq, x, p, [&] (int pos, EqParams& q)
            {
                if (! moving) return;
                for (auto& b : q.bands) if (b.used) b.freq *= pos % 8192 < 4096 ? 1.002f : 1.0f / 1.002f;
            });
            best = juce::jmin (best, test::threadMs() - start);
        }
        const double percent = 0.1 * best / 4.0;
        std::cout << "  " << name << ": " << juce::String (percent, 3) << " % of one core (" << juce::String (best / 4.0, 2) << " ms per second of audio)" << std::endl;
        return percent;
    };
    const double idle = cost ("nothing to do", false, {});
    auto p = defaults();
    const double design = cost ("the six bands of the picture, one dynamic", false, p);
    cost ("the same while everything moves", false, p, true);
    p.bands[3].depth = 35.0f;
    cost ("the same with depth", false, p);
    p.bands[3].spectral = true;
    const double withSpectral = cost ("the same, the dynamic band spectral", true, p);
   #if ! JUCE_DEBUG
    test::check (test::within (idle, 0.1) && test::within (design, 3.0) && test::within (withSpectral, 6.0), "too expensive");
   #endif

    // what a display asks for in a frame: 600 points of every curve
    float sum = 0.0f;
    const auto f = frequencies (600, 20.0, 20000.0);
    const double ms = test::leastMs ([&]
    {
        for (auto hz : f)
            for (int b = 0; b < 6; ++b) sum += Eq::bandDb (p.bands[(size_t) b], b == 3 ? -2.3f : 0.0f, fs, hz);
    }, 20);
    std::cout << "  all curves of the display, 600 points each: " << juce::String (ms, 3) << " ms per frame" << std::endl;
    test::check (std::isfinite (sum) && test::within (ms, 3.0), "the curves are too slow for the display");
});

static test::Suite eqPlugin ("eq: in the plug-in", []
{
    auto p = test::prepared();
    test::pictureEq (*p);
    auto& eq = p->getEngine().eq;
    juce::AudioBuffer<float> b (2, 512);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    bool finite = true;
    TestGuitar g;
    for (int k = 0; k < 200; ++k)
    {
        g.render (b, 48000.0);
        p->processBlock (b, midi);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { finite = finite && std::isfinite (b.getSample (c, i)); peak = juce::jmax (peak, std::abs (b.getSample (c, i))); }
    }
    std::cout << "  the dynamic band of the picture: " << eq.dynamicDb (3) << " dB now, hears " << eq.detectorDb (3) << " dB, threshold " << eq.thresholdDb (3) << " dB" << std::endl;
    test::check (finite && peak > 0.01f && peak < 4.0f, "the default sound: peak " + juce::String (peak));
    test::check (eq.dynamicDb (3) <= 0.0f && eq.dynamicDb (3) > -3.01f && eq.detectorDb (3) > -100.0f, "the dynamic band of the picture doesn't listen");
    test::check (p->getEngine().level (Part::eq) > 0.1f, "the EQ glows");
});
