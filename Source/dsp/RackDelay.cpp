#include "Rack.h"

namespace stg
{

using namespace st::dsp;
using fx::blockCoeff;

namespace
{
    using Pair = float[2][kMaxChunk];
    /** Types that go on by themselves with much feedback, held by their own saturation. */
    constexpr bool sings (DelayType t) noexcept { return t == DelayType::tape || t == DelayType::bucket; }
    inline void glide (float& value, float goal, float k) noexcept { value += k * (goal - value); if (std::abs (goal - value) < 1.0e-5f) value = goal; }
}

double Delay::tailSeconds (const DelayParams& p) noexcept
{
    const double time = juce::jlimit (0.001, (double) kMaxSeconds, (double) p.seconds);
    const double loop = juce::jlimit (0.0, 1.0, (double) p.feedback) * (double) (sings (p.type) ? fx::TapeEcho::kLoop : fx::CleanEcho::kLoop);
    if (loop > 0.999) return std::numeric_limits<double>::infinity();
    const double repeats = loop > 0.001 ? -3.0 / std::log10 (loop) : 0.0;
    if (p.type == DelayType::smear)
    {
        // every pass comes out a little later than the time, and its end trails off
        const double spread = fx::SmearEcho::spread (p.mod, time);
        return (time + 1.2 * spread) * (1.0 + repeats) + 10.0 * spread;
    }
    // the last note can be the first of a piece, which it ends
    const double first = p.type == DelayType::reverse ? 2.0 * fx::ReverseEcho::pieceSeconds (time) + fx::ReverseEcho::edgeSeconds (p.mod, time) : time;
    return first + time * repeats;
}

void Delay::prepare (double sampleRate)
{
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    insert.prepare (fs);
    line.prepare ((int) (fs * 1.1 * (double) kMaxSeconds));                         // what wobbles reads a little further back
    history.prepare ((int) (fs * 2.0 * ((double) kMaxSeconds + fx::ReverseEcho::kMostFade)) + 2 * kMaxChunk);
    ducker.prepare (fs);
    for (int t = 0; t < (int) DelayType::count; ++t) with (*this, (DelayType) t, [this] (auto& type) { type.prepare (fs); });
    fadeStep = (float) (1.0 / (0.03 * fs));
    reset();
}

void Delay::reset() noexcept
{
    insert.reset();
    ducker.reset();
    ducking.store (0.0f, std::memory_order_relaxed);
}

void Delay::process (float* const* x, int n, const DelayParams& p) noexcept
{
    if (! insert.begin (p.on, p.mix))
    {
        ducking.store (0.0f, std::memory_order_relaxed);
        return;
    }
    const fx::EchoChunk chunk { line, history, n, juce::jlimit (0.001, (double) kMaxSeconds, (double) p.seconds), p };
    const bool first = insert.justStarted();
    // Ducked, the loop gives back less, so that the gap doesn't open on a whole phrase piled up. A short time goes round more often
    // and gets a smaller part of it each time, or nothing would be left for the gap.
    const auto holding = [&] { return 1.0f - (1.0f - ducker.feedback()) * juce::jmin (1.0f, (float) chunk.seconds / 0.3f); };
    if (first)
    {
        line.clear();
        history.clear();
        now = next = p.type;
        with (*this, now, [&] (auto& type) { type.start (chunk.seconds); });
        ducker.snap (p.playing, p.duck);
        held = holding();
    }
    else if (next == now && p.type != now)
    {
        next = p.type;
        const double time = with (*this, now, [] (auto& type) { return type.time(); });
        const double settling = with (*this, next, [&] (auto& type) { type.start (time); return type.settling(); });
        fade = -(float) (settling * fs) * fadeStep;        // below 0 it only runs along
    }

    // What goes round again. A type that can sing by itself doesn't while the unit only rings out: it would never end.
    float loop = with (*this, next, [] (auto& type) { return type.kLoop; }) * juce::jlimit (0.0f, 1.0f, p.feedback);
    if (! insert.isActive() && sings (next)) loop = juce::jmin (loop, 0.9f);
    const float k = first ? 1.0f : blockCoeff (20.0, fs, n);
    if (first) { feedback = loop; bounce = p.pingPong ? 1.0f : 0.0f; }
    const float backFrom = feedback * held, bounceFrom = bounce;
    glide (feedback, loop, k);
    glide (bounce, p.pingPong ? 1.0f : 0.0f, k);
    held = holding();
    const float backTo = feedback * held;

    Pair in, wet, round, otherWet, otherRound, on, otherOn;
    insert.send (x, in[0], in[1], n);
    for (int i = 0; i < n; ++i)
    {
        history.write (in[0][i], in[1][i]);
        history.advance();
    }
    const bool changing = next != now;
    int piece = with (*this, now, [&] (auto& type) { return type.aim (chunk); });
    if (changing) piece = juce::jmin (piece, with (*this, next, [&] (auto& type) { return type.aim (chunk); }));

    // Chunk by chunk what comes off the line, then what goes back onto it. The shortest delay (1 ms) can be less than a chunk:
    // then in smaller steps.
    for (int done = 0; done < n;)
    {
        const int m = juce::jmin (piece, n - done);
        const auto play = [&] (DelayType t, Pair& back, Pair& heard)
        {
            float* b[2] { back[0] + done, back[1] + done };
            float* h[2] { heard[0] + done, heard[1] + done };
            with (*this, t, [&] (auto& type)
            {
                type.play (chunk, done, m, b, h);
                for (auto* y : h) juce::FloatVectorOperations::multiply (y, type.kLevel, m);
            });
        };
        const auto record = [&] (DelayType t, Pair& to)
        {
            const float takes = t == DelayType::reverse ? 0.0f : 1.0f;             // it has what came in from the history
            for (int i = done; i < done + m; ++i)
            {
                const float at = (float) (i + 1) / (float) n;
                const float back = backFrom + at * (backTo - backFrom), hop = bounceFrom + at * (bounce - bounceFrom);
                // ping-pong: in on the left, and every repeat changes sides
                const float backL = back * juce::jlimit (-2.0f, 2.0f, round[0][i]), backR = back * juce::jlimit (-2.0f, 2.0f, round[1][i]);
                const float inL = takes * in[0][i], inR = takes * in[1][i];
                const float toL = inL + backL, toR = inR + backR;
                to[0][i] = toL + hop * (0.5f * (inL + inR) + backR - toL);
                to[1][i] = toR + hop * (backL - toR);
            }
            float* y[2] { to[0] + done, to[1] + done };
            with (*this, t, [&] (auto& type) { type.record (y, m); });
        };
        const auto blend = [&] (Pair& a, const Pair& b)
        {
            for (auto c : { 0, 1 })
                for (int i = done; i < done + m; ++i) a[c][i] += juce::jlimit (0.0f, 1.0f, fade + fadeStep * (float) (i + 1)) * (b[c][i] - a[c][i]);
        };
        play (now, round, wet);
        if (changing)
        {
            play (next, otherRound, otherWet);
            blend (round, otherRound);
            blend (wet, otherWet);
        }
        record (now, on);
        if (changing)
        {
            record (next, otherOn);
            blend (on, otherOn);
        }
        for (int i = done; i < done + m; ++i)
        {
            line.write (on[0][i], on[1][i]);
            line.advance();
        }
        done += m;
    }
    if (changing)
    {
        fade += fadeStep * (float) n;
        if (fade >= 1.0f) now = next;
    }

    // ducked to silence is not rung out: what counts is the sound before it
    const float loudest = juce::jmax (fx::peakOf (wet[0], n), fx::peakOf (wet[1], n));
    const float ms = 1000.0f * (float) chunk.seconds;
    ducker.process (wet[0], wet[1], n, p.duck, p.playing, juce::jlimit (150.0f, 220.0f, 0.4f * ms), juce::jlimit (70.0f, 160.0f, 0.22f * ms));
    ducking.store (ducker.reduction(), std::memory_order_relaxed);
    insert.finish (x, wet[0], wet[1], n, (int) (with (*this, next, [] (auto& type) { return type.longestGap(); }) * fs), loudest);
}

} // namespace stg
