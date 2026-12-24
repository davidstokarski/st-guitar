#include "Channels.h"

#include <cstring>

namespace stg
{

using namespace st::dsp;

namespace
{
    // All of these are powers.
    constexpr double kPlaying = 1.0e-5;                     // -50 dBFS: under it nobody plays, and hum and hiss decide nothing
    constexpr double kFar = 1.0e-3, kNear = 1.0e-2;         // 30 and 20 dB
    // The most of each side falls, and only while something plays, so a rest changes nothing: slowly on the louder side (a note
    // that rings out does not bring the other side's hum closer), faster on the other (the lead has been plugged in over here)
    constexpr double kFallLoudDb = 1.5, kFallQuietDb = 10.0;            // per second
    constexpr double kFirstMs = 5.0;                        // of the first note: long enough for the other side's to have begun
    constexpr double kFadeMs = 20.0, kQuickFadeMs = 5.0;    // quick over a pick that has just begun
    constexpr double kFirstFadeMs = 0.3;                    // while the first note decides: too short to soften the pick, but no click
}

void InputSide::prepare (double sampleRate) noexcept
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    follow = 1.0 - std::exp (-1.0 / (0.01 * fs));
    fallLoud = std::pow (10.0, -0.1 * kFallLoudDb / fs);
    fallQuiet = std::pow (10.0, -0.1 * kFallQuietDb / fs);
    for (auto& s : other) s.prepare (fs, kFadeMs);
    reset();
}

void InputSide::reset() noexcept
{
    now = InputChannel::stereo;
    fresh = true;
    decided = false;
    heard.fill (false);
    power.fill (0.0);
    most.fill (0.0);
    alone = played = 0;
}

InputChannel InputSide::listen (float left, float right) noexcept
{
    const bool silent = ! heard[0] && ! heard[1];
    const std::array<double, 2> in { left * (double) left, right * (double) right };
    for (size_t c = 0; c < 2; ++c)
    {
        heard[c] = heard[c] || in[c] > 0.0;
        power[c] += follow * (in[c] - power[c]);
    }
    if (silent && heard[0] != heard[1]) return heard[0] ? InputChannel::left : InputChannel::right;

    const size_t loud = power[1] > power[0] ? 1 : 0, quiet = 1 - loud;
    if (power[loud] <= kPlaying) return now;
    most[loud] = juce::jmax (most[loud] * fallLoud, power[loud]);
    most[quiet] = juce::jmax (most[quiet] * fallQuiet, power[quiet]);
    const auto louder = loud == 0 ? InputChannel::left : InputChannel::right;
    if (! decided)
    {
        decided = ++played > 0.001 * kFirstMs * fs;
        return most[quiet] < (decided ? kFar : kNear) * most[loud] ? louder : InputChannel::stereo;
    }
    if (now == InputChannel::stereo)
    {
        alone = most[quiet] < kFar * most[loud] ? alone + 1 : 0;
        return alone > fs ? louder : now;
    }
    const size_t copied = now == InputChannel::left ? 0 : 1, over = 1 - copied;
    return power[over] > kPlaying && power[over] > kNear * most[copied] ? InputChannel::stereo : now;
}

void InputSide::go (InputChannel to, double ms) noexcept
{
    now = to;
    alone = 0;
    for (size_t c = 0; c < 2; ++c)
    {
        const float share = now == (c == 0 ? InputChannel::right : InputChannel::left) ? 1.0f : 0.0f;
        if (ms <= 0.0) { other[c].setCurrentAndTarget (share); continue; }
        other[c].setRampLength (juce::roundToInt (0.001 * ms * fs));
        other[c].setTarget (share);
    }
}

void InputSide::process (float* const* x, int n, InputChannel wanted) noexcept
{
    const bool automatic = wanted == InputChannel::automatic;
    if (! automatic) decided = true;
    if (fresh) go (automatic ? InputChannel::stereo : wanted, 0.0);
    else if (! automatic && wanted != now) go (wanted, kFadeMs);
    fresh = false;

    for (int i = 0; i < n; ++i)
    {
        const float l = x[0][i], r = x[1][i];
        if (automatic)
        {
            const bool first = ! heard[0] && ! heard[1], early = ! decided;
            if (const auto to = listen (l, r); to != now) go (to, first ? 0.0 : to == InputChannel::stereo ? kQuickFadeMs : early ? kFirstFadeMs : kFadeMs);
        }
        const float fromRight = other[0].getNext(), fromLeft = other[1].getNext();
        x[0][i] = fromRight >= 1.0f ? r : l + fromRight * (r - l);
        x[1][i] = fromLeft >= 1.0f ? l : r + fromLeft * (l - r);
    }
    for (auto& p : power) p = flushDenormal (p);
}

//==============================================================================
void Shadow::prepare (double sampleRate) noexcept
{
    wait = juce::roundToInt (0.3 * sampleRate);
    step = (float) (1.0 / (0.02 * sampleRate));
    reset();
}

void Shadow::reset() noexcept
{
    same = wait;
    share = 1.0f;
    off = 0.0f;
}

void Shadow::hear (const float* const* x, int n) noexcept
{
    if (std::memcmp (x[0], x[1], sizeof (float) * (size_t) n) == 0) { same = juce::jmin (wait, same + n); return; }
    same = 0;
    if (off < 1.0e-4f) share = 0.0f;
}

void Shadow::join (float* const* x, int n) noexcept
{
    const bool wanted = same >= wait;
    if (settled())
    {
        off = 0.0f;
        for (int i = 0; i < n; ++i) off = juce::jmax (off, std::abs (x[1][i] - x[0][i]));
        std::copy_n (x[0], n, x[1]);
        return;
    }
    off = 1.0f;
    if (! wanted && share <= 0.0f) return;
    for (int i = 0; i < n; ++i)
    {
        share = wanted ? juce::jmin (1.0f, share + step) : juce::jmax (0.0f, share - 4.0f * step);
        x[1][i] += share * (x[0][i] - x[1][i]);
    }
}

} // namespace stg
