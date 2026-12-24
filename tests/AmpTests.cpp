#include "Harness.h"
#include "Guitar.h"

using namespace stg;

// The Drive pedal and the Tight amp: their sound, measured. Most suites run the two parts the way the engine does (inside
// the shell's oversampler, in chunks of at most kMaxChunk), so they don't depend on what the other parts do.
namespace
{
    constexpr double kTwoPi = 6.283185307179586;

    /** The pedal and the amp as the engine runs them: up, drive, amp, down. */
    struct Rig
    {
        double fs;
        int os;
        st::dsp::Oversampler over;
        Drive drive;
        Amp amp;
        bool useDrive = true, useAmp = true;
        DriveParams dp;
        AmpParams ap;

        Rig (double rate, int osIndex, bool withDrive = true, bool withAmp = true) : fs (rate), os (osIndex), useDrive (withDrive), useAmp (withAmp)
        {
            over.prepare (fs, kMaxChunk, 2, kMaxOversamplingIndex);
            over.setFactorIndex (os);
            drive.prepare (fs * (1 << os), kMaxChunk << os);
            amp.prepare (fs * (1 << os), kMaxChunk << os);
        }

        void process (float* l, float* r, int n)
        {
            juce::ScopedNoDenormals noDenormals;             // as the processor: the oversampler's own delay rings out too
            for (int start = 0; start < n; start += kMaxChunk)
            {
                const int m = juce::jmin (kMaxChunk, n - start);
                float* io[2] { l + start, r + start };
                const juce::dsp::AudioBlock<const float> in (io, 2, (size_t) m);
                auto up = over.processUp (in);
                float* ox[2] { up.getChannelPointer (0), up.getChannelPointer (1) };
                const int k = (int) up.getNumSamples();
                if (useDrive) drive.process (ox, k, dp);
                if (useAmp) amp.process (ox, k, ap);
                juce::dsp::AudioBlock<float> out (io, 2, (size_t) m);
                over.processDown (out);
            }
        }

        /** Runs a mono signal through (both channels), returns the left output. */
        std::vector<float> run (const std::vector<float>& in)
        {
            std::vector<float> l (in), r (in);
            process (l.data(), r.data(), (int) l.size());
            return l;
        }
    };

    std::vector<float> sine (double fs, double hz, float amp, double seconds)
    {
        std::vector<float> v ((size_t) (fs * seconds));
        for (size_t i = 0; i < v.size(); ++i) v[i] = amp * (float) std::sin (kTwoPi * hz * (double) i / fs);
        return v;
    }

    std::vector<float> noise (double fs, float rms, double seconds, int seed = 3)
    {
        juce::Random rng (seed);
        std::vector<float> v ((size_t) (fs * seconds));
        for (auto& s : v) s = rms * 1.7320508f * (2.0f * rng.nextFloat() - 1.0f);
        return v;
    }

    std::vector<float> guitar (double fs, double seconds, float gain = 1.0f)
    {
        TestGuitar g;
        juce::AudioBuffer<float> b (1, (int) (fs * seconds));
        g.render (b, fs);
        std::vector<float> v ((size_t) b.getNumSamples());
        for (size_t i = 0; i < v.size(); ++i) v[i] = gain * b.getSample (0, (int) i);
        return v;
    }

    /** Palm-muted chugs on a low power chord, with an open chord now and then: plucked strings (tuned delay loops) damped
        by the palm. Deterministic. */
    std::vector<float> chugs (double fs, double seconds, float gain = 1.0f)
    {
        struct Str
        {
            std::vector<float> line;
            int len = 0, pos = 0;
            float last = 0.0f, decay = 0.99f, damp = 0.5f;
            float next()
            {
                if (len == 0) return 0.0f;
                const float x = line[(size_t) pos];
                line[(size_t) pos] = decay * (damp * x + (1.0f - damp) * last);
                last = x;
                pos = pos + 1 == len ? 0 : pos + 1;
                return x;
            }
        };
        juce::Random rng (7);
        std::array<Str, 3> s;
        auto pluck = [&] (Str& st, double midi, float strength, bool muted)
        {
            const double hz = 440.0 * std::exp2 ((midi - 69.0) / 12.0);
            st.len = (int) (fs / hz);
            st.line.assign ((size_t) st.len, 0.0f);
            float lp = 0.0f;
            for (int i = 0; i < st.len; ++i)
            {
                lp += (muted ? 0.25f : 0.6f) * ((2.0f * rng.nextFloat() - 1.0f) - lp);
                st.line[(size_t) i] = strength * lp;
            }
            st.pos = 0;
            st.damp = muted ? 0.62f : 0.5f;
            st.decay = (float) std::pow (0.001, 1.0 / (hz * (muted ? 0.18 : 2.5)));
        };
        const double step = 60.0 / 140.0 / 4.0;          // sixteenths at 140 BPM
        std::vector<float> v ((size_t) (fs * seconds));
        int64_t next = 0;
        int count = 0;
        float dc = 0.0f;
        for (size_t i = 0; i < v.size(); ++i)
        {
            if ((int64_t) i >= next)
            {
                const int bar = count % 16;
                const bool open = bar == 0 || bar == 10;
                const double root = (count / 16) % 2 == 0 ? 40.0 : 43.0;   // E, then G
                if (bar != 7 && bar != 15)
                    for (int k = 0; k < 3; ++k) pluck (s[(size_t) k], root + (k == 1 ? 7.0 : k == 2 ? 12.0 : 0.0), open ? 0.5f : 0.6f, ! open);
                ++count;
                next = (int64_t) ((double) count * step * fs);
            }
            float x = 0.0f;
            for (auto& st : s) x += st.next();
            dc += 0.002f * (x - dc);
            v[i] = gain * 0.5f * (x - dc);
        }
        return v;
    }

    float rms (const std::vector<float>& v, size_t from = 0)
    {
        double s = 0.0;
        for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
        return (float) std::sqrt (s / (double) juce::jmax ((size_t) 1, v.size() - from));
    }
    float peak (const std::vector<float>& v, size_t from = 0)
    {
        float p = 0.0f;
        for (size_t i = from; i < v.size(); ++i) p = juce::jmax (p, std::abs (v[i]));
        return p;
    }
    float db (double g) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-12, g))); }

    /** Averaged power spectrum (Welch, Blackman-Harris, half overlap) of v from `from`; bins of fs / 2^order. */
    std::vector<double> spectrum (const std::vector<float>& v, int order, size_t from = 0)
    {
        const int size = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> w ((size_t) size), buf ((size_t) size * 2);
        for (int i = 0; i < size; ++i)
        {
            const double t = kTwoPi * i / size;
            w[(size_t) i] = (float) (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t));
        }
        std::vector<double> p ((size_t) size / 2 + 1, 0.0);
        int frames = 0;
        for (size_t at = from; at + (size_t) size <= v.size(); at += (size_t) size / 2)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < size; ++i) buf[(size_t) i] = v[at + (size_t) i] * w[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (size_t k = 0; k < p.size(); ++k) p[k] += (double) buf[k] * buf[k];
            ++frames;
        }
        double w2 = 0.0;
        for (auto x : w) w2 += (double) x * x;
        for (auto& x : p) x /= juce::jmax (1, frames) * (double) size * w2;      // a band's sum is the signal's power in it
        return p;
    }

    /** Power in a band of a spectrum (bins of fs / 2^order), in dB. */
    float band (const std::vector<double>& p, double fs, double lo, double hi)
    {
        const double bin = fs / (double) ((p.size() - 1) * 2);
        double s = 0.0;
        for (size_t k = (size_t) std::ceil (lo / bin); k <= (size_t) std::floor (hi / bin) && k < p.size(); ++k) s += p[k];
        return (float) (10.0 * std::log10 (juce::jmax (1.0e-30, s)));
    }

    /** The third-octave bands from 80 Hz to 5 kHz (dB) of a signal made of lines at multiples of `spacing`: each line goes
        whole into the band of its frequency, so where a band's edge falls on a line doesn't matter. */
    std::vector<float> lineThirds (const std::vector<double>& p, double fs, double spacing)
    {
        const double bin = fs / (double) ((p.size() - 1) * 2);
        std::vector<double> b (20, 0.0);
        for (double f = spacing; f <= 5100.0; f += spacing)
        {
            const int k = (int) std::floor (3.0 * std::log2 (f / 80.0) + 0.5);
            if (k < 0 || k >= (int) b.size()) continue;
            const auto c = (long) std::lround (f / bin);
            for (long i = c - 5; i <= c + 5; ++i) if (i >= 0 && i < (long) p.size()) b[(size_t) k] += p[(size_t) i];
        }
        std::vector<float> out;
        for (auto v : b) out.push_back ((float) (10.0 * std::log10 (juce::jmax (1.0e-30, v))));
        return out;
    }

    /** A bridge humbucker into a cable: the synthetic strings are much brighter than a real pickup, so the files hear them
        through its resonance (3.2 kHz) and the falling top of a real DI (from ~200 Hz), at a DI's level (peaks -8 dBFS). */
    std::vector<float> pickup (std::vector<float> v, double fs)
    {
        st::dsp::Biquad b;
        b.prepare (1);
        b.setParameters (st::dsp::BiquadType::lowPass, fs, 3200.0, 1.3);
        circuit::OnePole tilt;
        const double g = circuit::onePoleGain (200.0, fs);
        juce::ScopedNoDenormals nd;
        for (auto& x : v) x = (float) (tilt.lp ((double) b.processSample (0, x), g) + 0.05 * (double) x);
        const float p = peak (v);
        for (auto& x : v) x *= 0.4f / juce::jmax (1.0e-6f, p);
        return v;
    }

    juce::String str (float v, int places = 1) { return juce::String (v, places); }
    void say (const juce::String& s) { std::cout << "    " << s << std::endl; }
    /** A check that also prints what it measured. */
    void measured (bool ok, const juce::String& what) { test::check (ok, what); if (ok) say (what); }
}

