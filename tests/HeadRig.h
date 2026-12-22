#pragma once
#include "Harness.h"
#include "Guitar.h"
#include <dsp/Engine.h>

/** What the tests of the newer heads share: a head by itself, sounds to play through it, and what to measure in them. */
namespace stg::headrig
{
constexpr double kTwoPi = 6.283185307179586;
using Samples = std::vector<float>;

inline juce::String str (float v, int digits = 1) { return juce::String (v, digits); }
inline void measured (bool ok, const juce::String& what)
{
    std::cout << "    " << what << std::endl;
    test::check (ok, what);
}
inline float db (double g) { return (float) (20.0 * std::log10 (juce::jmax (1.0e-12, g))); }

template <typename Head>
struct Rig
{
    Head head;
    AmpParams p;
    explicit Rig (double fs, AmpModel m = AmpModel::reaper) { p.model = m; head.prepare (fs, kMaxChunk); }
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

inline Samples guitar (double fs, double seconds, float gain = 1.0f)
{
    TestGuitar g;
    juce::AudioBuffer<float> b (1, (int) (fs * seconds));
    g.render (b, fs);
    Samples v (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
    for (auto& x : v) x *= gain;
    return v;
}
inline Samples sine (double fs, double hz, float level, double seconds)
{
    Samples v ((size_t) (fs * seconds));
    for (size_t i = 0; i < v.size(); ++i) v[i] = level * (float) std::sin (kTwoPi * hz * (double) i / fs);
    return v;
}
inline float peak (const Samples& v, size_t from = 0)
{
    float p = 0.0f;
    for (size_t i = from; i < v.size(); ++i) p = juce::jmax (p, std::abs (v[i]));
    return p;
}
inline float rms (const Samples& v, size_t from = 0)
{
    double s = 0.0;
    for (size_t i = from; i < v.size(); ++i) s += (double) v[i] * v[i];
    return (float) std::sqrt (s / (double) juce::jmax ((size_t) 1, v.size() - from));
}
/** The level of one frequency (Hann window). */
inline float tone (const Samples& v, double fs, double hz, size_t from)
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
inline bool sound (const Samples& v)
{
    return std::all_of (v.begin(), v.end(), [] (float x) { return std::isfinite (x) && (x == 0.0f || std::abs (x) >= std::numeric_limits<float>::min()); });
}

} // namespace stg::headrig
