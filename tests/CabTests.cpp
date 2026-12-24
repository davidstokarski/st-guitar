#include "Harness.h"
#include "Guitar.h"
#include "dsp/CabFile.h"
#include <complex>
#include <thread>

// The cab, its two mics and the room (build/cab): the designs, the convolution, the crossfades, files, the room, the cost.
// STG_CAB_LISTEN=<folder> also renders listening files there ("cab: listening files").

using namespace stg;

#if JUCE_MAC
#include <pthread.h>
extern "C" void (*malloc_logger) (uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
#endif

namespace
{
    using Cpx = std::complex<double>;
    float db (double v) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-12, v))); }

    /** Counts what this thread allocates or frees while it lives (macOS). The hook is called on every thread, so nothing in it
        may allocate: a thread_local would, the first time a thread the system has just started comes by. */
    struct MemoryWatch
    {
        static inline int count = 0;
       #if JUCE_MAC
        static void seen (uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t) { if (pthread_equal (pthread_self(), watched) != 0) ++count; }
        static inline pthread_t watched {};
        MemoryWatch() { count = 0; watched = pthread_self(); malloc_logger = seen; }
        ~MemoryWatch() { malloc_logger = nullptr; }
       #endif
    };

    /** The defaults of the parameters, the cab by itself (no head's curve). */
    CabParams defaults()
    {
        CabParams p;
        p.head = AmpModel::count;
        auto& l = p.mics[0];
        l.model = MicModel::dynamic57; l.speaker = 0; l.position = 0.22f; l.distanceCm = 2.0f; l.levelDb = 0.0f; l.pan = -0.3f;
        l.roomDb = -6.0f; l.roomOn = true;
        auto& r = p.mics[1];
        r.model = MicModel::ribbon121; r.speaker = 3; r.position = 0.48f; r.distanceCm = 15.0f; r.levelDb = 0.0f; r.pan = 0.3f;
        r.roomDb = limits::roomOffDb; r.roomOn = false;
        return p;
    }

    /** One mic in the middle, at 0 dB, without room; the other side off. */
    CabParams solo (MicModel m, float pos, float cm, int speaker = 0)
    {
        CabParams p;
        p.head = AmpModel::count;
        auto& a = p.mics[0];
        a.model = m; a.speaker = speaker; a.position = pos; a.distanceCm = cm; a.levelDb = 0.0f; a.pan = 0.0f; a.roomOn = false; a.roomDb = limits::roomOffDb;
        p.mics[1] = a;
        p.mics[1].on = false;
        return p;
    }

    CabDesignInput input (MicModel m, float pos, float cm, int speaker = 0) { return { CabModel::modern4x12, speaker, m, pos, cm }; }

    /** The response of samples at a frequency. */
    Cpx dft (const std::vector<float>& h, double fs, double hz)
    {
        const Cpx turn = std::polar (1.0, -st::dsp::kTwoPi * hz / fs);
        Cpx at (1.0, 0.0), sum;
        for (float v : h) { sum += (double) v * at; at *= turn; }
        return sum;
    }

    /** Power spectrum of a response, read as the average power over a band around a frequency (dB). */
    struct Spectrum
    {
        double fs = 48000.0;
        int size = 0;
        std::vector<double> power;

        Spectrum (const std::vector<float>& h, double rate) : fs (rate)
        {
            const int order = (int) std::ceil (std::log2 (juce::jmax ((double) h.size() * 2.0, fs * 2.0)));     // bins of 0.5 Hz or finer
            size = 1 << order;
            juce::dsp::FFT f (order);
            std::vector<float> w ((size_t) size * 2, 0.0f);
            std::copy (h.begin(), h.end(), w.begin());
            f.performRealOnlyForwardTransform (w.data(), true);
            power.resize ((size_t) size / 2 + 1);
            for (size_t k = 0; k < power.size(); ++k) power[k] = (double) w[2 * k] * w[2 * k] + (double) w[2 * k + 1] * w[2 * k + 1];
        }
        /** Average over `octaves` around hz. */
        float at (double hz, double octaves = 1.0 / 3.0) const
        {
            const double lo = hz * std::exp2 (-0.5 * octaves), hi = hz * std::exp2 (0.5 * octaves);
            const int a = juce::jmax (1, (int) std::floor (lo * size / fs)), b = juce::jmin ((int) power.size() - 1, (int) std::ceil (hi * size / fs));
            double sum = 0.0;
            for (int k = a; k <= b; ++k) sum += power[(size_t) k];
            return (float) (10.0 * std::log10 (juce::jmax (1.0e-24, sum / (b - a + 1))));
        }
        /** Average from lo to hi. */
        float band (double lo, double hi) const { return at (std::sqrt (lo * hi), std::log2 (hi / lo)); }
        /** Weighted loudness, as the cab scales files and designs (dB, 0 = as loud as the input). */
        float loudness() const
        {
            double p = 0.0, w = 0.0;
            for (size_t k = 1; k < power.size(); ++k)
            {
                const double hz = (double) k * fs / size;
                if (hz < 20.0 || hz > 20000.0) continue;
                const double weight = CabDesign::loudnessWeight ((float) hz) / hz;
                p += weight * power[k];
                w += weight;
            }
            return (float) (10.0 * std::log10 (p / w));
        }
    };

    void measured (bool ok, const juce::String& what) { if (ok) std::cout << "    " << what << std::endl; test::check (ok, what); }
    std::vector<float> designed (const CabDesignInput& in, double fs = 48000.0) { return CabDesign::design (in, fs, (int) (fs * 0.5)); }
    /** What all designs share is kept only while somebody holds it and takes longer to make than a design: for suites with many. */
    struct HeldTables
    {
        CabDesigner any;
        HeldTables() { any.prepare (48000.0, 4096); }
    };

    /** A cab, played in chunks; after a chunk that asked the worker for something it waits for it (as a bounce would want). */
    struct Rig
    {
        double fs;
        CabParams p;
        Cab cab;

        explicit Rig (double rate, const CabParams& start = defaults()) : fs (rate), p (start) { cab.prepare (fs, p); }

        void play (const float* in, float* l, float* r, int n, float* sl = nullptr, float* sr = nullptr)
        {
            float a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
            float* x[2] { a, b };
            float* send[2] { c, d };
            for (int pos = 0; pos < n; pos += kMaxChunk)
            {
                const int m = juce::jmin (kMaxChunk, n - pos);
                std::copy_n (in + pos, m, a);
                std::copy_n (in + pos, m, b);
                cab.process (x, m, p, send);
                if (l != nullptr) std::copy_n (a, m, l + pos);
                if (r != nullptr) std::copy_n (b, m, r + pos);
                if (sl != nullptr) std::copy_n (c, m, sl + pos);
                if (sr != nullptr) std::copy_n (d, m, sr + pos);
                if (cab.isDesigning()) cab.waitForDesigns (5000);
            }
        }
        /** Silence for a while: what is waiting fades in, the past is forgotten. */
        void quiet (int n) { std::vector<float> z ((size_t) n, 0.0f); play (z.data(), nullptr, nullptr, n); }
        /** What one sample of 1 gives (left channel), after the cab has settled. */
        std::vector<float> response (int n)
        {
            quiet ((int) (fs * 0.2));
            cab.reset();
            std::vector<float> in ((size_t) n, 0.0f), out ((size_t) n);
            in[0] = 1.0f;
            play (in.data(), out.data(), nullptr, n);
            return out;
        }
    };

    /** The test guitar through a simple distorting amp (high-pass, gain, tanh, a gentle low-pass), mono. */
    std::vector<float> distortedGuitar (double fs, double seconds, float gain = 25.0f)
    {
        TestGuitar guitar;
        juce::AudioBuffer<float> b (1, (int) (fs * seconds));
        guitar.render (b, fs);
        std::vector<float> out ((size_t) b.getNumSamples());
        const float hp = (float) std::exp (-st::dsp::kTwoPi * 90.0 / fs), lp = 1.0f - (float) std::exp (-st::dsp::kTwoPi * 9000.0 / fs);
        float x1 = 0.0f, y1 = 0.0f, z = 0.0f;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float x = b.getSample (0, i);
            y1 = hp * (y1 + x - x1);
            x1 = x;
            const float v = 0.5f * std::tanh (gain * y1);
            z += lp * (v - z);
            out[(size_t) i] = z;
        }
        return out;
    }

    double rmsOf (const float* x, int n) { double s = 0.0; for (int i = 0; i < n; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / juce::jmax (1, n)); }

    const juce::StringArray micNamesShort { "57", "121", "421", "87", "84" };
}

