#include "OctaveUp.h"

namespace stg
{

namespace
{
    constexpr double kReachMs = 25.0;                    // how far back a head may start to fit: two periods of a low E
}

void OctaveUp::prepare (double sampleRate, double hopMs)
{
    hop = juce::jmax (2 * kStep * kSteps, kStep * juce::roundToInt (hopMs * 0.001 * sampleRate / kStep));
    every = juce::jmax (1, juce::roundToInt (sampleRate / 8000.0));
    points = hop / every;
    margin = kStep * kSteps + 4 * every + 8;
    const int reach = juce::jmax (4, juce::roundToInt (kReachMs * 0.001 * sampleRate / every));
    const int size = juce::nextPowerOfTwo (3 * hop + margin + (reach + 2) * every + 2 * kMaxChunk);
    line.assign ((size_t) size, 0.0f);
    mask = size - 1;
    const int slowSize = juce::nextPowerOfTwo (size / every + 2);
    slow.assign ((size_t) slowSize, 0.0f);
    slowMask = slowSize - 1;
    rise.resize ((size_t) hop);
    for (int i = 0; i < hop; ++i) rise[(size_t) i] = (float) juce::square (std::sin (st::dsp::kPi * 0.5 * i / hop));
    ahead.assign ((size_t) points, 0.0f);
    match.assign ((size_t) reach, 0.0f);
    around.assign ((size_t) (2 * points + reach), 0.0f);
    reset();
}

void OctaveUp::reset() noexcept
{
    written = 0;
    start = -(int64_t) (3 * hop + margin);
    count = 0;
    sum = 0.0f;
    alike = 1.0f;
    opening = closing = {};
}

inline float OctaveUp::sampleAt (const Head& h) const noexcept
{
    if (h.at < 1) return 0.0f;                           // from before the reset
    const auto at = [this, &h] (int k) { return line[(size_t) ((h.at + k) & mask)]; };
    return h.tap[0] * at (-1) + h.tap[1] * at (0) + h.tap[2] * at (1) + h.tap[3] * at (2);
}

void OctaveUp::read (float* out, int n) noexcept
{
    for (int done = 0; done < n;)
    {
        if (count % kStep == 0)
        {
            const int step = (count - hop) / kStep + kSteps;
            if (count == 0) startHead();
            if (step == 0) prepareLook();
            if (step >= 0) look (step);
        }
        const int m = juce::jmin (n - done, kStep - count % kStep);
        for (int i = 0; i < m; ++i)
        {
            const float u = rise[(size_t) (count + i)], v = 1.0f - u;
            const float x = u * (opening.plays ? sampleAt (opening) : 0.0f) + v * (closing.plays ? sampleAt (closing) : 0.0f);
            out[done + i] = x / std::sqrt (u * u + v * v + 2.0f * alike * u * v);
            opening.at += 2;
            closing.at += 2;
        }
        done += m;
        count += m;
        if (count == hop) count = 0;
    }
}

void OctaveUp::write (const float* x, int n) noexcept
{
    for (int i = 0; i < n; ++i)
    {
        line[(size_t) (written & mask)] = x[i];
        sum += x[i];
        if (++written % every == 0)
        {
            slow[(size_t) ((written / every - 1) & slowMask)] = sum / (float) every;
            sum = 0.0f;
        }
    }
}

/** What the opening head will go on with once it closes, and the stretch the next one may start in. */
void OctaveUp::prepareLook() noexcept
{
    const int64_t from = written + kStep * kSteps;       // when the next head starts
    start = (from - 3 * hop - margin) / every * every;
    aheadPower = 0.0f;
    if (start < 0) return;                               // nothing there yet
    const double place = ((double) (opening.at + 2 * kStep * kSteps) + (double) opening.between) / every;
    const auto first = (int64_t) std::floor (place);
    const auto part = (float) (place - (double) first);
    for (int i = 0; i < points; ++i)
    {
        const int64_t k = first + 2 * i;
        const float a = k < 0 ? 0.0f : slow[(size_t) (k & slowMask)], b = k < -1 ? 0.0f : slow[(size_t) ((k + 1) & slowMask)];
        const float v = a + part * (b - a);
        ahead[(size_t) i] = v;
        aheadPower += v * v;
    }
    const int64_t back = start / every - (int64_t) match.size() + 1;
    for (size_t i = 0; i < around.size(); ++i) { const int64_t k = back + (int64_t) i; around[i] = k < 0 ? 0.0f : slow[(size_t) (k & slowMask)]; }
}

void OctaveUp::look (int step) noexcept
{
    using namespace st::dsp;
    const int reach = (int) match.size();
    for (int j = reach * step / kSteps; j < reach * (step + 1) / kSteps; ++j)
    {
        if (aheadPower < 1.0e-9f) { match[(size_t) j] = 0.0f; continue; }
        const float* x = around.data() + (reach - 1 - j);
        const float* y = ahead.data();
        Float4 both = four (0.0f), own = four (0.0f);
        for (int i = 0; i + 4 <= points; i += 4)
        {
            const float second[4] { x[2 * i], x[2 * i + 2], x[2 * i + 4], x[2 * i + 6] };
            const Float4 v = load4 (second);
            both += v * load4 (y + i);
            own += v * v;
        }
        const auto total = [] (Float4 v) { return lane (v, 0) + lane (v, 1) + lane (v, 2) + lane (v, 3); };
        match[(size_t) j] = total (both) / std::sqrt (total (own) * aheadPower + 1.0e-18f);
    }
}

void OctaveUp::startHead() noexcept
{
    closing = opening;
    double back = 0.0;                                   // in values of the slow copy
    alike = closing.plays ? 0.0f : 1.0f;
    if (closing.plays && aheadPower >= 1.0e-9f)
    {
        const auto top = std::max_element (match.begin(), match.end());
        const auto j = (size_t) std::distance (match.begin(), top);
        back = (double) j;
        alike = juce::jlimit (0.0f, 1.0f, *top);
        if (j > 0 && j + 1 < match.size())
        {
            const float a = match[j - 1], c = match[j + 1], bend = a - 2.0f * *top + c;
            if (bend < 0.0f) back += juce::jlimit (-0.5, 0.5, 0.5 * (double) ((a - c) / bend));
        }
    }
    const double place = (double) start - back * every;
    opening.at = (int64_t) std::floor (place);
    const auto f = (float) (place - (double) opening.at);
    opening.between = f;
    opening.tap = { 0.5f * f * (-1.0f + f * (2.0f - f)), 1.0f + f * f * (1.5f * f - 2.5f), 0.5f * f * (1.0f + f * (4.0f - 3.0f * f)), 0.5f * f * f * (f - 1.0f) };
    opening.plays = true;
}

} // namespace stg
