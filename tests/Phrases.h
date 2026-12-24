#pragma once
#include <juce_audio_basics/juce_audio_basics.h>

/** A guitar that plays what the strumming one of Guitar.h doesn't: single notes, power chords, palm mutes, strings the hand
    stops, and a chord left to ring until it is gone. Every string is a row of slightly stretched partials, each dying at its own
    speed and, as a real string does, in two directions a hair apart, so a held chord wavers like one. Seeded, the same at every
    sample rate. */
namespace test
{
class Phrase
{
public:
    static constexpr double forever = 1000.0;

    Phrase (double sampleRate, double seconds, int seed = 3) : fs (sampleRate), x ((size_t) (sampleRate * seconds), 0.0f), rng (seed) {}

    /** `strength` 0..1 also makes it brighter; `length`: when the hand stops the string (seconds). */
    void pluck (double at, double midi, double strength = 1.0, double length = forever, bool muted = false)
    {
        const double hz = 440.0 * std::exp2 ((midi - 69.0) / 12.0), picked = 0.13 + 0.02 * (rng.nextDouble() - 0.5);
        const auto from = (size_t) juce::jmax (0.0, at * fs);
        const auto to = (size_t) juce::jmin ((double) x.size(), (at + length + 0.03) * fs), hand = (size_t) juce::jmin ((double) x.size(), (at + length) * fs);
        for (int k = 1; k < 90; ++k)
        {
            const double f = hz * k * std::sqrt (1.0 + 7.0e-5 * k * k);
            if (f > juce::jmin (12000.0, 0.45 * fs)) break;
            const double level = strength * std::sin (pi * k * picked) * std::sin (pi * k * 0.1) / k / (1.0 + juce::square (f / (2000.0 + 4500.0 * strength)));
            double t60 = 7.0 * std::pow (110.0 / hz, 0.35) / (1.0 + std::pow (f / 2200.0, 1.3));
            if (muted) t60 = 1.0 / (1.0 / t60 + (1.0 + f / 500.0) / 0.22);
            const double phase = 0.5 * (rng.nextDouble() - 0.5);
            ring (from, hand, to, f, t60, 0.7 * level, phase);
            ring (from, hand, to, f * 1.0007, 0.55 * t60, 0.3 * level, phase);
        }
        // the pick itself
        const int click = (int) (0.004 * fs);
        for (int i = 0; i < click && from + (size_t) i < x.size(); ++i)
            x[from + (size_t) i] += (float) (strength * (muted ? 0.06 : 0.04) * (2.0 * rng.nextDouble() - 1.0) * juce::square (std::sin (pi * i / click)));
    }

    void strum (double at, const std::vector<int>& notes, double length = forever, double strength = 1.0, bool up = false, bool muted = false)
    {
        const double apart = notes.size() > 3 ? 0.007 : 0.002;
        for (size_t i = 0; i < notes.size(); ++i)
            pluck (at + (double) i * apart, notes[up ? notes.size() - 1 - i : i], strength * (i == 0 ? 1.0 : 0.85), length - (double) i * apart, muted);
    }

    /** What the cable carries: the loudest sample at `peakDb`, over a pickup's hum and hiss (RMS, dBFS; the hum of single coils is
        about -72, of a humbucker -84). */
    std::vector<float> played (double peakDb, double humDb = -84.0, double hissDb = -98.0) const
    {
        auto y = x;
        // the pickup and its cable: a resonance at 3.2 kHz, nothing much above it
        const auto c = juce::IIRCoefficients::makeLowPass (fs, 3200.0, 1.6);
        juce::IIRFilter pickup;
        pickup.setCoefficients (c);
        pickup.processSamples (y.data(), (int) y.size());
        float top = 1.0e-9f;
        for (auto v : y) top = juce::jmax (top, std::abs (v));
        const auto gain = (float) (std::pow (10.0, peakDb / 20.0) / top);
        const auto noise = hum (humDb, hissDb);
        for (size_t i = 0; i < y.size(); ++i) y[i] = y[i] * gain + noise[i];
        return y;
    }

    std::vector<float> hum (double humDb, double hissDb) const
    {
        std::vector<float> y (x.size());
        juce::Random r (5);
        const double a = std::pow (10.0, humDb / 20.0), b = std::pow (10.0, hissDb / 20.0) * std::sqrt (fs / 48000.0) * std::sqrt (3.0);
        std::array<float, 4096> table;                                      // one turn of 50 Hz with the buzz of a room on it
        double power = 0.0;
        for (size_t i = 0; i < table.size(); ++i)
        {
            double v = 0.0;
            for (int k = 1; k < 40; ++k) v += (k == 1 ? 1.0 : k % 2 == 1 ? 0.5 : 0.25) / std::pow (k, 0.75) * std::sin (2.0 * pi * k * (double) i / (double) table.size() + 1.7 * k * k);
            table[i] = (float) v;
            power += v * v / (double) table.size();
        }
        for (size_t i = 0; i < y.size(); ++i)
        {
            const double turn = std::fmod (50.0 * (double) i / fs, 1.0) * (double) table.size();
            const auto at = (size_t) turn;
            const double v = table[at] + (turn - (double) at) * (table[(at + 1) % table.size()] - table[at]);
            y[i] = (float) (a * v / std::sqrt (power) + b * (2.0 * r.nextDouble() - 1.0));
        }
        return y;
    }

private:
    static constexpr double pi = juce::MathConstants<double>::pi;
    double fs;
    std::vector<float> x;
    juce::Random rng;

    void ring (size_t from, size_t hand, size_t to, double hz, double t60, double level, double phase)
    {
        const double fall = std::pow (0.001, 1.0 / (t60 * fs)), stop = std::pow (0.001, 1.0 / (0.012 * fs)), w = 2.0 * pi * hz / fs;
        const double in = 1.0 / (0.0012 * fs);
        double re = level * std::sin (phase), im = -level * std::cos (phase), c = fall * std::cos (w), s = fall * std::sin (w);
        for (size_t i = from; i < to; ++i)
        {
            if (i == hand) { c *= stop; s *= stop; }
            x[i] += (float) (re * juce::jmin (1.0, (double) (i - from) * in));
            const double next = re * c - im * s;
            im = re * s + im * c;
            re = next;
            if (((i - from) & 1023) == 0 && re * re + im * im < 1.0e-13) break;
        }
    }
};

inline const std::vector<int> openE { 40, 47, 52, 56, 59, 64 }, openA { 45, 52, 57, 61, 64 }, openAm { 45, 52, 57, 60, 64 }, openD { 50, 57, 62, 66 },
                              openG { 43, 47, 50, 55, 59, 67 }, powerE { 40, 47, 52 }, powerG { 43, 50, 55 }, powerA { 45, 52, 57 };
}