//==============================================================================
static test::Suite character ("cab: each mic shows its character", []
{
    const HeldTables held;
    // the same place for all: the cap edge at 8 cm; differences between mics are the mics
    std::vector<Spectrum> s;
    for (int m = 0; m < (int) MicModel::count; ++m) s.emplace_back (designed (input ((MicModel) m, 0.22f, 8.0f)), 48000.0);
    auto rel = [&s] (MicModel m, double lo, double hi) { const auto& x = s[(size_t) m]; return x.band (lo, hi) - x.band (800.0, 1600.0); };

    const float presence57 = rel (MicModel::dynamic57, 4000.0, 6500.0), presence121 = rel (MicModel::ribbon121, 4000.0, 6500.0);
    const float presence87 = rel (MicModel::large87, 4000.0, 6500.0), presence421 = rel (MicModel::dynamic421, 2500.0, 6500.0);
    const float top57 = rel (MicModel::dynamic57, 5000.0, 9000.0), top121 = rel (MicModel::ribbon121, 5000.0, 9000.0);
    const float air87 = rel (MicModel::large87, 8000.0, 12000.0), air84 = rel (MicModel::small84, 8000.0, 12000.0), air57 = rel (MicModel::dynamic57, 8000.0, 12000.0);
    const float low421 = rel (MicModel::dynamic421, 70.0, 140.0), low57 = rel (MicModel::dynamic57, 70.0, 140.0), low84 = rel (MicModel::small84, 70.0, 140.0);
    const float low87 = rel (MicModel::large87, 70.0, 140.0);
    std::cout << "    4-6.5 kHz vs 1 kHz: 57 " << presence57 << ", 121 " << presence121 << ", 87 " << presence87 << " dB; 5-9 kHz: 57 " << top57
              << ", 121 " << top121 << "; 8-12 kHz: 87 " << air87 << ", 84 " << air84 << ", 57 " << air57 << "; 70-140 Hz: 421 " << low421
              << ", 57 " << low57 << ", 87 " << low87 << ", 84 " << low84 << std::endl;

    test::check (presence57 - presence121 > 5.0f, "the 57's presence peak stands above the ribbon: " + juce::String (presence57 - presence121, 1) + " dB");
    test::check (presence57 - presence87 > 3.0f, "and above the flatter large condenser: " + juce::String (presence57 - presence87, 1) + " dB");
    test::check (top57 - top121 > 4.0f, "the ribbon is darker above 5 kHz: " + juce::String (top57 - top121, 1) + " dB");
    test::check (presence421 > rel (MicModel::large87, 2500.0, 6500.0) + 1.5f, "the 421 has a broad presence");
    test::check (low421 > low57 + 2.0f && low421 > low84 + 3.0f, "the 421 has fuller lows than the 57 and the 84: " + juce::String (low421 - low57, 1) + ", " + juce::String (low421 - low84, 1) + " dB");
    test::check (air87 > air57 + 1.0f && air84 > air57 + 1.0f, "the condensers reach further up than the 57");
    test::check (low84 < low87 - 1.0f, "the small condenser is tight in the lows: " + juce::String (low84 - low87, 1) + " dB against the large one");

    // the speaker on its own: resonance near 100 Hz, breakup between 1.5 and 4 kHz, steep above 5.5 kHz with a dip near 7 kHz
    const auto& c = s[(size_t) MicModel::large87];
    const float res = c.at (100.0, 0.3), below = c.at (45.0, 0.3), breakup = c.band (2000.0, 4000.0), steep = c.at (10000.0, 0.3);
    const float mid = c.at (1100.0, 0.3);
    test::check (res > below + 6.0f, "the closed box rolls off below its resonance: " + juce::String (res - below, 1) + " dB");
    test::check (breakup > mid, "the cone breaks up between 2 and 4 kHz: " + juce::String (breakup - mid, 1) + " dB over 1 kHz");
    test::check (steep < breakup - 20.0f, "steep above: 10 kHz is " + juce::String (breakup - steep, 1) + " dB under the breakup");
    float dip = 0.0f;
    for (double hz = 6300.0; hz < 7800.0; hz += 50.0) dip = juce::jmin (dip, CabDesign::magnitudeDb (input (MicModel::large87, 0.22f, 8.0f), (float) hz) - 0.5f * (CabDesign::magnitudeDb (input (MicModel::large87, 0.22f, 8.0f), (float) hz * 0.85f) + CabDesign::magnitudeDb (input (MicModel::large87, 0.22f, 8.0f), (float) hz * 1.15f)));
    test::check (dip < -3.0f, "a dip near 7 kHz: " + juce::String (dip, 1) + " dB");

    // the four speakers differ a little, not much
    float most = 0.0f;
    for (int sp = 1; sp < limits::numSpeakers; ++sp)
        for (double hz : { 100.0, 400.0, 1600.0, 2500.0, 3700.0, 5000.0 })
            most = juce::jmax (most, std::abs (CabDesign::magnitudeDb (input (MicModel::dynamic57, 0.22f, 2.0f, sp), (float) hz) - CabDesign::magnitudeDb (input (MicModel::dynamic57, 0.22f, 2.0f, 0), (float) hz)));
    test::check (most > 0.3f && most < 4.0f, "the four speakers are a little different: up to " + juce::String (most, 1) + " dB");

    // the measured response follows magnitudeDb (the displays draw that), but for what lining up the phases costs
    float worst = 0.0f;
    const auto in = input (MicModel::dynamic57, 0.22f, 2.0f);
    const auto h = designed (in);
    for (double hz = 60.0; hz < 9000.0; hz *= 1.12)
        worst = juce::jmax (worst, std::abs (db (std::abs (dft (h, 48000.0, hz))) - CabDesign::magnitudeDb (in, (float) hz)));
    test::check (worst < 1.0f, "the design measures as magnitudeDb says: within " + juce::String (worst, 2) + " dB");
});

static test::Suite proximity ("cab: proximity bass and distance", []
{
    const HeldTables held;
    auto bass = [] (MicModel m, float cm) { Spectrum s (designed (input (m, 0.3f, cm)), 48000.0); return s.at (100.0, 0.5) - s.band (800.0, 1600.0); };
    float gain[(int) MicModel::count];
    juce::String text;
    for (int m = 0; m < (int) MicModel::count; ++m)
    {
        gain[m] = bass ((MicModel) m, 2.0f) - bass ((MicModel) m, 30.0f);
        text << micNamesShort[m] << " " << juce::String (gain[m], 1) << "  ";
    }
    std::cout << "    bass at 100 Hz, 2 cm against 30 cm: " << text << "dB" << std::endl;
    const float ribbon = gain[(int) MicModel::ribbon121], d57 = gain[(int) MicModel::dynamic57];
    test::check (ribbon > d57 + 0.5f, "a figure of eight gains the most bass close up");
    test::check (d57 > gain[(int) MicModel::large87] + 0.3f && d57 > gain[(int) MicModel::small84] + 0.3f, "the 57 more than the condensers");
    for (int m = 0; m < (int) MicModel::count; ++m) test::check (gain[m] > 2.0f, micNamesShort[m] + ": more bass close than far");
    // the 57 is thin from afar
    test::check (bass (MicModel::dynamic57, 30.0f) < bass (MicModel::dynamic421, 30.0f) - 2.0f, "the 57 is thin from afar");

    // further away: the reflections of the room grow against the direct sound
    auto roughness = [] (float cm)
    {
        const auto h = designed (input (MicModel::large87, 0.3f, cm));
        // the ripple of the fine response around its smooth form, 150..900 Hz
        Spectrum s (h, 48000.0);
        double sum = 0.0;
        int n = 0;
        for (double hz = 150.0; hz < 900.0; hz *= 1.01, ++n) sum += std::abs (s.at (hz, 0.005) - s.at (hz, 0.5));
        return sum / n;
    };
    const double near = roughness (1.0f), far = roughness (30.0f);
    // (close up there is the grain of the cone and the box alone)
    test::check (far > 1.3 * near, "early reflections from afar: ripple " + juce::String (near, 2) + " dB close, " + juce::String (far, 2) + " dB at 30 cm");

    // the level stays: every mic, place and distance within a little of the others (a bit softer from afar)
    float lo = 1.0e9f, hi = -1.0e9f;
    for (int m = 0; m < (int) MicModel::count; ++m)
        for (float pos : { 0.0f, 0.5f, 1.0f })
            for (float cm : { 0.0f, 10.0f, 30.0f })
            {
                const float l = Spectrum (designed (input ((MicModel) m, pos, cm)), 48000.0).loudness() + 0.05f * cm;
                lo = juce::jmin (lo, l);
                hi = juce::jmax (hi, l);
            }
    std::cout << "    weighted loudness of 45 designs: " << lo << " .. " << hi << " dB" << std::endl;
    test::check (hi - lo < 1.0f && std::abs (lo) < 1.0f && std::abs (hi) < 1.0f, "the designs are as loud as each other: " + juce::String (lo, 2) + " .. " + juce::String (hi, 2) + " dB");
});

static test::Suite place ("cab: the cap is brighter, the cone edge darker", []
{
    const HeldTables held;
    for (int m = 0; m < (int) MicModel::count; ++m)
    {
        Spectrum cap (designed (input ((MicModel) m, 0.0f, 2.0f)), 48000.0), edge (designed (input ((MicModel) m, 1.0f, 2.0f)), 48000.0);
        const float bright = (cap.band (2500.0, 6000.0) - cap.band (300.0, 900.0)) - (edge.band (2500.0, 6000.0) - edge.band (300.0, 900.0));
        const float body = (edge.band (200.0, 500.0) - edge.band (1000.0, 2000.0)) - (cap.band (200.0, 500.0) - cap.band (1000.0, 2000.0));
        if (m == 0) std::cout << "    57: cap " << bright << " dB brighter, edge " << body << " dB fuller in the low mids" << std::endl;
        test::check (bright > 6.0f, micNamesShort[m] + ": the cap is brighter by " + juce::String (bright, 1) + " dB");
        test::check (body > 1.5f, micNamesShort[m] + ": the edge has fuller low mids by " + juce::String (body, 1) + " dB");
    }
    // from afar the place counts for less
    Spectrum capFar (designed (input (MicModel::dynamic57, 0.0f, 30.0f)), 48000.0), edgeFar (designed (input (MicModel::dynamic57, 1.0f, 30.0f)), 48000.0);
    Spectrum capNear (designed (input (MicModel::dynamic57, 0.0f, 1.0f)), 48000.0), edgeNear (designed (input (MicModel::dynamic57, 1.0f, 1.0f)), 48000.0);
    const float far = capFar.band (2500.0, 6000.0) - edgeFar.band (2500.0, 6000.0), near = capNear.band (2500.0, 6000.0) - edgeNear.band (2500.0, 6000.0);
    test::check (far < 0.75f * near, "from afar the place matters less: " + juce::String (near, 1) + " dB close, " + juce::String (far, 1) + " dB at 30 cm");
});

