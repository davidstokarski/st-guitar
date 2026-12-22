#include "Harness.h"
#include "Guitar.h"

using namespace stg;

// The Reaper head: its sound, measured, and the change from one head to the other. The head oversamples itself, so most
// suites run it at the host's rate.
namespace
{
    constexpr double kTwoPi = 6.283185307179586;
    using Samples = std::vector<float>;

    juce::String str (float v, int digits = 1) { return juce::String (v, digits); }
    void measured (bool ok, const juce::String& what)
    {
        std::cout << "    " << what << std::endl;
        test::check (ok, what);
    }
    float db (double g) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-12, g))); }

    template <typename Head>
    struct Rig
    {
        Head head;
        AmpParams p;
        explicit Rig (double fs) { p.model = AmpModel::reaper; head.prepare (fs, kMaxChunk); }
        void process (Samples& l, Samples& r)
        {
            for (size_t at = 0; at < l.size(); at += (size_t) kMaxChunk)
            {
                float* io[2] { l.data() + at, r.data() + at };
                head.process (io, (int) juce::jmin ((size_t) kMaxChunk, l.size() - at), p);
            }
        }
        Samples run (Samples in) { auto r = in; process (in, r); return in; }
    };

    Samples guitar (double fs, double seconds, float gain = 1.0f)
    {
        TestGuitar g;
        juce::AudioBuffer<float> b (1, (int) (fs * seconds));
        g.render (b, fs);
        Samples v (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
        for (auto& x : v) x *= gain;
        return v;
    }
    Samples sine (double fs, double hz, float level, double seconds)
    {
        Samples v ((size_t) (fs * seconds));
        for (size_t i = 0; i < v.size(); ++i) v[i] = level * (float) std::sin (kTwoPi * hz * (double) i / fs);
        return v;
    }
    float peak (const Samples& v, size_t from = 0)
    {
        float p = 0.0f;
        for (size_t i = from; i < v.size(); ++i) p = juce::jmax (p, std::abs (v[i]));
        return p;
    }
    float rms (const Samples& v, size_t from = 0)
    {
        double s = 0.0;
        for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
        return (float) std::sqrt (s / (double) juce::jmax ((size_t) 1, v.size() - from));
    }
    /** The level of one frequency (Hann window). */
    float tone (const Samples& v, double fs, double hz, size_t from)
    {
        double c = 0.0, s = 0.0, w = 0.0;
        for (size_t i = from; i < v.size(); ++i)
        {
            const double h = 0.5 - 0.5 * std::cos (kTwoPi * (double) (i - from) / (double) (v.size() - from)), a = kTwoPi * hz * (double) i / fs;
            c += h * v[i] * std::cos (a);
            s += h * v[i] * std::sin (a);
            w += h;
        }
        return db (2.0 * std::sqrt (c * c + s * s) / w);
    }
    bool sound (const Samples& v)
    {
        return std::all_of (v.begin(), v.end(), [] (float x) { return std::isfinite (x) && (x == 0.0f || std::abs (x) >= std::numeric_limits<float>::min()); });
    }
}

static test::Suite driveSuite ("reaper: Drive adds saturation, not loudness", []
{
    const double fs = 48000.0;
    double last = -1.0e9;
    bool rising = true;
    for (double k = 0.0; k <= 10.0; k += 0.05) { rising = rising && Reaper::driveDb (k) >= last; last = Reaper::driveDb (k); }
    measured (rising, "Drive 0 .. 10: " + str ((float) Reaper::driveDb (0.0)) + " .. " + str ((float) Reaper::driveDb (10.0)) + " dB, never falling");

    const auto x = sine (fs, 220.0, 0.05f, 2.0);
    juce::String s ("third harmonic against the fundamental, and level, Drive 0, 2.5 .. 10:");
    Samples third, level;
    for (float d : { 0.0f, 2.5f, 5.0f, 7.5f, 10.0f })
    {
        Rig<Reaper> rig (fs);
        rig.p.reaper.drive = d;
        const auto y = rig.run (x);
        third.push_back (tone (y, fs, 660.0, 48000) - tone (y, fs, 220.0, 48000));
        Rig<Reaper> g (fs);
        g.p.reaper.drive = d;
        level.push_back (db (rms (g.run (guitar (fs, 3.0)), 24000)));
        s << " " << str (third.back()) << " (" << str (level.back()) << ")";
    }
    const auto [quiet, loud] = std::minmax_element (level.begin() + 1, level.end());
    measured (third[2] > third[0] + 6.0f && *loud - *quiet < 4.0f, s + " dB");
});

