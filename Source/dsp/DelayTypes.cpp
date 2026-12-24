#include "DelayTypes.h"
#include <numeric>

namespace stg::fx
{

using namespace st::dsp;

namespace
{
    constexpr float kLoopLowCutHz = 80.0f;               // the repeats don't pile up lows

    // The tape
    constexpr float kTapeInHz = 9000.0f;
    constexpr float kTapeFull = 0.36f;                   // where it bends
    // The bucket brigade
    constexpr float kChipLowHz = 90.0f;
    constexpr float kChipDrive = 1.5f, kChipFull = 1.6f;
    constexpr float kLeastLevel = 0.04f;                 // the compressor lifts nothing below it: then the pair only expands
    constexpr float kChipSecond = 0.10f, kChipThird = 0.055f;                  // its bend, the same at every level
    // The smear
    constexpr std::array<double, SmearEcho::kStages> kSmearMs { 1.1, 1.9, 3.1, 4.3, 6.7, 8.9, 13.7, 19.1, 23.3, 27.7 };
    constexpr double kSmearSide = 1.07;                  // the right side's are longer: the repeats grow wide
    constexpr double kSmearFrom = 0.33;                  // seconds: shorter times have shorter ones, together at most a third
    constexpr double kSmearSwing = 0.3;                  // ms: two of them move, so that nothing rings

