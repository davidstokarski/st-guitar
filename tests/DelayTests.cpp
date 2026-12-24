#include "Harness.h"
#include "Guitar.h"
#include <dsp/Rack.h>
#include <map>

// The delay's types and its ducking, measured: that Clean is what it always was, that every type repeats in time and as loud as
// Clean, what each does to a repeat, that nothing clicks or runs away, and that the Listener knows playing from ringing.
namespace
{
using namespace stg;
using namespace st::dsp;
using stg::Delay;                        // not the shell's
using test::check;
using Buf = juce::AudioBuffer<float>;

constexpr double fs = 48000.0;
constexpr DelayType allTypes[] { DelayType::clean, DelayType::tape, DelayType::bucket, DelayType::smear, DelayType::reverse };
juce::String num (double v, int places = 2) { return places > 0 ? juce::String (v, places) : juce::String (juce::roundToInt (v)); }
juce::String nameOf (DelayType t) { return delayTypeNames[(int) t]; }

//==============================================================================
// Sounds
//==============================================================================
Buf silence (double rate, double seconds) { Buf b (2, (int) (rate * seconds)); b.clear(); return b; }

Buf sound (double rate, double seconds, const std::function<double (double)>& at)
{
    Buf b (2, (int) (rate * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) at (i / rate));
    return b;
}

/** Two low tones: whatever a switch or a knob adds above them is a click. */
Buf hum (double rate, double seconds)
{
    return sound (rate, seconds, [] (double t) { return juce::jmin (1.0, 20.0 * t) * (0.25 * std::sin (kTwoPi * 196.0 * t) + 0.2 * std::sin (kTwoPi * 294.0 * t + 1.0)); });
}

/** A short burst with soft edges, its middle at `middle` seconds. */
Buf burst (double rate, double seconds, double middle, double length, double hz, double peak = 0.25)
{
    return sound (rate, seconds, [=] (double t)
    {
        const double x = (t - middle) / length;
        return std::abs (x) < 0.5 ? peak * juce::square (std::cos (kPi * x)) * std::sin (kTwoPi * hz * (t - middle)) : 0.0;
    });
}

/** Strings plucked when and as hard as you like (partials that die away, the high ones sooner). */
struct Player
{
    double rate;
    Buf out;
    Player (double sampleRate, double seconds) : rate (sampleRate), out (silence (sampleRate, seconds)) {}
    void pluck (double at, double note, double level, double held, double ring = 4.0)
    {
        const double f0 = 440.0 * std::exp2 ((note - 69.0) / 12.0);
        const int from = (int) (at * rate), to = juce::jmin (out.getNumSamples(), (int) ((at + held + 0.1) * rate));
        for (int k = 1; k * f0 < 5000.0; ++k)
        {
            const double t60 = ring / (1.0 + 0.15 * k), a = level / k * std::abs (std::sin (0.55 * k));
            std::complex<double> z = std::polar (a, 0.9 * k);
            const auto turn = std::polar (std::pow (0.001, 1.0 / (t60 * rate)), kTwoPi * k * f0 / rate);
            for (int i = from; i < to; ++i, z *= turn)
            {
                const double t = (i - from) / rate, on = juce::jmin (1.0, t * 1000.0), let = t > held ? std::exp (-(t - held) / 0.012) : 1.0;
                for (int c = 0; c < 2; ++c) out.addSample (c, i, (float) (on * let * z.imag()));
            }
        }
    }
    void hiss (float db)
    {
        juce::Random r (4);
        const float g = dbToGain (db);
        for (int i = 0; i < out.getNumSamples(); ++i) { const float v = g * (r.nextFloat() * 2.0f - 1.0f); for (int c = 0; c < 2; ++c) out.addSample (c, i, v); }
    }
};

//==============================================================================
// Measures
//==============================================================================
template <class F> Buf through (const Buf& in, F&& effect, int chunk = kMaxChunk)
{
    Buf out;
    out.makeCopyOf (in);
    juce::ScopedNoDenormals quick;
    for (int s = 0; s < in.getNumSamples(); s += chunk)
    {
        const int n = juce::jmin (chunk, in.getNumSamples() - s);
        float* x[2] { out.getWritePointer (0, s), out.getWritePointer (1, s) };
        effect (x, n, s);
    }
    return out;
}

/** The plug-in's own defaults, only the repeats. */
DelayParams wet (DelayType type, float seconds = 0.38f, float feedback = 0.38f, float mod = 3.0f)
{
    DelayParams p;
    p.type = type;
    p.seconds = seconds;
    p.feedback = feedback;
    p.mod = mod;
    p.mix = 1.0f;
    return p;
}

using Change = std::function<void (DelayParams&, double seconds)>;
/** A delay from the start, its settings changed on the way. */
Buf play (const Buf& in, DelayParams p, double rate = fs, const Change& change = {}, int chunk = kMaxChunk)
{
    auto d = std::make_unique<Delay>();
    d->prepare (rate);
    return through (in, [&] (float** x, int n, int s) { if (change) change (p, s / rate); d->process (x, n, p); }, chunk);
}

float rms (const Buf& b, int c, double from, double to, double rate = fs)
{
    const int a = (int) (from * rate), e = juce::jmin (b.getNumSamples(), (int) (to * rate));
    return e > a ? gainToDb (b.getRMSLevel (c, a, e - a)) : kMinusInfDb;
}
float peak (const Buf& b, double from, double to, double rate = fs)
{
    const int a = (int) (from * rate), e = juce::jmin (b.getNumSamples(), (int) (to * rate));
    return e > a ? gainToDb (b.getMagnitude (a, e - a)) : kMinusInfDb;
}

Buf banded (const Buf& in, double rate, double low, double high)
{
    Buf b;
    b.makeCopyOf (in);
    for (double q : { 0.541, 1.307 })
    {
        Biquad l, h;
        l.prepare (2);
        h.prepare (2);
        if (low > 0.0)           { l.setParameters (BiquadType::highPass, rate, low, q); l.process (b, b.getNumSamples()); }
        if (high < 0.45 * rate)  { h.setParameters (BiquadType::lowPass, rate, high, q); h.process (b, b.getNumSamples()); }
    }
    return b;
}

/** The loudest 5 ms above 2.5 kHz against the whole, dB: what a click looks like over the low tones of hum(). */
float splatter (const Buf& b, double from, double rate = fs)
{
    const auto high = banded (banded (b, rate, 2500.0, 1.0e6), rate, 2500.0, 1.0e6);
    float most = kMinusInfDb;
    for (double t = from; t + 0.005 < b.getNumSamples() / rate; t += 0.005) for (int c = 0; c < 2; ++c) most = juce::jmax (most, rms (high, c, t, t + 0.005, rate));
    return most - rms (b, 0, from, 100.0, rate);
}

/** How loud it is to the ear, about: the mids count more than the lows. */
float loudness (const Buf& b, double from, double to)
{
    const auto k = banded (b, fs, 100.0, 1.0e6);
    return rms (k, 0, from, to);
}

/** Of a tone's harmonic, dB. */
double partial (const Buf& b, double hz, double from, double to)
{
    std::complex<double> sum;
    const int a = (int) (from * fs), e = (int) (to * fs);
    for (int i = a; i < e; ++i) sum += (double) b.getSample (0, i) * (0.5 - 0.5 * std::cos (kTwoPi * (i - a) / (e - a))) * std::polar (1.0, -kTwoPi * hz * i / fs);
    return 20.0 * std::log10 (4.0 * std::abs (sum) / (e - a) + 1.0e-12);
}

/** When this share of the sound in a stretch has come, seconds. */
double arrival (const Buf& b, int c, double from, double to, double share)
{
    const int a = (int) (from * fs), e = juce::jmin (b.getNumSamples(), (int) (to * fs));
    double all = 0.0, sum = 0.0;
    for (int i = a; i < e; ++i) all += juce::square ((double) b.getSample (c, i));
    for (int i = a; i < e; ++i) if ((sum += juce::square ((double) b.getSample (c, i))) >= share * all) return i / fs;
    return to;
}

//==============================================================================
/** The delay as it was before it had types, word for word: sessions made with it must not change by a bit. */
class FirstDelay
{
public:
    void prepare (double sampleRate)
    {
        rate = sampleRate;
        insert.prepare (rate);
        line.prepare ((int) (rate * ((double) Delay::kMaxSeconds + 0.05)));
        low.prepare (rate, true);
        high.prepare (rate, false, 0.6);
    }

