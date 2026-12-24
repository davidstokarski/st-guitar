#include "HeadRig.h"

using namespace stg;
using namespace stg::headrig;

// The heads made of circuits in volts, Chime, Glass and Storm: their sound, measured, the springs and the tremolo in Glass, and
// the change between all heads.
namespace
{
    struct Which { AmpModel model; const char* name; };
    constexpr Which heads[] { { AmpModel::chime, "Chime" }, { AmpModel::glass, "Glass" }, { AmpModel::brit, "Storm" } };

    /** One of them by itself, at the host's rate (it oversamples itself). */
    struct One
    {
        Rig<Chime> chime;
        Rig<Glass> glass;
        Rig<Brit> brit;
        AmpParams p;
        One (double fs, AmpModel m) : chime (fs, m), glass (fs, m), brit (fs, m) { p.model = m; p.glass.reverb = 0.0f; }
        template <typename T> T& of (T& c, T& g, T& b) { return p.model == AmpModel::chime ? c : p.model == AmpModel::glass ? g : b; }
        void process (Samples& l, Samples& r)
        {
            chime.p = glass.p = brit.p = p;
            if (p.model == AmpModel::chime) chime.process (l, r); else if (p.model == AmpModel::glass) glass.process (l, r); else brit.process (l, r);
        }
        Samples run (Samples in) { auto r = in; process (in, r); return in; }
        float lamp() const { return p.model == AmpModel::chime ? chime.head.getLamp() : p.model == AmpModel::glass ? glass.head.getLamp() : brit.head.getLamp(); }
        /** The knob that drives it, and its Volume. */
        float& drive() { return of (p.chime.brilliant, p.glass.gain, p.brit.gain); }
        float& volume() { return of (p.chime.volume, p.glass.volume, p.brit.master); }
    };

    /** How loud a very quiet tone comes out, against how it went in (dB): the tone controls without the breaking up. */
    float small (const std::function<void (One&)>& set, AmpModel m, double hz)
    {
        const double fs = 48000.0;
        One rig (fs, m);
        set (rig);
        return tone (rig.run (sine (fs, hz, 2.0e-4f, 1.2)), fs, hz, 24000) - db (2.0e-4);
    }
}

static test::Suite cleanDrive ("clean amps: clean when they are played softly, breaking up when they are pushed", []
{
    const double fs = 48000.0;
    for (auto& [model, name] : heads)
    {
        // the harmonics of a note against itself, soft and hard, the driving knob low and high
        auto dirt = [&, m = model] (float knob, float level)
        {
            One rig (fs, m);
            rig.drive() = knob;
            const auto y = rig.run (sine (fs, 220.0, level, 1.5));
            double sum = 0.0;
            for (int h = 2; h <= 7; ++h) sum += std::pow (10.0, 0.1 * tone (y, fs, 220.0 * h, 36000));
            return (float) (10.0 * std::log10 (sum)) - tone (y, fs, 220.0, 36000);
        };
        const float soft = dirt (3.0f, 0.01f), hard = dirt (3.0f, 0.3f), pushed = dirt (8.0f, 0.3f);
        measured (soft < -34.0f && hard > soft + 12.0f && pushed > -20.0f, juce::String (name) + ": harmonics " + str (soft) + " dB softly, " + str (hard) + " dB hard, " + str (pushed) + " dB hard with the knob at 8");
    }
    One chime (fs, AmpModel::chime), glass (fs, AmpModel::glass);
    chime.drive() = glass.drive() = 4.0f;
    const auto x = sine (fs, 220.0, 0.063f, 1.5);
    const auto a = chime.run (x), b = glass.run (x);
    const float ca = tone (a, fs, 660.0, 36000) - tone (a, fs, 220.0, 36000), cb = tone (b, fs, 660.0, 36000) - tone (b, fs, 220.0, 36000);
    measured (cb < ca - 6.0f, "the same note at -24 dBFS: third harmonic " + str (ca) + " dB in Chime, " + str (cb) + " dB in Glass");
});

