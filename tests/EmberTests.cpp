#include "Harness.h"
#include "Guitar.h"
#include <dsp/Drive.h>
#include <dsp/SoftDrive.h>

using namespace stg;

// The Ember pedal: its response against the circuit's own equations, its diodes, how it breaks up and follows the hand, and what
// sets it apart from the Drive.
namespace
{
    using Samples = std::vector<float>;
    using C = std::complex<double>;
    constexpr double pi = juce::MathConstants<double>::pi;
    juce::String str (double v, int places = 1) { return juce::String (v, places); }
    void measured (bool ok, const juce::String& what) { if (ok) std::cout << "    " << what << std::endl; test::check (ok, what); }
    double db (double v) { return 20.0 * std::log10 (std::max (1.0e-12, v)); }

    template <typename Pedal, typename Params>
    Samples run (const Samples& in, const Params& p, double fs)
    {
        Pedal pedal;
        pedal.prepare (fs, 64);
        Samples a = in, b = in;
        for (size_t s = 0; s < a.size(); s += 64)
        {
            float* x[2] { a.data() + s, b.data() + s };
            pedal.process (x, (int) std::min<size_t> (64, a.size() - s), p);
        }
        return a;
    }
    Samples sine (double fs, double hz, double peak, double seconds = 0.5)
    {
        Samples x ((size_t) (fs * seconds));
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (peak * std::sin (2.0 * pi * hz * (double) i / fs));
        return x;
    }
    /** One frequency in the second half (peak, dB; a steep window, so that neighbours 100 dB up don't leak in). */
    double tone (const Samples& y, double fs, double hz)
    {
        const size_t from = y.size() / 2, n = y.size() - from;
        C sum;
        double w = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double t = 2.0 * pi * (double) i / (double) n, win = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2.0 * t) - 0.01168 * std::cos (3.0 * t);
            sum += win * (double) y[from + i] * std::polar (1.0, -2.0 * pi * hz * (double) i / fs);
            w += win;
        }
        return db (2.0 * std::abs (sum) / w);
    }
    double dirt (const Samples& y, double fs, double hz)
    {
        double sum = 0.0;
        for (int h = 2; h < 16; ++h) sum += std::pow (10.0, 0.1 * tone (y, fs, hz * h));
        return 10.0 * std::log10 (sum) - tone (y, fs, hz);
    }
    double level (const Samples& y, double fs, double from) { double sum = 0.0; size_t n = 0; for (size_t i = (size_t) (from * fs); i < y.size(); ++i, ++n) sum += (double) y[i] * y[i]; return 10.0 * std::log10 (sum / (double) n + 1.0e-20); }

    /** The circuit below its diodes' knee, from the parts on its schematic (dB). */
    double circuitDb (double hz, double gain, double toneKnob, double volume)
    {
        const C s (0.0, 2.0 * pi * hz);
        auto beside = [] (C a, C b) { return a * b / (a + b); };
        const C leg = beside (4.7e3, 3.3e3 + 1.0 / (s * 10.0e-9)) + 1.0 / (s * 10.0e-9);
        const C first = 1.0 + beside (200.0 + 1.0e4 * gain, 1.0 / (s * 47.0e-12)) / leg;
        const C second = beside (220.0e3, 6.8e3 + 0.049 / 4.0e-9) / (200.0 + 1.0e4 * (10.0 - gain) + 9.4e3 + 2.0 / (s * 220.0e-9));
        // the tone network: the wiper hangs on three branches
        const C top = 1.0e3 + 2.5e3 * (10.0 - toneKnob), bottom = 200.0 + 2.5e3 * toneKnob + 1.0 / (s * 10.0e-9), out = beside (1.0 / (s * 10.0e-9), 100.0e3), side = 6.8e3 + out;
        const C below = beside (bottom, side), through = below / (top + below) * out / side;
        const C blocks = s / (s + 2.0 * pi * 16.0) * s / (s + 2.0 * pi * 10.0);
        return db (std::abs (first * second * through * blocks) * 4.0 * circuit::audioTaper (0.1 * volume));
    }
}

static test::Suite circuitry ("ember: below its diodes it answers as the circuit does", []
{
    const double fs = 96000.0;
    double worst = 0.0;
    juce::String where;
    for (float gain : { 0.0f, 5.0f, 10.0f })
        for (float knob : { 0.0f, 5.0f, 10.0f })
        {
            SoftParams p;
            p.gain = gain;
            p.tone = knob;
            juce::String line;
            for (double hz : { 60.0, 120.0, 400.0, 1000.0, 3000.0, 8000.0 })
            {
                const double got = tone (run<SoftDrive> (sine (fs, hz, 1.0e-5), p, fs), fs, hz) + 100.0;
                line << " " << str (got);
                const double off = got - circuitDb (hz, gain, knob, 5.0);
                if (std::abs (off) > std::abs (worst)) { worst = off; where = "Gain " + str (gain) + ", Tone " + str (knob) + ", " + str (hz, 0) + " Hz"; }
            }
            std::cout << "    Gain " << gain << ", Tone " << knob << ", 60 Hz .. 8 kHz:" << line << " dB" << std::endl;
        }
    measured (std::abs (worst) < 0.5, "at most " + str (worst, 2) + " dB off the parts' own equations (" + where + ")");

    // the diodes: the current through 220k and through 6.8k + the two of them adds up again
    SoftDrive pedal;
    pedal.prepare (fs, 64);
    double off = 0.0;
    for (double microamps : { 0.2, 1.0, 3.0, 8.0, 25.0, 31.0, 80.0, 200.0 })
    {
        const double v = pedal.diodeStage (microamps);
        double lo = 0.0, hi = microamps * 1.0e-6;
        for (int k = 0; k < 60; ++k) { const double i = 0.5 * (lo + hi); (6.8e3 * i + 2.0 * 0.049 * std::asinh (i / 8.0e-9) < v ? lo : hi) = i; }
        off = std::max (off, std::abs ((v / 220.0e3 + lo) * 1.0e6 / microamps - 1.0));
    }
    measured (off < 0.01, "the diodes' curve: within " + str (100.0 * off, 2) + " %");
});