static test::Suite together ("cab: every mic hears the sound at the same moment", []
{
    const HeldTables held;
    // the delay between two designs over the whole range that matters: the slope of the phase between them, 300 Hz .. 4 kHz
    float most = 0.0f;
    juce::String where;
    for (double fs : { 44100.0, 48000.0, 192000.0 })
    {
        const auto base = designed (input (MicModel::dynamic57, 0.22f, 2.0f), fs);
        for (int m = 0; m < (int) MicModel::count; ++m)
            for (float cm : { 0.0f, 15.0f, 30.0f })
                for (float pos : { 0.0f, 1.0f })
                {
                    const auto h = designed (input ((MicModel) m, pos, cm, 3), fs);
                    double sxx = 0.0, sxy = 0.0, sx = 0.0, sy = 0.0;
                    int n = 0;
                    for (double hz = 300.0; hz <= 4000.0; hz += 25.0, ++n)
                    {
                        const double phase = std::arg (dft (h, fs, hz) / dft (base, fs, hz));
                        sx += hz; sy += phase; sxx += hz * hz; sxy += hz * phase;
                    }
                    const float ms = (float) (-(n * sxy - sx * sy) / (n * sxx - sx * sx) / juce::MathConstants<double>::twoPi * 1000.0);
                    if (std::abs (ms) > std::abs (most)) { most = ms; where = juce::String (micName ((MicModel) m)) + ", " + juce::String (cm) + " cm, position " + juce::String (pos) + ", " + juce::String (fs / 1000.0, 1) + " kHz"; }
                }
    }
    measured (std::abs (most) < 0.05f, "the furthest apart are " + juce::String (most, 4) + " ms (" + where + ")");
});

static test::Suite addUp ("cab: two mics add up, Phase turns one round", []
{
    const HeldTables held;
    Rig rig (48000.0);
    for (auto& m : rig.p.mics) { m.pan = 0.0f; m.levelDb = 0.0f; m.roomOn = false; }
    for (float cm : { 2.0f, 15.0f, 30.0f })
    {
        rig.p.mics[1].distanceCm = cm;
        rig.p.mics[1].phase = false;
        const auto both = rig.response (8192);
        rig.p.mics[1].phase = true;
        const auto flipped = rig.response (8192);
        // the sum of the two against what a sum of two that agree fully would be
        const auto left = designed (input (rig.p.mics[0].model, rig.p.mics[0].position, rig.p.mics[0].distanceCm, rig.p.mics[0].speaker)),
                   right = designed (input (rig.p.mics[1].model, rig.p.mics[1].position, cm, rig.p.mics[1].speaker));
        const Spectrum sum (both, 48000.0), turned (flipped, 48000.0), l (left, 48000.0), r (right, 48000.0);
        float lost = 0.0f, at = 0.0f;
        for (double hz = 63.0; hz < 8500.0; hz *= std::exp2 (1.0 / 3.0))
        {
            const float full = db (std::sqrt (0.5) * (std::pow (10.0, 0.05 * l.at (hz)) + std::pow (10.0, 0.05 * r.at (hz))));
            if (const float d = sum.at (hz) - full; d < lost) { lost = d; at = (float) hz; }
        }
        measured (lost > -1.5f, juce::String (cm) + " cm: together they lose at most " + juce::String (lost, 1) + " dB (at " + juce::String (at, 0) + " Hz)");
        const float low = sum.at (120.0, 1.0) - turned.at (120.0, 1.0);
        measured (low > 6.0f, juce::String (cm) + " cm: Phase takes " + juce::String (low, 1) + " dB off the lows");
    }
});

static test::Suite convolution ("cab: the convolution is exact, at every rate, also for long files", []
{
    for (double fs : { 44100.0, 96000.0, 192000.0 })
    {
        juce::Random rng (3);
        // a second of decaying noise as a file at the session's rate: every partition size takes part
        auto file = std::make_shared<ImpulseResponse>();
        file->sampleRate = fs;
        file->samples.resize ((size_t) fs);
        for (size_t i = 0; i < file->samples.size(); ++i) file->samples[i] = (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-(float) i / (float) (fs * 0.2));
        file->samples[0] = (float) std::sqrt (0.1 * fs);                     // its direct sound
        // what the cab makes of it: lined up and brought to the designs' loudness
        CabFile ready;
        ready.read (file);
        std::vector<float> played (file->samples.size() + 1000, 0.0f);
        played.resize ((size_t) ready.write (fs, played.data(), (int) played.size()));
        Rig rig (fs, solo (MicModel::dynamic57, 0.2f, 2.0f));
        rig.cab.setImpulseResponse (0, file);
        rig.quiet (kMaxChunk);
        const auto h = rig.response ((int) fs + 512);
        const double g = std::sqrt (0.5);                                    // in the middle
        // and a signal through it against plain convolution, at a few places
        const int n = (int) (fs * 1.2);
        std::vector<float> in ((size_t) n), out ((size_t) n);
        for (auto& v : in) v = rng.nextFloat() * 2.0f - 1.0f;
        rig.cab.reset();
        rig.play (in.data(), out.data(), nullptr, n);
        double worst = 0.0, scale = 0.0;
        for (int at : { 30, 700, 5000, (int) (fs * 0.5) + 33, n - 1 })
        {
            double want = 0.0;
            for (int k = 0; k <= at && k < (int) played.size(); ++k) want += g * played[(size_t) k] * in[(size_t) (at - k)];
            worst = juce::jmax (worst, std::abs (want - out[(size_t) at]));
            scale = juce::jmax (scale, std::abs (want));
        }
        test::check (worst < 2.0e-4 * scale, juce::String (fs / 1000.0, 1) + " kHz: out of the partitions as plain convolution: error " + juce::String (worst / scale, 7));
        double tail = 0.0;
        for (size_t i = played.size() + 16; i < h.size(); ++i) tail = juce::jmax (tail, (double) std::abs (h[i]));
        test::check (tail < 1.0e-5, "nothing after the response: " + juce::String (tail));
    }

    // a design through the cab is the design (in the middle, -3 dB)
    Rig rig (48000.0, solo (MicModel::ribbon121, 0.6f, 12.0f));
    const auto h = rig.response (8192);
    const auto want = designed (input (MicModel::ribbon121, 0.6f, 12.0f));
    double worst = 0.0;
    for (size_t i = 0; i < want.size(); ++i) worst = juce::jmax (worst, std::abs ((double) h[i] - std::sqrt (0.5) * want[i]));
    test::check (worst < 1.0e-5, "the cab plays the design: " + juce::String (worst));
});

