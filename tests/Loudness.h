#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <numeric>

/** How loud a sound is to an ear: ITU-R BS.1770 (K-weighted; 400 ms blocks every 100 ms; what is under -70 LUFS, and then what is
    10 LU under the rest, doesn't count), and its peak between the samples. For tests: takes a whole sound at once. */
namespace test
{
class Loudness
{
public:
    Loudness (const juce::AudioBuffer<float>& b, double sampleRate) : fs (sampleRate)
    {
        // the head's shelf and the low cut, for any sample rate (at 48 kHz the standard's own numbers)
        const double shelf = std::tan (pi * 1681.974450955533 / fs), q = 0.7071752369554196, vh = std::pow (10.0, 3.999843853973347 / 20.0), vb = std::pow (vh, 0.4996667741545416);
        const double a0 = 1.0 + shelf / q + shelf * shelf;
        const Filter first { { (vh + vb * shelf / q + shelf * shelf) / a0, 2.0 * (shelf * shelf - vh) / a0, (vh - vb * shelf / q + shelf * shelf) / a0 },
                             { 2.0 * (shelf * shelf - 1.0) / a0, (1.0 - shelf / q + shelf * shelf) / a0 } };
        const double cut = std::tan (pi * 38.13547087602444 / fs), cutQ = 0.5003270373238773, c0 = 1.0 + cut / cutQ + cut * cut;
        const Filter second { { 1.0, -2.0, 1.0 }, { 2.0 * (cut * cut - 1.0) / c0, (1.0 - cut / cutQ + cut * cut) / c0 } };

        sum.assign ((size_t) b.getNumSamples() + 1, 0.0);
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            Filter one = first, two = second;
            for (int i = 0; i < b.getNumSamples(); ++i) sum[(size_t) i + 1] += juce::square (two.next (one.next (b.getSample (c, i))));
        }
        for (size_t i = 1; i < sum.size(); ++i) sum[i] += sum[i - 1];
    }

    /** From one time to another (seconds), nothing left out: LUFS. */
    float between (double from, double to) const { return (float) lufs (power (from, to)); }

    /** The integrated loudness from one time to another. */
    float integrated (double from = 0.0, double to = 1.0e9) const
    {
        std::vector<double> blocks;
        for (double at = from; at + 0.4 <= juce::jmin (to, length()) + 1.0e-9; at += 0.1)
            if (const double p = power (at, at + 0.4); lufs (p) > -70.0) blocks.push_back (p);
        const double gate = lufs (mean (blocks)) - 10.0;
        blocks.erase (std::remove_if (blocks.begin(), blocks.end(), [&] (double p) { return lufs (p) <= gate; }), blocks.end());
        return (float) lufs (mean (blocks));
    }

    double length() const { return (double) (sum.size() - 1) / fs; }

    /** The largest value of the wave between the samples too (four times oversampled), dBFS. */
    static float truePeakDb (const juce::AudioBuffer<float>& b)
    {
        constexpr int taps = 16;
        std::array<std::array<float, taps>, 4> h;
        for (int p = 0; p < 4; ++p)
            for (int k = 0; k < taps; ++k)
            {
                const double t = k - (taps / 2 - 1) - 0.25 * p, w = std::cos (0.5 * pi * t / (0.5 * taps + 0.1));
                h[(size_t) p][(size_t) k] = (float) (std::abs (t) < 1.0e-9 ? 1.0 : std::sin (pi * t) / (pi * t) * w * w);
            }
        float top = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            const float* x = b.getReadPointer (c);
            for (int i = 0; i + taps <= b.getNumSamples(); ++i)
                for (auto& phase : h)
                {
                    float v = 0.0f;
                    for (int k = 0; k < taps; ++k) v += phase[(size_t) k] * x[i + k];
                    top = juce::jmax (top, std::abs (v));
                }
        }
        return juce::Decibels::gainToDecibels (top, -200.0f);
    }

private:
    static constexpr double pi = juce::MathConstants<double>::pi;
    struct Filter
    {
        std::array<double, 3> b;
        std::array<double, 2> a;
        double s1 = 0.0, s2 = 0.0;
        double next (double x)
        {
            const double y = b[0] * x + s1;
            s1 = b[1] * x - a[0] * y + s2;
            s2 = b[2] * x - a[1] * y;
            return y;
        }
    };
    double fs;
    std::vector<double> sum;                                                // of the weighted squares, both channels

    static double lufs (double power) { return -0.691 + 10.0 * std::log10 (power + 1.0e-20); }
    static double mean (const std::vector<double>& v) { return v.empty() ? 0.0 : std::accumulate (v.begin(), v.end(), 0.0) / (double) v.size(); }
    double power (double from, double to) const
    {
        const auto a = (size_t) juce::jlimit (0.0, (double) sum.size() - 1.0, from * fs), e = (size_t) juce::jlimit (0.0, (double) sum.size() - 1.0, to * fs);
        return e > a ? (sum[e] - sum[a]) / (double) (e - a) : 0.0;
    }
};
}