    /** A soft limit at 1, close to tanh. */
    inline float bend (float x) noexcept { x = juce::jlimit (-3.0f, 3.0f, x); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }
    inline float share (float knob) noexcept { return juce::jlimit (0.0f, 1.0f, knob * 0.1f); }
    inline double smearScale (double seconds) noexcept { return juce::jmin (1.0, seconds / kSmearFrom); }
    inline float smearGain (float mod) noexcept { return 0.25f + 0.35f * share (mod); }
}

//==============================================================================
void ReadHead::aim (double left, double right, int n, const EchoLine& line) noexcept
{
    const double goal[2] { left, right };
    for (size_t c = 0; c < 2; ++c)
    {
        const double end = juce::jlimit (4.0, (double) line.maximum(), goal[c]);
        from[c] = fresh ? end : at[c];
        step[c] = (end - from[c]) / (double) n;
        at[c] = end;
    }
    fresh = false;
}

void ReadHead::read (const EchoLine& line, int done, int m, float* l, float* r) const noexcept
{
    for (int i = 0; i < m; ++i)
    {
        // the line has not moved on yet: look i samples less far back
        const double t = (double) (done + i + 1);
        l[i] = line.read (0, from[0] + step[0] * t - (double) i);
        r[i] = line.read (1, from[1] + step[1] * t - (double) i);
    }
}

int ReadHead::reach() const noexcept
{
    return juce::jlimit (1, kMaxChunk, (int) juce::jmin (from[0], at[0], from[1], at[1]) - 2);
}

double GlidingTime::move (double goal, int n) noexcept
{
    const double seconds = n / fs, wanted = (double) blockCoeff (90.0, fs, n) * (goal - time);
    time += juce::jlimit (-seconds, 0.75 * seconds, wanted);
    if (std::abs (goal - time) < 1.0e-6) time = goal;
    return time;
}

//==============================================================================
void Transport::prepare (double sampleRate, Kind k)
{
    fs = sampleRate;
    kind = k;
    tick = 32 * juce::jmax (1, juce::roundToInt (fs / 48000.0));
    tickSeconds = tick / fs;
    corner = 1.0 - std::exp (-kTwoPi * (kind == Kind::tape ? 0.9 : 4.0) * tickSeconds);
    pull = 1.0 - std::exp (-tickSeconds / (kind == Kind::tape ? 0.35 : 0.06));
    past.assign ((size_t) juce::nextPowerOfTwo ((int) std::ceil (2.7 / tickSeconds)), 0.0);
    start (0.38);
}

void Transport::start (double seconds) noexcept
{
    last = at = 0;
    into = 0;
    past[0] = 0.0;
    now = seconds;
    speed = rate = before = 1.0 / seconds;
    turns = {};
    drift = {};
    random.setSeed (20);
}

double Transport::wobble (float mod) noexcept
{
    const double m = (double) share (mod);
    const auto spin = [this] (double& turn, double hz) { turn += hz * tickSeconds; turn -= std::floor (turn); };
    if (kind == Kind::clock)
    {
        // a slow triangle with soft corners
        spin (turns[0], 0.55 + 0.5 * m);
        drift[0] += corner * (4.0 * std::abs (turns[0] - 0.5) - 1.0 - drift[0]);
        return 0.011 * m * std::sqrt (m) * drift[0];
    }
    // the reel turns unevenly, the capstan with its first three harmonics, and the whole drifts like noise below 1 Hz
    drift[0] += corner * ((2.0 * random.nextDouble() - 1.0) * std::sqrt (3.0 / corner) - drift[0]);
    drift[1] += corner * (drift[0] - drift[1]);
    spin (turns[0], 0.83);
    spin (turns[1], 7.3 * (1.0 + 0.02 * drift[1]));
    if (m <= 0.0) return 0.0;
    const double a = kTwoPi * turns[1], depth = std::pow (m, 1.6);
    const double flutter = (std::sin (a) + 0.70 * std::sin (2.0 * a + 1.3) + 1.29 * std::sin (3.0 * a + 2.6)) / 1.63;
    return 0.0042 * depth * std::sin (kTwoPi * turns[0]) + 0.0022 * depth * flutter + 0.0028 * std::pow (m, 1.3) * drift[1];
}

void Transport::turn (double goal, float mod) noexcept
{
    const double set = 1.0 / goal;
    if (! juce::exactlyEqual (speed, set))
    {
        // the motor pulls it to the new speed, by an octave per pass at most
        const double way = std::log2 (set / speed), most = tickSeconds / juce::jmax (now, 0.01);
        speed = std::abs (way) < 1.0e-6 ? set : speed * std::exp2 (juce::jlimit (-most, most, pull * way));
    }
    rate = speed * (1.0 + wobble (mod));
}

double Transport::move (double goal, float mod, int n) noexcept
{
    const auto mask = (int64_t) past.size() - 1;
    for (int left = n; left > 0;)
    {
        const int m = juce::jmin (left, tick - into);
        left -= m;
        into += m;
        if (into < tick) break;
        const double p = past[(size_t) (last & mask)] + rate * tickSeconds;
        past[(size_t) (++last & mask)] = p;
        into = 0;
        turn (goal, mod);
    }
    const double head = past[(size_t) (last & mask)] + rate * into / fs, wanted = head - 1.0;
    if (wanted < 0.0) return now = ((double) last * tick + into) / fs - wanted / before;
    while (at < last && past[(size_t) ((at + 1) & mask)] <= wanted) ++at;      // it only ever moves on
    const double p = past[(size_t) (at & mask)], next = at < last ? past[(size_t) ((at + 1) & mask)] : head;
    const double part = (wanted - p) / (next - p) * (at < last ? tick : into);
    return now = ((double) (last - at) * tick + into - part) / fs;
}

//==============================================================================
float CleanEcho::toneHz (float tone) noexcept { return 1000.0f * std::pow (20.0f, share (tone)); }

void CleanEcho::prepare (double sampleRate)
{
    fs = sampleRate;
    glide.prepare (fs);
    for (auto* cut : { &low, &wetLow })   cut->prepare (fs, true);
    for (auto* cut : { &high, &wetHigh }) cut->prepare (fs, false, 0.6);
    start (0.38);
}

void CleanEcho::start (double seconds) noexcept
{
    glide.start (seconds);
    head.reset();
    low.reset();
    high.reset();
    phase = depth = 0.0;
    rest = 0;
}

int CleanEcho::aim (const EchoChunk& c) noexcept
{
    const double time = glide.move (c.seconds, c.n), place = time * fs - 1.0;
    head.aim (place, place, c.n, c.line);

    // up to 12 cents either way at 0.8 Hz: 1.4 ms
    const double m = (double) share (c.p.mod), goal = juce::jmin (0.0014 * m * m, 0.3 * time);
    if (rest == 0 && goal > 0.0)
    {
        wetLow = low;                                    // where the loop's are: it comes in without a step
        wetHigh = high;
        chorus = head;
        phase = 0.0;
    }
    if (goal > 0.0 || depth > 0.0) rest = (int) (0.1 * fs);
    else rest = juce::jmax (0, rest - c.n);
    if (rest == 0) return head.reach();
    depth += (double) blockCoeff (60.0, fs, c.n) * (goal - depth);
    if (std::abs (goal - depth) < 1.0e-8) depth = goal;
    phase += 0.8 * c.n / fs;
    phase -= std::floor (phase);
    // The sides sway together up to Mod 4, then more and more apart, to a quarter turn at 10. A little apart is the worst: the few
    // tenths of a millisecond between them are half a wave of the presence, which mono then loses.
    const double apart = 0.25 * smooth ((std::sqrt (depth / 0.0014) - 0.4) / 0.6);
    chorus.aim (place + depth * fs * std::sin (kTwoPi * phase), place + depth * fs * std::sin (kTwoPi * (phase - apart)), c.n, c.line);
    return juce::jmin (head.reach(), chorus.reach());
}

void CleanEcho::play (const EchoChunk& c, int done, int m, float* const* loop, float* const* wet) noexcept
{
    const float hz = toneHz (c.p.tone);
    head.read (c.line, done, m, loop[0], loop[1]);
    low.process (loop[0], loop[1], m, kLoopLowCutHz);
    high.process (loop[0], loop[1], m, hz);
    if (rest == 0)
    {
        for (int s = 0; s < 2; ++s) std::copy_n (loop[s], m, wet[s]);
        return;
    }
    chorus.read (c.line, done, m, wet[0], wet[1]);
    wetLow.process (wet[0], wet[1], m, kLoopLowCutHz);
    wetHigh.process (wet[0], wet[1], m, hz);
}

//==============================================================================
void TapeEcho::prepare (double sampleRate)
{
    fs = sampleRate;
    transport.prepare (fs, Transport::Kind::tape);
    in.prepare (fs, false);
    low.prepare (fs, true);
    high.prepare (fs, false, 0.58);
    bump.prepare (2);
    bump.setParameters (BiquadType::peak, fs, 105.0, 0.9, 2.5);
    start (0.38);
}

void TapeEcho::start (double seconds) noexcept
{
    transport.start (seconds);
    head.reset();
    for (auto* cut : { &in, &low, &high }) cut->reset();
    bump.reset();
}

int TapeEcho::aim (const EchoChunk& c) noexcept
{
    const double place = transport.move (c.seconds, c.p.mod, c.n) * fs - 1.0;
    head.aim (place, place, c.n, c.line);
    return head.reach();
}

void TapeEcho::play (const EchoChunk& c, int done, int m, float* const* loop, float* const* wet) noexcept
{
    head.read (c.line, done, m, loop[0], loop[1]);
    low.process (loop[0], loop[1], m, kLoopLowCutHz);
    high.process (loop[0], loop[1], m, 1400.0f * std::pow (6.3f, share (c.p.tone)));
    for (int s = 0; s < 2; ++s) std::copy_n (loop[s], m, wet[s]);
    bump.process (wet[0], wet[1], m);                    // once, where it is heard: in the loop it would take over
}

void TapeEcho::record (float* const* x, int m) noexcept
{
    in.process (x[0], x[1], m, kTapeInHz);               // what would fold back goes before the bend
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < m; ++i) x[s][i] = kTapeFull * bend (x[s][i] / kTapeFull);
}

