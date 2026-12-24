#include "Spring.h"
#include "ReverbTools.h"

namespace stg
{

namespace
{
    constexpr double kLengths[Spring::Design::lanes] { 0.0291, 0.0333, 0.0372, 0.0417 };       // one way (s)
    constexpr double kTops[Spring::Design::lanes] { 4300.0, 4050.0, 4500.0, 3900.0 };          // where a spring stops carrying (Hz)
    constexpr double kSharp = 1.8;                                                             // the allpasses' Q
    constexpr double kRight[Spring::Design::lanes] { 1.047, 0.961, 1.063, 0.953 }, kRightTop = 1.03;       // the right side's, times

    double lengthOf (size_t lane, bool right) noexcept { return kLengths[lane] * (right ? kRight[lane] : 1.0); }
    double topOf (size_t lane, bool right, double inside) noexcept { return juce::jmin (kTops[lane] * (right ? kRightTop : 1.0), 0.45 * inside); }
}

void Spring::Design::prepare (double fs, bool right)
{
    other = right;
    divide = juce::jmax (1, juce::roundToInt (fs / 23000.0));
    inside = fs / divide;
    for (size_t l = 0; l < (size_t) lanes; ++l)
    {
        const double w = std::tan (circuit::kPi * topOf (l, right, inside) / inside), n = 1.0 / (1.0 + w / kSharp + w * w);
        a1[l] = (float) (2.0 * (w * w - 1.0) * n);
        a2[l] = (float) ((1.0 - w / kSharp + w * w) * n);
        delay[l] = delayFor (l, 1.0);
        gain[l] = (float) std::pow (10.0, -3.0 * 2.0 * lengthOf (l, right) / decaySeconds);
        loss[l] = (float) circuit::onePoleGain (3600.0, inside);
    }
    gIn = circuit::onePoleGain (4600.0, fs);
    gLow = circuit::onePoleGain (320.0, fs);
    gOut = circuit::onePoleGain (5200.0, fs);
}

int Spring::Design::delayFor (size_t lane, double scale) const noexcept
{
    // the chain itself takes this long for the lows
    const double chain = stages * 2.0 / (kSharp * 2.0 * circuit::kPi * topOf (lane, other, inside));
    return juce::jlimit (1, kLine - 1, juce::roundToInt ((scale * lengthOf (lane, other) - 0.5 * chain) * inside));
}

double Spring::Design::roundAt (size_t lane, double hz) const noexcept
{
    const double top = std::tan (circuit::kPi * topOf (lane, other, inside) / inside), w = std::tan (circuit::kPi * hz / inside) / top;
    // the phase of an allpass is -2 atan (w / (Q (1 - w w))), in warped frequencies
    const double q = kSharp * (1.0 - w * w), slope = (kSharp * (1.0 + w * w)) / (q * q + w * w);
    const double warped = 0.5 * (1.0 + top * top * w * w) / (top * inside);
    return stages * 2.0 * slope * warped + 2.0 * delay[lane] / inside;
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

/** A spring's end while it moves: read between two samples, and from two places while it takes a new length. */
float Spring::moving (const Line& line, size_t lane, const Design& d, const Motion& m, float sway) const noexcept
{
    const auto read = [&line, lane, this] (float delay)
    {
        const int whole = (int) delay;
        const auto x = [&line, lane, whole, this] (int k) { return line[(size_t) ((at - whole - k) & (kLine - 1))][lane]; };
        return space::between (x (-1), x (0), x (1), x (2), delay - (float) whole);
    };
    const float y = read ((float) d.delay[lane] + sway);
    return (int) lane == m.lane ? y + m.fade * (read ((float) m.delay + sway) - y) : y;
}

double Spring::run (double x, const Design& d, const Motion* m) noexcept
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
        for (size_t l = 0; l < (size_t) lanes; ++l) v[l] = m != nullptr ? moving (there, l, d, *m, 0.0f) : there[(size_t) ((at - d.delay[l]) & (kLine - 1))][l];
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
            const float home = m != nullptr ? moving (back, l, d, *m, m->sway[l]) : back[(size_t) ((at - d.delay[l]) & (kLine - 1))][l];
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