    void process (float* const* x, int n, const DelayParams& p) noexcept
    {
        if (! insert.begin (p.on, p.mix)) return;
        const double goal = juce::jlimit (0.001, (double) Delay::kMaxSeconds, (double) p.seconds), seconds = n / rate;
        const bool first = insert.justStarted();
        if (first)
        {
            line.clear();
            low.reset();
            high.reset();
            time = goal;
        }
        const double wanted = (double) fx::blockCoeff (90.0, rate, n) * (goal - time);
        time += juce::jlimit (-seconds, 0.75 * seconds, wanted);
        if (std::abs (goal - time) < 1.0e-6) time = goal;
        const auto glide = [] (float& value, float to, float k) { value += k * (to - value); if (std::abs (to - value) < 1.0e-5f) value = to; };
        const float k = first ? 1.0f : fx::blockCoeff (20.0, rate, n);
        const float feedbackFrom = first ? 0.98f * p.feedback : feedback, bounceFrom = first ? (p.pingPong ? 1.0f : 0.0f) : bounce;
        if (first) { feedback = feedbackFrom; bounce = bounceFrom; }
        glide (feedback, juce::jlimit (0.0f, 0.98f, 0.98f * p.feedback), k);
        glide (bounce, p.pingPong ? 1.0f : 0.0f, k);
        const double end = juce::jlimit (4.0, (double) line.maximum(), time * rate - 1.0), from = first ? end : reads, step = (end - from) / (double) n;
        reads = end;
        float l[kMaxChunk], r[kMaxChunk], inL[kMaxChunk], inR[kMaxChunk];
        insert.send (x, inL, inR, n);
        const int piece = juce::jlimit (1, kMaxChunk, (int) juce::jmin (from, end) - 2);
        for (int done = 0; done < n;)
        {
            const int m = juce::jmin (piece, n - done);
            for (int i = 0; i < m; ++i)
            {
                const double t = (double) (done + i + 1);
                l[done + i] = line.read (0, from + step * t - (double) i);
                r[done + i] = line.read (1, from + step * t - (double) i);
            }
            low.process (l + done, r + done, m, 80.0f);
            high.process (l + done, r + done, m, 1000.0f * std::pow (20.0f, juce::jlimit (0.0f, 10.0f, p.tone) * 0.1f));
            for (int i = done; i < done + m; ++i)
            {
                const float t = (float) (i + 1) / (float) n;
                const float back = feedbackFrom + t * (feedback - feedbackFrom), hop = bounceFrom + t * (bounce - bounceFrom);
                const float backL = back * juce::jlimit (-2.0f, 2.0f, l[i]), backR = back * juce::jlimit (-2.0f, 2.0f, r[i]);
                const float toL = inL[i] + backL, toR = inR[i] + backR;
                line.write (toL + hop * (0.5f * (inL[i] + inR[i]) + backR - toL), toR + hop * (backL - toR));
                line.advance();
            }
            done += m;
        }
        insert.finish (x, l, r, n, (int) ((time + 0.1) * rate));
    }

private:
    double rate = 48000.0, time = 0.0, reads = 0.0;
    fx::Insert insert;
    fx::EchoLine line;
    fx::Cut low, high;
    float feedback = 0.0f, bounce = 0.0f;
};

test::Suite sSame ("delay: Clean is what it was before there were types, bit for bit", []
{
    for (double rate : { 44100.0, 192000.0 })
        for (int chunk : { 64, 13 })
        {
            juce::Random r (5);
            Buf in (2, (int) (rate * 2.5));
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (c, i, 0.3f * (r.nextFloat() * 2.0f - 1.0f));
            FirstDelay was;
            was.prepare (rate);
            auto is = std::make_unique<Delay>();
            is->prepare (rate);
            DelayParams p;
            int next = 0;
            const auto settings = [&] (int s)
            {
                if (s < next) return;
                next = s + (int) (rate * 0.12);
                p.on = r.nextInt (12) > 0;
                p.pingPong = r.nextBool();
                p.seconds = std::pow (10.0f, r.nextFloat() * 3.3f - 3.0f);
                p.feedback = 0.95f * r.nextFloat();
                p.tone = 10.0f * r.nextFloat();
                p.mix = r.nextInt (8) == 0 ? 0.0f : r.nextFloat();
                p.playing = r.nextFloat();                               // heard, but Duck is at 0
            };
            const auto a = through (in, [&] (float** x, int n, int s) { settings (s); was.process (x, n, p); }, chunk);
            r.setSeed (5);
            for (int i = 0; i < 2 * in.getNumSamples(); ++i) r.nextFloat();
            p = {};
            next = 0;
            const auto b = through (in, [&] (float** x, int n, int s) { settings (s); is->process (x, n, p); }, chunk);
            int differ = 0;
            for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) differ += juce::exactlyEqual (a.getSample (c, i), b.getSample (c, i)) ? 0 : 1;
            check (differ == 0, num (rate, 0) + " Hz, chunks of " + juce::String (chunk) + ": " + juce::String (differ) + " samples differ");
        }
});