static test::Suite cleanTone ("clean amps: every knob moves its own part of the sound", []
{
    struct Knob { AmpModel model; const char* name; std::function<float& (AmpParams&)> value; double there, elsewhere; float least; };
    const Knob knobs[] {
        { AmpModel::chime, "Low",  [] (AmpParams& p) -> float& { return p.chime.low; }, 90.0, 5000.0, 6.0f },
        { AmpModel::chime, "High", [] (AmpParams& p) -> float& { return p.chime.high; }, 5000.0, 90.0, 6.0f },
        { AmpModel::glass, "Low",  [] (AmpParams& p) -> float& { return p.glass.low; }, 90.0, 5000.0, 6.0f },
        { AmpModel::glass, "Mid",  [] (AmpParams& p) -> float& { return p.glass.mid; }, 500.0, 6000.0, 4.0f },
        { AmpModel::glass, "High", [] (AmpParams& p) -> float& { return p.glass.high; }, 5000.0, 90.0, 6.0f },
        { AmpModel::brit, "Low",  [] (AmpParams& p) -> float& { return p.brit.low; }, 90.0, 5000.0, 4.0f },
        { AmpModel::brit, "Mid",  [] (AmpParams& p) -> float& { return p.brit.mid; }, 500.0, 8000.0, 3.0f },
        { AmpModel::brit, "High", [] (AmpParams& p) -> float& { return p.brit.high; }, 5000.0, 90.0, 4.0f },
        { AmpModel::brit, "Presence", [] (AmpParams& p) -> float& { return p.brit.presence; }, 4000.0, 90.0, 2.0f } };
    for (auto& k : knobs)
    {
        auto change = [&k] (double hz)
        {
            return small ([&k] (One& o) { k.value (o.p) = 8.0f; }, k.model, hz) - small ([&k] (One& o) { k.value (o.p) = 2.0f; }, k.model, hz);
        };
        const float there = change (k.there), elsewhere = change (k.elsewhere);
        measured (there > k.least && std::abs (elsewhere) < 0.5f * there, juce::String (ampName (k.model)) + " " + k.name + " 2 to 8: " + str (there) + " dB at " + str ((float) k.there, 0) + " Hz, " + str (elsewhere) + " dB at " + str ((float) k.elsewhere, 0) + " Hz");
    }
    // Cut darkens both channels; Bright and the Brilliant channel's volume keep the top when they are turned down
    auto cut = [] (float v, double hz) { return small ([v] (One& o) { o.p.chime.cut = v; }, AmpModel::chime, hz); };
    measured (cut (10.0f, 5000.0) - cut (0.0f, 5000.0) < -10.0f && std::abs (cut (10.0f, 120.0) - cut (0.0f, 120.0)) < 2.0f, "Chime's Cut: " + str (cut (10.0f, 5000.0) - cut (0.0f, 5000.0)) + " dB at 5 kHz, " + str (cut (10.0f, 120.0) - cut (0.0f, 120.0)) + " dB at 120 Hz");
    auto bright = [] (float gain, bool on, double hz) { return small ([=] (One& o) { o.p.glass.gain = gain; o.p.glass.bright = on; }, AmpModel::glass, hz); };
    const float low = bright (2.0f, true, 6000.0) - bright (2.0f, false, 6000.0), high = bright (8.0f, true, 6000.0) - bright (8.0f, false, 6000.0);
    measured (low > 6.0f && low > high + 4.0f && std::abs (bright (4.0f, true, 100.0) - bright (4.0f, false, 100.0)) < 1.0f, "Glass's Bright at 6 kHz: " + str (low) + " dB at Gain 2, " + str (high) + " dB at Gain 8");
    // both of Chime's channels are there, and silent with both volumes down
    auto channel = [] (float n, float b) { return small ([=] (One& o) { o.p.chime.normal = n; o.p.chime.brilliant = b; }, AmpModel::chime, 400.0); };
    measured (channel (5.0f, 0.0f) > -10.0f && channel (0.0f, 5.0f) > 0.0f && channel (0.0f, 0.0f) < -60.0f, "Chime's channels at 400 Hz: Normal " + str (channel (5.0f, 0.0f)) + " dB, Brilliant " + str (channel (0.0f, 5.0f)) + " dB, none " + str (channel (0.0f, 0.0f)) + " dB");

    const double fs = 48000.0;
    const auto x = guitar (fs, 1.5);
    for (auto& [model, name] : heads)
    {
        if (model == AmpModel::brit) continue;                  // (its Master is a part of the circuit)
        Samples level;
        for (float v : { 4.0f, 5.0f, 6.0f, 0.0f })
        {
            One rig (fs, model);
            rig.volume() = v;
            level.push_back (db (rms (rig.run (x), 24000)));
        }
        measured (std::abs (level[1] - level[0] - 6.02f) < 0.05f && std::abs (level[2] - level[1] - 6.02f) < 0.05f && level[3] < -200.0f, juce::String (name) + ", Volume 4, 5, 6: " + str (level[0]) + ", " + str (level[1]) + ", " + str (level[2]) + " dB, silent at 0");
    }
});