//==============================================================================
namespace
{
    /** Small-signal response of a rig in bands: quiet noise through it, output minus input per band (dB). */
    struct Response
    {
        std::vector<double> in, out;
        double fs;
        float operator() (double lo, double hi) const { return band (out, fs, lo, hi) - band (in, fs, lo, hi); }
    };
    Response response (Rig& rig, float level = 1.0e-4f, double seconds = 4.0)
    {
        const auto x = noise (rig.fs, level, seconds);
        const auto y = rig.run (x);
        return { spectrum (x, 13, (size_t) rig.fs), spectrum (y, 13, (size_t) rig.fs), rig.fs };
    }

    /** Harmonic content of a steady tone at `hz`: power of harmonics 2..20 over the fundamental, dB. */
    float harmonics (const std::vector<float>& y, double fs, double hz)
    {
        const auto p = spectrum (y, 14, (size_t) fs);
        const double bin = fs / 16384.0;
        auto at = [&] (double f) { double s = 0; for (int k = -4; k <= 4; ++k) { const auto i = (size_t) std::lround (f / bin) + (size_t) k; if (i < p.size()) s += p[i]; } return s; };
        double h = 0.0;
        for (int k = 2; k <= 20 && k * hz < fs * 0.45; ++k) h += at (k * hz);
        return (float) (10.0 * std::log10 (h / at (hz)));
    }

    bool finiteAndNormal (const std::vector<float>& v)
    {
        for (auto x : v)
            if (! std::isfinite (x) || (std::abs (x) > 0.0f && std::abs (x) < std::numeric_limits<float>::min())) return false;
        return true;
    }

    EngineSettings quietChain()
    {
        EngineSettings s;
        s.board = boardFromText ("drive").pack();
        s.rack = rackFromText ("comp,delay,reverb").pack();
        s.gate.on = false;
        s.eq.on = false;
        s.doubler.on = false;
        s.comp.on = s.delay.on = s.reverb.on = false;
        for (auto& m : s.cab.mics) { m.roomOn = false; m.roomDb = limits::roomOffDb; }
        return s;
    }

    /** Plays `seconds` of the test guitar through an engine, in chunks; returns the left output. */
    std::vector<float> play (Engine& e, const EngineSettings& s, TestGuitar& g, double seconds)
    {
        const int n = (int) (e.getSampleRate() * seconds);
        juce::AudioBuffer<float> b (2, n);
        g.render (b, e.getSampleRate());
        for (int at = 0; at < n; at += kMaxChunk)
            e.process (b.getWritePointer (0) + at, b.getWritePointer (1) + at, juce::jmin (kMaxChunk, n - at), s);
        return { b.getReadPointer (0), b.getReadPointer (0) + n };
    }
}

static test::Suite offBitExact ("amp: drive off and power off give the input back bit for bit", []
{
    // the engine's own switch, with everything else in the chain off: after the fade, the chain plays exactly what it
    // plays when the part was never on
    for (int which = 0; which < 2; ++which)
    {
        const bool amp = which == 1;
        auto s = quietChain();
        s.amp.power = false;                  // the drive is tested without the amp, so nothing after it remembers the difference
        s.drive.on = amp;                     // the amp is tested with the drive on in front
        auto wasOn = s, neverOn = s;
        (amp ? wasOn.amp.power : wasOn.drive.on) = true;
        (amp ? neverOn.amp.power : neverOn.drive.on) = false;
        Engine a, b;
        a.prepare (48000.0, wasOn);
        b.prepare (48000.0, neverOn);
        TestGuitar ga, gb;
        play (a, wasOn, ga, 1.0);
        play (b, neverOn, gb, 1.0);
        const auto ya = play (a, neverOn, ga, 2.0), yb = play (b, neverOn, gb, 2.0);
        size_t from = ya.size();
        for (size_t i = ya.size(); i-- > 0;) if (! juce::exactlyEqual (ya[i], yb[i])) { from = i + 1; break; }
        const double ms = 1000.0 * (double) from / 48000.0;
        measured (from < (size_t) (0.5 * 48000.0) && rms (yb) > 1.0e-3f, juce::String (amp ? "power off" : "drive off")
                     + ": identical from " + str ((float) ms, 1) + " ms after the switch on");
    }
});

static test::Suite standby ("amp: standby is silent, with a fade; the lamps dim", []
{
    for (int os = 0; os <= kMaxOversamplingIndex; ++os)
    {
        Rig rig (48000.0, os, false, true);
        auto x = guitar (48000.0, 1.0);
        rig.run (x);
        rig.ap.standby = true;
        auto y = rig.run (guitar (48000.0, 0.5));
        const auto quiet = peak (y, (size_t) (0.03 * 48000.0));
        const float first = std::abs (y[1]) + std::abs (y[2]);
        test::check (quiet <= 0.0f && first > 0.0f, "standby: silent after the fade (" + str (quiet, 6) + "), not cut at once");
        test::check (rig.amp.getLamp() <= 0.0f, "the lamp is dark");
        rig.ap.standby = false;
        y = rig.run (guitar (48000.0, 0.5));
        test::check (finiteAndNormal (y) && rms (y, (size_t) (0.05 * 48000.0)) > 1.0e-3f && std::abs (y[0]) < 1.0e-3f, "back from standby, fading in");
        test::check (rig.amp.getLamp() >= 1.0f, "the lamp is lit again");
    }
});

static test::Suite extremes ("amp: never NaN, inf or denormal, at every extreme and with loud, DC and silent input", []
{
    struct Case { const char* name; std::function<void (DriveParams&, AmpParams&)> set; };
    const Case cases[] {
        { "defaults", [] (DriveParams&, AmpParams&) {} },
        { "all 0", [] (DriveParams& d, AmpParams& a) { d.drive = d.tone = d.level = 0; a.gain = a.low = a.mid = a.high = a.presence = a.resonance = a.master = 0; } },
        { "all 10", [] (DriveParams& d, AmpParams& a) { d.drive = d.tone = d.level = 10; a.gain = a.low = a.mid = a.high = a.presence = a.resonance = a.master = 10; a.bright = true; } },
        { "crunch, low input", [] (DriveParams&, AmpParams& a) { a.crunch = true; a.input = AmpInput::low; a.gain = 10; } },
        { "mid 0, bass 10", [] (DriveParams&, AmpParams& a) { a.mid = 0; a.low = 10; a.high = 0; } },
    };
    for (double fs : { 44100.0, 192000.0 })
        for (int os = 0; os <= kMaxOversamplingIndex; ++os)
            for (auto& c : cases)
            {
                Rig rig (fs, os);
                c.set (rig.dp, rig.ap);
                const auto what = juce::String (c.name) + " at " + str ((float) (fs / 1000.0)) + " kHz " + oversamplingNames[os];
                auto loud = sine (fs, 82.0, 40.0f, 0.3);
                for (size_t i = 0; i < loud.size(); i += 97) loud[i] = (i / 97) % 2 == 0 ? 1.0e4f : -1.0e4f;
                const auto y1 = rig.run (loud);
                const auto y2 = rig.run (std::vector<float> ((size_t) (fs * 0.3), 0.9f));            // DC
                const auto y3 = rig.run (std::vector<float> ((size_t) (fs * 1.5), 0.0f));            // silence
                const auto y4 = rig.run (std::vector<float> ((size_t) (fs * 0.1), 1.0e-30f));        // next to nothing
                test::check (finiteAndNormal (y1) && finiteAndNormal (y2) && finiteAndNormal (y3) && finiteAndNormal (y4), what + ": finite, no denormals");
                test::check (peak (y1) < 4.0f, what + ": loud input stays bounded: " + str (peak (y1), 2));
                test::check (std::abs (y2.back()) < 0.05f, what + ": DC doesn't come out: " + str (y2.back(), 4));
                test::check (peak (y3, y3.size() / 2) < 1.0e-6f, what + ": silence after it: " + juce::String (peak (y3, y3.size() / 2)));
            }
});

