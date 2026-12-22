#include "Shifter.h"

namespace stg
{

using namespace st::dsp;

namespace
{
    // Times in ms
    constexpr double kLongest = 42.0;          // the furthest a tap goes back: two periods of a low F#
    constexpr double kShortestJump = 1.2;
    constexpr double kWindow = 14.0;           // how much of the wave is compared
    constexpr double kFade = 5.0, kUpFade = 2.0, kAttackFade = 1.5;
    constexpr double kComfort = 2.0;           // shifting up: how much is left when it starts to look
    constexpr double kMargin = 0.35;           // the tap lands this far before an attack
    constexpr int kMaxWindow = 160;            // a multiple of 4
    // what a match loses per kLongest of distance: among equals the nearest wins (the least late, the shortest repeat)
    constexpr float kPenalty = 0.1f, kUpPenalty = 0.9f;

    double ratioOf (double semitones) noexcept { return std::exp2 (semitones / 12.0); }
}

void PickDetector::prepare (double fs) noexcept
{
    const double t = std::tan (kPi * 1200.0 / fs);
    g = t / (1.0 + t);
    fall = (float) std::exp (-1.0 / (0.004 * fs));
    slowFall = (float) std::exp (-1.0 / (0.05 * fs));
    rise = onePoleCoeff (6.0, fs);
    pause = (int) (0.035 * fs);
    reset();
}

void PickDetector::reset() noexcept
{
    state = 0.0;
    fast = slow = 0.0f;
    since = longAgo;
}

//==============================================================================
void Shifter::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int length = juce::nextPowerOfTwo ((int) std::ceil (fs * 0.1) + 64);
    mask = length - 1;
    for (auto& l : line) l.assign ((size_t) length, 0.0f);

    // a windowed sinc between the samples
    for (int p = 0; p <= kPhases; ++p)
    {
        const double at = (double) p / kPhases;
        double sum = 0.0;
        std::array<double, kTaps> h {};
        for (int k = 0; k < kTaps; ++k)
        {
            const double t = (double) (k - (kTaps / 2 - 1)) - at, w = std::cos (0.5 * kPi * t / (0.5 * kTaps + 0.02));
            const double sinc = std::abs (t) < 1.0e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t);
            h[(size_t) k] = std::abs (t) < 0.5 * kTaps ? sinc * w * w : 0.0;
            sum += h[(size_t) k];
        }
        for (int k = 0; k < kTaps; ++k) kernel[(size_t) p][(size_t) k] = (float) (h[(size_t) k] / sum);
    }

    every = juce::jmax (1, juce::roundToInt (fs / 8000.0));
    slowRate = fs / every;
    slowFilter[0] = BiquadCoeffs::design (BiquadType::lowPass, fs, 2600.0, 0.541196);
    slowFilter[1] = BiquadCoeffs::design (BiquadType::lowPass, fs, 2600.0, 1.306563);
    lookEvery = juce::jmax (1, juce::roundToInt (slowRate * 0.001));

    pick.prepare (fs);
    glide = onePoleCoeff (4.0, fs);
    wetStep = (float) (1.0 / (0.003 * fs));
    reset();
}

void Shifter::reset() noexcept
{
    for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
    slow.fill (0.0f);
    slowState.fill (0.0);
    write = slowWrite = sinceSlow = sinceLook = 0;
    tap = old = kReach;
    fade = 1.0f;
    pick.reset();
    attackWaiting = false;
    engaged = false;
    wet = 0.0f;
    jumps = 0;
    fresh = true;
}

float Shifter::readAt (const std::vector<float>& l, double distance) const noexcept
{
    const double at = (double) write - distance, whole = std::floor (at);
    const double between = (at - whole) * kPhases;
    const int phase = (int) between, first = (int) whole - (kTaps / 2 - 1);
    const float part = (float) (between - phase);
    const auto& a = kernel[(size_t) phase];
    const auto& b = kernel[(size_t) phase + 1];
    float sum = 0.0f;
    for (int k = 0; k < kTaps; ++k) sum += l[(size_t) ((first + k) & mask)] * (a[(size_t) k] + part * (b[(size_t) k] - a[(size_t) k]));
    return sum;
}