static test::Suite rates ("cab: the same response at 44.1 to 192 kHz", []
{
    const HeldTables held;
    for (auto in : { input (MicModel::dynamic57, 0.22f, 2.0f), input (MicModel::ribbon121, 0.48f, 15.0f, 3), input (MicModel::small84, 1.0f, 30.0f, 2) })
    {
        const auto ref = designed (in, 48000.0);
        for (double fs : { 44100.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            const auto h = designed (in, fs);
            float worst = 0.0f, at = 0.0f, phase = 0.0f;
            for (double hz = 60.0; hz < 14000.0; hz *= 1.05)
            {
                const auto a = dft (h, fs, hz), b = dft (ref, 48000.0, hz);
                if (const float d = std::abs (db (std::abs (a)) - db (std::abs (b))); d > worst) { worst = d; at = (float) hz; }
                if (hz < 10000.0) phase = juce::jmax (phase, (float) std::abs (std::arg (a / b)));
            }
            test::check (worst < 0.2f && phase < 0.02f, juce::String (fs / 1000.0, 1) + " kHz " + micName (in.mic) + ": within "
                                                         + juce::String (worst, 2) + " dB (at " + juce::String (juce::roundToInt (at)) + " Hz), phase "
                                                         + juce::String (phase, 3) + " rad");
        }
    }
    // and through the cab, at every rate
    for (double fs : { 44100.0, 192000.0 })
    {
        Rig rig (fs);
        rig.p.mics[1].on = false;
        const Spectrum played (rig.response ((int) (fs * 0.2)), fs), want (designed (input (MicModel::dynamic57, 0.22f, 2.0f), fs), fs);
        float worst = 0.0f;
        for (double hz = 60.0; hz < 12000.0; hz *= 1.1) worst = juce::jmax (worst, std::abs (played.at (hz) - want.at (hz) - db (std::cos (0.175 * juce::MathConstants<double>::pi))));
        test::check (worst < 0.05f, juce::String (fs / 1000.0, 1) + " kHz through the cab: within " + juce::String (worst, 3) + " dB");
    }
});

static test::Suite fades ("cab: changes crossfade without clicks", []
{
    const double fs = 48000.0;
    const int n = (int) (fs * 0.6), at = (int) (fs * 0.2);
    std::vector<float> sine ((size_t) n);
    for (int i = 0; i < n; ++i) sine[(size_t) i] = 0.5f * (float) std::sin (st::dsp::kTwoPi * 220.0 * i / fs);

    // the biggest step from one sample to the next: around the change, against the steady sound before and after
    auto jumps = [&] (const juce::String& what, std::function<void (CabParams&)> change, std::function<void (Rig&)> also = {})
    {
        Rig rig (fs, solo (MicModel::dynamic57, 0.0f, 0.0f));
        rig.p.mics[0].pan = -0.6f;
        std::vector<float> l ((size_t) n), r ((size_t) n);
        rig.play (sine.data(), l.data(), r.data(), at);
        change (rig.p);
        if (also) also (rig);
        rig.play (sine.data() + at, l.data() + at, r.data() + at, n - at);
        auto most = [&] (int a, int b) { float m = 0.0f; for (int i = a + 1; i < b; ++i) m = juce::jmax (m, std::abs (l[(size_t) i] - l[(size_t) i - 1]), std::abs (r[(size_t) i] - r[(size_t) i - 1])); return m; };
        const float before = most (at - 4800, at), during = most (at, at + 4800), after = most (n - 4800, n);
        test::check (during <= 1.05f * juce::jmax (before, after) + 1.0e-4f, what + ": steps of " + juce::String (during, 4) + " while it changes, "
                                                                                + juce::String (before, 4) + " before, " + juce::String (after, 4) + " after");
        return during;
    };
    jumps ("another mic, place and distance", [] (CabParams& p) { p.mics[0].model = MicModel::ribbon121; p.mics[0].position = 1.0f; p.mics[0].distanceCm = 30.0f; });
    jumps ("another head", [] (CabParams& p) { p.head = AmpModel::reaper; });
    jumps ("another speaker", [] (CabParams& p) { p.mics[0].speaker = 3; });
    jumps ("Phase", [] (CabParams& p) { p.mics[0].phase = true; });
    jumps ("level and pan", [] (CabParams& p) { p.mics[0].levelDb = -12.0f; p.mics[0].pan = 1.0f; });
    auto file = std::make_shared<ImpulseResponse>();
    file->sampleRate = 44100.0;
    file->samples = CabDesign::design (input (MicModel::large87, 0.8f, 20.0f), 44100.0, 8000);
    jumps ("a file instead of the design", [] (CabParams&) {}, [file] (Rig& r) { r.cab.setImpulseResponse (0, file); });

    // a knob turned all the way while playing: a design every few milliseconds, no click anywhere
    Rig rig (fs, solo (MicModel::dynamic57, 0.0f, 2.0f));
    std::vector<float> l ((size_t) n), r ((size_t) n);
    float worst = 0.0f, steady = 0.0f;
    for (int pos = 0; pos < n; pos += kMaxChunk)
    {
        rig.p.mics[0].position = juce::jlimit (0.0f, 1.0f, (float) (pos - at) / (float) (fs * 0.3));
        rig.p.mics[0].distanceCm = 2.0f + 20.0f * rig.p.mics[0].position;
        const int m = juce::jmin (kMaxChunk, n - pos);
        float a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
        float* x[2] { a, b };
        float* send[2] { c, d };
        std::copy_n (sine.data() + pos, m, a);
        std::copy_n (sine.data() + pos, m, b);
        rig.cab.process (x, m, rig.p, send);
        std::copy_n (a, m, l.data() + pos);
        if (pos % 640 == 0) juce::Thread::sleep (2);                      // the worker keeps up as it would in real time
    }
    for (int i = 1; i < n; ++i) (i < at ? steady : worst) = juce::jmax (i < at ? steady : worst, std::abs (l[(size_t) i] - l[(size_t) i - 1]));
    test::check (worst < 1.6f * steady, "a knob turned while playing: steps of " + juce::String (worst, 4) + ", " + juce::String (steady, 4) + " before");
});

static test::Suite off ("cab: a side that is off is silent, the room is off at its left end", []
{
    const double fs = 48000.0;
    const auto guitar = distortedGuitar (fs, 1.0);
    const int n = (int) guitar.size();
    Rig rig (fs);
    std::vector<float> l ((size_t) n), r ((size_t) n), sl ((size_t) n), sr ((size_t) n);
    rig.play (guitar.data(), l.data(), r.data(), n / 2);
    test::check (rig.cab.sideRms (0) > 0.01f && rig.cab.sideRms (1) > 0.01f, "both sides glow: " + juce::String (rig.cab.sideRms (0)) + ", " + juce::String (rig.cab.sideRms (1)));
    for (auto& m : rig.p.mics) m.on = false;
    rig.play (guitar.data() + n / 2, l.data() + n / 2, r.data() + n / 2, n / 2, sl.data() + n / 2, sr.data() + n / 2);
    const int quiet = n / 2 + (int) (fs * 0.03);
    bool silent = true;
    for (int i = quiet; i < n; ++i) silent = silent && l[(size_t) i] == 0.0f && r[(size_t) i] == 0.0f && sl[(size_t) i] == 0.0f && sr[(size_t) i] == 0.0f;
    test::check (silent, "both off: nothing comes out after the fade (30 ms)");
    test::check (rig.cab.sideRms (0) == 0.0f && rig.cab.sideRms (1) == 0.0f, "and they don't glow");
    float fade = 0.0f;
    for (int i = n / 2 + 1; i < quiet; ++i) fade = juce::jmax (fade, std::abs (l[(size_t) i] - l[(size_t) i - 1]));
    float playing = 0.0f;
    for (int i = n / 2 - 4800; i < n / 2; ++i) playing = juce::jmax (playing, std::abs (l[(size_t) i] - l[(size_t) i - 1]));
    test::check (fade <= playing * 1.05f, "it fades: steps " + juce::String (fade, 4) + " against " + juce::String (playing, 4) + " while playing");

    // one side off: only the other one is heard
    Rig one (fs);
    one.p.mics[1].on = false;
    for (auto& m : one.p.mics) m.pan = 0.0f;
    const auto alone = one.response (4096);
    const auto want = designed (input (MicModel::dynamic57, 0.22f, 2.0f));
    double worst = 0.0;
    for (size_t i = 0; i < want.size() && i < alone.size(); ++i) worst = juce::jmax (worst, std::abs ((double) alone[i] - std::sqrt (0.5) * want[i]));
    test::check (worst < 1.0e-5, "the right side off: the left alone");

    // the room's sends: Off gives nothing to the room, and the room gives nothing back
    Room room;
    room.prepare (fs);
    Rig sends (fs);
    for (auto& m : sends.p.mics) { m.roomOn = false; m.roomDb = limits::roomOffDb; }
    sends.quiet ((int) (fs * 0.05));
    std::vector<float> a ((size_t) n), b ((size_t) n), c ((size_t) n), d ((size_t) n);
    sends.play (guitar.data(), a.data(), b.data(), n, c.data(), d.data());
    bool none = true;
    for (int i = 0; i < n; ++i) none = none && c[(size_t) i] == 0.0f && d[(size_t) i] == 0.0f;
    test::check (none, "sends Off: nothing goes to the room");
    std::vector<float> roomL ((size_t) n, 0.0f), roomR ((size_t) n, 0.0f);
    for (int pos = 0; pos < n; pos += kMaxChunk)
    {
        const float* s[2] { c.data() + pos, d.data() + pos };
        float* o[2] { roomL.data() + pos, roomR.data() + pos };
        room.process (s, o, juce::jmin (kMaxChunk, n - pos));
    }
    bool back = true;
    for (int i = 0; i < n; ++i) back = back && roomL[(size_t) i] == 0.0f && roomR[(size_t) i] == 0.0f;
    test::check (back, "and the room gives nothing back");

    // a send at -6 dB: the room rings on after the guitar stops, a short room
    Rig lively (fs);
    lively.p.mics[1].roomOn = true;
    lively.p.mics[1].roomDb = -6.0f;
    std::vector<float> in ((size_t) (n * 2), 0.0f);
    std::copy (guitar.begin(), guitar.end(), in.begin());
    std::vector<float> e ((size_t) (n * 2)), f ((size_t) (n * 2)), g ((size_t) (n * 2)), h ((size_t) (n * 2));
    lively.play (in.data(), e.data(), f.data(), n * 2, g.data(), h.data());
    room.reset();
    std::vector<float> wetL ((size_t) (n * 2), 0.0f), wetR ((size_t) (n * 2), 0.0f);
    for (int pos = 0; pos < n * 2; pos += kMaxChunk)
    {
        const float* s[2] { g.data() + pos, h.data() + pos };
        float* o[2] { wetL.data() + pos, wetR.data() + pos };
        room.process (s, o, juce::jmin (kMaxChunk, n * 2 - pos));
    }
    const double dry = rmsOf (e.data() + n / 2, n / 2), wet = rmsOf (wetL.data() + n / 2, n / 2);
    const double after = rmsOf (wetL.data() + n + (int) (fs * 0.15), (int) (fs * 0.1)), late = rmsOf (wetL.data() + n + (int) (fs * 0.9), (int) (fs * 0.1));
    std::cout << "    room at -6 dB sends: " << db (wet / dry) << " dB against the mics; 150 ms after the end " << db (after / wet) << " dB, 900 ms after " << db (late / wet) << " dB" << std::endl;
    test::check (wet > 0.0 && db (wet / dry) > -20.0f && db (wet / dry) < -6.0f, "the room is there, under the mics: " + juce::String (db (wet / dry), 1) + " dB");
    test::check (after > 1.0e-3 * wet && db (late / wet) < -40.0f, "a short room: it rings on, then it's gone");
    // stereo: the room spreads what comes in on one side
    double cross = 0.0, pl = 0.0, pr = 0.0;
    for (int i = n / 2; i < n; ++i) { cross += (double) wetL[(size_t) i] * wetR[(size_t) i]; pl += (double) wetL[(size_t) i] * wetL[(size_t) i]; pr += (double) wetR[(size_t) i] * wetR[(size_t) i]; }
    test::check (std::abs (cross / std::sqrt (pl * pr)) < 0.7, "the room comes back in stereo: correlation " + juce::String (cross / std::sqrt (pl * pr), 2));
});

static test::Suite files ("cab: impulse responses from files, at another rate", []
{
    const HeldTables held;
    // a response at 44.1 kHz (a design of our own, so we know what it should sound like) in a 96 kHz session
    const auto want = CabDesign::design (input (MicModel::large87, 0.7f, 10.0f, 1), 44100.0, 8192);
    auto dir = juce::File::createTempFile ("stg-cab-ir");
    dir.createDirectory();
    auto write = [&dir] (const juce::String& name, int channels, std::function<float (int, int)> sample, int n)
    {
        auto wav = dir.getChildFile (name + ".wav");
        juce::AudioBuffer<float> b (channels, n);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) b.setSample (c, i, sample (c, i));
        std::unique_ptr<juce::OutputStream> out (wav.createOutputStream().release());
        auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (44100.0).withNumChannels (channels).withBitsPerSample (32)
                                                                       .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer != nullptr) writer->writeFromAudioSampleBuffer (b, 0, n);
        return wav;
    };
    const auto mono = write ("Mono", 1, [&] (int, int i) { return 0.3f * want[(size_t) i]; }, (int) want.size());
    const auto other = CabDesign::design (input (MicModel::ribbon121, 0.2f, 3.0f, 2), 44100.0, 8192);
    const auto stereo = write ("Stereo", 2, [&] (int c, int i) { return c == 0 ? 0.5f * want[(size_t) i] : 0.4f * other[(size_t) i]; }, (int) want.size());

    auto p = test::prepared (96000.0);
    auto& cab = p->getEngine().cab;
    test::check (p->loadImpulseResponse (0, mono), "the file loads");
    test::check (cab.waitForDesigns (5000), "the worker takes it");
    CabParams q = defaults();
    for (auto& m : q.mics) { m.pan = 0.0f; m.roomOn = false; }
    q.mics[1].on = false;
    auto measure = [&] ()
    {
        float a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
        float* x[2] { a, b };
        float* send[2] { c, d };
        for (int k = 0; k < 100; ++k) { std::fill_n (a, kMaxChunk, 0.0f); std::fill_n (b, kMaxChunk, 0.0f); cab.process (x, kMaxChunk, q, send); }
        cab.reset();
        std::vector<float> h (96000 / 4);
        for (size_t pos = 0; pos < h.size(); pos += kMaxChunk)
        {
            std::fill_n (a, kMaxChunk, 0.0f);
            std::fill_n (b, kMaxChunk, 0.0f);
            if (pos == 0) a[0] = b[0] = 1.0f;
            cab.process (x, kMaxChunk, q, send);
            std::copy_n (a, kMaxChunk, h.data() + pos);
        }
        return h;
    };
    const Spectrum file (want, 44100.0);
    auto compare = [&] (const juce::String& what, const Spectrum& got)
    {
        const float offset = got.band (800.0, 1600.0) - file.band (800.0, 1600.0);
        float worst = 0.0f;
        for (double hz = 50.0; hz < 15000.0; hz *= 1.08) worst = juce::jmax (worst, std::abs (got.at (hz, 1.0 / 6.0) - file.at (hz, 1.0 / 6.0) - offset));
        test::check (worst < 0.5f, what + ": the response of the file, within " + juce::String (worst, 2) + " dB from 50 Hz to 15 kHz");
        const float loud = got.loudness() - db (std::sqrt (0.5));
        test::check (std::abs (loud) < 0.3f, what + ": as loud as a design: " + juce::String (loud, 2) + " dB");
        const float above = got.at (30000.0, 0.5) - got.band (800.0, 1600.0);
        test::check (above < -60.0f, what + ": nothing above what the file has: " + juce::String (above, 1) + " dB at 30 kHz");
    };
    compare ("44.1 kHz mono in 96 kHz", Spectrum (measure(), 96000.0));

    // a stereo file: its channels are mixed
    test::check (p->loadImpulseResponse (0, stereo), "a stereo file loads");
    test::check (cab.waitForDesigns (5000), "taken");
    std::vector<float> mixed (want.size());
    for (size_t i = 0; i < want.size(); ++i) mixed[i] = 0.25f * want[i] + 0.2f * other[i];
    const Spectrum mixedSpectrum (mixed, 44100.0);
    const Spectrum got (measure(), 96000.0);
    float worst = 0.0f;
    const float offset = got.band (800.0, 1600.0) - mixedSpectrum.band (800.0, 1600.0);
    for (double hz = 50.0; hz < 15000.0; hz *= 1.08) worst = juce::jmax (worst, std::abs (got.at (hz, 1.0 / 6.0) - mixedSpectrum.at (hz, 1.0 / 6.0) - offset));
    test::check (worst < 0.5f, "stereo: the sum of its channels, within " + juce::String (worst, 2) + " dB");

    // cleared: the design again
    p->clearImpulseResponse (0);
    test::check (cab.waitForDesigns (5000) && cab.getImpulseResponse (0) == nullptr, "cleared");
    const Spectrum back (measure(), 96000.0), design (designed (input (MicModel::dynamic57, 0.22f, 2.0f), 96000.0), 96000.0);
    float diff = 0.0f;
    for (double hz = 60.0; hz < 12000.0; hz *= 1.1) diff = juce::jmax (diff, std::abs (back.at (hz) - design.at (hz) - db (std::sqrt (0.5))));
    test::check (diff < 0.05f, "and the designed cab plays again: within " + juce::String (diff, 3) + " dB");

    // the whole plug-in plays it, and a session with the file opens with it
    juce::MemoryBlock state;
    test::check (p->loadImpulseResponse (1, mono), "on the right side");
    p->getStateInformation (state);
    auto second = test::prepared (44100.0);
    second->setStateInformation (state.getData(), (int) state.getSize());
    test::check (second->getEngine().cab.waitForDesigns (5000) && second->getEngine().cab.getImpulseResponse (1) != nullptr, "a session opens with its file");
    test::runGuitar (*second, 40);
    test::check (second->getEngine().level (Part::cabRight) > 0.05f, "and plays it");
    dir.deleteRecursively();
});