//==============================================================================
test::Suite sTime ("delay: every type repeats in time, and as loud as Clean", []
{
    // the first, second and third repeat of a burst: its middle, or (Smear) the point where a sixth of it has come
    for (auto type : allTypes)
    {
        if (type == DelayType::reverse) continue;                        // backwards: below
        juce::String line;
        for (float seconds : { 0.06f, 0.25f, 0.9f })
            for (float mod : { 0.0f, 10.0f })
            {
                const auto in = burst (fs, 0.2 + 3.6 * (double) seconds, 0.1, 0.012, 1000.0);
                const auto out = play (in, wet (type, seconds, 0.5f, mod));
                const double share = type == DelayType::smear ? 0.16 : 0.5, start = arrival (in, 0, 0.0, 0.2, share);
                line << "  " << num (1000.0 * (double) seconds, 0) << (mod > 0.0f ? " (Mod 10):" : ":");
                for (int k = 1; k <= (type == DelayType::smear && mod > 0.0f ? 1 : 3); ++k)
                {
                    const double beat = 0.1 + k * (double) seconds, off = arrival (out, 0, beat - 0.5 * (double) seconds, beat + 0.5 * (double) seconds, share) - start - k * (double) seconds;
                    line << " " << num (1000.0 * off);
                    // at Mod 10 every pass may move it: by the chorus's 1.4 ms, by up to 4 ms in the machines; what is dissolved is less exact
                    const double allowed = type == DelayType::smear ? 2.0 + 0.02 * k * 1000.0 * juce::jmin (0.33, (double) seconds) : mod <= 0.0f ? 1.5 : type == DelayType::clean ? 0.5 + 1.4 * k : 1.0 + 4.0 * k;
                    check (std::abs (1000.0 * off) < allowed, nameOf (type) + ", " + num (seconds, 3) + " s, Mod " + num (mod, 0) + ", repeat " + juce::String (k) + " is " + num (1000.0 * off) + " ms off");
                }
            }
        std::cout << "  " << nameOf (type) << ", ms off the beat:" << line << std::endl;
    }

    TestGuitar guitar (11);
    Buf strum (2, (int) (fs * 5.0));
    guitar.render (strum, fs);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < strum.getNumSamples(); ++i) strum.setSample (c, i, 0.4f * std::tanh (12.0f * strum.getSample (c, i)));
    strum = banded (strum, fs, 90.0, 4800.0);                             // as from an amp and its cab
    const float clean = loudness (play (strum, wet (DelayType::clean)), 1.0, 5.0);
    juce::String line;
    for (auto type : allTypes)
    {
        const float apart = loudness (play (strum, wet (type)), 1.0, 5.0) - clean;
        line << "  " << nameOf (type) << " " << num (apart);
        check (std::abs (apart) < 1.5f, nameOf (type) + " is " + num (apart) + " dB louder than Clean");
    }
    std::cout << "  against Clean, dB:" << line << std::endl;
});

test::Suite sColour ("delay: what each type does to a repeat", []
{
    // the highs of the first and the fourth repeat (a burst of noise), against its mids: each type is darker than the one before
    juce::Random r (2);
    auto in = silence (fs, 2.2);
    for (int i = 0; i < 4800; ++i) for (int c = 0; c < 2; ++c) in.setSample (c, i + 960, 0.2f * (r.nextFloat() * 2.0f - 1.0f));
    std::map<DelayType, std::array<float, 2>> dark;
    for (auto type : { DelayType::clean, DelayType::tape, DelayType::bucket })
    {
        const auto out = play (in, wet (type, 0.4f, 0.6f, 0.0f)), mids = banded (out, fs, 300.0, 1000.0), highs = banded (out, fs, 3000.0, 6000.0);
        for (int k : { 1, 4 }) dark[type][k == 1 ? 0 : 1] = rms (highs, 0, 0.4 * k, 0.4 * k + 0.15) - rms (mids, 0, 0.4 * k, 0.4 * k + 0.15);
        std::cout << "  " << nameOf (type) << ": 3 to 6 kHz against the mids " << num (dark[type][0], 1) << " dB, " << num (dark[type][1], 1) << " dB on the fourth repeat" << std::endl;
    }
    for (int k = 0; k < 2; ++k)
        check (dark[DelayType::tape][(size_t) k] < dark[DelayType::clean][(size_t) k] - 1.5f && dark[DelayType::bucket][(size_t) k] < dark[DelayType::tape][(size_t) k] - 6.0f, "Clean, Tape, Analog: each darker than the last");
    check (dark[DelayType::clean][1] < dark[DelayType::clean][0] - 5.0f, "and every repeat darker than the one before");
    check (fx::BucketEcho::toneHz (6.0f, 1.0) < 0.6f * fx::BucketEcho::toneHz (6.0f, 0.2), "Analog: a longer time is darker");

    // distortion of the first repeat of a 440 Hz tone
    const auto harmonics = [] (DelayType type, float db)
    {
        const double a = dbToGain (db);
        const auto out = play (sound (fs, 1.0, [a] (double t) { return a * std::sin (kTwoPi * 440.0 * t); }), wet (type, 0.1f, 0.0f, 0.0f));
        const double first = partial (out, 440.0, 0.5, 1.0);
        return std::array<double, 2> { partial (out, 880.0, 0.5, 1.0) - first, partial (out, 1320.0, 0.5, 1.0) - first };
    };
    const auto clean = harmonics (DelayType::clean, -6.0f), tapeSoft = harmonics (DelayType::tape, -30.0f), tapeLoud = harmonics (DelayType::tape, -12.0f),
               chipSoft = harmonics (DelayType::bucket, -30.0f), chipLoud = harmonics (DelayType::bucket, -12.0f);
    std::cout << "  2nd / 3rd harmonic, dB: Tape " << num (tapeSoft[0], 0) << " / " << num (tapeSoft[1], 0) << " at -30 dBFS, " << num (tapeLoud[0], 0) << " / " << num (tapeLoud[1], 0) << " at -12; Analog "
              << num (chipSoft[0], 0) << " / " << num (chipSoft[1], 0) << " and " << num (chipLoud[0], 0) << " / " << num (chipLoud[1], 0) << std::endl;
    check (clean[0] < -90.0 && clean[1] < -90.0, "Clean adds nothing");
    check (tapeSoft[1] < -58.0 && tapeLoud[1] > -36.0 && tapeLoud[1] < -24.0 && tapeLoud[0] < -90.0, "Tape: clean when soft, bends evenly when loud");
    check (chipSoft[0] > -42.0 && chipLoud[0] > -34.0 && chipSoft[0] > chipSoft[1] && chipLoud[0] > chipLoud[1], "Analog: a little dirt at every level, mostly the second");

    // Smear: a repeat keeps its energy and spreads; Mod is how far, and the sides go apart
    const auto tick = burst (fs, 1.4, 0.1, 0.006, 1200.0);
    float width[2] {};
    for (int m = 0; m < 2; ++m)
    {
        const auto out = play (tick, wet (DelayType::smear, 0.5f, 0.5f, 10.0f * (float) m)), plain = play (tick, wet (DelayType::clean, 0.5f, 0.5f, 0.0f));
        width[m] = (float) (1000.0 * (arrival (out, 0, 0.4, 0.85, 0.9) - arrival (out, 0, 0.4, 0.85, 0.1)));
        check (std::abs (rms (out, 0, 0.4, 0.85) - rms (plain, 0, 0.4, 0.85)) < 1.0f, "Smear: as much sound as before");
    }
    std::cout << "  Smear: 80 % of a tick comes within " << num (width[0], 0) << " ms at Mod 0, " << num (width[1], 0) << " ms at 10" << std::endl;
    check (width[0] > 25.0f && width[1] > 2.0f * width[0], "Smear dissolves with Mod");
});

test::Suite sMono ("delay: a little Mod on Clean leaves the echo whole in mono", []
{
    // the same noise on both sides: what the middle keeps of the echo's presence, where a few tenths of a millisecond are half a wave
    juce::Random r (6);
    auto in = silence (fs, 5.0);
    for (int i = 0; i < in.getNumSamples(); ++i) { const float v = 0.2f * (r.nextFloat() * 2.0f - 1.0f); for (int c = 0; c < 2; ++c) in.setSample (c, i, v); }
    const auto lost = [&] (float mod)
    {
        const auto out = banded (play (in, wet (DelayType::clean, 0.2f, 0.0f, mod)), fs, 2000.0, 5000.0);
        auto mid = out;
        mid.addFrom (0, 0, out, 1, 0, out.getNumSamples());
        mid.applyGain (0.5f);
        return 0.5f * (rms (out, 0, 0.5, 5.0) + rms (out, 1, 0.5, 5.0)) - rms (mid, 0, 0.5, 5.0);
    };
    const float little = lost (3.0f), middle = lost (5.0f), all = lost (10.0f);
    std::cout << "  2 to 5 kHz in mono, dB lost at Mod 3, 5, 10: " << num (little) << ", " << num (middle) << ", " << num (all) << std::endl;
    check (little < 0.2f, "Mod 3, the default, loses " + num (little) + " dB in mono");
    check (middle < 1.0f, "Mod 5 loses " + num (middle) + " dB in mono");
    check (all > 1.5f, "Mod 10 no longer opens the sides");
});

