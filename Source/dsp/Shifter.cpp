#include "Shifter.h"
#include <numeric>

namespace stg
{

using namespace st::dsp;

namespace
{
    // Times in ms
    constexpr double kLongest = 75.0;          // the furthest a tap goes back: the common period of an open A minor
    constexpr double kShortestJump = 1.2;
    constexpr double kWindow = 28.0;           // how much of the wave is compared: two strings a third apart need to beat in it
    constexpr double kFade = 5.0, kUpFade = 2.0, kAttackFade = 1.5, kStopFade = 2.0, kTogetherFade = 20.0;
    constexpr double kComfort = 2.0;           // shifting up: how much is left when it starts to look
    constexpr double kMargin = 0.35;           // the tap lands this far before an attack
    constexpr double kUpLead = 4.0;            // shifting up: and this much earlier, or the new note has run out before it is known
    constexpr int kStopMs = 6, kStopReach = 45;                             // a stop: this long, against every such stretch before
    constexpr float kStopped = 0.2f;
    constexpr int kMaxWindow = 240;            // a multiple of 16
    constexpr double kSilent = 1.0e-6;
    constexpr float kFadeOut = 0.6f;           // how much less the oldest of it counts than the newest
    constexpr float kPenalty = 0.1f;           // what a match loses per kLongest of distance: among equals the nearest wins

    double ratioOf (double semitones) noexcept { return std::exp2 (semitones / 12.0); }
}

//==============================================================================
void Shifter::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    const int length = juce::nextPowerOfTwo ((int) std::ceil (fs * 0.1) + 64);
    mask = length - 1;
    for (auto& l : line) l.assign ((size_t) length, 0.0f);
    between = SincTable::shared (256);

    every = juce::jmax (1, juce::roundToInt (fs / 8000.0));
    slowRate = fs / every;
    slowFilter[0] = BiquadCoeffs::design (BiquadType::lowPass, fs, 2600.0, 0.541196);
    slowFilter[1] = BiquadCoeffs::design (BiquadType::lowPass, fs, 2600.0, 1.306563);
    lookEvery = juce::jmax (1, juce::roundToInt (slowRate * 0.001));

    pick.prepare (fs);
    splitStep = (float) (1000.0 / (kTogetherFade * fs));
    glide = onePoleCoeff (4.0, fs);
    wetStep = (float) (1.0 / (0.003 * fs));
    reset();
}

void Shifter::reset() noexcept
{
    for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
    for (auto& t : taps) t.reset();
    pick.reset();
    write = 0;
    engaged = coming = false;
    wet = split = 0.0f;
    fresh = true;
}

void Shifter::Tap::reset() noexcept
{
    start();
    slow.fill (0.0f);
    slowState.fill (0.0);
    quietFor = (int) slow.size();
    slowWrite = sinceSlow = 0;
    sincePick = PickDetector::longAgo;
    attackWaiting = false;
    jumps = 0;
}

float Shifter::Tap::slowAt (double distance) const noexcept
{
    const double at = (double) slowWrite - distance, whole = std::floor (at);
    const float t = (float) (at - whole);
    const int i = (int) whole, m = (int) slow.size() - 1;
    const float a = slow[(size_t) ((i - 1) & m)], b = slow[(size_t) (i & m)], c = slow[(size_t) ((i + 1) & m)], d = slow[(size_t) ((i + 2) & m)];
    return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}

/** The slow copy. */
void Shifter::listen (Tap& t, float x) const noexcept
{
    double s = x;
    for (size_t k = 0; k < 2; ++k)
    {
        const auto& f = slowFilter[k];
        const double o = f.b0 * s + t.slowState[2 * k];
        t.slowState[2 * k] = f.b1 * s - f.a1 * o + t.slowState[2 * k + 1];
        t.slowState[2 * k + 1] = f.b2 * s - f.a2 * o;
        s = o;
    }
    if (++t.sinceSlow >= every)
    {
        t.sinceSlow = 0;
        t.slowWrite = (t.slowWrite + 1) & ((int) t.slow.size() - 1);
        t.slow[(size_t) t.slowWrite] = (float) s;
        t.quietFor = std::abs (s) > kSilent ? 0 : juce::jmin (t.quietFor + 1, (int) t.slow.size());
        ++t.sinceLook;
    }
}

void Shifter::jumpTo (Tap& t, double distance, double ms, float likeness) const noexcept
{
    t.old = t.back;
    t.back = distance;
    t.fade = 0.0f;
    t.fadeStep = (float) (1000.0 / (ms * fs));
    t.alike = juce::jlimit (0.0f, 1.0f, likeness);
    ++t.jumps;
}