static test::Suite toneSuite ("reaper: the tone knobs are 12 dB either way, flat at 5; Volume is 6 dB a step", []
{
    const double fs = 48000.0;
    struct Knob { const char* name; float ReaperParams::* value; double hz; float reach; };
    const Knob knobs[] { { "Low", &ReaperParams::low, 50.0, 12.0f }, { "Mid", &ReaperParams::mid, 666.0, 12.0f }, { "High", &ReaperParams::high, 4182.0, 12.0f }, { "Presence", &ReaperParams::presence, 19000.0, 10.1f } };      // a wide shelf, still on its way to 12 there
    for (auto& k : knobs)
    {
        // a sine at the knob's frequency stays a line there whatever the clip makes of it, and the knobs come after the clip
        const auto x = sine (fs, k.hz, 0.1f, 1.5);
        float level[3] {};
        for (int i = 0; i < 3; ++i)
        {
            Rig<Reaper> rig (fs);
            rig.p.reaper.*k.value = 5.0f * (float) i;
            level[i] = tone (rig.run (x), fs, k.hz, 24000);
        }
        const float down = level[0] - level[1], up = level[2] - level[1];
        measured (std::abs (down + k.reach) < 0.3f && std::abs (up - k.reach) < 0.3f, juce::String (k.name) + " 0 and 10 at " + str ((float) k.hz, 0) + " Hz: " + str (down, 2) + ", " + str (up, 2) + " dB");
    }
    const auto x = guitar (fs, 1.5);
    Samples level;
    for (float v : { 4.0f, 5.0f, 6.0f })
    {
        Rig<Reaper> rig (fs);
        rig.p.reaper.volume = v;
        level.push_back (db (rms (rig.run (x), 24000)));
    }
    measured (std::abs (level[1] - level[0] - 6.0f) < 0.05f && std::abs (level[2] - level[1] - 6.0f) < 0.05f, "Volume 4, 5, 6: " + str (level[0], 2) + ", " + str (level[1], 2) + ", " + str (level[2], 2) + " dB");
});

static test::Suite rates ("reaper: the same sound at 44.1 to 384 kHz", []
{
    auto chord = [] (double fs)
    {
        Samples v ((size_t) (fs * 2.0));
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double t = (double) i / fs;
            v[i] = (float) (0.12 * std::sin (kTwoPi * 110.0 * t) + 0.09 * std::sin (kTwoPi * 165.0 * t + 1.0) + 0.06 * std::sin (kTwoPi * 220.0 * t + 2.0));
        }
        return v;
    };
    auto lines = [&chord] (double fs)
    {
        Rig<Reaper> rig (fs);
        const auto y = rig.run (chord (fs));
        Samples l;
        for (double hz = 55.0; hz < 8000.0; hz *= 1.5) l.push_back (tone (y, fs, 55.0 * std::round (hz / 55.0), (size_t) fs));
        return l;
    };
    const auto ref = lines (192000.0);
    const float top = *std::max_element (ref.begin(), ref.end());
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 384000.0 })
    {
        const auto l = lines (fs);
        float worst = 0.0f;
        for (size_t i = 0; i < l.size(); ++i) if (ref[i] > top - 45.0f) worst = juce::jmax (worst, std::abs (l[i] - ref[i]));
        measured (worst < 1.0f, str ((float) (fs / 1000.0)) + " kHz: within " + str (worst, 2) + " dB of 192 kHz");
    }
});

static test::Suite extremes ("reaper: never NaN, inf or denormal, no DC, silence after it", []
{
    for (double fs : { 44100.0, 192000.0 })
        for (float k : { 0.0f, 5.0f, 10.0f })
        {
            Rig<Reaper> rig (fs);
            rig.p.reaper = { k, k, k, k, k, 5.0f };
            const auto what = "all " + str (k, 0) + " at " + str ((float) (fs / 1000.0)) + " kHz: ";
            auto loud = sine (fs, 82.0, 40.0f, 0.3);
            for (size_t i = 0; i < loud.size(); i += 97) loud[i] = (i / 97) % 2 == 0 ? 1.0e4f : -1.0e4f;
            const auto a = rig.run (loud), b = rig.run (Samples ((size_t) (fs * 1.0), 0.9f)), c = rig.run (Samples ((size_t) (fs * 3.0), 0.0f)), d = rig.run (Samples ((size_t) (fs * 0.1), 1.0e-30f));
            test::check (sound (a) && sound (b) && sound (c) && sound (d), what + "finite, no denormals");
            test::check (peak (a) < (k > 5.0f ? 120.0f : 30.0f), what + "bounded: " + str (peak (a), 2));
            test::check (std::abs (b.back()) < 0.05f, what + "DC doesn't come out: " + str (b.back(), 4));
            test::check (peak (c, c.size() * 2 / 3) < 1.0e-5f, what + "silent afterwards: " + juce::String (peak (c, c.size() * 2 / 3)));
        }
});

static test::Suite standbySuite ("reaper: standby fades to silence and back, the lamp with it", []
{
    const double fs = 48000.0;
    Rig<Reaper> rig (fs);
    rig.run (guitar (fs, 1.0));
    rig.p.standby = true;
    const auto y = rig.run (guitar (fs, 0.5));
    test::check (peak (y, (size_t) (0.03 * fs)) <= 0.0f && std::abs (y[1]) + std::abs (y[2]) > 0.0f, "silent after a fade");
    test::check (rig.head.getLamp() <= 0.0f, "the lamp is dark");
    rig.p.standby = false;
    const auto z = rig.run (guitar (fs, 0.5));
    test::check (sound (z) && rms (z, 4800) > 1.0e-3f && std::abs (z[0]) < 1.0e-3f && rig.head.getLamp() >= 1.0f, "back, fading in, the lamp lit");
});