//==============================================================================
float BucketEcho::toneHz (float tone, double seconds) noexcept
{
    // half the clock is what the chip can carry, and a longer time is a slower clock
    return juce::jlimit (700.0f, 7000.0f, 3000.0f * (float) std::pow (0.3 / seconds, 0.4) * std::exp2 ((10.0f * share (tone) - 6.0f) / 3.0f));
}

void BucketEcho::prepare (double sampleRate)
{
    fs = sampleRate;
    transport.prepare (fs, Transport::Kind::clock);
    in.prepare (fs, false);
    first.prepare (fs, false, 0.54);
    second.prepare (fs, false, 1.0);
    low.prepare (fs, true);
    follow = blockCoeff (8.0, fs, 1);
    drain = (float) (1.0 - std::exp (-kTwoPi * 15.0 / fs));
    start (0.38);
}

void BucketEcho::start (double seconds) noexcept
{
    transport.start (seconds);
    head.reset();
    for (auto* cut : { &in, &first, &second, &low }) cut->reset();
    chips.fill ({});
}

int BucketEcho::aim (const EchoChunk& c) noexcept
{
    const double place = transport.move (c.seconds, c.p.mod, c.n) * fs - 1.0;
    head.aim (place, place, c.n, c.line);
    hz = 1.25f * toneHz (c.p.tone, transport.steady());
    return head.reach();
}