static test::Suite allFiles ("cab: impulse responses in every usual kind of file, and those that are none", []
{
    auto dir = juce::File::createTempFile ("stg-cab-kinds");
    dir.createDirectory();
    struct Kind { bool aiff; int bits; bool floats; double rate; int channels; };
    using Sample = std::function<float (int, double)>;                                      // channel, seconds
    auto write = [&dir] (const juce::String& name, const Kind& k, double seconds, const Sample& sample)
    {
        const auto file = dir.getChildFile (name + (k.aiff ? ".aiff" : ".wav"));
        juce::AudioBuffer<float> b (k.channels, juce::roundToInt (seconds * k.rate));
        for (int c = 0; c < k.channels; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, sample (c, i / k.rate));
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
        const auto options = juce::AudioFormatWriterOptions().withSampleRate (k.rate).withNumChannels (k.channels).withBitsPerSample (k.bits)
                                 .withSampleFormat (k.floats ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint : juce::AudioFormatWriterOptions::SampleFormat::integral);
        auto writer = k.aiff ? juce::AiffAudioFormat().createWriterFor (out, options) : juce::WavAudioFormat().createWriterFor (out, options);
        if (writer != nullptr) writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return file;
    };
    auto thump = [] (double t) { return t < 0.0 ? 0.0f : (float) (0.6 * std::exp (-t * 120.0) * std::cos (2.0 * juce::MathConstants<double>::pi * 180.0 * t)); };
    auto p = test::prepared();
    auto taken = [&p] (int side = 0) { return p->getEngine().cab.getImpulseResponse (side); };

    // every kind says the same
    std::vector<Kind> kinds { { false, 16, false, 44100.0, 1 }, { false, 24, false, 48000.0, 2 }, { false, 32, false, 96000.0, 1 }, { false, 32, true, 44100.0, 2 }, { false, 24, false, 88200.0, 1 },
                              { false, 24, false, 176400.0, 1 }, { false, 32, true, 192000.0, 1 }, { false, 16, false, 22050.0, 1 }, { true, 16, false, 44100.0, 2 }, { true, 24, false, 48000.0, 1 }, { true, 24, false, 96000.0, 2 } };
    for (auto& k : kinds)
    {
        const auto name = juce::String (k.rate / 1000.0, 1) + " kHz " + juce::String (k.bits) + (k.floats ? " bit float " : " bit ") + (k.channels == 1 ? "mono" : "stereo") + (k.aiff ? " aiff" : " wav");
        const auto read = p->loadImpulseResponse (0, write (name, k, 0.05, [&] (int, double t) { return thump (t); }));
        const auto ir = taken();
        float worst = 1.0f;
        if (read && ir != nullptr && ir->samples.size() > 100 && std::abs (ir->sampleRate - k.rate) < 0.5)
        {
            worst = 0.0f;
            for (size_t i = 0; i < ir->samples.size(); ++i) worst = juce::jmax (worst, std::abs (ir->samples[i] - thump ((double) i / k.rate)));
        }
        test::check (worst < 1.0e-4f, name + ": within " + juce::String (worst, 6) + (read.failed() ? " " + read.getErrorMessage() : juce::String()));
        test::check (p->getImpulseResponseName (0) == name, "named by its file");
    }

    // the sound far into a long file: silence before it is left out, and it is cut to a second without a step
    const Kind wav { false, 24, false, 48000.0, 1 };
    juce::Random random (5);
    test::check (p->loadImpulseResponse (0, write ("Long", wav, 6.0, [&] (int, double t) { return t < 2.5 ? 0.0f : 0.5f * (random.nextFloat() - 0.5f); })), "a long file");
    auto ir = taken();
    test::check (ir != nullptr && ir->samples.size() == 48000, "a second of it");
    if (ir != nullptr && ir->samples.size() == 48000)
    {
        const auto& v = ir->samples;
        auto first = std::find_if (v.begin(), v.end(), [] (float s) { return std::abs (s) > 0.01f; }) - v.begin();
        test::check (std::abs ((double) first - 480.0) < 20.0, "from 10 ms before its sound: " + juce::String ((int) first) + " samples");
        auto loudest = [&v] (size_t from, size_t to) { float m = 0.0f; for (size_t i = from; i < to; ++i) m = juce::jmax (m, std::abs (v[i])); return m; };
        test::check (loudest (40000, 43000) > 0.24f && loudest (47900, 48000) < 0.001f, "and it fades out");
    }
    test::check (p->loadImpulseResponse (0, write ("Tail", wav, 0.9, [&] (int, double t) { return t < 0.02 ? thump (t) : 0.0f; })) && taken()->samples.size() < 1000, "silence after it isn't kept");

    // two channels that cancel: the louder one, not the thin rest
    test::check (p->loadImpulseResponse (0, write ("Turned", { false, 24, false, 48000.0, 2 }, 0.05, [&] (int c, double t) { return thump (t) * (c == 0 ? 0.9f : -1.0f); })), "one channel turned over");
    test::check (taken() != nullptr && std::abs (std::abs (taken()->samples[0]) - 0.6f) < 0.01f, "the louder one plays: " + juce::String (taken()->samples[0], 2));

    // what can't be used says why, and what plays stays
    auto refused = [&] (const juce::File& f, const juce::String& why)
    {
        const auto r = p->loadImpulseResponse (0, f);
        test::check (r.failed() && r.getErrorMessage().contains (why) && r.getErrorMessage().contains (f.getFileName()), r.failed() ? r.getErrorMessage() : f.getFileName() + " was taken");
        test::check (p->getImpulseResponseName (0) == "Turned" && taken() != nullptr, "and nothing changes");
    };
    const auto text = dir.getChildFile ("Notes.wav"), empty = dir.getChildFile ("Empty.wav"), head = dir.getChildFile ("Head only.wav");
    text.replaceWithText ("not a sound at all, whatever it calls itself");
    empty.create();
    const auto half = dir.getChildFile ("Half.wav");
    juce::MemoryBlock whole;
    write ("Good", wav, 0.05, [&] (int, double t) { return thump (t); }).loadFileAsData (whole);
    head.replaceWithData (whole.getData(), 60);
    refused (text, "can't be read");
    refused (empty, "can't be read");
    half.replaceWithData (whole.getData(), whole.getSize() / 2);
    refused (head, "can't be read");
    refused (half, "can't be read");
    refused (dir.getChildFile ("Gone.wav"), "isn't there");
    refused (write ("Silent", wav, 0.2, [] (int, double) { return 0.0f; }), "no sound");
    refused (write ("Song", { false, 16, false, 8000.0, 1 }, 60.0, [&] (int, double t) { return (float) std::sin (t * 500.0); }), "too long");
    dir.deleteRecursively();
});