static test::Suite stereoSuite ("reaper: two different channels each sound as they would alone", []
{
    const double fs = 48000.0;
    const auto a = guitar (fs, 2.0);
    auto b = a;
    for (size_t i = (size_t) fs; i < b.size(); ++i) b[i] = 0.7f * a[i] + 0.3f * a[i - 37];
    Rig<Reaper> both (fs), left (fs), right (fs);
    Samples l (a), r (b);
    both.process (l, r);
    test::check (l == left.run (a) && r == right.run (b), "bit for bit");
});

static test::Suite change ("amps: from one head to the other while it plays, without a click", []
{
    // a click is a step: the largest one from sample to sample around the change, against what the two heads do by themselves
    const double fs = 48000.0;
    auto steps = [] (const Samples& v, size_t from, size_t to)
    {
        float s = 0.0f;
        for (size_t i = juce::jmax ((size_t) 1, from); i < juce::jmin (to, v.size()); ++i) s = juce::jmax (s, std::abs (v[i] - v[i - 1]));
        return s;
    };
    const auto x = sine (fs, 196.0, 0.05f, 1.0);
    Rig<Amps> rig (fs);
    rig.p.gain = 3.0f;
    rig.p.reaper.drive = 1.0f;
    for (auto m : { AmpModel::tight, AmpModel::reaper, AmpModel::tight })
    {
        const auto before = rig.run (x);
        rig.p.model = m;
        const auto after = rig.run (x);
        Samples all (before);
        all.insert (all.end(), after.begin(), after.end());
        const float own = juce::jmax (steps (before, before.size() / 2, before.size()), steps (after, after.size() / 2, after.size()));
        const float now = steps (all, before.size() - 1, before.size() + 4800);
        measured (sound (after) && now < 1.6f * own, juce::String ("to ") + ampName (m) + ": largest step " + str (now, 4) + ", on their own " + str (own, 4));
    }

    // once it has changed, the new head plays exactly as if it had always been there, and only it
    Rig<Amps> amps (fs);
    amps.p.model = AmpModel::tight;
    amps.run (guitar (fs, 0.5));
    amps.p.model = AmpModel::reaper;
    amps.run (Samples ((size_t) fs * 4, 0.0f));
    Rig<Reaper> alone (fs);
    alone.run (Samples ((size_t) fs * 4, 0.0f));
    const auto g = guitar (fs, 1.0);
    const auto p = amps.run (g), q = alone.run (g);
    float diff = 0.0f;
    for (size_t i = 0; i < p.size(); ++i) diff = juce::jmax (diff, std::abs (p[i] - q[i]));
    measured (diff < 1.0e-4f * peak (q), "the same as the head alone, within " + juce::String (diff));

    // back and forth faster than it fades
    Rig<Amps> quick (fs);
    bool ok = true;
    for (int i = 0; i < 200; ++i)
    {
        quick.p.model = i % 2 == 0 ? AmpModel::reaper : AmpModel::tight;
        ok = ok && sound (quick.run (Samples (g.begin() + i * 100, g.begin() + i * 100 + 100)));
    }
    test::check (ok, "back and forth faster than it fades");
});

static test::Suite inEngine ("reaper: in the plug-in, about as loud as Tight, each head with its own knobs", []
{
    auto p = test::prepared();
    auto level = [&p]
    {
        TestGuitar g;
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        double s = 0.0;
        for (int k = 0; k < 500; ++k)
        {
            g.render (b, 48000.0);
            p->processBlock (b, midi);
            if (k >= 100) s += 0.5 * (std::pow (b.getRMSLevel (0, 0, 512), 2) + std::pow (b.getRMSLevel (1, 0, 512), 2));
        }
        return db (std::sqrt (s / 400.0));
    };
    const float tight = level();
    test::set (*p, ids::ampModel, 1.0f);
    float reaper = level();
    measured (std::abs (tight - reaper) < 4.0f, "Tight " + str (tight) + " dBFS, Reaper " + str (reaper) + " dBFS");
    measured (p->getEngine().level (Part::amp) > 0.4f && p->getEngine().level (Part::amp) < 0.98f, "it glows: " + str (p->getEngine().level (Part::amp), 2));
    test::set (*p, ids::ampGain, 0.0f);
    test::set (*p, ids::ampMaster, 0.0f);
    test::check (std::abs (level() - reaper) < 0.3f, "Tight's knobs do nothing to it");
    test::set (*p, ids::rackOn, 0.0f);                      // nothing after the amp that answers to the level
    test::set (*p, ids::eqOn, 0.0f);
    reaper = level();
    test::set (*p, ids::reaperVolume, 3.0f);
    const float lower = level();
    measured (std::abs (reaper - lower - 12.0f) < 1.0f, "Volume 3: " + str (lower - reaper) + " dB");
});