static test::Suite springSuite ("glass: the springs ring on, later and darker than the guitar, and stop", []
{
    for (double fs : { 48000.0, 96000.0, 192000.0 })
    {
        auto click = [fs] (float reverb)
        {
            One rig (fs, AmpModel::glass);
            rig.p.glass.reverb = reverb;
            Samples x ((size_t) (fs * 3.5), 0.0f);
            for (int i = 0; i < (int) (fs * 0.002); ++i) x[(size_t) i] = 0.05f * (float) std::sin (kTwoPi * 1000.0 * i / fs);
            return rig.run (x);
        };
        const auto dry = click (0.0f), wet = click (10.0f);
        Samples only (dry.size());
        for (size_t i = 0; i < dry.size(); ++i) only[i] = wet[i] - dry[i];
        auto level = [&] (const Samples& v, double from, double to) { return db (rms (Samples (v.begin() + (int) (from * fs), v.begin() + (int) (to * fs)))); };
        const float first = level (only, 0.0, 0.02), after = level (only, 0.03, 0.13), one = level (only, 1.0, 1.1), two = level (only, 2.0, 2.1);
        measured (first < after - 20.0f && one - two > 15.0f && one - two < 45.0f && level (dry, 1.0, 1.1) < one - 20.0f,
                  str ((float) fs / 1000.0f, 0) + " kHz: nothing for 20 ms (" + str (first) + "), then " + str (after) + " dB; falls " + str (one - two) + " dB a second");
    }
    // Reverb turned down: the tail dies in the tank and the springs are left alone
    One rig (48000.0, AmpModel::glass);
    rig.p.glass.reverb = 8.0f;
    rig.run (guitar (48000.0, 1.0));
    const auto tail = rig.run (Samples (48000 * 8, 0.0f));
    test::check (sound (tail) && peak (tail, tail.size() - 4800) < 1.0e-5f, "silent in the end: " + juce::String (peak (tail, tail.size() - 4800)));
});

static test::Suite tremoloSuite ("glass: the tremolo turns as fast and as deep as it is set", []
{
    const double fs = 48000.0;
    for (auto [speed, depth, wanted] : { std::tuple { 0.0f, 10.0f, 2.4 }, std::tuple { 5.0f, 5.0f, 4.8 }, std::tuple { 10.0f, 10.0f, 9.6 }, std::tuple { 5.0f, 0.0f, 0.0 } })
    {
        One rig (fs, AmpModel::glass);
        rig.p.glass.speed = speed;
        rig.p.glass.depth = depth;
        const auto y = rig.run (sine (fs, 400.0, 0.01f, 5.0));
        // the level, 5 ms at a time, from the second second on
        Samples e;
        for (size_t i = 48000; i + 240 <= y.size(); i += 240) e.push_back (rms (Samples (y.begin() + (int) i, y.begin() + (int) i + 240)));
        const auto [lo, hi] = std::minmax_element (e.begin(), e.end());
        const float deep = db (*hi / *lo);
        const float middle = 0.5f * (*lo + *hi);
        int turns = 0;
        for (size_t i = 1; i < e.size(); ++i) if (e[i - 1] < middle && e[i] >= middle) ++turns;
        const double hz = turns / 4.0;
        const auto what = "Speed " + str (speed, 0) + ", Depth " + str (depth, 0) + ": " + str (deep) + " dB deep";
        if (wanted <= 0.0) measured (deep < 0.2f, what);
        else measured (std::abs (hz - wanted) < 0.4 && deep > (depth > 5.0f ? 10.0f : 4.0f) && deep < 22.0f, what + ", " + str ((float) hz, 2) + " Hz");
    }
});