static test::Suite rates ("amp: the same sound at 44.1 to 192 kHz, at 1x, 2x and 4x", []
{
    // a steady power chord (A, E, A) at a DI's level through the drive and the amp; third-octave bands 80 Hz .. 5 kHz
    auto chord = [] (double fs)
    {
        std::vector<float> v ((size_t) (fs * 3.0));
        for (size_t i = 0; i < v.size(); ++i)
        {
            const double t = (double) i / fs;
            v[i] = (float) (0.12 * std::sin (kTwoPi * 110.0 * t) + 0.09 * std::sin (kTwoPi * 165.0 * t + 1.0) + 0.06 * std::sin (kTwoPi * 220.0 * t + 2.0));
        }
        return v;
    };
    std::vector<float> ref;
    {
        Rig rig (96000.0, 2);
        ref = lineThirds (spectrum (rig.run (chord (96000.0)), 15, 96000), 96000.0, 55.0);
    }
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int os = 0; os <= kMaxOversamplingIndex; ++os)
        {
            Rig rig (fs, os);
            const auto b = lineThirds (spectrum (rig.run (chord (fs)), fs > 100000.0 ? 16 : 15, (size_t) fs), fs, 55.0);
            const float top = *std::max_element (ref.begin(), ref.end());
            float worst = 0.0f, mean = 0.0f;
            int used = 0;
            for (size_t k = 0; k < b.size(); ++k)
                if (ref[k] > top - 40.0f)              // bands with something in them (the chord's lines are 55 Hz apart)
                {
                    worst = juce::jmax (worst, std::abs (b[k] - ref[k]));
                    mean += std::abs (b[k] - ref[k]);
                    ++used;
                }
            mean /= (float) juce::jmax (1, used);
            const float allowed = os == 0 ? 3.0f : 1.5f;
            measured (worst < allowed, str ((float) (fs / 1000.0)) + " kHz " + oversamplingNames[os] + ": bands within " + str (worst, 2) + " dB (mean "
                         + str (mean, 2) + ") of 96 kHz at 4x");
        }
});

static test::Suite gainSuite ("amp: Gain raises the harmonics, step by step", []
{
    const double fs = 48000.0;
    const auto x = sine (fs, 220.0, 0.1f, 3.0);
    float last = -1000.0f;
    bool rising = true;
    juce::String s ("harmonics over the fundamental, Gain 0..10:");
    std::vector<float> h;
    for (float g = 0.0f; g <= 10.0f; g += 1.0f)
    {
        Rig rig (fs, 1, false, true);
        rig.ap.gain = g;
        rig.ap.master = 2.0f;                             // the power amp stays clean: this is the preamp
        h.push_back (harmonics (rig.run (x), fs, 220.0));
        // while it plays clean the first stage's and the last one's second harmonics partly cancel; from there on it only rises
        rising = rising && (h.back() < -35.0f || h.back() > last - 0.3f);
        last = h.back();
        s << " " << str (h.back());
    }
    measured (rising && h.back() - h.front() > 15.0f && h[2] < -30.0f, s + " dB");
});

static test::Suite brightSuite ("amp: Bright adds treble, more at low Gain", []
{
    float lift[2] {};
    for (int k = 0; k < 2; ++k)
    {
        const float g = k == 0 ? 2.0f : 9.0f;
        float tilt[2] {};
        for (int b = 0; b < 2; ++b)
        {
            Rig rig (48000.0, 1, false, true);
            rig.ap.gain = g;
            rig.ap.bright = b == 1;
            const auto r = response (rig, k == 0 ? 3.0e-4f : 3.0e-7f);
            tilt[b] = r (2500.0, 6000.0) - r (200.0, 800.0);
        }
        lift[k] = tilt[1] - tilt[0];
    }
    measured (lift[0] > 6.0f && lift[1] > 1.5f && lift[0] > lift[1] + 3.0f, "treble against the mids, Bright on minus off: Gain 2 " + str (lift[0])
              + " dB, Gain 9 " + str (lift[1]) + " dB");
});

static test::Suite crunchSuite ("amp: Crunch takes two stages out: less dirt, looser, about as loud", []
{
    float dirt[2] {}, lows[2] {}, loud[2] {};
    for (int c = 0; c < 2; ++c)
    {
        auto rig = [c] (float gain) { auto r = std::make_unique<Rig> (48000.0, 1, false, true); r->ap.crunch = c == 1; r->ap.gain = gain; return r; };
        const auto r = response (*rig (3.0f), 1.0e-6f);
        lows[c] = r (70.0, 140.0) - r (800.0, 1250.0);
        dirt[c] = harmonics (rig (7.2f)->run (sine (48000.0, 220.0, 0.05f, 3.0)), 48000.0, 220.0);
        loud[c] = db (rms (rig (7.2f)->run (guitar (48000.0, 3.0)), 0));
    }
    measured (dirt[0] - dirt[1] > 10.0f && lows[1] > lows[0] + 2.0f && std::abs (loud[1] - loud[0]) < 4.0f, "harmonics over the fundamental at Gain 7.2: " + str (dirt[0]) + " dB, with Crunch " + str (dirt[1])
              + " dB; lows against 1 kHz: " + str (lows[0]) + " dB, with Crunch " + str (lows[1]) + " dB; level " + str (loud[0]) + " dB, with Crunch " + str (loud[1]) + " dB");
});

static test::Suite travelSuite ("amp: Gain is there from 0 to 10, with Crunch as without: louder and dirtier step by step, never lost", []
{
    const double fs = 48000.0;
    const auto x = guitar (fs, 3.0), note = sine (fs, 220.0, 0.25f, 1.5);
    for (bool crunch : { false, true })
    {
        juce::String s (crunch ? "with Crunch, level" : "level");
        std::vector<float> level, dirt;
        for (int g = 0; g <= 10; ++g)
        {
            auto rig = [&] { auto r = std::make_unique<Rig> (fs, 1, false, true); r->ap.gain = (float) g; r->ap.crunch = crunch; return r; };
            level.push_back (db (rms (rig()->run (x), 0)));
            dirt.push_back (harmonics (rig()->run (note), fs, 220.0));
            s << " " << str (level.back()) << " (" << str (dirt.back()) << ")";
        }
        bool rising = true;
        for (size_t g = 1; g < level.size(); ++g) rising = rising && level[g] > level[g - 1] - 0.3f && level[g] < level[g - 1] + 4.0f;
        measured (rising && level[10] - level[0] < 18.0f, s + " dB (and the harmonics over the fundamental of a loud note), Gain 0 .. 10");
        bool dirtier = true;
        for (size_t g = 2; g < dirt.size(); ++g) dirtier = dirtier && dirt[g] > dirt[g - 1] + (dirt[g] < -10.0f ? 0.5f : 0.0f);
        test::check (dirt[0] < -25.0f && dirtier, "clean at the left, and dirtier with each step from 1");
    }
});