/** A hand on the strings: the last few milliseconds are far quieter than any stretch as long in the periods before them (a low
    string's wave has quiet stretches too, but they come back). The shifted note ends then, not when the tap gets there. */
bool Shifter::hasStopped (const float* past) const noexcept
{
    std::array<float, kStopReach> peaks;                                    // of every millisecond, the newest first
    const int perMs = juce::jmax (1, (int) (slowRate * 0.001));
    for (int k = 0; k < kStopReach; ++k)
    {
        const auto range = juce::FloatVectorOperations::findMinAndMax (past + k * perMs, perMs);
        peaks[(size_t) k] = juce::jmax (-range.getStart(), range.getEnd());
    }
    const auto loudest = [&] (int from, int count) { return *std::max_element (peaks.begin() + from, peaks.begin() + from + count); };
    // a millisecond shorter than what it is held against: the same stretch a period ago need not begin on a whole one
    float quietest = 1.0e9f;
    for (int k = kStopMs + 2; k + kStopMs <= kStopReach; ++k) quietest = juce::jmin (quietest, loudest (k, kStopMs - 1));
    return loudest (0, kStopMs) < kStopped * quietest;
}

/** Looks for a place that looks like what the tap has just played, and goes there if it is good enough for how late it is. */
void Shifter::look (Tap& t, double drift) const noexcept
{
    const double perMs = slowRate * 0.001, here = juce::jmax (0.0, (t.back - t.sinceSlow) / every);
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
        // not to before the note it is playing began, or its attack comes twice
        if (const int begun = t.sincePick / every; begun > from + 4) to = juce::jmin (to, begun);
    }
    to = juce::jmin (to, (int) t.slow.size() - kMaxWindow - 4);
    if (to - from < 2) return;

    // in silence every place is as good as the next one: no need to compare them, it goes to the nearest when it has to
    const int window = juce::jmin (kMaxWindow, juce::roundToInt (kWindow * perMs) & ~15);
    if (t.quietFor > juce::jmax (to, (int) std::ceil (here)) + window + 2)
    {
        if (need >= 1.0) jumpTo (t, juce::jmax (kReach, (double) from * every + t.sinceSlow), down ? kFade : kUpFade, 0.0f);
        return;
    }

    // the wave as it was played, what was played last counting most, against every place in reach
    std::array<float, kMaxWindow> played;
    float energy = 1.0e-12f;
    for (int j = 0; j < window; ++j)
    {
        const float w = 1.0f - kFadeOut * (float) j / (float) window, v = t.slowAt (here + j);
        played[(size_t) j] = v * w;
        energy += v * v * w;
    }
    std::array<float, 1024> past;                                           // past[k] = k slow samples ago
    const int m = (int) t.slow.size() - 1, known = juce::jmax (to + window, (int) (kStopReach * perMs)) + 1;
    for (int k = 0; k < known; ++k) past[(size_t) k] = t.slow[(size_t) ((t.slowWrite - k) & m)];

    if (down && here > 2.0 * perMs && hasStopped (past.data())) return jumpTo (t, kReach, kStopFade, 0.0f);

    std::array<float, 1024> likes;
    int count = 0;
    const auto square = [&] (int k) { return (double) past[(size_t) k] * past[(size_t) k]; };
    double own = 0.0, sloped = 0.0;                                         // the place's own energy, moved along with it
    for (int j = 0; j < window; ++j)
    {
        own += square (from + j);
        sloped += j * square (from + j);
    }
    for (int c = from; c <= to; ++c)
    {
        const float* v = past.data() + c;
        std::array<float, 16> cross {};
        for (int j = 0; j < window; j += 16)
            for (int k = 0; k < 16; ++k) cross[(size_t) k] += played[(size_t) (j + k)] * v[j + k];
        const float both = std::accumulate (cross.begin(), cross.end(), 0.0f);
        likes[(size_t) count++] = both / std::sqrt (energy * (1.0e-12f + (float) juce::jmax (0.0, own - kFadeOut * sloped / window)));
        own += square (c + window) - square (c);
        sloped += window * square (c + window) - own;
    }

    // a real match is a peak: at the edge of the reach the wave may only be on its way to one just outside, and to go there
    // would put the note out of tune a little with every jump
    const float penalty = kPenalty / (float) furthest;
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

    const double enough = 0.997 - 0.3 * need * need * need * need;           // a good match early, any match in the end
    if (need < 1.0 && bestLike < enough) return;
    double exact = from + place;
    if (place > 0 && place + 1 < count)
    {
        const double before = likes[(size_t) place - 1], after = likes[(size_t) place + 1], bend = before - 2.0 * bestLike + after;
        if (bend < -1.0e-9) exact += juce::jlimit (-0.5, 0.5, 0.5 * (before - after) / bend);
    }
    jumpTo (t, juce::jmax (kReach, exact * every + t.sinceSlow), down ? kFade : kUpFade, bestLike);
}