static test::Suite heads ("cab: each head meets the cab in its own way", []
{
    const HeldTables held;
    const double fs = 48000.0;
    auto bare = input (MicModel::dynamic57, 0.22f, 2.0f), tight = bare, reaper = bare, chime = bare, glass = bare, brit = bare;
    tight.head = AmpModel::tight;
    reaper.head = AmpModel::reaper;
    chime.head = AmpModel::chime;
    glass.head = AmpModel::glass;
    brit.head = AmpModel::brit;
    const Spectrum none (designed (bare), fs), t (designed (tight), fs), r (designed (reaper), fs), c (designed (chime), fs), g (designed (glass), fs), b (designed (brit), fs);
    auto by = [&] (const Spectrum& s, double hz) { return s.at (hz, 1.0 / 6.0) - none.at (hz, 1.0 / 6.0); };
    test::check (by (t, 80.0) - by (t, 200.0) < -4.0f && by (t, 860.0) - by (t, 200.0) > 4.5f, "Tight: less thump, more mids: " + juce::String (by (t, 80.0), 1) + " dB at 80 Hz, " + juce::String (by (t, 860.0), 1) + " dB at 860 Hz");
    test::check (by (r, 345.0) - by (r, 1000.0) > 1.0f && by (r, 2250.0) - by (r, 1000.0) < -3.5f && by (r, 6400.0) - by (r, 1000.0) < -4.5f, "Reaper: more body, less presence: " + juce::String (by (r, 345.0), 1) + " dB at 345 Hz, " + juce::String (by (r, 2250.0), 1) + " dB at 2.25 kHz, " + juce::String (by (r, 6400.0), 1) + " dB at 6.4 kHz");

    test::check (by (c, 118.0) - by (c, 400.0) < -10.0f && by (c, 870.0) - by (c, 400.0) > 1.5f, "Chime: as from an open box, the voice forward: " + juce::String (by (c, 118.0), 1) + " dB at 118 Hz, " + juce::String (by (c, 870.0), 1) + " dB at 870 Hz");
    test::check (by (g, 118.0) - by (g, 600.0) < -6.0f && by (g, 5200.0) - by (g, 1200.0) < -1.5f, "Glass: open too, smoother on top: " + juce::String (by (g, 118.0), 1) + " dB at 118 Hz, " + juce::String (by (g, 5200.0), 1) + " dB at 5.2 kHz");

    test::check (by (b, 760.0) - by (b, 200.0) > 2.0f && by (b, 2700.0) - by (b, 760.0) < -3.0f, "Storm: its bark forward, less of the mics' presence: " + juce::String (by (b, 760.0), 1) + " dB at 760 Hz, " + juce::String (by (b, 2700.0), 1) + " dB at 2.7 kHz");

    // the plug-in tells the cab which head is on; none when the amp is off
    auto p = test::prepared();
    test::check (p->readSettings().cab.head == AmpModel::tight, "Tight drives the cab");
    test::set (*p, ids::ampModel, 1.0f);
    test::check (p->readSettings().cab.head == AmpModel::reaper, "Reaper does once it is chosen");
    test::set (*p, ids::ampPower, 0.0f);
    test::check (p->readSettings().cab.head == AmpModel::count, "with the amp off the cab is by itself");

    // a file is played as it is, whichever head is on
    auto file = std::make_shared<ImpulseResponse>();
    file->sampleRate = fs;
    file->samples = designed (bare);
    Rig rig (fs, solo (MicModel::dynamic57, 0.22f, 2.0f));
    rig.cab.setImpulseResponse (0, file);
    const auto before = rig.response (4096);
    rig.p.head = AmpModel::reaper;
    const auto after = rig.response (4096);
    float worst = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) worst = juce::jmax (worst, std::abs (before[i] - after[i]));
    test::check (worst < 1.0e-6f, "a file sounds the same behind every head");
});

static test::Suite cabs ("cabs: each has its own sound", []
{
    const HeldTables held;
    const double fs = 48000.0;
    auto on = [] (CabModel c, MicModel m = MicModel::dynamic57, float pos = 0.22f, float cm = 2.0f, int speaker = 0) { return CabDesignInput { c, speaker, m, pos, cm }; };
    std::vector<Spectrum> s;
    for (int c = 0; c < (int) CabModel::count; ++c) s.emplace_back (designed (on ((CabModel) c)), fs);
    auto rel = [&s] (CabModel c, double lo, double hi) { return s[(size_t) c].band (lo, hi) - s[(size_t) c].band (700.0, 1400.0); };
    auto low = [&] (CabModel c) { return rel (c, 70.0, 140.0); };
    std::cout << "    against 1 kHz:  70-140 Hz  200-400 Hz  2-4.5 kHz  6-9 kHz" << std::endl;
    for (int c = 0; c < (int) CabModel::count; ++c)
        std::cout << "      " << juce::String (cabName ((CabModel) c)).paddedRight (' ', 12) << juce::String (low ((CabModel) c), 1).paddedLeft (' ', 8) << juce::String (rel ((CabModel) c, 200.0, 400.0), 1).paddedLeft (' ', 11)
                  << juce::String (rel ((CabModel) c, 2000.0, 4500.0), 1).paddedLeft (' ', 11) << juce::String (rel ((CabModel) c, 6000.0, 9000.0), 1).paddedLeft (' ', 11) << std::endl;
    using C = CabModel;
    test::check (low (C::chime2x12) < low (C::modern4x12) - 4.0f && low (C::glass2x12) < low (C::modern4x12) - 2.0f, "without a back there is less thump");
    test::check (low (C::glass2x12) > low (C::chime2x12) + 1.0f, "Glass's lows are firmer than Chime's");
    test::check (rel (C::reaper4x12, 6000.0, 9000.0) < rel (C::modern4x12, 6000.0, 9000.0) - 1.0f, "Reaper's top ends first");
    test::check (rel (C::chime2x12, 6000.0, 9000.0) > rel (C::modern4x12, 6000.0, 9000.0) + 1.0f, "Chime's reaches further up");
    for (int a = 0; a < (int) C::count; ++a)
        for (int b = a + 1; b < (int) C::count; ++b)
        {
            double sum = 0.0;
            int n = 0;
            for (double hz = 80.0; hz < 7000.0; hz *= 1.12, ++n) sum += std::pow (s[(size_t) a].at (hz, 1.0 / 6.0) - s[(size_t) b].at (hz, 1.0 / 6.0), 2.0);
            const float apart = (float) std::sqrt (sum / n);
            measured (apart > 1.5f, juce::String (cabName ((C) a)) + " and " + cabName ((C) b) + ": " + juce::String (apart, 1) + " dB apart");
        }
    float lo = 1.0e9f, hi = -1.0e9f, worst = 0.0f;
    for (int c = 0; c < (int) C::count; ++c)
    {
        float least = 1.0e9f, most = -1.0e9f;
        for (auto m : { MicModel::dynamic57, MicModel::ribbon121, MicModel::large87 })
            for (float pos : { 0.0f, 1.0f })
                for (float cm : { 2.0f, 30.0f })
                {
                    const float l = Spectrum (designed (on ((C) c, m, pos, cm, 3)), fs).loudness() + 0.05f * cm;
                    lo = juce::jmin (lo, l);
                    hi = juce::jmax (hi, l);
                    least = juce::jmin (least, l);
                    most = juce::jmax (most, l);
                }
        std::cout << "    " << cabName ((C) c) << ": its designs " << least << " .. " << most << " dB" << std::endl;
    }
    test::check (hi - lo < 1.2f && std::abs (lo) < 1.0f && std::abs (hi) < 1.0f, "every design on every cab is as loud: " + juce::String (lo, 2) + " .. " + juce::String (hi, 2) + " dB");

    // a 2x12 has two speakers: a mic set to an empty place stands at the one in the same column
    for (auto c : { C::chime2x12, C::glass2x12 })
    {
        int count = 0;
        for (int i = 0; i < limits::numSpeakers; ++i)
        {
            count += cabHasSpeaker (c, i) ? 1 : 0;
            test::check (cabHasSpeaker (c, cabPlace (c, i)) && cabPlace (c, i) % 2 == i % 2, juce::String (cabName (c)) + ": place " + juce::String (i) + " stands at " + juce::String (cabPlace (c, i)));
            const auto a = designed (on (c, MicModel::dynamic57, 0.3f, 4.0f, i)), b = designed (on (c, MicModel::dynamic57, 0.3f, 4.0f, cabPlace (c, i)));
            for (size_t k = 0; k < a.size(); ++k) worst = juce::jmax (worst, std::abs (a[k] - b[k]));
        }
        test::check (count == 2, juce::String (cabName (c)) + ": two speakers");
    }
    test::check (worst == 0.0f, "and sounds like it");
    for (int a = 0; a < (int) AmpModel::count; ++a)
        for (int b = 0; b < a; ++b) test::check (matchingCab ((AmpModel) a) != matchingCab ((AmpModel) b), juce::String (ampName ((AmpModel) a)) + " has a cab of its own");
});

