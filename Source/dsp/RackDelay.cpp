#include "Rack.h"

namespace stg
{

using namespace st::dsp;
using fx::blockCoeff;

namespace
{
    constexpr float kLoopLowCutHz = 80.0f;               // the repeats don't pile up lows
    inline void glide (float& value, float goal, float k) noexcept { value += k * (goal - value); if (std::abs (goal - value) < 1.0e-5f) value = goal; }
}

float Delay::toneHz (float tone) noexcept { return 1000.0f * std::pow (20.0f, juce::jlimit (0.0f, 10.0f, tone) * 0.1f); }

void Delay::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    insert.prepare (fs);
    line.prepare ((int) (fs * ((double) kMaxSeconds + 0.05)));
    low.prepare (fs, true);
    high.prepare (fs, false, 0.6);
    reset();
}

void Delay::reset() noexcept
{
    insert.reset();
    line.clear();
    low.reset();
    high.reset();
    time = 0.0;
    reads = {};
    feedback = bounce = 0.0f;
}

void Delay::process (float* const* x, int n, const DelayParams& p) noexcept
{
    if (! insert.begin (p.on, p.mix)) return;
    const double goal = juce::jlimit (0.001, (double) kMaxSeconds, (double) p.seconds), seconds = n / fs;
    const bool first = insert.justStarted();
    if (first)
    {
        line.clear();
        low.reset();
        high.reset();
        time = goal;
    }

    // A new time is reached like on a machine with a moving head: the pitch bends by an octave at most and nothing clicks.
    const double wanted = (double) blockCoeff (90.0, fs, n) * (goal - time);
    time += juce::jlimit (-seconds, 0.75 * seconds, wanted);
    if (std::abs (goal - time) < 1.0e-6) time = goal;

    const float k = first ? 1.0f : blockCoeff (20.0, fs, n);
    const float feedbackFrom = first ? 0.98f * p.feedback : feedback, bounceFrom = first ? (p.pingPong ? 1.0f : 0.0f) : bounce;
    if (first) { feedback = feedbackFrom; bounce = bounceFrom; }
    glide (feedback, juce::jlimit (0.0f, 0.98f, 0.98f * p.feedback), k);
    glide (bounce, p.pingPong ? 1.0f : 0.0f, k);

    const double longest = (double) line.maximum(), end = juce::jlimit (4.0, longest, time * fs - 1.0);
    double from[2], step[2];
    for (size_t c = 0; c < 2; ++c)
    {
        from[c] = first ? end : reads[c];
        step[c] = (end - from[c]) / (double) n;
        reads[c] = end;
    }
    const float hz = toneHz (p.tone);

    // One chunk of what comes off the line, then what goes back onto it. The shortest delay (1 ms) can be less than a chunk:
    // then in smaller steps.
    float l[kMaxChunk], r[kMaxChunk], inL[kMaxChunk], inR[kMaxChunk];
    insert.send (x, inL, inR, n);
    const int piece = juce::jlimit (1, kMaxChunk, (int) juce::jmin (from[0], end) - 2);
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (piece, n - done);
        for (int i = 0; i < m; ++i)
        {
            // the line has not moved on yet: look i samples less far back
            const double t = (double) (done + i + 1);
            l[done + i] = line.read (0, from[0] + step[0] * t - (double) i);
            r[done + i] = line.read (1, from[1] + step[1] * t - (double) i);
        }
        low.process (l + done, r + done, m, kLoopLowCutHz);
        high.process (l + done, r + done, m, hz);
        for (int i = done; i < done + m; ++i)
        {
            const float t = (float) (i + 1) / (float) n;
            const float back = feedbackFrom + t * (feedback - feedbackFrom), hop = bounceFrom + t * (bounce - bounceFrom);
            // ping-pong: in on the left, and every repeat changes sides
            const float backL = back * juce::jlimit (-2.0f, 2.0f, l[i]), backR = back * juce::jlimit (-2.0f, 2.0f, r[i]);
            const float toL = inL[i] + backL, toR = inR[i] + backR;
            line.write (toL + hop * (0.5f * (inL[i] + inR[i]) + backR - toL), toR + hop * (backL - toR));
            line.advance();
        }
        done += m;
    }
    insert.finish (x, l, r, n, (int) ((time + 0.1) * fs));
}

} // namespace stg