void BucketEcho::play (const EchoChunk& c, int done, int m, float* const* loop, float* const* wet) noexcept
{
    head.read (c.line, done, m, loop[0], loop[1]);
    first.process (loop[0], loop[1], m, hz);
    second.process (loop[0], loop[1], m, hz);
    low.process (loop[0], loop[1], m, kChipLowHz);
    for (int s = 0; s < 2; ++s) std::copy_n (loop[s], m, wet[s]);
}

void BucketEcho::record (float* const* x, int m) noexcept
{
    in.process (x[0], x[1], m, hz);
    for (size_t s = 0; s < 2; ++s)
    {
        auto chip = chips[s];
        for (int i = 0; i < m; ++i)
        {
            float y = kChipDrive * x[s][i] / juce::jmax (chip.in, kLeastLevel);
            chip.in += follow * (juce::jmin (std::abs (y), 2.0f) - chip.in);
            y = kChipFull * bend (y / kChipFull);
            y -= y * y * (kChipSecond + kChipThird * y);
            chip.dc += drain * (y - chip.dc);
            y -= chip.dc;
            x[s][i] = y * chip.out / kChipDrive;
            chip.out += follow * (std::abs (y) - chip.out);
        }
        chips[s] = { flushDenormal (chip.in), flushDenormal (chip.out), flushDenormal (chip.dc) };
    }
}

//==============================================================================
void SmearEcho::prepare (double sampleRate)
{
    fs = sampleRate;
    glide.prepare (fs);
    low.prepare (fs, true);
    high.prepare (fs, false, 0.6);
    size = juce::nextPowerOfTwo ((int) std::ceil (0.001 * fs * (kSmearMs.back() * kSmearSide + kSmearSwing)) + 8);
    mask = size - 1;
    cells.assign ((size_t) (2 * kStages * size), 0.0f);
    warmStep = (float) (1.0 / (0.01 * fs));
    start (0.38);
}

void SmearEcho::start (double seconds) noexcept
{
    glide.start (seconds);
    head.reset();
    low.reset();
    high.reset();
    std::fill (cells.begin(), cells.end(), 0.0f);
    pos = 0;
    turns = { 0.0, 0.5 };
    warm = 0.0f;
    fresh = true;
}

double SmearEcho::spread (float mod, double seconds) noexcept
{
    // of one allpass: its length times sqrt (2 g^2 / (1 - g^2))
    const double g = (double) smearGain (mod), squares = std::inner_product (kSmearMs.begin(), kSmearMs.end(), kSmearMs.begin(), 0.0);
    return 0.001 * smearScale (seconds) * std::sqrt (2.0 * squares * g * g / (1.0 - g * g));
}