static test::Suite barePot ("amp: settings from when Gain was the bare pot are given the sound they had", []
{
    // level and level of the sample-to-sample difference (the treble), measured in the amp as it was then
    struct Was { float gain, master; bool bright, crunch; float level, treble; };
    const Was all[] { { 2.5f, 10.0f, false, false, -22.52f, -30.04f }, { 3.0f, 10.0f, false, false, -15.82f, -23.28f }, { 4.0f, 4.5f, false, false, -21.54f, -28.61f },
                      { 3.0f, 10.0f, true, false, -10.98f, -17.50f },  { 4.0f, 4.5f, true, false, -19.05f, -25.15f }, { 2.5f, 10.0f, false, true, -53.25f, -60.03f },
                      { 6.3f, 10.0f, false, true, -15.12f, -21.79f },  { 7.2f, 4.5f, false, true, -24.70f, -31.38f }, { 9.5f, 4.5f, false, true, -18.95f, -25.00f },
                      { 6.3f, 10.0f, true, true, -12.61f, -18.60f },   { 9.5f, 4.5f, true, true, -18.43f, -24.15f }, { 5.6f, 4.5f, false, false, -17.84f, -23.75f },
                      { 7.2f, 4.5f, false, false, -17.20f, -22.74f },  { 7.2f, 4.5f, true, false, -16.81f, -22.13f } };
    // under the pot's low end the sound comes close: as loud, a little less treble with Bright on
    const Was low[] { { 0.0f, 10.0f, false, false, -35.34f, 0.0f }, { 2.0f, 4.5f, false, false, -42.87f, 0.0f }, { 0.0f, 4.5f, true, false, -38.42f, 0.0f }, { 1.0f, 10.0f, true, false, -25.71f, 0.0f },
                      { 0.0f, 10.0f, true, true, -54.64f, 0.0f },   { 2.0f, 4.5f, true, true, -65.36f, 0.0f },   { 4.0f, 10.0f, true, true, -29.54f, 0.0f } };
    const auto x = guitar (48000.0, 2.0);
    const auto play = [&x] (const Was& w)
    {
        auto amp = std::make_unique<Amp>();
        amp->prepare (48000.0, kMaxChunk);
        AmpParams p;
        const auto now = Amp::fromBarePot ({ w.gain, w.master }, w.bright, w.crunch);
        p.gain = now.gain;
        p.master = now.master;
        p.bright = w.bright;
        p.crunch = w.crunch;
        auto l = x, r = x;
        for (size_t at = 0; at < l.size(); at += (size_t) kMaxChunk)
        {
            float* io[2] { l.data() + at, r.data() + at };
            amp->process (io, (int) juce::jmin ((size_t) kMaxChunk, l.size() - at), p);
        }
        for (size_t i = l.size(); --i > 0;) r[i] = l[i] - l[i - 1];
        return std::pair { std::abs (db (rms (l, 0)) - w.level), std::abs (db (rms (r, 0)) - w.treble) };
    };
    float worst = 0.0f, near = 0.0f;
    for (auto& w : all) { const auto [level, treble] = play (w); worst = juce::jmax (worst, level, treble); }
    for (auto& w : low) near = juce::jmax (near, play (w).first);
    measured (worst < 0.05f && near < 1.0f, "level and treble within " + str (worst, 3) + " dB, under the pot's low end the level within " + str (near, 2) + " dB");
    for (float g : { 5.0f, 6.6f, 10.0f })
    {
        const auto same = Amp::fromBarePot ({ g, 4.2f }, true, false);
        test::check (juce::exactlyEqual (same.gain, g) && juce::exactlyEqual (same.master, 4.2f), "from 5 up nothing has moved: " + str (same.gain, 3) + ", " + str (same.master, 3));
    }
    for (int switches = 0; switches < 4; ++switches)
        for (float g = 0.0f; g <= 10.0f; g += 0.1f)
        {
            const auto k = Amp::fromBarePot ({ g, 10.0f }, switches > 1, switches % 2 == 1);
            if (! (k.gain >= 0.0f && k.gain <= 10.0f && k.master >= 0.0f && k.master <= 10.0f)) test::check (false, "off the knobs' travel: " + str (g) + " -> " + str (k.gain, 3) + ", " + str (k.master, 3));
        }
});

static test::Suite jumps ("amp: another preset's Gain, Crunch and Master at once are no burst, nor is waking up to them", []
{
    const double fs = 48000.0;
    struct Set { const char* name; float gain, master; bool bright, crunch; };
    const Set sets[] { { "clean", 1.0f, 4.3f, true, false }, { "rhythm", 7.2f, 4.5f, false, false }, { "crunch", 9.0f, 5.5f, true, true }, { "quiet", 1.24f, 1.75f, false, false }, { "all of it", 10.0f, 1.75f, false, true },
                       { "high, low Master", 10.0f, 2.0f, false, false }, { "crunch, high Master", 10.0f, 6.0f, false, true } };
    float worst[2] { -100.0f, -100.0f };
    juce::String where[2];
    for (float level : { 0.005f, 0.05f })
        for (auto& from : sets) for (auto& to : sets)
            for (int asleep = 0; asleep < 2; ++asleep)
            {
                if (&from == &to) continue;
                Rig rig (fs, 1, false, true);
                const auto turn = [&rig] (const Set& s) { rig.ap.gain = s.gain; rig.ap.master = s.master; rig.ap.bright = s.bright; rig.ap.crunch = s.crunch; };
                const auto x = sine (fs, 220.0, level, 0.4);
                turn (from);
                const auto a = rig.run (x);
                if (asleep == 1) { rig.ap.standby = true; rig.run (x); }
                turn (to);
                rig.ap.standby = false;
                const auto b = rig.run (x);
                const float before = asleep == 1 ? 0.0f : peak (a, a.size() - 2000), after = peak (b, b.size() - 2000), over = db (peak (b)) - db (juce::jmax (before, after));
                if (over > worst[asleep]) { worst[asleep] = over; where[asleep] = juce::String (from.name) + " to " + to.name + " at " + str (level, 3); }
            }
    measured (worst[0] < 2.5f && worst[1] < 1.0f, "at most " + str (worst[0]) + " dB over the louder of the two (" + where[0] + "), out of standby " + str (worst[1]) + " dB (" + where[1] + ")");
});

static test::Suite arrive ("amp: Gain, Master and Crunch wait for each other, but always get there", []
{
    // moved at random, slowly and fast, then left alone: soon it plays what an amp plays whose knobs were there all the time
    const double fs = 48000.0;
    juce::Random rng (11);
    float worst = -200.0f;
    for (int round = 0; round < 24; ++round)
    {
        Rig moved (fs, 1, false, true), there (fs, 1, false, true);
        const auto x = sine (fs, 220.0, 0.05f, 0.5);
        const int often = 1 << rng.nextInt (6);                                 // every how many blocks they move
        auto y = x;
        for (int start = 0, at = 0; start + kMaxChunk <= (int) y.size(); start += kMaxChunk, ++at)
        {
            if (at % often == 0)
            {
                moved.ap.gain = 10.0f * rng.nextFloat();
                moved.ap.master = 10.0f * rng.nextFloat();
                moved.ap.crunch = rng.nextBool();
            }
            auto r = std::vector<float> (y.begin() + start, y.begin() + start + kMaxChunk);
            moved.process (y.data() + start, r.data(), kMaxChunk);
        }
        there.ap = moved.ap;
        there.run (x);
        moved.run (x);
        auto off = moved.run (x);
        const auto wanted = there.run (x);
        const size_t tail = off.size() - 4400;                                  // whole turns of the note, both in the same place
        off.erase (off.begin(), off.begin() + (long) tail);
        worst = juce::jmax (worst, std::abs (db (peak (off)) - db (peak (wanted, tail))));
    }
    measured (worst < 0.1f, "half a second to a second later within " + str (worst, 4) + " dB");

    // Gain up while Master fades down: they go together, there is no hole in between
    float hole = 200.0f;
    for (float seconds : { 0.2f, 0.4f, 1.0f })
        for (bool up : { true, false })
        {
            Rig rig (fs, 1, false, true);
            const auto at = [&rig, up] (float t) { rig.ap.gain = up ? 2.0f + 6.0f * t : 8.0f - 6.0f * t; rig.ap.master = up ? 8.0f - 6.0f * t : 2.0f + 6.0f * t; };
            const auto x = sine (fs, 440.0, 0.05f, 0.4);
            at (0.0f);
            const auto a = rig.run (x);
            auto y = sine (fs, 440.0, 0.05f, seconds + 0.2);
            for (int start = 0; start + kMaxChunk <= (int) y.size(); start += kMaxChunk)
            {
                at (juce::jmin (1.0f, (float) (start / fs) / seconds));
                auto r = std::vector<float> (y.begin() + start, y.begin() + start + kMaxChunk);
                rig.process (y.data() + start, r.data(), kMaxChunk);
            }
            const auto b = rig.run (x);
            const float soft = juce::jmin (peak (a, a.size() - 2000), peak (b, b.size() - 2000));
            for (size_t from = 0; from + 960 <= y.size() - (size_t) kMaxChunk; from += 960) hole = juce::jmin (hole, db (peak (std::vector<float> (y.begin() + (long) from, y.begin() + (long) from + 960))) - db (soft));
        }
    measured (hole > -4.0f, "moved against each other over 0.2 to 1 s: never more than " + str (-hole) + " dB under the softer end");
});

