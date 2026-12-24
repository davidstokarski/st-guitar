#pragma once
#include <cmath>
#include <complex>
#include <functional>
#include <random>
#include <vector>

// Plucked strings for the tuner, with the truth beside them: stiff partials that decay by themselves, a pick's noise, a string
// that starts sharp and settles, two directions of swing that beat, hum, hiss, and other strings that ring along.
namespace tunersound
{
constexpr double pi = 3.14159265358979323846;

struct StringSpec
{
    const char* name;
    double hz, stiffness, t60;         // the first partial's nominal frequency, B, seconds the first partial takes to fall 60 dB
};
// B of the six strings of an ordinary set for electric guitar as measured (Zollner 2007); the lower ones extrapolated (thicker cores)
inline const StringSpec strings[] {
    { "B0", 30.868, 2.6e-4, 7.0 },  { "E1", 41.203, 2.2e-4, 7.0 },  { "F#1", 46.249, 2.0e-4, 7.0 }, { "A1", 55.0, 1.8e-4, 7.0 },   { "B1", 61.735, 1.6e-4, 7.0 },
    { "D2", 73.416, 1.2e-4, 7.0 },  { "E2", 82.407, 1.1e-4, 7.0 },  { "A2", 110.0, 6.5e-5, 6.5 },   { "D3", 146.832, 4.5e-5, 6.0 }, { "G3", 195.998, 8.4e-5, 5.5 },
    { "B3", 246.942, 2.9e-5, 5.0 }, { "E4", 329.628, 1.1e-5, 4.5 }, { "E5", 659.255, 4.4e-5, 3.0 }, { "B5", 987.767, 6.0e-5, 2.5 }, { "E6", 1318.51, 8.0e-5, 2.0 } };
constexpr int numStrings = 15;
inline int byName (const char* n) { for (int i = 0; i < numStrings; ++i) if (std::string (strings[i].name) == n) return i; return 6; }

struct Pluck
{
    double at = 0.5, cents = 0.0, level = 0.2;    // seconds, off the nominal pitch, peak-ish amplitude
    double glide = 0.0;                           // cents sharp at the pick; settles with the string's energy (twice as fast as its level)
    double swing = 0.0;                           // cents between its two directions of swing (they beat); 0 = one only
    double vibrato = 0.0, vibratoHz = 5.5;        // cents either way, from 0.4 s after the pick
    double bend = 0.0;                            // cents a second: a tuning peg being turned, from 0.6 s after the pick
    double pluckAt = 0.17, pickupAt = 0.10;       // along the string
    double noise = 0.35;                          // the pick's own noise
    double until = 1.0e9;                         // it is stopped here
    double first = 1.0;                           // its first partial, times this (thin low end)
    int harmonic = 1;                             // 2 = touched over the 12th fret: every other partial 36 dB down
};

struct Sound
{
    double rate = 48000.0;
    std::vector<float> x;
    std::mt19937 rng { 17 };
    Sound (double r, double seconds) : rate (r), x ((size_t) (r * seconds), 0.0f) {}

    /** The first partial's frequency at time t after the pick. */
    static double truth (const StringSpec& s, const Pluck& p, double t)
    {
        const double settle = 6.9078 / s.t60 * 2.0 + 1.2;         // the energy goes faster at first: the upper partials take it along
        double c = p.cents + p.glide * std::exp (-settle * t);
        if (p.vibrato != 0.0 && t > 0.4) c += p.vibrato * std::sin (2.0 * pi * p.vibratoHz * (t - 0.4));
        if (p.bend != 0.0 && t > 0.6) c += p.bend * (t - 0.6);
        return s.hz * std::exp2 (c / 1200.0);
    }