test::Suite sWobble ("delay: the machines' transport", []
{
    // pitch (cents) of what is read, from the way the delay moves
    const auto run = [] (fx::Transport::Kind kind, double rate, double from, double to, float mod, double seconds, int chunk = kMaxChunk)
    {
        fx::Transport t;
        t.prepare (rate, kind);
        t.start (from);
        std::vector<double> d;
        for (int s = 0; s < (int) (seconds * rate); s += chunk) d.push_back (t.move (to, mod, chunk));
        return d;
    };
    const auto bend = [] (const std::vector<double>& d, double step) { double most = 0.0; for (size_t i = 1; i < d.size(); ++i) most = juce::jmax (most, std::abs (1200.0 * std::log2 (juce::jmax (1.0e-3, 1.0 - (d[i] - d[i - 1]) / step)))); return most; };
    for (auto kind : { fx::Transport::Kind::tape, fx::Transport::Kind::clock })
    {
        const juce::String name = kind == fx::Transport::Kind::tape ? "Tape" : "Analog";
        juce::String line;
        const double limits[2][4] { { 0.001, 7.0, 14.0, 36.0 }, { 0.001, 5.0, 11.0, 36.0 } };
        double last = -1.0;
        for (int m = 0; m < 4; ++m)
        {
            const float mod[] { 0.0f, 3.0f, 5.0f, 10.0f };
            const double cents = bend (run (kind, fs, 0.38, 0.38, mod[m], 20.0), kMaxChunk / fs);
            line << " " << num (cents, 1);
            check (cents < limits[kind == fx::Transport::Kind::tape ? 0 : 1][m] && cents > last, name + " at Mod " + num (mod[m], 0) + " bends by " + num (cents, 1) + " cents");
            last = cents;
        }
        std::cout << "  " << name << ": cents at most at Mod 0, 3, 5, 10:" << line;

        // a new time: reached exactly, by an octave of bend at most on the way down
        for (auto [a, b] : { std::pair { 0.38, 0.5 }, { 0.5, 0.19 }, { 2.0, 0.001 }, { 0.001, 2.0 } })
        {
            const auto d = run (kind, fs, a, b, 0.0f, 8.0);
            size_t there = d.size();
            while (there > 0 && std::abs (d[there - 1] / b - 1.0) < 0.01) --there;
            std::cout << (juce::exactlyEqual (a, 0.38) ? "; there within 1 %:" : ",") << " " << num (1000.0 * a, 0) << " to " << num (1000.0 * b, 0) << " ms " << num ((double) there * kMaxChunk / fs) << " s";
            check (std::abs (d.back() - b) < 1.0e-7, name + " arrives at " + num (1000.0 * b) + " ms: " + num (1000.0 * d.back(), 5));
            if (b < a) check (bend (d, kMaxChunk / fs) < 1200.0, name + " bends up by more than an octave");
        }
        std::cout << std::endl;
        // the same for every chunk size and at every rate
        const auto plain = run (kind, fs, 0.3, 0.45, 6.0f, 3.0, 32), fine = run (kind, fs, 0.3, 0.45, 6.0f, 3.0, 1), fast = run (kind, 4.0 * fs, 0.3, 0.45, 6.0f, 3.0, 64);
        double apart = 0.0;
        for (size_t i = 0; i < plain.size(); ++i) apart = juce::jmax (apart, std::abs (plain[i] - fine[32 * i + 31]), std::abs (plain[i] - fast[juce::jmin (fast.size() - 1, 2 * i + 1)]));
        check (apart < 2.0e-5, name + " moves otherwise in other chunks or at 192 kHz: " + num (1000.0 * apart, 4) + " ms");
    }
});

//==============================================================================
test::Suite sReverse ("delay: Reverse plays the phrase backwards", []
{
    // three notes that rise in pitch, after a pause: they come back as one piece, the last one first, and so does the repeat
    const float T = 0.5f;
    Player hands (fs, 3.6);
    const double start = 1.13;                                             // not on the pieces' own grid
    const double notes[] { 52.0, 59.0, 66.0 };
    for (int k = 0; k < 3; ++k) hands.pluck (start + 0.14 * k, notes[k], 0.3, 0.12);
    auto p = wet (DelayType::reverse, T, 0.5f, 0.0f);
    p.tone = 10.0f;
    const auto out = play (hands.out, p, fs, [&] (DelayParams& q, double t) { q.playing = t >= start && t < start + 0.45 ? 1.0f : 0.0f; });
    // out (start + T + t) = in (start + T - t)
    const auto alike = [&] (double at, int way)
    {
        double ab = 0.0, aa = 0.0, bb = 0.0;
        for (int i = (int) (0.02 * fs); i < (int) (((double) T - 0.02) * fs); ++i)
        {
            const double a = out.getSample (0, (int) (at * fs) + i), b = hands.out.getSample (0, (int) ((way < 0 ? start + (double) T : start) * fs) + way * i);
            ab += a * b;
            aa += a * a;
            bb += b * b;
        }
        return ab / std::sqrt (aa * bb + 1.0e-20);
    };
    double first = 0.0, second = 0.0, forwards = 0.0;
    for (int i = -80; i < 80; ++i)                                         // a chunk of play and the filters' own time
    {
        first = juce::jmax (first, alike (start + (double) T + i / fs, -1));
        second = juce::jmax (second, alike (start + 2.0 * (double) T + i / fs, -1));
        forwards = juce::jmax (forwards, alike (start + (double) T + i / fs, 1));
    }
    std::cout << "  the phrase backwards: correlation " << num (first, 3) << " (forwards " << num (forwards, 3) << "), its repeat " << num (second, 3) << " (" << num (rms (out, 0, start + 1.0, start + 1.5) - rms (out, 0, start + 0.5, start + 1.0), 1) << " dB)" << std::endl;
    // (the cuts of the loop turn the phase of the lowest notes, so it is never quite 1)
    check (first > 0.9 && forwards < 0.4, "the phrase comes back whole and backwards");
    check (second > 0.75, "and its repeat backwards again");
    const float before = rms (out, 0, start, start + 0.49) - rms (out, 0, start + 0.5, start + 1.0);
    check (before < -50.0f, "before it there is nothing: " + num (before, 1) + " dB");

    // the pieces join without a click, whatever the time and the edges, and a steady noise stays as loud
    float worst = kMinusInfDb;
    const auto low = hum (fs, 2.6);
    for (float seconds : { 0.001f, 0.06f, 0.1f, 0.38f, 1.0f })
        for (float mod : { 0.0f, 3.0f, 10.0f }) worst = juce::jmax (worst, splatter (play (low, wet (DelayType::reverse, seconds, 0.4f, mod)), 0.2));
    juce::Random r (3);
    auto hiss = silence (fs, 4.0);
    for (int i = 0; i < hiss.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) hiss.setSample (c, i, 0.1f * (r.nextFloat() * 2.0f - 1.0f));
    const float even = rms (play (hiss, wet (DelayType::reverse, 0.2f, 0.0f, 10.0f)), 0, 1.0, 4.0) - rms (play (hiss, wet (DelayType::smear, 0.2f, 0.0f, 0.0f)), 0, 1.0, 4.0);
    std::cout << "  joints: above 2.5 kHz " << num (worst, 1) << " dB at most; noise stays within " << num (even) << " dB" << std::endl;
    check (worst < -55.0f, "a joint clicks: " + num (worst, 1) + " dB");
    check (std::abs (even) < 0.5f, "the joints change the level by " + num (even) + " dB");
});