float Shifter::slowAt (double distance) const noexcept
{
    const double at = (double) slowWrite - distance, whole = std::floor (at);
    const float t = (float) (at - whole);
    const int i = (int) whole, m = (int) slow.size() - 1;
    const float a = slow[(size_t) ((i - 1) & m)], b = slow[(size_t) (i & m)], c = slow[(size_t) ((i + 1) & m)], d = slow[(size_t) ((i + 2) & m)];
    return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}

/** The slow copy and the pick attacks, from both channels' middle. */
void Shifter::listen (float mid) noexcept
{
    double s = mid;
    for (size_t k = 0; k < 2; ++k)
    {
        const auto& f = slowFilter[k];
        const double o = f.b0 * s + slowState[2 * k];
        slowState[2 * k] = f.b1 * s - f.a1 * o + slowState[2 * k + 1];
        slowState[2 * k + 1] = f.b2 * s - f.a2 * o;
        s = o;
    }
    if (++sinceSlow >= every)
    {
        sinceSlow = 0;
        slowWrite = (slowWrite + 1) & ((int) slow.size() - 1);
        slow[(size_t) slowWrite] = (float) s;
        ++sinceLook;
    }

    if (pick.next (mid)) attackWaiting = true;
}

void Shifter::jumpTo (double distance, double ms, float likeness) noexcept
{
    old = tap;
    tap = distance;
    fade = 0.0f;
    fadeStep = (float) (1000.0 / (ms * fs));
    alike = juce::jlimit (0.0f, 1.0f, likeness);
    ++jumps;
}

/** Looks for a place that looks like what the tap has just played, and goes there if it is good enough for how late it is. */
void Shifter::look (double drift) noexcept
{
    const double perMs = slowRate * 0.001, here = juce::jmax (0.0, (tap - sinceSlow) / every);
    const bool down = drift > 0.0;
    const double nearest = kReach / every + 1.0, furthest = kLongest * perMs;

    // how badly it has to go: 0 = only for a perfect match, 1 = now
    double need;
    int from, to;
    if (down)
    {
        const double span = here - nearest - kShortestJump * perMs;
        if (span <= 0.0) return;
        need = here / furthest;
        from = (int) std::ceil (nearest);
        to = (int) std::floor (here - kShortestJump * perMs);
    }
    else
    {
        const double reserve = here - nearest - kUpFade * perMs * -drift;     // what is left once a crossfade has run
        const double comfortable = juce::jmax (kComfort, -2.0 * drift) * perMs;
        if (reserve > comfortable) return;
        need = 1.0 - juce::jlimit (0.0, 1.0, reserve / comfortable);
        // far enough that the crossfade and the next look are over before it runs out again
        from = (int) std::ceil (here + juce::jmax (kShortestJump, (kUpFade + 1.0) * -drift) * perMs);
        to = (int) std::floor (here + furthest);
    }
    to = juce::jmin (to, (int) slow.size() - kMaxWindow - 4);
    if (to - from < 2) return;

    // the wave as it was played, what was played last counting most, against every place in reach
    const int window = juce::jmin (kMaxWindow, juce::roundToInt (kWindow * perMs) & ~3);
    std::array<float, kMaxWindow> played, weight;
    float energy = 1.0e-12f;
    for (int j = 0; j < window; ++j)
    {
        const float w = 1.0f - 0.6f * (float) j / (float) window, v = slowAt (here + j);
        weight[(size_t) j] = w;
        played[(size_t) j] = v * w;
        energy += v * v * w;
    }
    std::array<float, 1024> past;                                           // past[k] = k slow samples ago
    const int m = (int) slow.size() - 1;
    for (int k = from; k < to + window + 1; ++k) past[(size_t) k] = slow[(size_t) ((slowWrite - k) & m)];

    std::array<float, 1024> likes;
    int count = 0;
    for (int c = from; c <= to; ++c)
    {
        const float* v = past.data() + c;
        std::array<float, 4> cross {}, own {};
        for (int j = 0; j < window; j += 4)
            for (int k = 0; k < 4; ++k)
            {
                cross[(size_t) k] += played[(size_t) (j + k)] * v[j + k];
                own[(size_t) k] += v[j + k] * v[j + k] * weight[(size_t) (j + k)];
            }
        likes[(size_t) count++] = (cross[0] + cross[1] + cross[2] + cross[3]) / std::sqrt (energy * (1.0e-12f + own[0] + own[1] + own[2] + own[3]));
    }

    // a real match is a peak: at the edge of the reach the wave may only be on its way to one just outside, and to go there
    // would put the note out of tune a little with every jump
    const float penalty = (down ? kPenalty : kUpPenalty) / (float) furthest;
    float best = -10.0f;
    int place = -1;
    for (int i = 1; i + 1 < count; ++i)
        if (const float like = likes[(size_t) i]; like >= likes[(size_t) i - 1] && like > likes[(size_t) i + 1])
            if (const float score = like - penalty * (float) i; score > best) { best = score; place = i; }
    if (place < 0)
    {
        if (need < 1.0) return;
        place = (int) (std::max_element (likes.begin(), likes.begin() + count) - likes.begin());
    }
    const float bestLike = likes[(size_t) place];

    const double enough = 0.997 - 0.5 * need * need;                        // a good match early, any match in the end
    if (need < 1.0 && bestLike < enough) return;
    double exact = from + place;
    if (place > 0 && place + 1 < count)
    {
        const double before = likes[(size_t) place - 1], after = likes[(size_t) place + 1], bend = before - 2.0 * bestLike + after;
        if (bend < -1.0e-9) exact += juce::jlimit (-0.5, 0.5, 0.5 * (before - after) / bend);
    }
    jumpTo (juce::jmax (kReach, exact * every + sinceSlow), down ? kFade : kUpFade, bestLike);
}