static test::Suite cleanRates ("clean amps: the same sound at 44.1 to 384 kHz", []
{
    auto chord = [] (double fs)
    {
        Samples v ((size_t) (fs * 2.0));
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double t = (double) i / fs;
            v[i] = (float) (0.06 * std::sin (kTwoPi * 110.0 * t) + 0.045 * std::sin (kTwoPi * 165.0 * t + 1.0) + 0.03 * std::sin (kTwoPi * 220.0 * t + 2.0));
        }
        return v;
    };
    for (auto& [model, name] : heads)
    {
        auto lines = [&chord, m = model] (double fs)
        {
            One rig (fs, m);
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
            measured (worst < 1.0f, juce::String (name) + ", " + str ((float) (fs / 1000.0)) + " kHz: within " + str (worst, 2) + " dB of 192 kHz");
        }
    }
});

static test::Suite cleanExtremes ("clean amps: never NaN, inf or denormal, no DC, silence after it", []
{
    for (auto& [model, name] : heads)
        for (double fs : { 44100.0, 192000.0 })
            for (float k : { 0.0f, 5.0f, 10.0f })
            {
                One rig (fs, model);
                rig.p.chime = { k, k, k, k, k, 5.0f };
                rig.p.glass = { k, k, k, k, k, k, k, 5.0f, k > 5.0f };
                rig.p.brit = { k > 5.0f ? AmpInput::low : AmpInput::high, k, k, k, k, k, k };
                const auto what = juce::String (name) + ", all " + str (k, 0) + " at " + str ((float) (fs / 1000.0)) + " kHz: ";
                auto loud = sine (fs, 82.0, 40.0f, 0.3);
                for (size_t i = 0; i < loud.size(); i += 97) loud[i] = (i / 97) % 2 == 0 ? 1.0e4f : -1.0e4f;
                const auto a = rig.run (loud), b = rig.run (Samples ((size_t) (fs * 1.0), 0.9f));
                rig.p.glass.reverb = juce::jmin (5.0f, k);
                const auto c = rig.run (Samples ((size_t) (fs * (model == AmpModel::glass ? 9.0 : 3.0)), 0.0f)),      // (Glass has a reverb)
                           d = rig.run (Samples ((size_t) (fs * 0.1), 1.0e-30f));
                test::check (sound (a) && sound (b) && sound (c) && sound (d), what + "finite, no denormals");
                test::check (peak (a) < 12.0f, what + "bounded: " + str (peak (a), 2));
                test::check (peak (c, c.size() * 8 / 9) < 1.0e-5f, what + "silent afterwards: " + juce::String (peak (c, c.size() * 8 / 9)));
            }
});

static test::Suite cleanStandby ("clean amps: standby fades to silence and back, the lamp with it; two channels as they would sound alone", []
{
    const double fs = 48000.0;
    for (auto& [model, name] : heads)
    {
        const auto n = juce::String (name) + ": ";
        One rig (fs, model);
        rig.p.glass.reverb = 6.0f;
        rig.run (guitar (fs, 1.0));
        rig.p.standby = true;
        const auto y = rig.run (guitar (fs, 0.5));
        test::check (peak (y, (size_t) (0.03 * fs)) <= 0.0f && std::abs (y[1]) + std::abs (y[2]) > 0.0f && rig.lamp() <= 0.0f, n + "silent after a fade, the lamp dark");
        rig.p.standby = false;
        const auto z = rig.run (guitar (fs, 0.5));
        test::check (sound (z) && rms (z, 4800) > 1.0e-3f && std::abs (z[0]) < 1.0e-3f && rig.lamp() >= 1.0f, n + "back, fading in, the lamp lit");

        // woken at other knobs it plays what one plays that fell asleep there (but for the turn of Glass's tremolo)
        One moved (fs, model), there (fs, model);
        moved.drive() = moved.volume() = 9.0f;
        there.drive() = there.volume() = 2.0f;
        const auto x = sine (fs, 220.0, 0.05f, 0.3);
        for (auto* o : { &moved, &there }) { o->run (x); o->p.standby = true; o->run (x); o->p.standby = false; }
        moved.drive() = moved.volume() = 2.0f;
        auto off = moved.run (x);
        const auto wanted = there.run (x);
        for (size_t i = 0; i < off.size(); ++i) off[i] -= wanted[i];
        test::check (peak (off) < 0.01f * peak (wanted), n + "knobs turned down in standby: no burst on waking, " + str (peak (off) / peak (wanted), 4));

        const auto a = guitar (fs, 2.0);
        auto b = a;
        for (size_t i = (size_t) fs; i < b.size(); ++i) b[i] = 0.7f * a[i] + 0.3f * a[i - 37];
        One two (fs, model), left (fs, model), right (fs, model);
        for (auto* o : { &two, &left, &right }) { o->p.glass.reverb = 5.0f; o->p.glass.depth = 5.0f; }
        Samples l (a), r (b);
        two.process (l, r);
        test::check (l == left.run (a) && r == right.run (b), n + "two different channels, bit for bit as alone");
    }
});

