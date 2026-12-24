#include "Ducker.h"

namespace stg::fx
{

using namespace st::dsp;

namespace
{
    constexpr float kLowCutHz = 90.0f;
    constexpr float kFall = 350.0f;                      // dB/s: slower than the gaps between the half waves of a low string
    constexpr double kSlowMs = 40.0;                     // "a moment ago"
    constexpr float kPick = 5.0f, kTouch = 1.5f;         // dB above a moment ago: a new pick; something picked over ringing strings,
    constexpr float kTouchFor = 0.012f;                  // if it lasts this long, seconds: noise and beating strings rise for less
    constexpr float kPlayed = 9.0f, kDied = 26.0f;       // dB below the note's peak: still played .. died away
    constexpr float kHeldPlayed = 3.0f, kHeldDied = 12.0f;                 // the same for a note that is only held:
    constexpr float kHeldFrom = 1.0f, kHeldTo = 3.0f;    // seconds since anything was picked
    constexpr float kHands = 30.0f, kNote = 18.0f;       // dB below the usual pick: a noise of the hands .. a note
    constexpr float kUsual = -26.0f, kLeastUsual = -40.0f;
    constexpr float kCreep = 1.5f, kUnderUsual = 36.0f, kLoudestNoise = -60.0f;       // the noise floor it learns
    constexpr float kNoise = 5.0f, kSound = 15.0f;       // dB above it: noise .. sound
    constexpr double kDownMs = 6.0;                      // two poles: 90 % down after 23 ms
}

void Listener::reset() noexcept
{
    low[0] = low[1] = 0.0f;
    level = slow = note = -140.0f;
    noise = kLoudestNoise;                               // the first quiet moment says how low it really is
    usual = kUsual;
    lifted = age = reading = 0.0f;
    rising = false;
}

float Listener::hear (const float* const* x, int n) noexcept
{
    if (n <= 0) return reading;
    const float g = std::tan ((float) kPi * kLowCutHz / (float) fs), k = g / (1.0f + g);
    float peak = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        float s = low[c];
        for (int i = 0; i < n; ++i)
        {
            const float v = (x[c][i] - s) * k, lp = v + s;
            s = lp + v;
            peak = juce::jmax (peak, std::abs (x[c][i] - lp));
        }
        low[c] = flushDenormal (s);
    }
    const float dt = (float) (n / fs);
    level = juce::jmax (gainToDb (juce::jmax (peak, 1.0e-7f)), level - kFall * dt);
    slow += blockCoeff (kSlowMs, fs, n) * (level - slow);
    noise = juce::jmin (juce::jmax (level, -90.0f), noise + kCreep * dt, juce::jmax (usual - kUnderUsual, kLoudestNoise));
    lifted = level - slow > kTouch ? lifted + dt : 0.0f;
    age = lifted > kTouchFor ? 0.0f : juce::jmin (age + dt, 100.0f);

    const bool up = level - slow > kPick && level > noise + 10.0f;
    if (level > note || up) note = level;                // louder than the note so far, or picked again
    if (! up && rising)                                  // the pick is over: this is how loud it was
    {
        const float d = note - usual;
        usual = juce::jmax (usual + (d > 0.0f ? 0.7f * d : d > -24.0f ? 0.2f * d : -1.5f), kLeastUsual);
    }
    rising = up;

    const float old = smooth ((age - kHeldFrom) / (kHeldTo - kHeldFrom));
    const float played = kPlayed + old * (kHeldPlayed - kPlayed), died = kDied + old * (kHeldDied - kDied);
    reading = smooth ((note - (usual - kHands)) / (kHands - kNote))
            * smooth ((level - noise - kNoise) / (kSound - kNoise))
            * (1.0f - smooth ((note - level - played) / (died - played)));
    return reading;
}

void Ducker::reset() noexcept
{
    held = wait = first = down = depth = 0.0f;
    gain = 1.0f;
}

void Ducker::snap (float playing, float amount) noexcept
{
    held = first = down = playing;
    wait = 0.0f;
    depth = amount;
    gain = 1.0f - down * (1.0f - floorGain (depth));
}

void Ducker::process (float* l, float* r, int n, float amount, float playing, float holdMs, float releaseMs) noexcept
{
    // it follows the playing even at 0, so turning the knob up finds it where it should be
    const float ms = (float) (1000.0 * n / fs);
    if (playing >= held) { held = playing; wait = holdMs; }
    else if (wait > 0.0f) wait -= ms;
    else held = playing;
    const bool falling = held > down;
    const float k = blockCoeff (falling ? kDownMs : (double) releaseMs, fs, n);
    if (falling) first = juce::jmax (first, down);       // picked again on the way back up: from there, not up a little more first
    first += k * (held - first);
    down += k * (first - down);
    if (down < 1.0e-6f) down = 0.0f;
    depth += blockCoeff (20.0, fs, n) * (amount - depth);
    if (std::abs (amount - depth) < 1.0e-4f) depth = amount;

    const float goal = depth > 0.0f ? 1.0f - down * (1.0f - floorGain (depth)) : 1.0f;
    if (juce::exactlyEqual (goal, 1.0f) && juce::exactlyEqual (gain, 1.0f)) return;
    const float step = (goal - gain) / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float g = gain + step * (float) (i + 1);
        l[i] *= g;
        r[i] *= g;
    }
    gain = goal;
}

} // namespace stg::fx