static test::Suite crunchSwitch ("amp: switching Crunch is no burst", []
{
    const double fs = 48000.0;
    float worst = -100.0f;
    juce::String where;
    for (float level : { 0.02f, 0.2f })
        for (float gain : { 0.0f, 3.0f, 5.0f, 7.2f, 10.0f })
            for (bool on : { true, false })
            {
                Rig rig (fs, 1, false, true);
                rig.ap.gain = gain;
                rig.ap.crunch = ! on;
                const auto x = sine (fs, 220.0, level, 0.6);
                const auto a = rig.run (x);
                rig.ap.crunch = on;
                const auto b = rig.run (x);
                const float before = peak (a, a.size() - 2000), after = peak (b, b.size() - 2000), over = db (peak (b)) - db (juce::jmax (before, after));
                if (over > worst) { worst = over; where = "Gain " + str (gain) + (on ? ", on" : ", off"); }
            }
    measured (worst < 0.5f, "at most " + str (worst, 2) + " dB over the louder of the two (" + where + ")");

    // a clean note stays clean meanwhile: what lies over 5 times the note, against the note, before, during and after (the amp
    // alone, nothing in front of it that would take the top away)
    float dirt = -200.0f;
    for (float level : { 0.1f, 0.3f })
        for (float gain : { 0.0f, 1.0f, 2.0f, 3.0f })
            for (bool on : { true, false })
            {
                auto amp = std::make_unique<Amp>();
                amp->prepare (2.0 * fs, kMaxChunk);
                AmpParams p;
                p.gain = gain;
                p.bright = true;
                const auto x = sine (2.0 * fs, 440.0, level, 0.5);
                const auto over = [&] (bool crunch)
                {
                    p.crunch = crunch;
                    auto l = x, r = x;
                    for (size_t at = 0; at < l.size(); at += (size_t) kMaxChunk)
                    {
                        float* io[2] { l.data() + at, r.data() + at };
                        amp->process (io, (int) juce::jmin ((size_t) kMaxChunk, l.size() - at), p);
                    }
                    const float note = peak (l, l.size() / 2);
                    st::dsp::Biquad cut[3];
                    for (auto& c : cut) { c.prepare (1); c.setParameters (st::dsp::BiquadType::highPass, 2.0 * fs, 2200.0, 0.707); }
                    for (auto& v : l) for (auto& c : cut) v = c.processSample (0, v);
                    return std::pair { peak (l, 1000) / note, peak (l, l.size() * 3 / 4) / note };
                };
                const float before = over (! on).second;
                const auto [during, after] = over (on);
                const float more = db (during) - db (juce::jmax (before, after, 0.003f));
                if (more > dirt) { dirt = more; where = "Gain " + str (gain) + (on ? ", on, " : ", off, ") + str (level); }
            }
    measured (dirt < 3.0f, "a clean note's overtones while it switches: at most " + str (dirt) + " dB over the more there is before or after (" + where + ")");
});

static test::Suite toneSuite ("amp: Low, Mid and High each move their own band", []
{
    struct Knob { const char* name; float AmpParams::* knob; int own; };
    const Knob knobs[] { { "Low", &AmpParams::low, 0 }, { "Mid", &AmpParams::mid, 1 }, { "High", &AmpParams::high, 2 } };
    const double bands[3][2] { { 60.0, 150.0 }, { 400.0, 1000.0 }, { 3000.0, 6000.0 } };
    for (auto& k : knobs)
    {
        float moved[3] {};
        for (int v = 0; v < 2; ++v)
        {
            Rig rig (48000.0, 1, false, true);
            rig.ap.gain = 3.0f;
            rig.ap.*k.knob = v == 0 ? 0.0f : 10.0f;
            const auto r = response (rig, 1.0e-6f);
            for (int b = 0; b < 3; ++b) moved[b] += (v == 0 ? -1.0f : 1.0f) * r (bands[b][0], bands[b][1]);
        }
        const float own = moved[k.own];
        bool largest = true;
        for (int b = 0; b < 3; ++b) if (b != k.own) largest = largest && std::abs (moved[b]) < own;
        measured (own > 5.0f && largest, juce::String (k.name) + " 0 -> 10 moves lows " + str (moved[0]) + " dB, mids " + str (moved[1]) + " dB, highs "
                  + str (moved[2]) + " dB");
    }
});

static test::Suite feedbackSuite ("amp: Presence lifts the highs, Resonance the lows", []
{
    struct Knob { const char* name; float AmpParams::* knob; };
    for (auto k : { Knob { "Presence", &AmpParams::presence }, Knob { "Resonance", &AmpParams::resonance } })
    {
        float lows = 0.0f, highs = 0.0f, mids = 0.0f;
        for (int v = 0; v < 2; ++v)
        {
            Rig rig (48000.0, 1, false, true);
            rig.ap.gain = 3.0f;
            rig.ap.*k.knob = v == 0 ? 0.0f : 10.0f;
            const auto r = response (rig, 1.0e-6f);
            const float sign = v == 0 ? -1.0f : 1.0f;
            lows += sign * r (75.0, 125.0);
            mids += sign * r (500.0, 1000.0);
            highs += sign * r (4000.0, 8000.0);
        }
        const bool presence = k.knob == &AmpParams::presence;
        const bool ok = presence ? highs > 5.0f && std::abs (lows) < 1.0f : lows > 5.0f && std::abs (highs) < 1.0f;
        measured (ok && std::abs (mids) < 3.0f, juce::String (k.name) + " 0 -> 10: lows " + str (lows) + " dB, mids " + str (mids) + " dB, highs " + str (highs) + " dB");
    }
});

static test::Suite aliasing ("amp: aliasing at 2x stays well below the harmonics (3 kHz, full gain)", []
{
    for (int run = 0; run < 4; ++run)
    {
        const int withDrive = run == 1 ? 1 : 0, os = run < 2 ? 1 : run == 2 ? 0 : 2;     // 2x amp, 2x drive + amp; then 1x, 4x for the record
        const double fs = 44100.0;                        // 3 kHz doesn't divide it, so aliases fall between the harmonics
        Rig rig (fs, os, withDrive == 1, true);
        rig.ap.gain = 10.0f;
        rig.ap.master = 6.0f;
        const auto out = rig.run (sine (fs, 3000.0, 0.25f, 4.0));
        const auto p = spectrum (out, 16, (size_t) fs);
        const double bin = fs / 65536.0;
        double fund = 0, harm = 0, alias = 0, aliasPeak = 0, harmPeak = 0, aliasAt = 0;
        for (size_t k = (size_t) (20.0 / bin); k < p.size(); ++k)
        {
            const double f = (double) k * bin, nearest = std::round (f / 3000.0) * 3000.0;
            if (nearest > 0.0 && std::abs (f - nearest) < 8.0 * bin)
            {
                harm += p[k];
                if (nearest < 3001.0) fund = std::max (fund, p[k]);
                else harmPeak = std::max (harmPeak, p[k]);
            }
            else
            {
                alias += p[k];
                if (p[k] > aliasPeak) { aliasPeak = p[k]; aliasAt = f; }
            }
        }
        const float peakDbc = (float) (10.0 * std::log10 (aliasPeak / fund)), harmDbc = (float) (10.0 * std::log10 (harmPeak / fund));
        const float ratio = (float) (10.0 * std::log10 (alias / harm));
        const auto what = juce::String (withDrive == 1 ? "drive + amp" : "amp") + " at " + oversamplingNames[os];
        if (os != 1)
        {
            say (what + " (for the record): strongest alias " + str (peakDbc) + " dBc, all aliases " + str (ratio) + " dB under all harmonics");
            continue;
        }
        measured (peakDbc < -58.0f && peakDbc < harmDbc - 45.0f && ratio < -54.0f, what + ": strongest alias " + str (peakDbc) + " dBc (at " + str ((float) aliasAt, 0) + " Hz), strongest harmonic " + str (harmDbc)
                  + " dBc, all aliases " + str (ratio) + " dB under all harmonics");
    }
});