//==============================================================================
test::Suite sClicks ("delay: changing the type and the knobs while it plays never clicks", []
{
    const auto low = hum (fs, 2.4);
    std::map<DelayType, float> own;
    for (auto type : allTypes) own[type] = splatter (play (low, wet (type, 0.2f, 0.5f)), 0.3);
    float most = kMinusInfDb;
    for (auto a : allTypes) for (auto b : allTypes)
    {
        if (b <= a) continue;
        const float got = splatter (play (low, wet (a, 0.2f, 0.5f), fs, [&] (DelayParams& q, double t) { q.type = (int) (t / 0.3) % 2 == 1 ? b : a; }), 0.3);
        most = juce::jmax (most, got);
        check (got < juce::jmax (-60.0f, own[a] + 6.0f, own[b] + 6.0f), nameOf (a) + " and " + nameOf (b) + ": above 2.5 kHz " + num (got, 1) + " dB");
    }
    std::cout << "  types, there and back: above 2.5 kHz " << num (most, 1) << " dB at most" << std::endl;

    struct Knob { const char* name; Change turn; float allowed; };
    const auto odd = [] (double t) { return (int) (t / 0.21) % 2 == 1; };
    const std::vector<Knob> knobs {
        { "Time, a little",  [&] (DelayParams& q, double t) { q.seconds = odd (t) ? 0.24f : 0.2f; }, -44.0f },      // the head sets off at once: a bend, no step
        { "Time, a lot",     [&] (DelayParams& q, double t) { q.feedback = 0.0f; q.seconds = odd (t) ? 0.001f : 0.2f; }, -40.0f },
        { "Feedback",        [&] (DelayParams& q, double t) { q.feedback = odd (t) ? 0.95f : 0.0f; }, -60.0f },
        { "Tone",            [&] (DelayParams& q, double t) { q.tone = odd (t) ? 0.0f : 10.0f; }, -45.0f },
        { "Mod",             [&] (DelayParams& q, double t) { q.mod = odd (t) ? 10.0f : 0.0f; }, -55.0f },
        { "Ping-pong",       [&] (DelayParams& q, double t) { q.pingPong = odd (t); }, -60.0f },
        { "Duck",            [&] (DelayParams& q, double t) { q.duck = 1.0f; q.playing = odd (t) ? 1.0f : 0.0f; }, -55.0f } };
    for (const auto& knob : knobs)
    {
        juce::String line;
        for (auto type : allTypes)
        {
            const float got = splatter (play (low, wet (type, 0.2f, 0.5f), fs, knob.turn), 0.3);
            line << " " << num (got, 0);
            check (got < juce::jmax (knob.allowed, own[type] + 6.0f), nameOf (type) + ", " + knob.name + ": above 2.5 kHz " + num (got, 1) + " dB");
        }
        std::cout << "  " << knob.name << ":" << line << std::endl;
    }

    // a type that comes in plays on with what is in the line: no hole
    for (auto type : allTypes)
    {
        const auto out = play (low, wet (type == DelayType::clean ? DelayType::tape : DelayType::clean, 0.2f, 0.5f), fs, [&] (DelayParams& q, double t) { if (t > 1.0) q.type = type; });
        float least = 0.0f;
        for (double t = 0.9; t < 2.3; t += 0.02) least = juce::jmin (least, rms (out, 0, t, t + 0.04) - rms (out, 0, 0.6, 0.95));
        check (least > -9.0f, nameOf (type) + " comes in with a hole of " + num (least, 1) + " dB");
    }
});

test::Suite sSides ("delay: ping-pong with every type", []
{
    const auto in = burst (fs, 2.2, 0.05, 0.03, 700.0);
    for (auto type : allTypes)
    {
        auto p = wet (type, 0.4f, 0.7f);
        p.pingPong = true;
        const auto out = play (in, p);
        juce::String line;
        float last = 0.0f;
        for (int k = 1; k <= 4; ++k)
        {
            const double a = 0.4 * k - 0.1, b = a + 0.38;                  // (Reverse: 0.4 s pieces, so its first is 0.3 s later)
            const double shift = type == DelayType::reverse ? 0.3 : 0.0;
            const float apart = rms (out, 0, a + shift, b + shift) - rms (out, 1, a + shift, b + shift);
            line << " " << num (apart, 0);
            check (std::abs (apart) > 12.0f && (k == 1 || apart * last < 0.0f), nameOf (type) + ", repeat " + juce::String (k) + ": " + num (apart, 1) + " dB to the left after " + num (last, 1));
            last = apart;
        }
        std::cout << "  " << nameOf (type) << ", left against right (dB):" << line << std::endl;
    }
});

test::Suite sFeedback ("delay: much feedback sings and never runs away", []
{
    Player hands (fs, 24.0);
    for (double note : { 52.0, 59.0, 64.0 }) hands.pluck (0.05, note, 0.25, 0.4);
    for (auto type : allTypes)
    {
        const bool sings = type == DelayType::tape || type == DelayType::bucket;
        const auto out = play (hands.out, wet (type, 0.2f, 0.95f));
        const float early = peak (out, 2.0, 4.0), late = peak (out, 14.0, 16.0), end = peak (out, 22.0, 24.0);
        std::cout << "  " << nameOf (type) << " at 95 %: " << num (early, 1) << " dBFS at 2 s, " << num (late, 1) << " at 14 s, " << num (end, 1) << " at 22 s" << std::endl;
        if (sings) check (late > -26.0f && end > -26.0f && end < -6.0f && end < late + 1.5f, nameOf (type) + " holds itself");
        else       check (late < early - 15.0f && end < late - 5.0f, nameOf (type) + " dies away");
        check (peak (play (hands.out, wet (type, 0.2f, 0.8f)), 22.0, 24.0) < -55.0f, nameOf (type) + " at 80 % dies away");
    }
    // loud and steady into a full loop: held, too
    for (auto type : allTypes)
    {
        const auto loud = sound (fs, 8.0, [] (double t) { return 0.9 * std::sin (kTwoPi * 220.0 * t) > 0.0 ? 0.9 : -0.9; });
        const float top = peak (play (loud, wet (type, 0.05f, 0.95f)), 0.0, 8.0);
        check (top < (type == DelayType::tape || type == DelayType::bucket ? 10.0f : 24.0f), nameOf (type) + " with a square wave at 0.9: " + num (top, 1) + " dBFS");
    }
});