double SmearEcho::settling() const noexcept
{
    return 0.001 * kSmearSide * std::accumulate (kSmearMs.begin(), kSmearMs.end(), 0.0) * smearScale (time());
}

int SmearEcho::aim (const EchoChunk& c) noexcept
{
    const double time = glide.move (c.seconds, c.n), scale = smearScale (time);
    const bool settled = juce::exactlyEqual (time, c.seconds);
    const float m = share (c.p.mod), goal = smearGain (c.p.mod);
    gainFrom = fresh ? goal : gain;
    gain = gainFrom + (fresh ? 0.0f : blockCoeff (20.0, fs, c.n) * (goal - gainFrom));
    gainStep = (gain - gainFrom) / (float) c.n;
    turns[0] += 0.31 * c.n / fs;
    turns[1] += 0.43 * c.n / fs;
    for (auto& t : turns) t -= std::floor (t);

    // An allpass's sound comes, on the whole, as late as it is long, and g spreads it. The head goes ahead by the lengths less one
    // spread: so a sixth of every repeat has come by its beat, which is where the ear puts it, however far it has dissolved.
    double ahead[2] {};
    for (size_t s = 0; s < 2; ++s)
        for (size_t k = 0; k < (size_t) kStages; ++k)
        {
            auto& length = lengths[s][k];
            double to = 0.001 * fs * scale * kSmearMs[k] * (s == 0 ? 1.0 : kSmearSide);
            to = juce::jmax (1.0, settled ? std::round (to) : to);
            ahead[s] += to;
            if (k == 7 || k == 9) to += 0.001 * fs * scale * kSmearSwing * (double) m * std::sin (kTwoPi * (turns[k == 7 ? 0 : 1] + 0.25 * (double) s));
            to = juce::jmax (1.0, to);
            length.from = fresh ? to : length.at;
            length.step = (to - length.from) / (double) c.n;
            length.at = to;
        }
    const double wanted = spread (c.p.mod, time) * fs;
    behind = fresh ? wanted : behind + juce::jlimit (-0.03 * c.n, 0.03 * c.n, wanted - behind);        // half a semitone at most while Mod turns
    fresh = false;
    const double place = time * fs - 1.0 + behind;
    head.aim (place - ahead[0], place - ahead[1], c.n, c.line);
    return head.reach();
}

void SmearEcho::play (const EchoChunk& c, int done, int m, float* const* loop, float* const* wet) noexcept
{
    head.read (c.line, done, m, loop[0], loop[1]);
    for (int i = 0; i < m && warm < 1.0f; ++i)
    {
        warm = juce::jmin (1.0f, warm + warmStep);
        for (int s = 0; s < 2; ++s) loop[s][i] *= warm;
    }
    for (size_t s = 0; s < 2; ++s)
        for (size_t k = 0; k < (size_t) kStages; ++k)
        {
            float* x = loop[s];
            float* cell = cells.data() + (size_t) size * (s * (size_t) kStages + k);
            const auto length = lengths[s][k];
            const auto pass = [&] (auto&& read)
            {
                for (int i = 0; i < m; ++i)
                {
                    const float g = gainFrom + gainStep * (float) (done + i + 1), late = read (pos + i, i), v = x[i] + g * late;
                    cell[(pos + i) & mask] = v;
                    x[i] = late - g * v;
                }
            };
            if (juce::exactlyEqual (length.step, 0.0) && juce::exactlyEqual (length.at, std::floor (length.at)))
                pass ([this, cell, d = (int) length.at] (int p, int) { return cell[(p - d) & mask]; });
            else
                pass ([&] (int p, int i)
                {
                    const double d = length.from + length.step * (double) (done + i + 1);
                    const int whole = (int) d;
                    const float t = (float) (d - whole), b = cell[(p - whole) & mask], e = cell[(p - whole - 1) & mask];
                    if (whole < 2) return b + t * (e - b);
                    return cubic (cell[(p - whole + 1) & mask], b, e, cell[(p - whole - 2) & mask], t);
                });
        }
    pos = (pos + m) & mask;
    low.process (loop[0], loop[1], m, kLoopLowCutHz);
    high.process (loop[0], loop[1], m, 0.8f * CleanEcho::toneHz (c.p.tone));
    for (int s = 0; s < 2; ++s) std::copy_n (loop[s], m, wet[s]);
}