static test::Suite touch ("ember: little gain, soft corners, and it follows the hand", []
{
    const double fs = 96000.0;
    SoftParams p;
    std::array<std::array<double, 3>, 3> d {};
    const std::array<float, 3> gains { 1.0f, 4.0f, 10.0f };
    const std::array<double, 3> peaks { 0.01, 0.1, 0.5 };
    for (size_t g = 0; g < 3; ++g)
    {
        p.gain = gains[g];
        juce::String line;
        for (size_t k = 0; k < 3; ++k) { d[g][k] = dirt (run<SoftDrive> (sine (fs, 330.0, peaks[k]), p, fs), fs, 330.0); line << " " << str (d[g][k]); }
        std::cout << "    Gain " << gains[g] << ", 330 Hz at -40, -20, -6 dBFS: harmonics" << line << " dB" << std::endl;
    }
    measured (d[0][0] < -50.0 && d[1][0] < d[1][1] - 6.0 && d[2][1] > -20.0, "clean when played softly, broken up when hit");

    // past the knee it goes on growing: the resistor in front of the diodes
    const auto rise = [&] (auto play) { return tone (play (0.5), fs, 330.0) - tone (play (0.1), fs, 330.0); };
    p = {};
    p.gain = 7.0f;
    DriveParams q;
    q.drive = 7.0f;
    const double soft = rise ([&] (double peak) { return run<SoftDrive> (sine (fs, 330.0, peak), p, fs); });
    measured (soft > 3.0 && soft < 12.0, "14 dB harder comes out " + str (soft) + " dB louder at Gain 7");

    // against the Drive: no hump, the lows stay
    p.gain = 7.0f; p.tone = 5.0f;
    const auto lows = [&] (auto play) { return tone (play (100.0), fs, 100.0) - tone (play (1000.0), fs, 1000.0); };
    const double ember = lows ([&] (double hz) { return run<SoftDrive> (sine (fs, hz, 0.1), p, fs); });
    const double drive = lows ([&] (double hz) { return run<Drive> (sine (fs, hz, 0.1), q, fs); });
    const double emberTop = tone (run<SoftDrive> (sine (fs, 5000.0, 0.02), p, fs), fs, 5000.0) - tone (run<SoftDrive> (sine (fs, 1000.0, 0.02), p, fs), fs, 1000.0);
    const double driveTop = tone (run<Drive> (sine (fs, 5000.0, 0.02), q, fs), fs, 5000.0) - tone (run<Drive> (sine (fs, 1000.0, 0.02), q, fs), fs, 1000.0);
    std::cout << "    against 1 kHz: 100 Hz " << str (ember) << " dB (the Drive " << str (drive) << "), 5 kHz " << str (emberTop) << " dB (the Drive " << str (driveTop) << ")" << std::endl;
    measured (ember > drive + 1.0 && emberTop > driveTop + 1.0, "wider than the Drive at both ends");
});

static test::Suite levels ("ember: about unity at its defaults, the same at every rate, nothing folds back", []
{
    TestGuitar g;
    juce::AudioBuffer<float> b (2, 48000 * 4);
    g.render (b, 48000.0);
    const Samples in (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    const double up = level (run<SoftDrive> (in, SoftParams {}, 48000.0), 48000.0, 0.5) - level (in, 48000.0, 0.5);
    measured (std::abs (up) < 1.5, "Gain 4, Tone 5, Volume 5: the test guitar comes out " + str (up, 2) + " dB");
    SoftParams p;
    p.volume = 10.0f;
    const double most = level (run<SoftDrive> (in, p, 48000.0), 48000.0, 0.5) - level (in, 48000.0, 0.5);
    measured (most > 9.0, "Volume 10 pushes the amp by " + str (most) + " dB");

    p = {};
    p.gain = 8.0f;
    double apart = 0.0;
    for (double hz : { 110.0, 1000.0, 6000.0 })
    {
        const double want = tone (run<SoftDrive> (sine (192000.0, hz, 0.2), p, 192000.0), 192000.0, hz);
        for (double fs : { 44100.0, 48000.0, 96000.0, 384000.0 }) apart = std::max (apart, std::abs (tone (run<SoftDrive> (sine (fs, hz, 0.2), p, fs), fs, hz) - want));
    }
    measured (apart < 0.4, "44.1 to 384 kHz: within " + str (apart, 2) + " dB of 192 kHz");

    p.gain = 10.0f;
    p.tone = 10.0f;
    const double fs = 96000.0, hz = 4990.0;
    const auto y = run<SoftDrive> (sine (fs, hz, 0.5, 1.0), p, fs);
    const double own = tone (y, fs, hz);
    double alias = -200.0;
    // where the harmonics land that go over the pedal's own rate (192 kHz) and the engine's
    for (int fold = 1; fold <= 4; ++fold)
        for (int h = 2; h < 90; ++h)
            if (const double f = std::abs (fold * fs - h * hz); f > 30.0 && f < 20000.0 && std::abs (f - hz * std::round (f / hz)) > 30.0) alias = std::max (alias, tone (y, fs, f) - own);
    measured (alias < -60.0, "5 kHz pushed hard at Gain 10: strongest alias " + str (alias) + " dB");
});