test::Suite sTail ("delay: the tail it reports, and it rings out", []
{
    for (auto type : allTypes)
    {
        juce::String line;
        for (const auto& [seconds, feedback, mod] : { std::tuple { 0.05f, 0.8f, 3.0f }, { 0.3f, 0.0f, 10.0f }, { 0.3f, 0.6f, 3.0f }, { 0.12f, 0.8f, 10.0f } })
        {
            const auto p = wet (type, seconds, feedback, mod);
            const double told = Delay::tailSeconds (p), end = juce::jmax (0.8, 3.0 * (double) seconds);
            // the low mids, where a loop loses least, fairly soft (nothing is held back then)
            const auto in = sound (fs, end + 1.3 * told + 1.0, [&] (double t) { return t < end ? 0.03 * juce::jmin (1.0, 100.0 * (end - t)) * (std::sin (kTwoPi * 247.0 * t) + std::sin (kTwoPi * 440.0 * t) + std::sin (kTwoPi * 659.0 * t)) : 0.0; });
            const auto out = play (in, p);
            const float top = peak (out, 0.0, end);
            double gone = in.getNumSamples() / fs;
            while (gone > end && peak (out, gone - 0.01, gone) < top - 60.0f) gone -= 0.01;
            gone -= end;
            line << "  " << num (gone) << " of " << num (told);
            check (gone < told + 0.03 && gone > 0.45 * told, nameOf (type) + ", " + num (seconds, 3) + " s, " + num (100.0f * feedback, 0) + " %: 60 dB down after " + num (gone) + " s, told " + num (told) + " s");
        }
        const bool sings = type == DelayType::tape || type == DelayType::bucket;
        check (std::isinf (Delay::tailSeconds (wet (type, 0.3f, 0.95f))) == sings, nameOf (type) + " at 95 %: without an end only if it sings");
        std::cout << "  " << nameOf (type) << ", seconds to -60 dB:" << line << std::endl;

        // Mix to 0 while it sings: the input comes through bit for bit, and what is left dies, so the unit goes to sleep and starts empty
        const auto in = sound (fs, 9.0, [] (double t) { return t < 0.5 || t > 8.0 ? 0.2 * std::sin (kTwoPi * 300.0 * t) : 0.0; });
        const auto out = play (in, wet (type, 0.03f, 0.95f), fs, [] (DelayParams& q, double t) { q.mix = t > 1.0 && t < 7.5 ? 0.0f : 1.0f; });
        bool same = true;
        for (int i = (int) (1.1 * fs); i < (int) (7.4 * fs); ++i) same = same && juce::exactlyEqual (out.getSample (0, i), in.getSample (0, i));
        check (same, nameOf (type) + ": at mix 0 the input as it is");
        check (peak (out, 7.6, 7.99) < -100.0f, nameOf (type) + ": nothing is left of it when it comes back: " + num (peak (out, 7.6, 7.99), 1) + " dBFS");
    }
});

test::Suite sEverywhere ("delay: every type the same in every chunk size and at every rate", []
{
    const auto make = [] (double rate)
    {
        Player hands (rate, 2.2);
        for (int k = 0; k < 4; ++k) hands.pluck (0.1 + 0.3 * k, 45.0 + 7.0 * k, 0.25, 0.25);
        return hands.out;
    };
    const auto in = make (fs);
    for (auto type : allTypes)
    {
        const auto p = wet (type, 0.21f, 0.6f, 6.0f);
        const auto out = play (in, p);
        juce::String line;
        for (int chunk : { 1, 23 })
        {
            auto apart = play (in, p, fs, {}, chunk);
            for (int c = 0; c < 2; ++c) apart.addFrom (c, 0, out, c, 0, out.getNumSamples(), -1.0f);
            const float db = rms (apart, 0, 0.0, 2.2) - rms (out, 0, 0.0, 2.2);
            line << "  chunks of " << chunk << " " << num (db, 0) << " dB";
            check (db < -55.0f, nameOf (type) + ", chunks of " + juce::String (chunk) + ": " + num (db, 1) + " dB apart");
        }
        for (double rate : { 44100.0, 192000.0 })
        {
            const auto other = play (make (rate), p, rate);
            float worst = 0.0f;
            for (double hz = 100.0; hz < 5000.0; hz *= 2.0)
                worst = juce::jmax (worst, std::abs (rms (banded (other, rate, hz, 2.0 * hz), 0, 0.2, 2.2, rate) - rms (banded (out, fs, hz, 2.0 * hz), 0, 0.2, 2.2)));
            line << "  " << num (rate / 1000.0, 1) << " kHz " << num (worst) << " dB";
            check (worst < 0.6f, nameOf (type) + " at " + num (rate, 0) + " Hz: an octave is " + num (worst) + " dB apart");
        }
        std::cout << "  " << nameOf (type) << ":" << line << std::endl;
    }
});

//==============================================================================
test::Suite sDuck ("delay: ducking holds the repeats back while the guitar plays", []
{
    const auto low = hum (fs, 4.0);
    for (auto type : allTypes)
    {
        // no loop, so that only the gain is measured (in Smear and Reverse the tones come and go a little)
        auto p = wet (type, 0.3f, 0.0f, 0.0f);
        const auto playing = [] (DelayParams& q, double t) { q.playing = t < 2.0 ? 1.0f : 0.0f; };
        const auto open = play (low, p, fs, playing);
        juce::String line;
        for (float amount : { 0.25f, 0.5f, 0.75f, 1.0f })
        {
            p.duck = amount;
            const auto out = play (low, p, fs, playing);
            const float down = rms (out, 0, 1.0, 2.0) - rms (open, 0, 1.0, 2.0), wanted = juce::jmax (-60.0f, gainToDb (std::pow (1.0f - amount, 1.5f)));
            line << " " << num (down, 1);
            check (amount < 1.0f ? std::abs (down - wanted) < 0.1f : down < -100.0f, nameOf (type) + ", Duck " + num (100.0f * amount, 0) + " %: " + num (down, 1) + " dB");
            // in time for the next repeat: the way back takes a hold and a soft release
            const float soon = rms (out, 0, 2.05, 2.1) - rms (open, 0, 2.05, 2.1), back = rms (out, 0, 2.55, 2.6) - rms (open, 0, 2.55, 2.6), after = rms (out, 0, 3.5, 4.0) - rms (open, 0, 3.5, 4.0);
            check (soon < 0.9f * wanted && back > -2.0f && std::abs (after) < 0.05f, nameOf (type) + ", Duck " + num (100.0f * amount, 0) + " %, the gap: " + num (soon, 1) + ", " + num (back, 1) + ", " + num (after, 1) + " dB");
        }
        if (type == DelayType::clean) std::cout << "  25, 50, 75, 100 %:" << line << " dB" << std::endl;
    }

    // what goes round builds up less while it is ducked, so the gap doesn't open on the whole phrase
    auto p = wet (DelayType::clean, 0.1f, 0.8f, 0.0f);
    const auto playing = [] (DelayParams& q, double t) { q.playing = t < 3.0 ? 1.0f : 0.0f; };
    Player hands (fs, 4.0);
    for (int k = 0; k < 12; ++k) hands.pluck (0.05 + 0.25 * k, 52.0 + k % 5, 0.2, 0.2);
    const auto full = play (hands.out, p, fs, playing);
    p.duck = 1.0f;
    const auto less = play (hands.out, p, fs, playing);
    std::cout << "  the repeats in the gap: " << num (rms (less, 0, 3.5, 4.0) - rms (full, 0, 3.5, 4.0), 1) << " dB of what had piled up without" << std::endl;
    check (rms (less, 0, 3.5, 4.0) < rms (full, 0, 3.5, 4.0) - 2.0f && rms (less, 0, 3.5, 4.0) > rms (full, 0, 3.5, 4.0) - 14.0f, "the gap has the last notes, not the heap");

    // picked again while they are on their way back up: down at once, not up a little more first
    fx::Ducker duck;
    duck.prepare (fs);
    float gain = 1.0f, up = 0.0f;
    for (int k = 0; k < 750; ++k)
    {
        float l[kMaxChunk], r[kMaxChunk];
        std::fill_n (l, kMaxChunk, 1.0f);
        std::fill_n (r, kMaxChunk, 1.0f);
        duck.process (l, r, kMaxChunk, 1.0f, k < 100 || k >= 300 ? 1.0f : 0.0f, 150.0f, 70.0f);
        if (k == 300) up = l[kMaxChunk - 1] - gain;
        else if (k > 300) up = juce::jmax (up, l[kMaxChunk - 1] - gain);
        gain = l[kMaxChunk - 1];
    }
    check (up <= 0.0f, "a new pick on the way back up lifts them by " + num (up, 4) + " first");

    // the lamp; and ducked to silence is not rung out
    auto d = std::make_unique<Delay>();
    d->prepare (fs);
    p = wet (DelayType::clean, 0.4f, 0.8f, 0.0f);
    p.duck = 1.0f;
    p.playing = 1.0f;
    float lamp = 0.0f;
    const auto out = through (burst (fs, 3.0, 0.1, 0.1, 400.0), [&] (float** x, int n, int s)
    {
        if (s > 0.3 * fs) p.mix = 0.0f;                                    // nothing goes in, nothing is heard ..
        if (s > 1.6 * fs) { p.mix = 1.0f; p.playing = 0.0f; }              // .. and there it is again
        d->process (x, n, p);
        lamp = juce::jmax (lamp, d->getDucking());
    });
    check (lamp > 0.99f && d->getDucking() < 0.01f, "the lamp follows: " + num (lamp) + ", then " + num (d->getDucking()));
    check (peak (out, 1.9, 2.8) > -40.0f, "ducked to silence, the repeats went on: " + num (peak (out, 1.9, 2.8), 1) + " dBFS");
});