static test::Suite cleanChange ("amps: from any head to any other while it plays, without a click", []
{
    const double fs = 48000.0;
    auto steps = [] (const Samples& v, size_t from, size_t to)
    {
        float s = 0.0f;
        for (size_t i = juce::jmax ((size_t) 1, from); i < juce::jmin (to, v.size()); ++i) s = juce::jmax (s, std::abs (v[i] - v[i - 1]));
        return s;
    };
    const auto x = sine (fs, 196.0, 0.02f, 0.75);         // whole turns, so that it goes on where it ended
    Rig<Amps> rig (fs, AmpModel::tight);
    rig.p.gain = 3.0f;
    rig.p.reaper.drive = 1.0f;
    rig.p.chime.brilliant = 3.0f;
    rig.p.brit.gain = 2.0f;
    using M = AmpModel;
    for (auto m : { M::tight, M::chime, M::glass, M::chime, M::reaper, M::glass, M::tight, M::glass, M::reaper, M::chime, M::brit, M::tight, M::brit, M::glass, M::brit, M::reaper, M::brit, M::chime, M::tight })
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
});

static test::Suite cleanSmooth ("clean amps: knobs and the Bright switch move without clicks", []
{
    // a knob thrown from end to end while a note rings adds nothing above 15 kHz that was not there
    const double fs = 48000.0;
    auto above = [fs] (const Samples& v)
    {
        st::dsp::Biquad f[2];
        for (auto& q : f) { q.prepare (1); q.setParameters (st::dsp::BiquadType::highPass, fs, 15000.0, 0.7, 0.0); }
        float top = 0.0f;
        for (size_t i = 0; i < v.size(); ++i) { const float y = (float) f[1].processSample (0, f[0].processSample (0, v[i])); if (i > 24000) top = juce::jmax (top, std::abs (y)); }
        return top;
    };
    for (auto& [model, name] : heads)
    {
        const auto x = sine (fs, 146.8, 0.006f, 2.0);
        auto play = [&, m = model] (bool moving)
        {
            One rig (fs, m);
            rig.drive() = 3.0f;
            Samples out;
            for (size_t at = 0; at + 2400 <= x.size(); at += 2400)
            {
                const float v = (at / 2400) % 2 == 0 ? 2.0f : 8.0f;
                if (moving) { rig.p.chime = { v * 0.4f, 3.0f, v, 10.0f - v, v, 5.0f }; rig.p.glass = { 3.0f, v, 10.0f - v, v, 0.0f, v, 0.0f, 5.0f, v > 5.0f }; rig.p.brit = { AmpInput::high, 3.0f, v, 10.0f - v, v, 10.0f - v, 4.0f }; }
                const auto y = rig.run (Samples (x.begin() + (int) at, x.begin() + (int) at + 2400));
                out.insert (out.end(), y.begin(), y.end());
            }
            return out;
        };
        const auto still = play (false), moved = play (true);
        measured (above (moved) < 0.004f * peak (moved, 24000) + 2.0f * above (still), juce::String (name) + ": above 15 kHz " + juce::String (above (moved), 7) + " of " + str (peak (moved, 24000), 3) + " (at rest " + juce::String (above (still), 7) + ")");
    }
});