static test::Suite pairs ("cabs: every head on every cab, as loud as on the first", []
{
    // the whole plug-in as it opens but without the rack (its compressor would even them out), played by a guitar: third octaves of both sides and how loud the ear takes them
    // (STG_CABS=1 prints the third octaves)
    constexpr int bands = 25;
    struct Heard { std::array<float, (size_t) bands> third {}; float loud = 0.0f; };
    auto play = [] (AmpModel head, CabModel cab)
    {
        const double fs = 48000.0;
        auto p = test::prepared (fs);
        test::set (*p, ids::ampModel, (float) (int) head);
        test::set (*p, ids::rackOn, 0.0f);
        for (int side = 0; side < 2; ++side) test::set (*p, ids::cab (side), (float) (int) cab);
        p->applyPendingChanges();
        p->getEngine().cab.waitForDesigns (5000);
        TestGuitar g;
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        constexpr int order = 13, size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> w ((size_t) size * 2);
        Heard h;
        std::array<double, (size_t) bands> power {};
        double sum = 0.0;
        std::vector<float> sides[2];
        for (int k = 0; k < 330; ++k)
        {
            g.render (b, fs);
            p->processBlock (b, midi);
            if (k >= 45) for (int c = 0; c < 2; ++c) sides[c].insert (sides[c].end(), b.getReadPointer (c), b.getReadPointer (c) + 512);
        }
        for (auto& x : sides)
            for (size_t at = 0; at + (size_t) size <= x.size(); at += (size_t) size / 2)
            {
                std::fill (w.begin(), w.end(), 0.0f);
                for (int i = 0; i < size; ++i) w[(size_t) i] = x[at + (size_t) i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size));
                fft.performRealOnlyForwardTransform (w.data(), true);
                for (int k = 3; k < size / 2; ++k)
                {
                    const double hz = k * fs / size, e = (double) w[(size_t) (2 * k)] * w[(size_t) (2 * k)] + (double) w[(size_t) (2 * k + 1)] * w[(size_t) (2 * k + 1)];
                    const int band = (int) std::lround (3.0 * std::log2 (hz / 50.0));
                    if (band >= 0 && band < bands) power[(size_t) band] += e;
                    const double low = 1.0 / (1.0 + std::pow (45.0 / hz, 4.0)), high = 1.0 + 1.5 / (1.0 + std::pow (1500.0 / hz, 4.0));
                    sum += e * low * high;
                }
            }
        for (int i = 0; i < bands; ++i) h.third[(size_t) i] = (float) (10.0 * std::log10 (power[(size_t) i] + 1.0e-9));
        h.loud = (float) (10.0 * std::log10 (sum + 1.0e-9));
        return h;
    };
    constexpr int numHeads = (int) AmpModel::count, numCabs = (int) CabModel::count;
    std::array<std::array<Heard, (size_t) numCabs>, (size_t) numHeads> all;
    std::vector<std::thread> pool;
    for (int a = 0; a < numHeads; ++a) pool.emplace_back ([&, a] { for (int c = 0; c < numCabs; ++c) all[(size_t) a][(size_t) c] = play ((AmpModel) a, (CabModel) c); });
    for (auto& t : pool) t.join();
    for (int a = 0; a < numHeads; ++a)
    {
        auto& of = all[(size_t) a];
        juce::String line = juce::String (ampName ((AmpModel) a)) + ":";
        bool even = true;
        for (int c = 0; c < numCabs; ++c)
        {
            const float d = of[(size_t) c].loud - of[0].loud;
            line << "  " << cabName ((CabModel) c) << " " << juce::String (d, 2);
            even = even && std::abs (d) < 0.6f;
        }
        measured (even, line + " dB");
        if (std::getenv ("STG_CABS") != nullptr)
            for (int i = 0; i < bands; ++i)
            {
                std::cout << "      " << juce::String (50.0 * std::exp2 (i / 3.0), 0).paddedLeft (' ', 6);
                for (int c = 0; c < numCabs; ++c) std::cout << juce::String (of[(size_t) c].third[(size_t) i] - of[(size_t) c].loud, 1).paddedLeft (' ', 8);
                std::cout << std::endl;
            }
    }
});

static test::Suite extremes ("cab: no NaN at the extremes", []
{
    const HeldTables held;
    bool finite = true;
    float peak = 0.0f;
    for (double fs : { 44100.0, 192000.0 })
        for (int m = 0; m < (int) MicModel::count; ++m)
            for (float pos : { 0.0f, 1.0f })
                for (float cm : { 0.0f, limits::maxMicDistanceCm })
                    for (int sp : { 0, 3 })
                        for (float v : designed (input ((MicModel) m, pos, cm, sp), fs))
                        {
                            finite = finite && std::isfinite (v);
                            peak = juce::jmax (peak, std::abs (v));
                        }
    test::check (finite && peak < 4.0f, "every design is finite: peak " + juce::String (peak));
    test::check (std::isfinite (CabDesign::magnitudeDb (input (MicModel::ribbon121, -5.0f, 999.0f, 17), 0.0f))
                 && std::isfinite (CabDesign::magnitudeDb (input (MicModel::small84, 7.0f, -3.0f, -2), 96000.0f)), "out of range: still numbers");

    // loud and broken input, every setting at its end
    Rig rig (48000.0);
    for (auto& m : rig.p.mics) { m.levelDb = 12.0f; m.roomDb = 0.0f; m.distanceCm = 0.0f; m.position = 1.0f; m.model = MicModel::ribbon121; }
    std::vector<float> in (48000), l (48000), r (48000), sl (48000), sr (48000);
    for (size_t i = 0; i < in.size(); ++i) in[i] = (i / 50) % 2 == 0 ? 8.0f : -8.0f;
    in[1000] = std::numeric_limits<float>::quiet_NaN();
    in[2000] = std::numeric_limits<float>::infinity();
    rig.play (in.data(), l.data(), r.data(), (int) in.size(), sl.data(), sr.data());
    finite = true;
    for (size_t i = 0; i < in.size(); ++i) finite = finite && std::isfinite (l[i]) && std::isfinite (r[i]) && std::isfinite (sl[i]) && std::isfinite (sr[i]);
    test::check (finite, "loud square waves with NaN and inf in them: finite out");
    test::check (std::isfinite (rig.cab.sideRms (0)) && std::isfinite (rig.cab.sideRms (1)), "and the glow is a number");

    // an empty file and a silly rate
    auto empty = std::make_shared<ImpulseResponse>();
    empty->sampleRate = 1.0;
    rig.cab.setImpulseResponse (0, empty);
    rig.play (in.data(), l.data(), r.data(), 4800);
    finite = true;
    for (int i = 0; i < 4800; ++i) finite = finite && std::isfinite (l[(size_t) i]);
    test::check (finite, "an empty file: no harm");
});