//==============================================================================
/** The Listener with a Ducker behind it, as in a delay of 0.38 s: how far the repeats are down, 0..1. */
std::vector<float> heard (const Buf& in, double rate = fs, int chunk = kMaxChunk)
{
    fx::Listener ear;
    fx::Ducker duck;
    ear.prepare (rate);
    duck.prepare (rate);
    std::vector<float> all;
    for (int s = 0; s < in.getNumSamples(); s += chunk)
    {
        const float* x[2] { in.getReadPointer (0, s), in.getReadPointer (1, s) };
        const int n = juce::jmin (chunk, in.getNumSamples() - s);
        float l[kMaxChunk] {}, r[kMaxChunk] {};
        duck.process (l, r, n, 0.75f, ear.hear (x, n), 152.0f, 84.0f);
        all.insert (all.end(), (size_t) n, duck.reduction() / (1.0f - fx::Ducker::floorGain (0.75f)));
    }
    return all;
}
float least (const std::vector<float>& v, double from, double to, double rate = fs) { return *std::min_element (v.begin() + (int) (from * rate), v.begin() + (int) (to * rate)); }
float highest (const std::vector<float>& v, double from, double to, double rate = fs) { return *std::max_element (v.begin() + (int) (from * rate), v.begin() + (int) (to * rate)); }

/** Strumming (0.5 .. 3.5 s), chugs (5 .. 8), a lead line (9.5 .. 12), a note that is held (13.5 .. 18.5), hands on the strings (19.5 .. 21). */
Buf phrases (double rate, float hissDb = -72.0f)
{
    Player hands (rate, 21.0);
    for (int k = 0; k < 12; ++k) for (int s = 0; s < 6; ++s) hands.pluck (0.5 + 0.25 * k + 0.01 * s, 40.0 + 5.0 * s + (k / 4) * 2.0, k % 2 == 0 ? 0.06 : 0.04, 0.26, 5.0);
    for (int k = 0; k < 11; ++k) for (double note : { 40.0, 47.0 }) hands.pluck (5.0 + 0.273 * k, note, 0.14, 0.16, 0.5);
    for (int k = 0; k < 8; ++k) hands.pluck (9.5 + 0.31 * k, 64.0 + (k * 3) % 8, 0.16, 0.31);
    hands.pluck (13.5, 57.0, 0.18, 5.0, 8.0);
    juce::Random r (9);
    for (int k = 0; k < 3; ++k)
    {
        float lp = 0.0f;
        for (int i = 0; i < (int) (0.03 * rate); ++i)
        {
            lp += 0.2f * ((r.nextFloat() * 2.0f - 1.0f) - lp);
            for (int c = 0; c < 2; ++c) hands.out.addSample (c, (int) ((19.6 + 0.4 * k) * rate) + i, 0.012f * lp * (float) std::sin (kPi * i / (0.03 * rate)));
        }
    }
    hands.hiss (hissDb);
    return hands.out;
}

void listens (const juce::String& name, const std::vector<float>& v, double rate = fs)
{
    const float strum = least (v, 0.6, 3.4, rate), chugs = least (v, 5.06, 5.0 + 0.273 * 10 + 0.1, rate), lead = least (v, 9.6, 11.9, rate), note = least (v, 13.56, 14.0, rate);
    const float gaps = juce::jmax (highest (v, 4.2, 4.95, rate), highest (v, 8.4, 9.4, rate), highest (v, 12.7, 13.4, rate)), late = highest (v, 17.0, 18.4, rate), noises = highest (v, 19.5, 20.9, rate);
    std::cout << "  " << name << ": strumming " << num (strum) << ", chugs " << num (chugs) << ", lead " << num (lead) << ", a note " << num (note) << ", held for long " << num (late) << ", gaps " << num (gaps) << ", hands " << num (noises) << std::endl;
    check (strum > 0.95f && chugs > 0.95f && lead > 0.9f && note > 0.95f, name + ": while the guitar plays");
    check (gaps < 0.08f, name + ": in the gaps " + num (gaps));
    check (late < 0.15f, name + ": under a note that is only held " + num (late));
    check (noises < 0.35f, name + ": a hand on the strings is not a note, " + num (noises));
}

test::Suite sListener ("delay: the Listener knows playing from ringing, at any level", []
{
    const auto plain = phrases (fs);
    const auto base = heard (plain);
    listens ("as it is", base);

    // softer and louder guitars, other chunks, other rates: the same reading
    const auto apart = [&] (const std::vector<float>& v, double rate = fs)
    {
        int differ = 0;
        const int count = 21 * 500;
        for (int k = 0; k < count; ++k) differ += std::abs (v[(size_t) (k / 500.0 * rate)] - base[(size_t) (k / 500.0 * fs)]) > 0.1f ? 1 : 0;
        return 100.0 * differ / count;
    };
    juce::String line;
    for (float db : { -24.0f, -12.0f, 6.0f })
    {
        Buf b;
        b.makeCopyOf (plain);
        b.applyGain (dbToGain (db));
        const double other = apart (heard (b));
        line << "  " << num (db, 0) << " dB: " << num (other);
        check (other < 1.0, "the guitar " + num (db, 0) + " dB louder: another reading for " + num (other) + " % of the time");
    }
    for (int chunk : { 1, 16, 33 })
    {
        const double other = apart (heard (plain, fs, chunk));
        line << "  chunks of " << chunk << ": " << num (other);
        check (other < 2.0, "chunks of " + juce::String (chunk) + ": another reading for " + num (other) + " % of the time");
    }
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        const double other = apart (heard (phrases (rate), rate), rate);
        line << "  " << num (rate / 1000.0, 1) << " kHz: " << num (other);
        check (other < 2.5, num (rate, 0) + " Hz: another reading for " + num (other) + " % of the time");
    }
    std::cout << "  another reading, % of the time:" << line << std::endl;
});

