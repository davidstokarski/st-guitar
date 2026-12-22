#include "Spring.h"

namespace stg
{

namespace
{
    constexpr double kLengths[Spring::Design::lanes] { 0.0291, 0.0333, 0.0372, 0.0417 };       // one way (s)
    constexpr double kTops[Spring::Design::lanes] { 4300.0, 4050.0, 4500.0, 3900.0 };          // where a spring stops carrying (Hz)
    constexpr double kSharp = 1.8, kDecay = 2.3;                                               // the allpasses' Q; seconds to -60 dB
}

void Spring::Design::prepare (double fs)
{
    divide = juce::jmax (1, juce::roundToInt (fs / 23000.0));
    const double inside = fs / divide;
    for (size_t l = 0; l < (size_t) lanes; ++l)
    {
        const double w = std::tan (circuit::kPi * kTops[l] / inside), n = 1.0 / (1.0 + w / kSharp + w * w);
        a1[l] = (float) (2.0 * (w * w - 1.0) * n);
        a2[l] = (float) ((1.0 - w / kSharp + w * w) * n);
        // the chain itself takes this long for the lows
        const double chain = stages * 2.0 / (kSharp * 2.0 * circuit::kPi * kTops[l]);
        delay[l] = juce::jlimit (1, kLine - 1, juce::roundToInt ((kLengths[l] - 0.5 * chain) * inside));
        gain[l] = (float) std::pow (10.0, -3.0 * 2.0 * kLengths[l] / kDecay);
        loss[l] = (float) circuit::onePoleGain (3600.0, inside);
    }
    gIn = circuit::onePoleGain (4600.0, fs);
    gLow = circuit::onePoleGain (320.0, fs);
    gOut = circuit::onePoleGain (5200.0, fs);
}

void Spring::reset() noexcept
{
    in = out = {};
    for (auto* a : { &s1, &s2 }) for (auto& l : *a) l = {};
    for (auto* a : { &there, &back }) for (auto& l : *a) l = {};
    dull = {};
    at = phase = 0;
    quiet = 1 << 20;
    last = next = 0.0;
}

double Spring::run (double x, const Design& d) noexcept
{
    // the driver leaves the lows out, the springs the top
    x = in[0].hp (x, d.gLow);
    for (size_t i = 1; i < in.size(); ++i) x = in[i].lp (x, d.gIn);
    if (++phase >= d.divide)
    {
        phase = 0;
        constexpr int lanes = Design::lanes;
        Lane v;
        const auto now = (size_t) at;
        const float drive = std::abs (x) < 1.0e-12 ? 0.0f : (float) x;
        for (int l = 0; l < lanes; ++l) v[(size_t) l] = there[(size_t) ((at - d.delay[(size_t) l]) & (kLine - 1))][(size_t) l];
        for (int k = 0; k < Design::stages; ++k)
        {
            auto& p = s1[(size_t) k];
            auto& q = s2[(size_t) k];
            for (size_t l = 0; l < (size_t) lanes; ++l)
            {
                const float y = d.a2[l] * v[l] + p[l];
                p[l] = d.a1[l] * (v[l] - y) + q[l];
                q[l] = v[l] - d.a2[l] * y;
                v[l] = y;
            }
        }
        float sum = 0.0f, most = 0.0f;
        for (size_t l = 0; l < (size_t) lanes; ++l)
        {
            sum += (l % 2 == 0 ? 1.0f : -1.0f) * v[l];
            most = juce::jmax (most, std::abs (v[l]));
            const float step = (v[l] - dull[l]) * d.loss[l], y = step + dull[l];
            dull[l] = y + step;
            // back to the other end and in again
            const float home = back[(size_t) ((at - d.delay[l]) & (kLine - 1))][l];
            back[now][l] = d.gain[l] * y;
            there[now][l] = drive + home;
        }
        at = (at + 1) & (kLine - 1);
        quiet = most > 1.0e-7f || ! juce::exactlyEqual (drive, 0.0f) ? 0 : juce::jmin (quiet + 1, 1 << 20);
        if (most < 1.0e-20f)
        {
            for (auto* a : { &s1, &s2 }) for (auto& row : *a) for (auto& z : row) if (std::abs (z) < 1.0e-20f) z = 0.0f;
            for (auto& z : dull) if (std::abs (z) < 1.0e-20f) z = 0.0f;
        }
        last = next;
        next = 0.5 * sum;
    }
    double y = last + (next - last) * (double) phase / d.divide;
    for (size_t i = 0; i < 4; ++i) y = out[i].lp (y, d.gOut);
    return y;
}

} // namespace stg