static test::Suite touch ("amp: it follows the hand, and its hiss stays far under the guitar", []
{
    const double fs = 48000.0;
    // the amp alone: a string 26 dB softer comes out softer and cleaner, not at the same level
    float level[2] {}, dirt[2] {};
    for (int k = 0; k < 2; ++k)
    {
        Rig rig (fs, 1, false, true);
        const auto y = rig.run (sine (fs, 98.0, k == 0 ? 0.4f : 0.02f, 2.0));
        level[k] = db (rms (y, (size_t) fs));
        dirt[k] = harmonics (y, fs, 98.0);
    }
    measured (level[0] - level[1] > 2.5f && dirt[0] > dirt[1] + 3.0f, "26 dB softer: " + str (level[0] - level[1]) + " dB less comes out, its harmonics "
              + str (dirt[0]) + " dB, soft " + str (dirt[1]) + " dB");

    // what an interface hisses (-92 dBFS), against the guitar, at the defaults without the gate
    float out[2] {};
    for (int k = 0; k < 2; ++k)
    {
        Rig rig (fs, 1);
        out[k] = db (rms (rig.run (k == 0 ? pickup (guitar (fs, 4.0), fs) : noise (fs, 2.5e-5f, 2.0)), (size_t) fs));
    }
    measured (out[0] - out[1] > 24.0f, "drive + amp at the defaults: the guitar " + str (out[0]) + " dBFS, a hiss of -92 dBFS comes out at " + str (out[1]) + " dBFS");
});

static test::Suite tubes ("amp: the stages are what their tubes make them", []
{
    circuit::Triode hot, cold;
    hot.make ({});
    circuit::TriodeParts p;
    p.cathode = 39.0e3;
    p.bypass = 0.0;
    cold.make (p);
    auto swing = [] (const circuit::Triode& t, double volts)
    {
        circuit::Triode::State s;
        t.reset (s);
        const auto r = t.rateFor (192000.0);
        double lo = 0.0, hi = 0.0;
        for (int i = 0; i < 19200; ++i)
        {
            const double y = t.run (volts * std::sin (kTwoPi * 200.0 * i / 192000.0), s, r);
            if (i > 9600) { lo = juce::jmin (lo, y); hi = juce::jmax (hi, y); }
        }
        return std::pair (lo, hi);
    };
    measured (hot.smallSignalGain() < -45.0 && hot.smallSignalGain() > -70.0 && cold.smallSignalGain() < -1.5 && cold.smallSignalGain() > -3.0,
              "gain: " + str ((float) hot.smallSignalGain()) + ", the cold one " + str ((float) cold.smallSignalGain(), 2));
    const auto a = swing (hot, 20.0), b = swing (cold, 40.0);
    measured (a.second > 60.0 && a.first < -60.0 && b.second < 15.0 && b.first < -50.0, "driven hard: " + str ((float) a.first, 0) + " .. " + str ((float) a.second, 0)
              + " V, the cold one cuts one half off: " + str ((float) b.first, 0) + " .. " + str ((float) b.second, 0) + " V");
    circuit::Triode::State s;
    hot.reset (s);
    const auto r = hot.rateFor (192000.0);
    double rest = 0.0;
    for (int i = 0; i < 1000; ++i) rest = juce::jmax (rest, std::abs (hot.run (0.0, s, r)));
    test::check (rest <= 1.0e-12, "at rest it is silent: " + juce::String (rest, 3, true));
});

static test::Suite driveSuite ("drive: about unity at Drive 0, its hump in the mids", []
{
    const double fs = 48000.0;
    {
        Rig rig (fs, 1, true, false);
        rig.dp.drive = 0.0f;
        rig.dp.level = 5.0f;
        rig.dp.tone = 5.0f;
        const auto in = guitar (fs, 6.0);
        const auto out = rig.run (in);
        const float gain = db (rms (out, (size_t) fs)) - db (rms (in, (size_t) fs));
        measured (std::abs (gain) < 1.5f, "Drive 0, Tone 5, Level 5: the test guitar comes out " + str (gain, 2) + " dB");
    }
    {
        // the clipping branch's shape: quiet noise, Drive 10
        Rig rig (fs, 1, true, false);
        rig.dp.drive = 10.0f;
        rig.dp.tone = 10.0f;
        const auto r = response (rig, 1.0e-5f);
        double best = -1000.0, at = 0.0;
        for (double f = 100.0; f < 8000.0; f *= std::exp2 (1.0 / 6.0))
            if (const double v = r (f / 1.06, f * 1.06); v > best) { best = v; at = f; }
        const float lows = (float) (r (90.0, 110.0) - best), highs = (float) (r (7000.0, 9000.0) - best);
        measured (at > 500.0 && at < 2500.0 && lows < -10.0f && highs < -3.0f, "Drive 10: the response peaks at " + str ((float) at, 0) + " Hz; 100 Hz is "
                  + str (lows) + " dB under it, 8 kHz " + str (highs) + " dB");
    }
});

static test::Suite tighten ("drive: in front of the amp it tightens the low end", []
{
    // how much low end goes into the amp's clipping: the pedal's output, lows (60..200 Hz) against mids (500 Hz..2 kHz)
    const double fs = 48000.0;
    const auto in = pickup (chugs (fs, 6.0), fs);
    float share[2] {}, ampLows[2] {};
    for (int on = 0; on < 2; ++on)
    {
        Rig pedal (fs, 1, on == 1, false);
        const auto p = spectrum (pedal.run (in), 14, (size_t) fs);
        share[on] = band (p, fs, 60.0, 200.0) - band (p, fs, 500.0, 2000.0);
        Rig rig (fs, 1, on == 1, true);
        const auto q = spectrum (rig.run (in), 14, (size_t) fs);
        ampLows[on] = band (q, fs, 60.0, 200.0) - band (q, fs, 60.0, 8000.0);
    }
    measured (share[1] < share[0] - 4.0f && ampLows[1] < ampLows[0], "lows against mids into the amp: " + str (share[0]) + " dB without the pedal, "
              + str (share[1]) + " dB with it; the amp's lows in its output: " + str (ampLows[0]) + " dB, with the pedal " + str (ampLows[1]) + " dB");
});

static test::Suite glow ("amp: the glow follows the amp and the pedal", []
{
    auto p = test::prepared();
    test::runGuitar (*p, 400);
    auto& e = p->getEngine();
    const float amp = e.level (Part::amp), drive = e.level (Part::drive);
    measured (amp > 0.45f && amp < 0.95f && drive > 0.3f && drive < 0.9f, "Heavy Rhythm: the amp glows " + str (amp, 2) + ", the pedal " + str (drive, 2));
    test::set (*p, ids::ampMaster, 0.0f);
    test::runGuitar (*p, 300);
    measured (e.level (Part::amp) < 0.05f, "Master 0: " + str (e.level (Part::amp), 3));
    test::set (*p, ids::ampMaster, 4.5f);
    test::set (*p, ids::ampStandby, 1.0f);
    test::runGuitar (*p, 300);
    measured (e.level (Part::amp) < 0.05f && e.amp.getLamp() < 0.01f, "standby: " + str (e.level (Part::amp), 3) + ", lamp " + str (e.amp.getLamp(), 2));
    test::set (*p, ids::ampStandby, 0.0f);
    test::set (*p, ids::ampMaster, 9.0f);
    test::runGuitar (*p, 300);
    measured (e.level (Part::amp) > amp, "Master 9: " + str (e.level (Part::amp), 2));
});