static test::Suite cleanAlias ("clean amps: aliasing at 2x stays well below the note", []
{
    const double fs = 96000.0, hz = 3000.0 * 1.0137;
    auto worst = [&] (auto& rig)
    {
        const auto y = rig.run (sine (fs, hz, 0.2f, 1.5));
        // where the harmonics past half the inner rate, or half the host's, would come back to
        float most = -200.0f, at = 0.0f;
        for (int h = 2; h < 140; ++h)
            for (double inside : { 96000.0, 192000.0 })
            {
                const double f = hz * h, folded = std::abs (f - inside * std::round (f / inside)), turn = folded / hz;
                if (f < inside * 0.5 || folded < 200.0 || folded > 20000.0 || std::abs (turn - std::round (turn)) * hz < 60.0) continue;
                const float level = tone (y, fs, folded, 48000);
                if (level > most) { most = level; at = (float) folded; }
            }
        return std::pair { most - tone (y, fs, hz, 48000), at };
    };
    Rig<Amp> tight (fs, AmpModel::tight);
    tight.p.gain = 8.0f;
    const auto [yardstick, where] = worst (tight);
    std::cout << "    Tight, Gain 8, 3 kHz: strongest alias " + str (yardstick) + " dB against the note, at " + str (where, 0) + " Hz" << std::endl;
    for (auto& [model, name] : heads)
    {
        One rig (fs, model);
        rig.drive() = 8.0f;
        const auto [level, at] = worst (rig);
        measured (level < -58.0f, juce::String (name) + ", 3 kHz pushed hard: strongest alias " + str (level) + " dB, at " + str (at, 0) + " Hz");
    }
});

static test::Suite cleanCost ("clean amps: what they cost", []
{
    const double fs = 96000.0;                                  // the engine's rate at 2x
    for (auto& [model, name] : heads)
    {
        for (bool springs : { false, true })
        {
            if (springs && model != AmpModel::glass) continue;
            One rig (fs, model);
            rig.p.glass.reverb = springs ? 4.0f : 0.0f;
            const auto g = guitar (fs, 2.0);
            const double ms = test::leastMs ([&] { auto l = g, r = g; rig.process (l, r); }) / 2.0;
            measured (test::within (ms, 90.0), juce::String (name) + (springs ? " with its springs" : "") + ": " + str ((float) ms) + " ms per second of a mono guitar");
        }
    }
});

static test::Suite cleanEngine ("clean amps: in the plug-in, about as loud as Tight, each head with its own knobs", []
{
    auto p = test::prepared();
    auto level = [&p]
    {
        TestGuitar g;
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        double s = 0.0;
        for (int k = 0; k < 300; ++k)
        {
            g.render (b, 48000.0);
            p->processBlock (b, midi);
            if (k >= 100) s += 0.5 * (std::pow (b.getRMSLevel (0, 0, 512), 2) + std::pow (b.getRMSLevel (1, 0, 512), 2));
        }
        return db (std::sqrt (s / 200.0));
    };
    const float tight = level();
    for (auto& [model, name] : heads)
    {
        test::set (*p, ids::ampModel, (float) (int) model);
        const float own = level();
        const float glow = p->getEngine().level (Part::amp);
        measured (std::abs (tight - own) < 4.5f && glow > 0.4f && glow < 0.98f, "Tight " + str (tight) + " dBFS, " + name + " " + str (own) + " dBFS; it glows " + str (glow, 2));
        test::set (*p, ids::ampGain, 0.0f);
        test::set (*p, ids::reaperVolume, 0.0f);
        test::check (std::abs (level() - own) < 0.3f, juce::String (name) + ": the other heads' knobs do nothing to it");
        test::set (*p, model == AmpModel::chime ? ids::chimeVolume : model == AmpModel::glass ? ids::glassVolume : ids::britMaster, 0.0f);
        level();                                                // the room and the reverb ring out
        test::check (level() < -80.0f, juce::String (name) + ": its own Volume does");
    }
});