//==============================================================================
void ReverseEcho::prepare (double sampleRate)
{
    fs = sampleRate;
    glide.prepare (fs);
    low.prepare (fs, true);
    high.prepare (fs, false, 0.6);
    start (0.38);
}

void ReverseEcho::start (double seconds) noexcept
{
    glide.start (seconds);
    head.reset();
    low.reset();
    high.reset();
    age = {};
    sides = { Side::middle, Side::middle };
    newest = still = 0;
    faded = fade = 1;
    again = false;
}

int ReverseEcho::aim (const EchoChunk& c) noexcept
{
    const double place = glide.move (c.seconds, c.n) * fs - 1.0;
    head.aim (place, place, c.n, c.line);
    readBack (c);
    return head.reach();
}

double ReverseEcho::edgeSeconds (float mod, double seconds) noexcept
{
    const double widest = juce::jmin (0.35 * pieceSeconds (seconds), kMostFade);
    return kLeastFade + (widest - kLeastFade) * std::pow ((double) share (mod), 1.2);
}

void ReverseEcho::readBack (const EchoChunk& c) noexcept
{
    const int length = (int) (fs * pieceSeconds (c.seconds)), edge = (int) (fs * edgeSeconds (c.p.mod, c.seconds));

    // a phrase after a pause: what is played from here on comes back as one piece
    if (c.p.playing > 0.05f)
    {
        again = again || still > length;
        still = 0;
    }
    else still = juce::jmin (still + c.n, length + 1);

    for (int i = 0; i < c.n; ++i)
    {
        if (faded >= fade && (again || age[(size_t) newest] >= length))
        {
            const auto before = sides[(size_t) newest];
            newest = 1 - newest;
            age[(size_t) newest] = faded = 0;
            fade = edge;
            // ping-pong: the pieces change sides, the first one of a phrase (the next) is on the left
            sides[(size_t) newest] = ! c.p.pingPong ? Side::middle : again || before == Side::left ? Side::right : Side::left;
            again = false;
        }
        float l = 0.0f, r = 0.0f;
        const auto add = [&] (size_t h, float g)
        {
            // the newest sample first, then further back by one while the present moves on by one
            const double d = (double) (2 * age[h]++ + 1 + c.n - i);
            const float a = g * c.history.read (0, d), b = g * c.history.read (1, d);
            if (sides[h] == Side::middle) { l += a; r += b; }
            else (sides[h] == Side::left ? l : r) += 0.5f * (a + b);
        };
        if (faded < fade)
        {
            // what the two read has nothing in common: equal power
            const float turn = 0.5f * (float) kPi * ((float) faded + 0.5f) / (float) fade;
            ++faded;
            add ((size_t) newest, std::sin (turn));
            add ((size_t) (1 - newest), std::cos (turn));
        }
        else add ((size_t) newest, 1.0f);
        piece[0][(size_t) i] = l;
        piece[1][(size_t) i] = r;
    }
}

void ReverseEcho::play (const EchoChunk& c, int done, int m, float* const* loop, float* const* wet) noexcept
{
    head.read (c.line, done, m, loop[0], loop[1]);
    for (int s = 0; s < 2; ++s) juce::FloatVectorOperations::add (loop[s], piece[(size_t) s].data() + done, m);
    low.process (loop[0], loop[1], m, kLoopLowCutHz);
    high.process (loop[0], loop[1], m, 0.8f * CleanEcho::toneHz (c.p.tone));
    for (int s = 0; s < 2; ++s) std::copy_n (loop[s], m, wet[s]);
}

} // namespace stg::fx