    void pluck (const StringSpec& s, const Pluck& p)
    {
        std::uniform_real_distribution<double> u (0.0, 1.0);
        const auto start = (size_t) (p.at * rate), stop = std::min (x.size(), (size_t) std::min (p.until * rate, 1.0e12));
        const size_t length = stop > start ? stop - start : 0, fade = (size_t) (0.004 * rate);
        std::vector<double> turns (length);                       // the first partial's phase, in turns
        double phase = 0.0;
        for (size_t i = 0; i < length; ++i) { turns[i] = phase; phase += truth (s, p, (double) i / rate) / rate; }
        double sum = 0.0;
        std::vector<double> amp (64, 0.0);
        for (int n = 1; n < 64; ++n)
        {
            // a plucked string through a magnetic pickup (it hears speed): 1/n, where it is plucked, where the pickup is
            double a = std::sin (n * pi * p.pluckAt) / n * std::sin (n * pi * p.pickupAt) / std::pow (1.0 + std::pow (n * s.hz / 3500.0, 2.0), 0.7);
            if (n == 1) a *= p.first;
            if (n % p.harmonic != 0) a *= 0.016;
            amp[(size_t) n] = a;
            sum += std::abs (a);
        }
        for (int n = 1; n < 64; ++n)
        {
            const double r = n * std::sqrt ((1.0 + s.stiffness * n * n) / (1.0 + s.stiffness)), f = s.hz * r;
            if (f > std::min (9000.0, 0.45 * rate)) break;
            const double a = p.level * amp[(size_t) n] / sum * 1.6, t60 = s.t60 / (1.0 + std::pow (f / 1400.0, 1.1));
            const double fall = std::exp (-6.9078 / (t60 * rate)), fall2 = std::exp (-6.9078 / (0.55 * t60 * rate));
            const double start1 = u (rng) * 0.1, start2 = u (rng) * 0.1;
            double e1 = p.swing != 0.0 ? 0.65 * a : a, e2 = p.swing != 0.0 ? 0.35 * a : 0.0;
            const double off = std::exp2 (p.swing / 1200.0);
            for (size_t i = 0; i < length; ++i)
            {
                const double t = (double) i / rate, in = std::min (1.0, t / 0.001), out = std::min (1.0, (double) (length - i) / (double) fade);
                double v = e1 * std::sin (2.0 * pi * (turns[i] * r + start1));
                if (e2 > 1.0e-9) v += e2 * std::sin (2.0 * pi * (turns[i] * r * off + start2));
                x[start + i] += (float) (v * in * out);
                e1 *= fall;
                e2 *= fall2;
                if (e1 < 1.0e-8) break;
            }
        }
        // the pick: a few milliseconds of noise
        std::normal_distribution<double> g (0.0, 1.0);
        double lp = 0.0;
        for (size_t i = 0; i < (size_t) (0.015 * rate) && start + i < x.size(); ++i)
        {
            lp += 0.5 * (g (rng) - lp);
            x[start + i] += (float) (p.noise * p.level * 0.5 * lp * std::exp (-(double) i / (0.003 * rate)));
        }
    }

    /** The other open strings (of `hz`) hum along quietly: they come up slowly and stay. */
    void sympathy (const std::vector<double>& hz, double at, double level)
    {
        std::uniform_real_distribution<double> u (0.0, 1.0);
        const auto start = (size_t) (at * rate);
        for (double f0 : hz)
            for (int n = 1; n <= 6; ++n)
            {
                const double f = f0 * n * (1.0 + 3.0e-5 * n * n), a = level / n, ph = u (rng);
                for (size_t i = start; i < x.size(); ++i)
                {
                    const double t = (double) (i - start) / rate;
                    x[i] += (float) (a * (1.0 - std::exp (-t / 0.08)) * std::exp (-t * 1.2) * std::sin (2.0 * pi * (f * t + ph)));
                }
            }
    }

    /** Mains hum with its buzz; `level` is the peak of its first partial. */
    void hum (double hz, double level)
    {
        static constexpr double shape[] { 1.0, 0.35, 0.6, 0.12, 0.45, 0.08, 0.35, 0.06, 0.25, 0.04, 0.18, 0.0, 0.12 };
        for (int n = 1; n <= 13; ++n)
            for (size_t i = 0; i < x.size(); ++i) x[i] += (float) (level * shape[n - 1] * std::sin (2.0 * pi * (hz * n * (double) i / rate + 0.13 * n * n)));
    }

    void hiss (double level)
    {
        std::normal_distribution<double> g (0.0, level);
        for (auto& v : x) v += (float) g (rng);
    }
};
} // namespace tunersound