static test::Suite smooth ("amp: knobs and switches move without clicks", []
{
    // the largest second difference while something changes, against the largest before and after it
    const double fs = 48000.0;
    // each move sets its knobs part of the way (t = 0 .. 1; a switch flips half way)
    struct Move { const char* name; std::function<void (Rig&, float)> set; };
    auto lerp = [] (float a, float b, float t) { return a + (b - a) * t; };
    const Move moves[] {
        { "Gain 2 -> 10", [=] (Rig& r, float t) { r.ap.gain = lerp (2.0f, 10.0f, t); } },
        { "Crunch on", [] (Rig& r, float t) { r.ap.crunch = t > 0.5f; } },
        { "Crunch off", [] (Rig& r, float t) { r.ap.crunch = t < 0.5f; } },
        { "Bright on", [] (Rig& r, float t) { r.ap.bright = t > 0.5f; } },
        { "Low input", [] (Rig& r, float t) { r.ap.input = t > 0.5f ? AmpInput::low : AmpInput::high; } },
        { "Master 2 -> 9", [=] (Rig& r, float t) { r.ap.master = lerp (2.0f, 9.0f, t); } },
        { "Low, Mid, High 1 -> 9", [=] (Rig& r, float t) { r.ap.low = r.ap.mid = r.ap.high = lerp (1.0f, 9.0f, t); } },
        { "Presence, Resonance 0 -> 10", [=] (Rig& r, float t) { r.ap.presence = r.ap.resonance = lerp (0.0f, 10.0f, t); } },
        { "Drive 0 -> 10, Level 2 -> 9", [=] (Rig& r, float t) { r.dp.drive = lerp (0.0f, 10.0f, t); r.dp.level = lerp (2.0f, 9.0f, t); } },
    };
    // a click is a burst of energy at the top of the band, where the amp itself has next to nothing (its transformer and
    // plates roll off long before): the peak of the output above 15 kHz while something moves, against before and after
    auto click = [fs] (const std::vector<float>& v, size_t from, size_t to)
    {
        st::dsp::Biquad a, b;
        a.prepare (1);
        b.prepare (1);
        a.setParameters (st::dsp::BiquadType::highPass, fs, 15000.0, 0.54);
        b.setParameters (st::dsp::BiquadType::highPass, fs, 15000.0, 1.31);
        float worst = 0.0f;
        for (size_t i = 0; i < juce::jmin (to, v.size()); ++i)
        {
            const float h = b.processSample (0, a.processSample (0, v[i]));
            if (i >= from) worst = juce::jmax (worst, std::abs (h));
        }
        return worst;
    };
    {
        // the detector itself: a step of 3 % of the signal's peak in a steady output stands far out
        Rig rig (fs, 1);
        rig.ap.gain = 3.0f;
        rig.ap.master = 3.0f;
        auto y = rig.run (sine (fs, 196.0, 0.1f, 1.0));
        const float p = peak (y, y.size() / 2);
        for (size_t i = y.size() * 3 / 4; i < y.size(); ++i) y[i] += 0.03f * p;
        const float steady = click (y, y.size() / 2, y.size() * 3 / 4 - 300), stepped = click (y, y.size() * 3 / 4 - 240, y.size() * 3 / 4 + 240);
        measured (stepped > 3.0f * steady, "the detector: a step of 3 % of the peak gives " + juce::String (stepped, 2, true) + " above 15 kHz, the steady output "
                  + juce::String (steady, 2, true));
    }
    auto start = [] (Rig& r) { r.ap.gain = 3.0f; r.ap.master = 3.0f; r.dp.drive = 1.0f; };
    const auto x = sine (fs, 196.0, 0.1f, 2.0);
    for (auto& m : moves)
    {
        // the knobs standing still anywhere along the way: the most there is up there without a click (and anything 80 dB
        // under the signal is no click either)
        float steady = 0.0f, loudest = 0.0f;
        for (float t : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            Rig rig (fs, 1);
            start (rig);
            m.set (rig, t);
            const auto y = rig.run (x);
            steady = juce::jmax (steady, click (y, y.size() / 2, y.size()));
            loudest = juce::jmax (loudest, peak (y, y.size() / 2));
        }
        Rig rig (fs, 1);
        start (rig);
        m.set (rig, 0.0f);
        std::vector<float> a (x.begin(), x.begin() + (long) x.size() / 2), b (x.begin() + (long) x.size() / 2, x.end());
        auto y = rig.run (a);
        m.set (rig, 1.0f);
        const auto yb = rig.run (b);
        const size_t at = y.size();
        y.insert (y.end(), yb.begin(), yb.end());
        const float during = click (y, at, at + (size_t) (0.15 * fs));
        measured (during < juce::jmax (1.5f * steady, 1.0e-4f * loudest), juce::String (m.name) + ": above 15 kHz " + juce::String (during, 2, true)
                  + " while it moves, at most " + juce::String (steady, 2, true) + " standing still on the way (the signal's peak "
                  + juce::String (loudest, 2, true) + ")");
    }
});

static test::Suite cpu ("amp: what the drive and the amp cost", []
{
    for (int k = 0; k < 2; ++k)
    {
        // each part alone at 2x (the oversampler's own cost taken out)
        Rig bare (48000.0, 1, false, false), rig (48000.0, 1, k == 0, k == 1);
        const auto g = guitar (48000.0, 4.0);
        std::vector<float> l, r;
        const double over = test::leastMs ([&] { l = r = g; bare.process (l.data(), r.data(), (int) l.size()); });
        const double ms = (test::leastMs ([&] { l = r = g; rig.process (l.data(), r.data(), (int) l.size()); }) - over) / 4.0;
        say (juce::String (k == 0 ? "the drive" : "the amp") + " alone at 2x: " + str ((float) ms, 1) + " ms per second of stereo audio");
    }
    for (int os = 0; os <= kMaxOversamplingIndex; ++os)
    {
        Rig rig (48000.0, os);
        const auto g = guitar (48000.0, 4.0);
        std::vector<float> l, r;
        const double ms = test::leastMs ([&] { l = r = g; rig.process (l.data(), r.data(), (int) l.size()); }) / 4.0;
        measured (test::within (ms, 150.0), "48 kHz " + oversamplingNames[os] + ": " + str ((float) ms, 1) + " ms per second of stereo audio (oversampler included)");
    }
});