/** One sample further: the tap falls behind (or catches up), and goes where an attack or the wave asks it to. */
void Shifter::move (Tap& t, double drift) const noexcept
{
    t.back = juce::jlimit (kReach, (double) mask - 16.0, t.back + drift);
    t.old = juce::jlimit (kReach, (double) mask - 16.0, t.old + drift);
    if (t.fade < 1.0f) t.fade = juce::jmin (1.0f, t.fade + t.fadeStep);
    if (t.attackWaiting)
    {
        const double lead = kMargin + (drift > 0.0 ? 0.0 : kUpLead * (1.0 - drift));
        const double there = kReach + t.sincePick + lead * 0.001 * fs;
        t.attackWaiting = false;
        if (t.back > there + 0.002 * fs) jumpTo (t, there, kAttackFade, 0.0f);
    }
    else if (t.sinceLook >= lookEvery && t.fade >= 1.0f)
    {
        t.sinceLook = 0;
        look (t, drift);
    }

    // crossfade: as loud as either, whatever they have in common
    t.in = 1.0f;
    t.out = 0.0f;
    if (t.fade < 1.0f)
    {
        const float a = t.fade, b = 1.0f - t.fade, level = 1.0f / std::sqrt (a * a + b * b + 2.0f * t.alike * a * b);
        t.in = a * level;
        t.out = b * level;
    }
}

float Shifter::play (const Tap& t, size_t channel) const noexcept
{
    const auto& l = line[channel];
    float y = t.in * between->read (l, mask, write - t.back);
    if (t.out > 0.0f) y += t.out * between->read (l, mask, write - t.old);
    return y;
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
    // The second take's tap sets off from where the first one is, over a line that has always been its own. When the Doubler has
    // gone off, the second channel fades back to the tap of both; one that is a copy of the first needs none.
    if (mono) split = 0.0f;
    else if (apart && split <= 0.0f)
    {
        taps[1] = taps[0];
        coming = pick.sinceLast() < behind;
        split = 1.0f;
    }
    double driftOf = 0.0, drift = 0.0;                                      // samples a tap falls behind per sample, at `driftOf`
    for (int i = 0; i < n; ++i)
    {
        write = (write + 1) & mask;
        for (int c = 0; c < 2; ++c) line[(size_t) c][(size_t) write] = x[c][i];
        const float played = apart ? x[0][i] : 0.5f * (x[0][i] + x[1][i]);
        listen (taps[0], played);
        if (pick.next (played)) taps[0].attackWaiting = coming = true;
        taps[0].sincePick = pick.sinceLast();
        const bool two = split > 0.0f;
        if (two)
        {
            listen (taps[1], x[1][i]);
            if (taps[1].sincePick < PickDetector::longAgo) ++taps[1].sincePick;
            if (coming && taps[0].sincePick >= behind)
            {
                taps[1].sincePick = taps[0].sincePick - behind;
                taps[1].attackWaiting = true;
                coming = false;
            }
            split = apart ? juce::jmin (1.0f, split + splitStep) : juce::jmax (0.0f, split - splitStep);
        }

        semis += (wanted - semis) * glide;
        if (std::abs (wanted - semis) < 1.0e-4) semis = wanted;
        const bool asked = std::abs (semis) > 0.005;
        if (asked && ! engaged)
        {
            engaged = true;
            for (auto& t : taps) t.start();
        }
        wet = asked ? juce::jmin (1.0f, wet + wetStep) : juce::jmax (0.0f, wet - wetStep);
        if (! engaged) continue;
        if (! asked && wet <= 0.0f) { engaged = false; continue; }

        if (! juce::exactlyEqual (semis, driftOf)) { driftOf = semis; drift = 1.0 - ratioOf (semis); }
        move (taps[0], drift);
        if (two) move (taps[1], drift);

        const auto put = [&] (int c, float y) { x[c][i] = wet >= 1.0f ? y : x[c][i] + wet * (y - x[c][i]); };
        put (0, play (taps[0], 0));
        if (mono) x[1][i] = x[0][i];
        else if (split <= 0.0f) put (1, play (taps[0], 1));
        else if (split >= 1.0f) put (1, play (taps[1], 1));
        else
        {
            const float together = 1.0f - split;                            // as powers: the two may have nothing in common
            put (1, (split * play (taps[1], 1) + together * play (taps[0], 1)) / std::sqrt (split * split + together * together));
        }
    }
}

} // namespace stg