void Shifter::process (float* const* x, int n, float semitones, bool mono) noexcept
{
    const double wanted = juce::jlimit (-24.0, 24.0, (double) semitones);
    if (fresh)
    {
        fresh = false;
        semis = wanted;
        engaged = std::abs (semis) > 0.005;
        wet = engaged ? 1.0f : 0.0f;
    }
    const int channels = mono ? 1 : 2;
    for (int i = 0; i < n; ++i)
    {
        write = (write + 1) & mask;
        for (int c = 0; c < 2; ++c) line[(size_t) c][(size_t) write] = x[c][i];
        listen (0.5f * (x[0][i] + x[1][i]));

        semis += (wanted - semis) * glide;
        if (std::abs (wanted - semis) < 1.0e-4) semis = wanted;
        const bool asked = std::abs (semis) > 0.005;
        if (asked && ! engaged)
        {
            engaged = true;
            tap = old = kReach;
            fade = 1.0f;
            sinceLook = 0;
        }
        wet = asked ? juce::jmin (1.0f, wet + wetStep) : juce::jmax (0.0f, wet - wetStep);
        if (! engaged) continue;
        if (! asked && wet <= 0.0f) { engaged = false; continue; }

        const double drift = 1.0 - ratioOf (semis);                         // samples the tap falls behind per sample
        tap = juce::jlimit (kReach, (double) mask - 16.0, tap + drift);
        old = juce::jlimit (kReach, (double) mask - 16.0, old + drift);
        if (fade < 1.0f) fade = juce::jmin (1.0f, fade + fadeStep);
        if (attackWaiting && drift > 0.0)
        {
            const double there = kReach + pick.sinceLast() + kMargin * 0.001 * fs;
            attackWaiting = false;
            if (tap > there + 0.002 * fs) jumpTo (there, kAttackFade, 0.0f);
        }
        else if (sinceLook >= lookEvery && fade >= 1.0f)
        {
            sinceLook = 0;
            attackWaiting = false;
            look (drift);
        }

        // crossfade: as loud as either, whatever they have in common
        float a = 1.0f, b = 0.0f;
        if (fade < 1.0f)
        {
            a = fade;
            b = 1.0f - fade;
            const float level = 1.0f / std::sqrt (a * a + b * b + 2.0f * alike * a * b);
            a *= level;
            b *= level;
        }
        for (int c = 0; c < channels; ++c)
        {
            const auto& l = line[(size_t) c];
            float y = a * readAt (l, tap);
            if (b > 0.0f) y += b * readAt (l, old);
            x[c][i] = wet >= 1.0f ? y : x[c][i] + wet * (y - x[c][i]);
        }
        if (mono) x[1][i] = x[0][i];
    }
}

} // namespace stg