static test::Suite loudness ("cab: the default mics are about as loud as the input", []
{
    const double fs = 48000.0;
    const auto guitar = distortedGuitar (fs, 4.0);
    const int n = (int) guitar.size();
    Rig rig (fs);
    std::vector<float> l ((size_t) n), r ((size_t) n);
    rig.play (guitar.data(), l.data(), r.data(), n);
    const int from = (int) (fs * 0.5);
    const float in = db (rmsOf (guitar.data() + from, n - from));
    const float out = db (std::sqrt (0.5 * (std::pow (rmsOf (l.data() + from, n - from), 2) + std::pow (rmsOf (r.data() + from, n - from), 2))));
    std::cout << "    the distorted guitar " << in << " dB RMS in, " << out << " dB out of the two default mics" << std::endl;
    test::check (std::abs (out - in) < 3.0f, "the default mics are about as loud as the input: " + juce::String (out - in, 1) + " dB");

    // and every mic alone, in the middle at the cap edge, close to the others
    float lo = 1.0e9f, hi = -1.0e9f;
    for (int m = 0; m < (int) MicModel::count; ++m)
        for (float cm : { 2.0f, 15.0f })
        {
            Rig one (fs, solo ((MicModel) m, 0.3f, cm));
            one.play (guitar.data(), l.data(), r.data(), n);
            const float level = db (rmsOf (l.data() + from, n - from) * std::sqrt (2.0)) - in;
            lo = juce::jmin (lo, level);
            hi = juce::jmax (hi, level);
        }
    std::cout << "    one mic at a time: " << lo << " .. " << hi << " dB against the input" << std::endl;
    test::check (hi - lo < 4.0f, "one mic at a time, any of them: within " + juce::String (hi - lo, 1) + " dB of each other");
});

static test::Suite cost ("cab: cost and memory", []
{
    for (double fs : { 48000.0, 96000.0, 192000.0 })
    {
        const auto guitar = distortedGuitar (fs, 2.0);
        const int n = (int) guitar.size();
        auto run = [&] (Rig& rig, Room& room, bool withRoom)
        {
            const double best = test::leastMs ([&]
            {
                float a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
                float* x[2] { a, b };
                float* send[2] { c, d };
                for (int pos = 0; pos < n; pos += kMaxChunk)
                {
                    const int m = juce::jmin (kMaxChunk, n - pos);
                    std::copy_n (guitar.data() + pos, m, a);
                    std::copy_n (guitar.data() + pos, m, b);
                    rig.cab.process (x, m, rig.p, send);
                    if (withRoom) room.process (send, x, m);
                }
            });
            return 0.1 * best / (n / fs);
        };
        Rig rig (fs);
        rig.p.mics[1].roomOn = true;
        rig.p.mics[1].roomDb = -10.0f;
        Room room;
        room.prepare (fs);
        const double both = run (rig, room, true), cabOnly = run (rig, room, false);
        // two files of a second
        auto file = std::make_shared<ImpulseResponse>();
        file->sampleRate = 44100.0;
        file->samples.resize (44100);
        juce::Random rng (2);
        for (size_t i = 0; i < file->samples.size(); ++i) file->samples[i] = (rng.nextFloat() - 0.5f) * std::exp (-(float) i / 9000.0f);
        Rig withFiles (fs);
        withFiles.cab.setImpulseResponse (0, file);
        withFiles.cab.setImpulseResponse (1, file);
        withFiles.quiet (kMaxChunk);
        withFiles.cab.waitForDesigns (5000);
        const double longFiles = run (withFiles, room, false);
        for (auto& m : rig.p.mics) m.on = false;
        rig.quiet ((int) (fs * 0.05));
        const double offCost = run (rig, room, false);
        std::cout << "    " << juce::roundToInt (fs) << " Hz: two mics + room " << juce::String (both, 2) << " % of a core (cab "
                  << juce::String (cabOnly, 2) << " %), two 1 s files " << juce::String (longFiles, 2) << " %, both off " << juce::String (offCost, 3) << " %" << std::endl;
        test::check (test::within (both, fs > 100000.0 ? 12.0 : 4.0), "affordable: " + juce::String (both, 2) + " %");
        test::check (test::within (offCost, 0.1), "off costs next to nothing: " + juce::String (offCost, 3) + " %");
    }

    // no allocation on the audio thread: playing, changing designs, files, sides off and on, resets
    Rig rig (48000.0);
    Room room;
    room.prepare (48000.0);
    const auto guitar = distortedGuitar (48000.0, 2.0);
    auto file = std::make_shared<ImpulseResponse>();
    file->sampleRate = 96000.0;
    file->samples = CabDesign::design (input (MicModel::small84, 0.4f, 6.0f), 96000.0, 20000);
   #if JUCE_MAC
    {
        // the watch itself: it sees this thread's memory, and threads that start and allocate meanwhile neither count nor upset it
        const MemoryWatch watch;
        void* volatile p = std::malloc (100);
        std::free (p);
        const int own = MemoryWatch::count;
        std::vector<std::thread> others;
        for (int i = 0; i < 8; ++i) others.emplace_back ([] { void* volatile q = nullptr; for (int k = 0; k < 1000; ++k) { q = std::malloc (100); std::free (q); } });
        for (auto& t : others) t.join();
        const int all = MemoryWatch::count;
        test::check (own >= 2 && all < 1000, "the watch counts this thread's memory only: " + juce::String (own) + ", " + juce::String (all));
    }
   #endif
    int touched = 0;
    {
        float a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
        float* x[2] { a, b };
        float* send[2] { c, d };
        const MemoryWatch watch;
        for (int pos = 0, k = 0; pos + kMaxChunk <= (int) guitar.size(); pos += kMaxChunk, ++k)
        {
            if (k == 100) rig.p.mics[0].model = MicModel::dynamic421;
            if (k == 300) rig.p.mics[1].position = 0.9f;
            if (k == 500) rig.p.mics[0].on = false;
            if (k == 700) rig.p.mics[0].on = true;
            if (k == 900) rig.cab.reset();
            if (k == 1000) rig.p.mics[1].phase = true;
            if (k == 1100) { rig.p.mics[0].roomOn = false; room.reset(); }
            std::copy_n (guitar.data() + pos, kMaxChunk, a);
            std::copy_n (guitar.data() + pos, kMaxChunk, b);
            rig.cab.process (x, kMaxChunk, rig.p, send);
            room.process (send, x, kMaxChunk);
            if (k % 20 == 0) juce::Thread::sleep (3);                       // the worker has time to design and hand over
        }
        touched = MemoryWatch::count;
    }
    test::check (touched == 0, "the audio thread allocates nothing: " + juce::String (touched) + " times");
    test::check (! rig.cab.isDesigning(), "and the worker has caught up");
    (void) file;
});

//==============================================================================
static test::Suite listeningFiles ("cab: listening files (STG_CAB_LISTEN=<folder>)", []
{
    const auto where = juce::SystemStats::getEnvironmentVariable ("STG_CAB_LISTEN", {});
    if (where.isEmpty()) { std::cout << "    (not asked for)" << std::endl; return; }
    juce::File dir (where);
    dir.createDirectory();
    const double fs = 48000.0;
    const auto guitar = distortedGuitar (fs, 6.0);
    const int n = (int) guitar.size();
    auto save = [&] (const juce::String& name, const std::vector<float>& l, const std::vector<float>& r)
    {
        auto file = dir.getChildFile (name + ".wav");
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
        juce::AudioBuffer<float> b (2, (int) l.size());
        for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, 0.7f * l[(size_t) i]); b.setSample (1, i, 0.7f * r[(size_t) i]); }
        auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24));
        if (writer != nullptr) writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        std::cout << "    " << file.getFullPathName() << std::endl;
    };
    save ("00 distorted guitar, no cab", guitar, guitar);
    const char* places[] { "cap", "edge", "cone" };
    const float positions[] { 0.0f, 1.0f, 0.5f };
    for (int m = 0; m < (int) MicModel::count; ++m)
        for (int k = 0; k < 3; ++k)
            for (float cm : { 2.0f, 15.0f })
            {
                Rig rig (fs, solo ((MicModel) m, positions[k], cm));
                std::vector<float> l ((size_t) n), r ((size_t) n);
                rig.play (guitar.data(), l.data(), r.data(), n);
                save (juce::String (m + 1).paddedLeft ('0', 2) + " " + micName ((MicModel) m) + ", " + places[k] + ", " + juce::String ((int) cm) + " cm", l, r);
            }
    // the responses themselves (mono, 32-bit float, at 48 kHz), to look at
    auto irs = dir.getChildFile ("responses");
    irs.createDirectory();
    for (int m = 0; m < (int) MicModel::count; ++m)
        for (float pos : { 0.0f, 0.22f, 0.5f, 1.0f })
            for (float cm : { 0.0f, 2.0f, 15.0f, 30.0f })
            {
                const auto h = designed (input ((MicModel) m, pos, cm));
                auto file = irs.getChildFile (juce::String (micName ((MicModel) m)) + " " + juce::String (pos, 2) + " " + juce::String ((int) cm) + "cm.wav");
                file.deleteFile();
                std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
                juce::AudioBuffer<float> b (1, (int) h.size());
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, h[(size_t) i]);
                auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (1).withBitsPerSample (32)
                                                                               .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
                if (writer != nullptr) writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
    std::cout << "    " << irs.getFullPathName() << " (the responses)" << std::endl;

    for (bool phase : { false, true })
    {
        Rig rig (fs);
        rig.p.mics[1].phase = phase;
        Room room;
        room.prepare (fs);
        std::vector<float> l ((size_t) n), r ((size_t) n), sl ((size_t) n), sr ((size_t) n);
        rig.play (guitar.data(), l.data(), r.data(), n, sl.data(), sr.data());
        for (int pos = 0; pos < n; pos += kMaxChunk)
        {
            const float* s[2] { sl.data() + pos, sr.data() + pos };
            float* o[2] { l.data() + pos, r.data() + pos };
            room.process (s, o, juce::jmin (kMaxChunk, n - pos));
        }
        save (phase ? "21 the two default mics with room, Phase on the right (Heavy Rhythm)" : "20 the two default mics with room", l, r);
    }
});