test::Suite sListenerNoise ("delay: the Listener with noise, a driven sound, and the gate off", []
{
    listens ("hiss at -56 dBFS", heard (phrases (fs, -56.0f)));

    // nothing, and nothing but noise
    check (highest (heard (silence (fs, 1.0)), 0.0, 0.99) <= 0.0f, "silence is not playing");
    for (float db : { -70.0f, -56.0f })
    {
        Player nobody (fs, 8.0);
        nobody.hiss (db);
        const float v = highest (heard (nobody.out), 5.0, 7.9);
        std::cout << "  only hiss at " << num (db, 0) << " dBFS: " << num (v) << std::endl;
        check (v < 0.1f, "hiss at " + num (db, 0) + " dBFS is taken for playing: " + num (v));
    }

    // the tests' own guitar strums on and on
    TestGuitar guitar (11);
    Buf strum (2, (int) (fs * 6.0));
    guitar.render (strum, fs);
    const float on = least (heard (strum), 0.1, 5.9);
    std::cout << "  six seconds of strumming: never under " << num (on) << std::endl;
    check (on > 0.95f, "strumming on and on: " + num (on));

    // a guitar that comes in driven already: its level says little, but the gaps still open
    auto driven = phrases (fs, -84.0f);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < driven.getNumSamples(); ++i) driven.setSample (c, i, 0.4f * std::tanh (100.0f * driven.getSample (c, i)));
    driven = banded (driven, fs, 90.0, 4800.0);
    const auto v = heard (driven);
    const float played = juce::jmin (least (v, 0.6, 3.4), least (v, 9.6, 11.9)), gaps = juce::jmax (highest (v, 4.3, 4.95), highest (v, 12.7, 13.4));
    std::cout << "  driven before it comes in: playing " << num (played) << ", gaps " << num (gaps) << std::endl;
    check (played > 0.9f && gaps < 0.1f, "a driven guitar: playing " + num (played) + ", gaps " + num (gaps));

    // noise that is loud against it (the gate off) keeps the repeats down for three seconds at most
    Player loud (fs, 9.0);
    for (int k = 0; k < 8; ++k) loud.pluck (0.5 + 0.25 * k, 45.0 + k % 3, 0.2, 0.25);
    loud.hiss (-26.0f);
    check (highest (heard (loud.out), 6.5, 8.9) < 0.2f, "loud hiss after the last note: " + num (highest (heard (loud.out), 6.5, 8.9)));
});

test::Suite sInPlugin ("delay: ducking in the plug-in, behind a driven amp", []
{
    // only the repeats are heard; the guitar plays for three seconds and stops
    const auto level = [] (float duck, DelayType type)
    {
        auto p = test::prepared (48000.0, 512);
        p->setRack (rackFromText ("delay"));
        test::set (*p, ids::delayOn, 1.0f);
        test::set (*p, ids::delayMix, 100.0f);
        test::set (*p, ids::delaySync, 0.0f);
        test::set (*p, ids::delayTime, 400.0f);
        test::set (*p, ids::delayFeedback, 40.0f);
        test::set (*p, ids::delayType, (float) type);
        test::set (*p, ids::delayDuck, duck);
        p->prepareToPlay (48000.0, 512);
        TestGuitar guitar (5, -90.0f);
        Buf b (2, 512), all (2, 512 * 420);
        juce::MidiBuffer midi;
        for (int k = 0; k < 420; ++k)
        {
            if (k < 281) guitar.render (b, 48000.0); else b.clear();
            p->processBlock (b, midi);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, 512 * k, b, c, 0, 512);
        }
        return std::pair { rms (all, 0, 1.5, 2.9), rms (all, 0, 3.42, 3.8) };
    };
    for (auto type : { DelayType::clean, DelayType::tape })
    {
        const auto open = level (0.0f, type), ducked = level (75.0f, type);
        std::cout << "  " << nameOf (type) << ", Duck 75 %: " << num (ducked.first - open.first, 1) << " dB while it plays, " << num (ducked.second - open.second, 1) << " dB in the gap" << std::endl;
        check (ducked.first - open.first < -16.0f, nameOf (type) + " while it plays: " + num (ducked.first - open.first, 1) + " dB");
        check (ducked.second - open.second > -6.0f, nameOf (type) + " in the gap: " + num (ducked.second - open.second, 1) + " dB");
    }
});

//==============================================================================
test::Suite sAbuse ("delay: anything goes in, nothing breaks", []
{
    juce::Random r (6);
    for (double rate : { 22050.0, 48000.0, 192000.0 })
    {
        auto d = std::make_unique<Delay>();
        d->prepare (rate);
        DelayParams p;
        int next = 0, kind = 0;
        float most = 0.0f;
        bool finite = true;
        juce::ScopedNoDenormals quick;
        for (int s = 0; s < (int) (6.0 * rate);)
        {
            if (s >= next)
            {
                next = s + r.nextInt ((int) (0.2 * rate));
                kind = r.nextInt (5);
                p.on = r.nextInt (8) > 0;
                p.pingPong = r.nextBool();
                p.type = (DelayType) r.nextInt ((int) DelayType::count + 1);
                p.seconds = r.nextInt (6) == 0 ? 9.0f : 2.0f * std::pow (r.nextFloat(), 4.0f);
                p.feedback = r.nextFloat();
                p.tone = 10.0f * r.nextFloat();
                p.mod = 10.0f * r.nextFloat();
                p.mix = r.nextInt (6) == 0 ? 0.0f : r.nextFloat();
                p.duck = r.nextFloat();
            }
            p.playing = r.nextFloat();
            float a[2][kMaxChunk];
            float* x[2] { a[0], a[1] };
            const int n = 1 + r.nextInt (kMaxChunk);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i)
                a[c][i] = kind == 0 ? 4.0f * (r.nextFloat() - 0.5f) : kind == 1 ? 1.0f : kind == 2 ? 1.0e-39f : kind == 3 ? (r.nextInt (300) == 0 ? 1.0f : 0.0f) : 0.0f;
            d->process (x, n, p);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { finite = finite && std::isfinite (a[c][i]); most = juce::jmax (most, std::abs (a[c][i])); }
            finite = finite && d->getDucking() >= 0.0f && d->getDucking() <= 1.0f;
            s += n;
        }
        check (finite && most < 40.0f, num (rate, 0) + " Hz: the highest sample " + num (gainToDb (most), 1) + " dB");
    }
});

test::Suite sDelayCost ("delay: cost of each type", []
{
    juce::String line;
    for (auto type : allTypes)
    {
        auto d = std::make_unique<Delay>();
        d->prepare (fs);
        auto p = wet (type, 0.3f, 0.6f, 5.0f);
        p.pingPong = true;
        p.duck = 0.5f;
        p.playing = 0.7f;
        const auto in = hum (fs, 1.0);
        const double percent = 0.1 * test::leastMs ([&] { through (in, [&] (float** x, int n, int) { d->process (x, n, p); }); }, 6);
        line << " " << nameOf (type) << " " << num (percent);
       #if ! JUCE_DEBUG
        check (test::within (percent, 0.6), nameOf (type) + " is expensive: " + num (percent) + " %");
       #endif
    }
    std::cout << "  48 kHz, % of one core:" << line << std::endl;
});
} // namespace