//==============================================================================
// Listening files: STG_RENDER_DIR=<folder> StGuitarPluginTests --only "amp: listening"
// The test guitar (chords) and palm-muted chugs through the drive and the amp at a few settings, 48 kHz at 2x as the engine
// runs them, each also through a rough 4x12-like filter (only for listening here: the real cab is another part).
namespace
{
    void writeWav (const juce::File& f, const std::vector<float>& v, double fs)
    {
        f.deleteFile();
        juce::AudioBuffer<float> b (1, (int) v.size());
        b.copyFrom (0, 0, v.data(), (int) v.size());
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (f);
        if (auto w = format.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (1).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    std::vector<float> roughCab (std::vector<float> v, double fs)
    {
        using st::dsp::BiquadType;
        struct F { BiquadType type; double hz, q, db; };
        for (auto f : { F { BiquadType::highPass, 75.0, 0.8, 0.0 }, F { BiquadType::peak, 110.0, 1.4, 5.0 }, F { BiquadType::peak, 450.0, 1.0, -2.5 },
                        F { BiquadType::peak, 2400.0, 1.6, 3.0 }, F { BiquadType::lowPass, 5200.0, 0.9, 0.0 }, F { BiquadType::lowPass, 6500.0, 0.6, 0.0 } })
        {
            st::dsp::Biquad b;
            b.prepare (1);
            b.setParameters (f.type, fs, f.hz, f.q, f.db);
            juce::ScopedNoDenormals nd;
            for (auto& x : v) x = b.processSample (0, x);
        }
        return v;
    }
}

static test::Suite listening ("amp: listening files (STG_RENDER_DIR)", []
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("STG_RENDER_DIR", {});
    if (dir.isEmpty()) { say ("set STG_RENDER_DIR to a folder to render them"); return; }
    const juce::File folder (dir);
    folder.createDirectory();
    const double fs = 48000.0;
    struct Setting { const char* name; bool drive, amp; std::function<void (DriveParams&, AmpParams&)> set; };
    const Setting settings[] {
        { "1-heavy-rhythm", true, true, [] (DriveParams&, AmpParams&) {} },
        { "2-heavy-rhythm-no-pedal", false, true, [] (DriveParams&, AmpParams&) {} },
        { "3-gain-10-bright", true, true, [] (DriveParams&, AmpParams& a) { a.gain = 10.0f; a.bright = true; } },
        { "4-crunch-gain-4", false, true, [] (DriveParams&, AmpParams& a) { a.crunch = true; a.gain = 4.0f; a.master = 5.0f; } },
        { "5-edge-of-breakup", false, true, [] (DriveParams&, AmpParams& a) { a.crunch = true; a.bright = true; a.gain = 1.5f; a.master = 6.0f; } },
        { "6-lead", true, true, [] (DriveParams& d, AmpParams& a)
          { d.drive = 2.6f; d.tone = 6.0f; d.level = 8.6f; a.gain = 8.0f; a.low = 5.0f; a.mid = 6.2f; a.high = 6.0f; a.presence = 6.4f; a.resonance = 5.4f; a.master = 5.0f; } },
        { "7-drive-pedal-alone", true, false, [] (DriveParams& d, AmpParams&) { d.drive = 6.0f; d.tone = 5.0f; d.level = 6.0f; } },
        { "8-di", false, false, [] (DriveParams&, AmpParams&) {} },
    };
    const std::pair<const char*, std::vector<float>> inputs[] { { "chords", pickup (guitar (fs, 10.0), fs) }, { "chugs", pickup (chugs (fs, 10.0), fs) } };
    for (auto& s : settings)
        for (auto& [what, in] : inputs)
        {
            Rig rig (fs, 1, s.drive, s.amp);
            s.set (rig.dp, rig.ap);
            const auto out = rig.run (in);
            const auto base = juce::String (s.name) + "-" + what;
            writeWav (folder.getChildFile (base + ".wav"), out, fs);
            const auto cab = roughCab (out, fs);
            writeWav (folder.getChildFile (base + "-cab.wav"), cab, fs);
            say (base + ": rms " + str (db (rms (out, (size_t) fs))) + " dBFS, peak " + str (db (peak (out))) + " dBFS; through the rough cab rms "
                 + str (db (rms (cab, (size_t) fs))) + ", peak " + str (db (peak (cab))));
            test::check (finiteAndNormal (out) && peak (out) < 1.0f, base + " renders");
        }
});
static test::Suite balance ("amp: a solid low end, cutting upper mids, no fizz (Heavy Rhythm)", []
{
    // octaves of the amp's own output (no cab) for chugs from a pickup-like DI: the bass octave near the top, the upper
    // mids on top, the fizz octave (8 kHz) well under them
    const double fs = 48000.0;
    const auto in = pickup (chugs (fs, 8.0), fs);
    for (int d = 0; d < 2; ++d)
    {
        Rig rig (fs, 1, d == 1, true);
        const auto p = spectrum (rig.run (in), 13, (size_t) fs);
        std::vector<float> o;
        for (double c : { 63.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0 }) o.push_back (band (p, fs, c / 1.414, c * 1.414));
        const float top = *std::max_element (o.begin(), o.end());
        juce::String s;
        for (auto& x : o) { x -= top; s << " " << str (x); }
        const bool ok = d == 0 ? o[1] > -4.0f && o[5] > -5.0f && o[7] < o[5] - 5.0f              // the amp: full lows, the upper mids near them, the fizz under those
                               : o[1] > -8.0f && o[1] < -1.0f && o[5] > -4.0f && o[7] < -3.5f;   // with the pedal: tighter, more upper mids
        measured (ok, juce::String (d == 1 ? "drive + amp" : "amp") + ", octaves 63 Hz .. 8 kHz against the loudest:" + s + " dB");
    }
});

static test::Suite presets ("amp: every factory preset plays at a sensible level", []
{
    auto p = test::prepared();
    const auto& all = p->presets.getPresets();
    for (int i = 1; i < (int) all.size(); ++i)
    {
        p->presets.loadPreset (i);
        p->applyPendingChanges();
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        TestGuitar g;
        double sum = 0.0;
        float top = 0.0f;
        int count = 0;
        for (int k = 0; k < 280; ++k)
        {
            g.render (b, 48000.0);
            p->processBlock (b, midi);
            if (k < 60) continue;
            for (int c = 0; c < 2; ++c)
                for (int j = 0; j < 512; ++j) { const float v = b.getSample (c, j); sum += (double) v * v; top = juce::jmax (top, std::abs (v)); ++count; }
        }
        const float level = db (std::sqrt (sum / count));
        if (! all[(size_t) i].isFactory) continue;
        measured (level > -32.0f && level < -8.0f && top < 1.0f, all[(size_t) i].name + ": " + str (level) + " dBFS RMS, peak " + str (db (top)));
    }
});

static test::Suite stereo ("amp: two different channels each sound as they would alone (a mono guitar runs once)", []
{
    // the amp runs one chain while both channels are the same; when they part it carries on with two, and each channel
    // must come out bit for bit as if it had been alone
    const double fs = 48000.0;
    const auto a = guitar (fs, 3.0);
    auto b = a;
    for (size_t i = (size_t) fs; i < b.size(); ++i) b[i] = 0.7f * a[i] + 0.3f * a[i - 37];     // parts after a second

    Rig both (fs, 1), left (fs, 1), right (fs, 1);
    std::vector<float> l (a), r (b);
    both.process (l.data(), r.data(), (int) l.size());
    const auto la = left.run (a), rb = right.run (b);
    size_t diff = 0;
    for (size_t i = 0; i < l.size(); ++i) diff += (std::memcmp (&l[i], &la[i], sizeof (float)) != 0 || std::memcmp (&r[i], &rb[i], sizeof (float)) != 0) ? 1 : 0;
    measured (diff == 0, "samples that differ from each channel alone: " + juce::String ((int) diff));

    // what a stereo input costs (both chains run)
    std::vector<float> g = guitar (fs, 10.0), h (g);
    for (size_t i = 1; i < h.size(); ++i) h[i] = 0.9f * g[i] + 0.1f * g[i - 1];
    Rig bare (fs, 1, false, false), rig (fs, 1);
    auto l2 = g, r2 = h;
    double t0 = test::threadMs();
    bare.process (l2.data(), r2.data(), (int) l2.size());
    const double over = test::threadMs() - t0;
    l2 = g;
    r2 = h;
    t0 = test::threadMs();
    rig.process (l2.data(), r2.data(), (int) l2.size());
    say ("a stereo input at 48 kHz 2x: drive + amp " + str ((float) ((test::threadMs() - t0 - over) / 10.0), 1)
         + " ms per second (the oversampler " + str ((float) (over / 10.0), 1) + " ms)");
});

// Listening files of the whole plug-in: STG_RENDER_DIR=<folder> StGuitarPluginTests --only "plug-in: listening"
// Each factory preset with the pickup-like test guitar (chords, then chugs) in mono, through everything (gate, pedals, amp,
// cab, EQ, doubler, rack) at 48 kHz, written as stereo files.
static test::Suite pluginListening ("plug-in: listening files of the factory presets (STG_RENDER_DIR)", []
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("STG_RENDER_DIR", {});
    if (dir.isEmpty()) { say ("set STG_RENDER_DIR to a folder to render them"); return; }
    const juce::File folder (dir);
    folder.createDirectory();
    const double fs = 48000.0;
    const int block = 512;
    auto in = pickup (guitar (fs, 8.0), fs);
    const auto ch = pickup (chugs (fs, 8.0), fs);
    in.insert (in.end(), (size_t) fs, 0.0f);
    in.insert (in.end(), ch.begin(), ch.end());
    in.insert (in.end(), (size_t) (3.0 * fs), 0.0f);                       // let the delay and reverb ring out

    auto p = test::prepared (fs, block, 1);
    const auto& all = p->presets.getPresets();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        if (! all[(size_t) i].isFactory) continue;
        p->presets.loadPreset (i);
        p->applyPendingChanges();
        test::waitForCab (*p);
        juce::AudioBuffer<float> b (2, block), out (2, (int) in.size());
        juce::MidiBuffer midi;
        for (int k = 0; k < 40; ++k) { b.clear(); p->processBlock (b, midi); }      // settle (glides, cab crossfades)
        for (int at = 0; at < (int) in.size(); at += block)
        {
            const int n = juce::jmin (block, (int) in.size() - at);
            b.clear();
            b.copyFrom (0, 0, in.data() + at, n);
            p->processBlock (b, midi);
            for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, n);
        }
        const auto f = folder.getChildFile (juce::String (i).paddedLeft ('0', 2) + " " + all[(size_t) i].name + ".wav");
        f.deleteFile();
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f);
        if (auto w = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fs).withNumChannels (2).withBitsPerSample (24)))
            w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        const float top = juce::jmax (out.getMagnitude (0, 0, out.getNumSamples()), out.getMagnitude (1, 0, out.getNumSamples()));
        const float level = juce::jmax (out.getRMSLevel (0, 0, out.getNumSamples()), out.getRMSLevel (1, 0, out.getNumSamples()));
        say (all[(size_t) i].name + ": rms " + str (db (level)) + " dBFS, peak " + str (db (top)) + " dBFS");
        test::check (std::isfinite (level) && top < 1.0f, all[(size_t) i].name + " renders without clipping");
    }
});
