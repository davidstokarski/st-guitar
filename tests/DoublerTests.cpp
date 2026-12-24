#include "Harness.h"
#include "Guitar.h"
#include "Phrases.h"
#include <dsp/Channels.h>
#include <dsp/Doubler.h>
#include <dsp/Pedals.h>

// The Doubler (two takes of one guitar, each with its own pedals, amp and cab) and the side of the input the guitar is on. Held
// here: an ear hears one take only, each note of the second one is another performance, a held note does not start to swim, it is as
// loud as the guitar alone, comes and goes without a click or a hole, and off it leaves nothing behind.
namespace
{
using namespace stg;
using namespace st::dsp;
using stg::Doubler;
using test::check;
using Buf = juce::AudioBuffer<float>;

juce::String num (double v, int places = 2) { return juce::String (v, places); }

/** Notes picked every `every` seconds from `first` on, `ring` seconds long (60 dB): a hard attack and damped partials as a pickup
    hears them, the same at every rate. Both channels alike. */
Buf riff (double rate, double seconds, double every, double ring = 1.5, double first = 0.1)
{
    static constexpr int notes[] { 40, 47, 43, 52, 45, 40, 55, 50, 41, 48 };
    Buf b (2, (int) (rate * seconds));
    b.clear();
    juce::Random r (3);
    int count = 0;
    for (double at = first; at < seconds; at += every, ++count)
        for (int k = 1; k <= 30; ++k)
        {
            const double hz = 440.0 * std::exp2 ((notes[count % 10] - 69) / 12.0) * k * std::sqrt (1.0 + 0.00006 * k * k), phase = 6.28 * r.nextDouble();
            if (hz > 8000.0) break;
            const double t60 = ring / (1.0 + 0.1 * k), start = std::ceil (at * rate);
            const int from = (int) start, to = juce::jmin (b.getNumSamples(), (int) ((at + juce::jmin (every, t60)) * rate));
            std::complex<double> z = std::polar (0.16 * std::abs (std::sin (0.4 * k)) / std::sqrt (k), phase + kTwoPi * hz * (from / rate - at));
            const auto turn = std::polar (std::exp (-6.9078 / (t60 * rate)), kTwoPi * hz / rate);
            for (int i = from; i < to; ++i, z *= turn)
                b.addSample (0, i, (float) (z.imag() * juce::jmin (1.0, (i - from) / (0.001 * rate), (to - i) / (0.003 * rate))));
        }
    b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
    return b;
}

/** Runs f (x, n, at) over a copy of a sound, in chunks. */
template <class F> Buf through (const Buf& in, F&& f, int chunk = kMaxChunk)
{
    Buf out;
    out.makeCopyOf (in);
    for (int s = 0; s < in.getNumSamples(); s += chunk)
    {
        const int n = juce::jmin (chunk, in.getNumSamples() - s);
        float* x[2] { out.getWritePointer (0, s), out.getWritePointer (1, s) };
        f (x, n, s);
    }
    return out;
}

bool same (const Buf& a, const Buf& b, int from = 0)
{
    for (int c = 0; c < 2; ++c)
        if (std::memcmp (a.getReadPointer (c, from), b.getReadPointer (c, from), sizeof (float) * (size_t) (a.getNumSamples() - from)) != 0) return false;
    return true;
}

/** The largest difference between two sounds from a sample on, both sides (dB). */
float apart (const Buf& a, const Buf& b, int from)
{
    float most = 0.0f;
    for (int c = 0; c < 2; ++c) for (int i = from; i < a.getNumSamples(); ++i) most = juce::jmax (most, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return gainToDb (most);
}

float rms (const Buf& b, int c, double from, double to, double rate)
{
    const int a = (int) (from * rate), e = juce::jmin (b.getNumSamples(), (int) (to * rate));
    return b.getRMSLevel (c, a, juce::jmax (1, e - a));
}

/** How loud a side is: K-weighted (ITU-R BS.1770), as the ear and every loudness meter have it. 48 kHz. */
float loudness (const Buf& b, int c, double from)
{
    double a1 = 0.0, a2 = 0.0, b1 = 0.0, b2 = 0.0, sum = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const double x = b.getSample (c, i), shelf = 1.53512485958697 * x + a1;
        a1 = -2.69169618940638 * x + 1.69065929318241 * shelf + a2;
        a2 = 1.19839281085285 * x - 0.73248077421585 * shelf;
        const double y = shelf + b1;
        b1 = -2.0 * shelf + 1.99004745483398 * y + b2;
        b2 = shelf - 0.99007225036621 * y;
        if (i >= from * 48000.0) sum += y * y;
    }
    return (float) (10.0 * std::log10 (sum + 1.0e-20));
}

struct Change { double at; juce::String id; float value; };

std::unique_ptr<StGuitarProcessor> plugin (std::vector<Change> settings, double rate = 48000.0, int block = 512, const juce::String& board = defaultBoard)
{
    auto p = test::prepared (rate, block, 2);
    p->setBoard (boardFromText (board));
    for (auto& s : settings) test::set (*p, s.id, s.value);
    p->applyPendingChanges();
    p->getEngine().cab.waitForDesigns (5000);
    p->prepareToPlay (rate, block);
    return p;
}

Buf play (StGuitarProcessor& p, const Buf& in, std::vector<Change> changes = {}, double rate = 48000.0, int block = 512)
{
    juce::MidiBuffer midi;
    return through (in, [&] (float** x, int n, int at)
    {
        for (auto& c : changes) if (c.at >= 0.0 && at >= c.at * rate) { test::set (p, c.id, c.value); c.at = -1.0; }
        Buf b (x, 2, n);
        p.processBlock (b, midi);
    }, block);
}

/** One guitar into the amp and the cab, no room, no rack: what the Doubler does with it can be measured. */
std::vector<Change> bare (std::vector<Change> more = {})
{
    std::vector<Change> s { { 0, ids::gateOn, 0 }, { 0, ids::rackOn, 0 }, { 0, ids::mic (0, "room"), limits::roomOffDb }, { 0, ids::mic (1, "room"), limits::roomOffDb } };
    s.insert (s.end(), more.begin(), more.end());
    return s;
}

//==============================================================================
test::Suite sOff ("doubler: off, it is as if it were not there", []
{
    juce::Random r (4);
    Buf in (2, 48000);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < in.getNumSamples(); ++i) in.setSample (c, i, r.nextFloat() - 0.5f);
    Doubler d;
    d.prepare (48000.0);
    float none[2][kMaxChunk] {};
    float* sends[2] { none[0], none[1] };
    const auto out = through (in, [&] (float** x, int n, int) { d.split (x, n, {}); d.place (x, sends, n); });
    check (same (in, out) && ! d.hasTwoTakes(), "a stereo sound passes bit for bit");

    // in the plug-in: a second of it, and a moment later nothing of it is left (the EQ's dynamic bands remember, so without them)
    const auto guitar = riff (48000.0, 2.5, 0.25);
    const auto never = play (*plugin (bare ({ { 0, ids::eqOn, 0 } })), guitar);
    auto p = plugin (bare ({ { 0, ids::eqOn, 0 }, { 0, ids::doublerOn, 1 } }));
    const auto once = play (*p, guitar, { { 1.0, ids::doublerOn, 0 } });
    std::cout << "  after it went off the plug-in's sound differs from never having had it on by " << num (apart (never, once, 52800), 0) << " dB (0.1 s later), "
              << num (apart (never, once, 96000), 0) << " dB (1 s)" << std::endl;
    check (apart (never, once, 52800) < -50.0f && same (never, once, 96000), "something of it stays after it went off");
});

test::Suite sEar ("doubler: an ear hears one take", []
{
    const double rate = 48000.0;
    const auto in = riff (rate, 12.0, 0.25);
    DoublerParams p;
    p.on = true;
    Doubler d;
    d.prepare (rate);
    float none[2][kMaxChunk] {};
    float* sends[2] { none[0], none[1] };
    bool played = true;
    // the second take is taken out behind the split: what is left is where the first one is
    const auto first = through (in, [&] (float** x, int n, int at)
    {
        d.split (x, n, p);
        played = played && std::memcmp (x[0], in.getReadPointer (0, at), sizeof (float) * (size_t) n) == 0;
        std::fill_n (x[1], n, 0.0f);
        d.place (x, sends, n);
    });
    check (played, "the first take is the guitar as it was played, bit for bit");
    // without the lows, which are on both sides
    std::array<std::vector<float>, 2> high;
    for (int c = 0; c < 2; ++c)
    {
        double lp[4] {};
        for (int i = 0; i < in.getNumSamples(); ++i)
        {
            double v = first.getSample (c, i);
            for (auto& s : lp) { s += 0.05 * (v - s); v -= s; }            // 400 Hz
            high[(size_t) c].push_back ((float) v);
        }
    }
    int alone = 0, windows = 0, changes = 0, last = -1;
    for (size_t at = 9600; at + 480 < high[0].size(); at += 480)
    {
        double e[2] {};
        for (size_t c = 0; c < 2; ++c) for (size_t i = at; i < at + 480; ++i) e[c] += high[c][i] * high[c][i];
        ++windows;
        if (juce::jmin (e[0], e[1]) > 1.0e-3 * juce::jmax (e[0], e[1])) continue;
        ++alone;
        const int side = e[1] > e[0] ? 1 : 0;
        changes += last >= 0 && side != last ? 1 : 0;
        last = side;
    }
    std::cout << "  in " << num (100.0 * alone / windows, 1) << " % of the time one side has nothing of the first take; it changed sides " << changes << " times in 48 notes" << std::endl;
    check (alone > 0.85 * windows, "both sides have the first take in them, " + num (100.0 * alone / windows, 1) + " % apart");
    check (changes >= 14 && changes <= 40, "it changes sides now and then: " + juce::String (changes));
});

test::Suite sRest ("doubler: after a rest, too, the second ear waits for its own take", []
{
    // Silence of every length between short notes: the channels are the same then, and only one of them may still be running
    const double rate = 48000.0;
    float worst = kMinusInfDb;
    double at = 0.0;
    for (double every : { 0.4, 0.55, 0.7, 1.0, 1.4 })
    {
        const auto in = riff (rate, 4.0 * every + 0.1, every, 0.1);
        auto p = plugin (bare ({ { 0, ids::doublerOn, 1 }, { 0, ids::doublerTime, 20 }, { 0, ids::doublerLoose, 0 } }));
        const int late = p->getLatencySamples();
        const auto out = play (*p, in);
        for (int k = 0; k < 4; ++k)
        {
            // the first 8 ms of the note, without the lows: the second take is 13 ms away at least
            const int from = late + (int) ((0.1 + k * every) * rate);
            double e[2] {};
            for (int c = 0; c < 2; ++c)
                for (int i = from; i < from + 384; ++i) e[c] += std::pow ((double) out.getSample (c, i) - 2.0 * out.getSample (c, i - 1) + out.getSample (c, i - 2), 2.0);
            if (const auto ghost = (float) (10.0 * std::log10 (juce::jmin (e[0], e[1]) / juce::jmax (e[0], e[1]))); ghost > worst) { worst = ghost; at = every; }
        }
    }
    std::cout << "  before its own take comes the second ear has " << num (worst, 0) << " dB of the first one at most (notes every " << num (at) << " s)" << std::endl;
    check (worst < -30.0f, "a ghost of the first take in the second ear, " + num (worst, 0) + " dB");
});

test::Suite sNotes ("doubler: every note is another performance", []
{
    juce::String line;
    std::vector<float> at48;
    for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (float time : { 2.0f, 8.0f, 20.0f })
        {
            if (rate != 48000.0 && time != 8.0f) continue;
            const double seconds = rate == 48000.0 ? 50.0 : 12.5;
            const auto in = riff (rate, seconds, 0.25);
            DoublerParams p;
            p.on = true;
            p.timeMs = time;
            Doubler d;
            d.prepare (rate);
            uint32_t seen = d.getLook().notes;
            std::vector<float> distances;
            int left = 0, row = 0, longest = 0, before = -1;
            through (in, [&] (float** x, int n, int)
            {
                d.split (x, n, p);
                const auto l = d.getLook();
                if (l.notes == seen) return;
                seen = l.notes;
                distances.push_back (l.distanceMs);
                left += l.first == 0 ? 1 : 0;
                row = l.first == before ? row + 1 : 1;
                longest = juce::jmax (longest, row);
                before = l.first;
            });
            const int played = (int) std::ceil ((seconds - 0.1) / 0.25), heard = (int) distances.size();
            const auto name = num (time, 0) + " ms at " + num (rate / 1000.0, 1) + " kHz";
            check (std::abs (heard - played) <= played / 25 + 1, name + ": it heard " + juce::String (heard) + " of " + juce::String (played) + " notes");
            check (longest <= 3, name + ": one side first " + juce::String (longest) + " times in a row");
            if (rate == 48000.0)
            {
                double mean = 0.0, square = 0.0;
                for (float v : distances) { mean += v; square += v * v; }
                mean /= heard;
                square /= heard;
                line << "\n    " << name << ": " << num (mean) << " ms apart on average, spread " << num (std::sqrt (square - mean * mean)) << ", left first " << num (100.0 * left / heard, 0) << " %";
                // at 2 ms there is no room to be closer, only further apart
                check (std::abs (mean / time - 1.0) < 0.12 || (time < 3.0f && mean > 1.8 && mean < 3.0), name + ": " + num (mean) + " ms apart on average");
                check (left > 0.38 * heard && left < 0.62 * heard, name + ": the left is first in " + num (100.0 * left / heard, 0) + " % of the notes");
                if (time == 8.0f) at48 = distances;
            }
            else
            {
                float most = 0.0f;
                for (size_t k = 0; k < juce::jmin (distances.size(), at48.size()); ++k) most = juce::jmax (most, std::abs (distances[k] - at48[k]));
                check (at48.empty() || most < 0.3f, name + ": another performance than at 48 kHz, by up to " + num (most) + " ms");
            }
        }
    std::cout << " " << line << std::endl;

    // what it says is what it does: clicks for picks (a low murmur under them), and where they come out again
    const double rate = 48000.0;
    Buf clicks (2, (int) (rate * 10.0));
    clicks.clear();
    std::vector<int> at;
    for (int i = 4800; i < clicks.getNumSamples() - 4800; i += 12000) { at.push_back (i); for (int c = 0; c < 2; ++c) clicks.setSample (c, i, 0.5f); }
    for (float time : { 3.0f, 8.0f, 25.0f })
    {
        DoublerParams p;
        p.on = true;
        p.timeMs = time;
        Doubler d;
        d.prepare (rate);
        std::vector<float> told;
        const auto out = through (clicks, [&] (float** x, int n, int s) { d.split (x, n, p); for (int a : at) if (a >= s && a < s + n) told.push_back (d.getLook().distanceMs); });
        float most = 0.0f;
        for (size_t k = 0; k < juce::jmin (told.size(), at.size()); ++k)
        {
            int peak = at[k];
            for (int i = at[k]; i < at[k] + 3000; ++i) if (std::abs (out.getSample (1, i)) > std::abs (out.getSample (1, peak))) peak = i;
            most = juce::jmax (most, std::abs ((float) (1000.0 * (peak - at[k]) / rate) - told[k]));
        }
        check (told.size() == at.size() && most < 0.25f, num (time, 0) + " ms: the panel says up to " + num (most) + " ms something else than what plays");
    }
});

test::Suite sHeld ("doubler: a held note does not swim", []
{
    // six notes of four seconds: how fast the second take's phase runs away from the first one's is its detuning
    const double rate = 48000.0, hz = 330.0;
    const int note = (int) (4.0 * rate);
    for (float loose : { 0.5f, 1.0f })
        for (float time : { 2.0f, 8.0f, 30.0f })
        {
            Buf in (2, 6 * note);
            for (int i = 0; i < in.getNumSamples(); ++i)
            {
                const double t = (i % note) / rate - 0.1, left = (note - i % note) / rate;
                const float v = t < 0.0 ? 0.0f : (float) (0.3 * std::sin (kTwoPi * hz * t) * std::exp (-0.5 * t) * juce::jmin (1.0, t * 3000.0, 20.0 * left));
                in.setSample (0, i, v);
                in.setSample (1, i, v);
            }
            DoublerParams p;
            p.on = true;
            p.timeMs = time;
            p.loose = loose;
            Doubler d;
            d.prepare (rate);
            const auto out = through (in, [&] (float** x, int n, int) { d.split (x, n, p); });
            const uint32_t notes = d.getLook().notes;
            double most = 0.0, longest = 0.0;
            for (int k = 0; k < 6; ++k)
            {
                double before = 0.0, all = 0.0, least = 0.0, highest = 0.0;
                for (int s = k * note + 24000; s + 4800 <= (k + 1) * note; s += 4800)
                {
                    std::complex<double> a, b;
                    for (int i = 0; i < 4800; ++i)
                    {
                        const auto w = std::polar (0.5 - 0.5 * std::cos (kTwoPi * i / 4800.0), -kTwoPi * hz * (s + i) / rate);
                        a += w * (double) out.getSample (0, s + i);
                        b += w * (double) out.getSample (1, s + i);
                    }
                    const double phase = std::arg (b / a), turn = s > k * note + 24000 ? std::remainder (phase - before, kTwoPi) : 0.0;
                    before = phase;
                    most = juce::jmax (most, std::abs (1200.0 * std::log2 (1.0 + turn / (kTwoPi * 0.1 * hz))));
                    all += turn;
                    least = juce::jmin (least, all);
                    highest = juce::jmax (highest, all);
                }
                longest = juce::jmax (longest, 1000.0 * (highest - least) / (kTwoPi * hz));
            }
            const auto name = num (time, 0) + " ms, Loose " + num (100.0 * loose, 0) + " %";
            std::cout << "  " << name << ": at most " << num (most, 1) << " cents off, the distance moves by " << num (longest, 1) << " ms in one note" << std::endl;
            check (notes == 6, name + ": six picks, and it heard " + juce::String ((int) notes));
            check (most < (loose > 0.5f ? 20.0 : 11.0), name + ": a held note is " + num (most, 1) + " cents out of tune");
            check (longest < 1.9 * time + 9.0, name + ": it wanders by " + num (longest, 1) + " ms");
        }
});

test::Suite sLevel ("doubler: as loud as the guitar alone, on every amp and at every pan", []
{
    const double rate = 48000.0;
    const auto in = riff (rate, 3.0, 0.14);
    // two mics hard left and right are not quite the same sound, so some of them is lost where the takes have both in the middle
    struct Case { const char* name; double most; std::vector<Change> settings; };
    const std::vector<Case> cases {
        { "Tight", 0.5, { { 0, ids::oversampling, 0 } } },
        { "Tight, the mics hard apart", 0.7, { { 0, ids::mic (0, "pan"), -100 }, { 0, ids::mic (1, "pan"), 100 }, { 0, ids::oversampling, 0 } } },
        { "Glass", 0.5, { { 0, ids::ampModel, 3 }, { 0, ids::driveOn, 0 }, { 0, ids::oversampling, 0 } } },
        { "no amp, no cab", 0.5, { { 0, ids::ampPower, 0 }, { 0, ids::driveOn, 0 }, { 0, ids::cabOn, 0 }, { 0, ids::oversampling, 0 } } } };
    for (auto& c : cases)
    {
        const auto off = play (*plugin (bare (c.settings)), in);
        for (float width : { 100.0f, 40.0f })
        {
            if (width < 100.0f && &c != &cases.front()) continue;
            auto settings = c.settings;
            settings.push_back ({ 0, ids::doublerOn, 1 });
            settings.push_back ({ 0, ids::doublerWidth, width });
            const auto on = play (*plugin (bare (settings)), in);
            double gain[2], lr = 0.0, sum = 0.0, was = 0.0;
            const double both = 10.0 * std::log10 (0.5 * (std::pow (10.0, 0.1 * loudness (off, 0, 0.5)) + std::pow (10.0, 0.1 * loudness (off, 1, 0.5))));
            for (int s = 0; s < 2; ++s) gain[s] = loudness (on, s, 0.5) - both;
            for (int i = 24000; i < in.getNumSamples(); ++i)
            {
                lr += on.getSample (0, i) * (double) on.getSample (1, i);
                sum += juce::square ((double) on.getSample (0, i) + on.getSample (1, i));
                was += juce::square ((double) off.getSample (0, i) + off.getSample (1, i));
            }
            const double alike = lr / (rms (on, 0, 0.5, 9.0, rate) * (double) rms (on, 1, 0.5, 9.0, rate) * (in.getNumSamples() - 24000)), mono = 10.0 * std::log10 (sum / was);
            const auto name = juce::String (c.name) + ", Width " + num (width, 0) + " %";
            std::cout << "  " << name << ": left " << num (gain[0]) << " dB, right " << num (gain[1]) << " dB, in mono " << num (mono) << " dB, the sides agree by " << num (alike) << std::endl;
            check (std::abs (gain[0]) < c.most && std::abs (gain[1]) < c.most, name + ": " + num (gain[0]) + " / " + num (gain[1]) + " dB against the guitar alone");
            check (width < 100.0f || std::abs (alike) < 0.45, name + ": the sides agree by " + num (alike));
        }
    }
});

test::Suite sSwitch ("doubler: it comes and goes without a click or a hole", []
{
    constexpr double rate = 48000.0;
    const auto in = riff (rate, 3.0, 0.7, 6.0);
    // The last one hears the pitch pedal by itself, where each take has a tap of its own. With no amp to even it out, the
    // guitar and the second take dip further while one fades into the other: they have other phases
    struct Case { const char* name; float hole; std::vector<Change> settings; };
    const Case cases[] {
        { "with the cab", -3.0f, { { 0, ids::cabOn, 1 } } },
        { "without the cab", -3.0f, { { 0, ids::cabOn, 0 } } },
        { "7 semitones down, no amp", -8.0f, { { 0, ids::cabOn, 0 }, { 0, ids::ampPower, 0 }, { 0, ids::driveOn, 0 }, { 0, ids::transposeOn, 1 }, { 0, ids::transposeSemitones, -7 } } } };
    for (auto& one : cases)
    {
        const juce::String name (one.name);
        auto settings = bare (one.settings);
        settings.push_back ({ 0, ids::oversampling, 0 });
        auto with = settings;
        with.push_back ({ 0, ids::doublerOn, 1 });
        const auto fresh = [] (const std::vector<Change>& s) { return plugin (s, rate, 512, "drive,transpose"); };
        const auto off = play (*fresh (settings), in), on = play (*fresh (with), in);
        std::vector<Change> flips;
        for (int k = 0; k < 11; ++k) flips.push_back ({ 0.5 + 0.21 * k, ids::doublerOn, k % 2 == 0 ? 1.0f : 0.0f });
        const auto got = play (*fresh (settings), in, flips);
        double hole = 0.0, bump = 0.0;
        for (double t = 0.4; t < 2.95; t += 0.005)
            for (int c = 0; c < 2; ++c)
            {
                const float a = rms (off, c, t, t + 0.02, rate), b = rms (on, c, t, t + 0.02, rate), g = rms (got, c, t, t + 0.02, rate);
                if (juce::jmin (a, b) < 0.003f) continue;
                hole = juce::jmin (hole, (double) gainToDb (g / juce::jmin (a, b)));
                bump = juce::jmax (bump, (double) gainToDb (g / juce::jmax (a, b)));
            }
        // a click: a jump in the second difference far over what either sound has around there
        const auto edge = [&] (const Buf& b, int c, int from, int to) { float m = 0.0f; for (int i = juce::jmax (2, from); i < juce::jmin (to, b.getNumSamples()); ++i) m = juce::jmax (m, std::abs (b.getSample (c, i) - 2.0f * b.getSample (c, i - 1) + b.getSample (c, i - 2))); return m; };
        double click = 0.0;
        for (int s = (int) (0.4 * rate); s + 480 < in.getNumSamples(); s += 480)
            for (int c = 0; c < 2; ++c) click = juce::jmax (click, (double) edge (got, c, s, s + 480) / (1.0e-4 + juce::jmax (edge (off, c, s - 2400, s + 2880), edge (on, c, s - 2400, s + 2880))));
        std::cout << "  " << name << ": at a switch the level is at least " << num (hole) << " dB of the quieter, at most +" << num (bump) << " dB of the louder; the sharpest edge "
                  << num (click) << " of the sound's own" << std::endl;
        check (hole > one.hole, name + ": a hole of " + num (hole) + " dB at a switch");
        check (bump < 3.0, name + ": a bump of " + num (bump) + " dB at a switch");
        check (click < 1.5, name + ": a click at a switch, " + num (click) + " times the sound's own edges");
    }
});

test::Suite sRepeat ("doubler: a bounce repeats, whatever the block size", []
{
    const auto in = riff (48000.0, 3.0, 0.2);
    DoublerParams p;
    p.on = true;
    Buf first;
    for (int chunk : { 64, 1, 17, 37 })
    {
        Doubler d;
        d.prepare (48000.0);
        float none[2][kMaxChunk] {};
        float* sends[2] { none[0], none[1] };
        const auto out = through (in, [&] (float** x, int n, int) { d.split (x, n, p); d.place (x, sends, n); }, chunk);
        if (chunk == 64) first.makeCopyOf (out);
        else check (apart (first, out, 0) < -110.0f, "chunks of " + juce::String (chunk) + " differ by " + num (apart (first, out, 0), 0) + " dB");
    }
    auto processor = plugin (bare ({ { 0, ids::doublerOn, 1 } }));
    const auto once = play (*processor, in);
    processor->prepareToPlay (48000.0, 512);
    check (same (once, play (*processor, in)), "the same twice, bit for bit");
});

test::Suite sParts ("doubler: each take has its own pedals", []
{
    const double rate = 96000.0;
    const auto loud = riff (rate, 1.5, 0.3), quiet = riff (rate, 1.5, 0.37, 1.0, 0.2);
    Buf in (2, loud.getNumSamples());
    in.copyFrom (0, 0, loud, 0, 0, loud.getNumSamples());
    in.copyFrom (1, 0, quiet, 0, 0, quiet.getNumSamples());
    in.applyGain (1, 0, in.getNumSamples(), 0.2f);
    const auto both = [&] (int c) { Buf b (2, in.getNumSamples()); for (int k = 0; k < 2; ++k) b.copyFrom (k, 0, in, c, 0, in.getNumSamples()); return b; };
    const auto alone = [&] (const char* name, auto params, auto make)
    {
        const auto run = [&] (const Buf& b) { auto fx = make(); fx->prepare (rate, kMaxChunk); fx->setTwoTakes (true); return through (b, [&] (float** x, int n, int) { fx->process (x, n, params); }); };
        const auto together = run (in), one = run (both (0)), two = run (both (1));
        const auto bits = sizeof (float) * (size_t) in.getNumSamples();
        check (std::memcmp (together.getReadPointer (0), one.getReadPointer (0), bits) == 0 && std::memcmp (together.getReadPointer (1), two.getReadPointer (1), bits) == 0,
               juce::String (name) + ": one take hears the other");
    };
    SqueezeParams squeeze;
    squeeze.on = true;
    alone ("Squeeze", squeeze, [] { return std::make_unique<Squeeze>(); });
    ChugParams chug;
    chug.on = true;
    alone ("Chug", chug, [] { return std::make_unique<Chug>(); });
});

test::Suite sPitched ("doubler: behind a pitch pedal the takes stay as far apart as Time says, and each pick is played once", []
{
    // where the shifter plays from, sample by sample, tells when a pick comes out, and how often
    const double rate = 48000.0;
    for (bool chords : { false, true })                             // palm mutes; strums over the chord before, which still rings
        for (float time : { 8.0f, 14.0f })
        {
            test::Phrase phrase (rate, 11.5);
            std::vector<double> times;
            const double every = chords ? 0.5 : 0.18;
            for (int i = 0; i < (chords ? 22 : 60); ++i)
            {
                times.push_back (0.2 + every * i);
                if (chords) phrase.strum (times.back(), i % 2 == 0 ? test::openE : test::openA, 0.8);
                else phrase.pluck (times.back(), 40 + 3 * (i % 3), 0.9, 0.16, true);
            }
            const auto guitar = phrase.played (-12.0, -84.0, -98.0);
            Buf in (2, (int) guitar.size());
            for (int c = 0; c < 2; ++c) in.copyFrom (c, 0, guitar.data(), (int) guitar.size());
            DoublerParams p;
            p.on = true;
            p.timeMs = time;
            Doubler d;
            d.prepare (rate);
            constexpr int chunk = 16;
            std::vector<double> behind;                             // the second take, in every chunk
            std::vector<std::pair<int, float>> notes;               // the picks it heard, and how far away the second take has them (ms)
            uint32_t seen = 0;
            const auto takes = through (in, [&] (float** x, int n, int s)
            {
                d.split (x, n, p);
                behind.push_back (d.getDistance());
                const auto look = d.getLook();
                if (std::exchange (seen, look.notes) == look.notes) return;
                for (double t : times) if (s + n > t * rate && s < (t + 0.01) * rate) notes.push_back ({ (int) (t * rate), look.distanceMs });
            }, chunk);
            double drawn = 0.0;
            for (auto& n : notes) drawn += n.second / (double) notes.size();
            juce::String line;
            for (int by : { -12, -7, -2, 5, 7 })
            {
                Shifter shifter;
                shifter.prepare (rate);
                std::array<std::vector<double>, 2> from;            // the sample a take plays, at every moment
                through (takes, [&] (float** x, int n, int s)
                {
                    shifter.setTwoTakes (true, behind[(size_t) (s / chunk)]);
                    shifter.process (x, n, (float) by, false);
                    for (int c = 0; c < 2; ++c) from[(size_t) c].push_back (s - 0.001 * rate * shifter.getDelayMs (c));
                }, 1);
                double apartMs = 0.0;
                int twice[2] {};
                for (auto& [at, away] : notes)
                {
                    double first[2] {};
                    for (size_t c = 0; c < 2; ++c)
                    {
                        const double pick = at + 0.001 * rate * (0.3 + (c == 1 ? away : 0.0f));
                        int count = 0;
                        for (auto i = (size_t) pick; i < juce::jmin (from[c].size(), (size_t) pick + (size_t) (0.15 * rate)); ++i)
                            if (from[c][i - 1] < pick && from[c][i] >= pick && ++count == 1) first[c] = (double) i;
                        twice[c] += count > 1 ? 1 : 0;
                    }
                    apartMs += 1000.0 * (first[1] - first[0]) / rate / (double) notes.size();
                }
                line << "  " << by << ": " << num (apartMs, 1) << " ms, " << twice[0] << " and " << twice[1] << " twice";
                const auto name = juce::String (chords ? "chords" : "mutes") + ", Time " + num (time, 0) + ", " + juce::String (by) + " semitones: ";
                // (over a ringing chord the first take's pick is heard a millisecond late, the second one's place is known by then)
                check (std::abs (apartMs - drawn) < (chords ? 2.0 : 1.0), name + num (apartMs, 1) + " ms apart instead of " + num (drawn, 1));
                check (twice[1] <= twice[0] + (int) notes.size() / 10, name + "the second take plays " + juce::String (twice[1]) + " of " + juce::String ((int) notes.size()) + " picks twice, the first " + juce::String (twice[0]));
            }
            std::cout << "  " << (chords ? "chords, " : "mutes, ") << num (time, 0) << " ms, " << (int) notes.size() << " picks " << num (drawn, 1) << " ms apart;" << line << std::endl;
        }

    // the Doubler comes on 30 ms after a pick and has the second take 20 ms behind: that pick is over for both
    {
        test::Phrase one (rate, 1.0);
        one.pluck (0.2, 45, 0.9);
        const auto note = one.played (-12.0, -84.0, -98.0);
        Buf in (2, (int) note.size());
        for (int c = 0; c < 2; ++c) in.copyFrom (c, 0, note.data(), (int) note.size());
        Shifter shifter;
        shifter.prepare (rate);
        double most = 0.0;
        through (in, [&] (float** x, int n, int s)
        {
            shifter.setTwoTakes (s >= 0.23 * rate, 0.02);
            shifter.process (x, n, -12.0f, false);
            most = juce::jmax (most, std::abs (shifter.getDelayMs (1) - shifter.getDelayMs (0)));
        }, 16);
        check (most < 0.01, "a pick from before the Doubler came on moves the second take by " + num (most, 1) + " ms");
    }

    // and in the plug-in, from the picks heard on its two sides
    test::Phrase phrase (rate, 6.0);
    for (int i = 0; i < 28; ++i) phrase.pluck (0.2 + 0.2 * i, 40 + 3 * (i % 3), 0.9, 0.16, true);
    const auto guitar = phrase.played (-12.0, -84.0, -98.0);
    Buf in (2, (int) guitar.size());
    for (int c = 0; c < 2; ++c) in.copyFrom (c, 0, guitar.data(), (int) guitar.size());
    const auto apartMs = [&] (float semitones)
    {
        const auto out = play (*plugin (bare ({ { 0, ids::cabOn, 0 }, { 0, ids::ampPower, 0 }, { 0, ids::driveOn, 0 }, { 0, ids::transposeOn, 1 }, { 0, ids::transposeSemitones, semitones },
                                                { 0, ids::doublerOn, 1 }, { 0, ids::doublerTime, 14 } }), rate, 512, "drive,transpose"), in);
        std::array<std::vector<double>, 2> heard;                   // the first pick on each side after each note begins (s), or 0
        for (int c = 0; c < 2; ++c)
        {
            PickDetector ear;
            ear.prepare (rate);
            heard[(size_t) c].resize (28);
            for (int i = 0; i < out.getNumSamples(); ++i)
                if (const double t = i / rate, note = std::floor ((t - 0.2) / 0.2); ear.next (out.getSample (c, i)) && note >= 0.0 && note < 28.0)
                    if (auto& first = heard[(size_t) c][(size_t) note]; first <= 0.0) first = t;
        }
        double sum = 0.0;
        for (size_t k = 0; k < 28; ++k) sum += std::abs (heard[0][k] - heard[1][k]);
        return 1000.0 * sum / 28.0;
    };
    const double plain = apartMs (0.0f), down = apartMs (-7.0f);
    std::cout << "  in the plug-in: " << num (plain, 1) << " ms apart, 7 semitones down " << num (down, 1) << std::endl;
    check (plain > 8.0 && std::abs (down - plain) < 1.5, "in the plug-in, 7 semitones down: " + num (down, 1) + " ms apart instead of " + num (plain, 1));
});

test::Suite sCost ("doubler: one amp again once it is off", []
{
    const auto in = riff (48000.0, 1.0, 0.25);
    auto p = plugin ({ { 0, ids::doublerOn, 0 } }), never = plugin ({ { 0, ids::doublerOn, 0 } });
    // in turns with one that never had it on, and on for longer where it seems too much: a machine is slower for a while, a fault stays
    const auto costs = [&] (double limit)
    {
        std::array<double, 2> ms { 1.0e9, 1.0e9 };
        for (int k = 0; k < 5 || (k < 40 && ms[1] >= limit * ms[0]); ++k)
            for (size_t i = 0; i < 2; ++i) ms[i] = juce::jmin (ms[i], test::leastMs ([&] { play (i == 0 ? *never : *p, in); }, 1));
        return ms;
    };
    play (*never, in);
    constexpr double mostOn = 2.6, mostOff = 1.25;
    test::set (*p, ids::doublerOn, 1.0f);
    play (*p, in);
    const auto on = costs (mostOn);
    test::set (*p, ids::doublerOn, 0.0f);
    play (*p, in);
    play (*p, in);
    const auto off = costs (mostOff);
    std::cout << "  the default sound: " << num (on[0], 1) << " ms per second, with the Doubler " << num (on[1], 1) << "; later " << num (off[0], 1) << ", where it is off again " << num (off[1], 1) << std::endl;
    check (off[1] < mostOff * off[0], "once off it still costs " + num (off[1], 1) + " ms per second instead of " + num (off[0], 1));
    check (on[1] < mostOn * on[0], "it costs more than another amp: " + num (on[1], 1) + " ms per second");
});

test::Suite sAbuse ("doubler: with every pedal, at every rate, thrown around", []
{
    juce::Random r (12);
    for (double rate : { 44100.0, 192000.0 })
        for (int os = 0; os <= kMaxOversamplingIndex; ++os)
        {
            if (rate > 100000.0 && os > 1) continue;
            EngineSettings s;
            s.oversampling = os;
            s.doubler.on = true;
            Engine e;
            e.prepare (rate, s);
            TestGuitar g;
            Buf b (2, kMaxChunk);
            bool finite = true;
            float most = 0.0f;
            juce::ScopedNoDenormals quick;
            for (int k = 0, until = (int) (0.8 * rate / kMaxChunk), next = 0; k < until; ++k)
            {
                if (k >= next)
                {
                    next = k + 1 + r.nextInt (until / 8);
                    s.doubler = { r.nextInt (4) > 0, 2.0f + 28.0f * r.nextFloat(), r.nextFloat(), r.nextFloat() };
                    s.growl.on = r.nextBool(); s.chug.on = r.nextBool(); s.squeeze.on = r.nextBool(); s.phaser.on = r.nextBool();
                    s.transpose.on = r.nextBool(); s.thicken.on = r.nextBool(); s.bend.on = r.nextBool(); s.soft.on = r.nextBool();
                    s.amp.power = r.nextInt (5) > 0;
                    s.cab.mics[0].on = r.nextInt (3) > 0;
                    s.cab.mics[1].on = r.nextInt (3) > 0;
                    s.input = (InputChannel) r.nextInt ((int) InputChannel::count);
                }
                g.render (b, rate);
                if (k % 97 == 50) b.setSample (r.nextInt (2), 3, std::numeric_limits<float>::quiet_NaN());
                if (k % 61 == 50) b.applyGain (30.0f);
                e.process (b.getWritePointer (0), b.getWritePointer (1), kMaxChunk, s);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < kMaxChunk; ++i) { finite = finite && std::isfinite (b.getSample (c, i)); most = juce::jmax (most, std::abs (b.getSample (c, i))); }
            }
            check (finite && most < 30.0f, num (rate / 1000.0, 1) + " kHz " + oversamplingNames[os] + ": finite and sane, highest " + num (gainToDb (most), 1) + " dB");
        }
});

//==============================================================================
test::Suite sInput ("input channel: a guitar on one side is played on both", []
{
    const double rate = 48000.0;
    const auto guitar = riff (rate, 4.0, 0.25);
    const int length = guitar.getNumSamples();
    juce::Random r (9);
    const auto on = [&] (float left, float right, float hiss = 0.0f)
    {
        Buf b;
        b.makeCopyOf (guitar);
        b.applyGain (0, 0, length, left);
        b.applyGain (1, 0, length, right);
        for (int c = 0; c < 2; ++c) if (hiss > 0.0f) for (int i = 0; i < length; ++i) b.addSample (c, i, hiss * (r.nextFloat() - 0.5f));
        return b;
    };
    const auto run = [&] (const Buf& in, InputChannel wanted, InputChannel* playing = nullptr, int chunk = kMaxChunk)
    {
        InputSide s;
        s.prepare (rate);
        const auto out = through (in, [&] (float** x, int n, int) { s.process (x, n, wanted); }, chunk);
        if (playing != nullptr) *playing = s.playing();
        return out;
    };
    const auto equalSides = [&] (const Buf& b, int from) { return std::memcmp (b.getReadPointer (0, from), b.getReadPointer (1, from), sizeof (float) * (size_t) (length - from)) == 0; };
    using C = InputChannel;
    C playing = C::automatic;

    check (same (run (guitar, C::automatic, &playing), guitar) && playing == C::stereo, "the same on both sides passes bit for bit");
    check (same (run (on (1, 0), C::automatic, &playing), guitar) && playing == C::left, "only on the left: as if it were on both, from the first sample");
    check (same (run (on (0, 1), C::automatic, &playing), guitar) && playing == C::right, "only on the right: the same");
    const auto hissy = on (1.0f, 0.0f, 0.001f);
    const auto out = run (hissy, C::automatic, &playing);
    check (playing == C::left && equalSides (out, (int) (0.13 * rate)), "hiss on the other side: decided in the first note");
    {
        // ... whose pick is as loud as every other one's
        const float pick = gainToDb (rms (out, 1, 0.1, 0.105, rate) / rms (guitar, 1, 0.1, 0.105, rate));
        check (pick > -0.2f && pick < 0.2f, "and its first 5 ms on the other side are " + num (pick) + " dB from the guitar's");
        // the other side of a stereo sound may come a moment later
        auto late = on (1.0f, 0.0f, 0.0001f);
        late.copyFrom (1, 144, guitar, 1, 0, length - 144);
        const auto pair = run (late, C::automatic, &playing);
        check (playing == C::stereo && same (pair, late, (int) (0.112 * rate)), "a stereo sound whose right side begins 3 ms later: stereo, too");
        // ... or is another note, louder or softer: no click while the first one makes up its mind
        const int later = (int) (0.25 * rate), from = (int) (0.09 * rate), to = (int) (0.13 * rate);
        const auto steepest = [&] (const Buf& b) { float most = 0.0f; for (int c = 0; c < 2; ++c) for (int i = from; i < to; ++i) most = juce::jmax (most, std::abs (b.getSample (c, i) - b.getSample (c, i - 1))); return most; };
        float click = 0.0f;
        for (float share : { 0.5f, 0.2f, 0.1f, 0.07f, 0.05f, 0.035f })
        {
            auto two = on (1.0f, 0.0f, 0.0001f);
            two.addFrom (1, 0, guitar, 1, later, length - later, share);
            click = juce::jmax (click, steepest (run (two, C::automatic)) / steepest (two));
        }
        check (click < 1.2f, "two notes at once: a step " + num (click) + " times as steep as the notes themselves");
    }
    const auto stereo = on (1.0f, 0.2f, 0.001f);
    check (same (run (stereo, C::automatic, &playing), stereo) && playing == C::stereo, "14 dB apart is stereo, untouched");
    check (same (run (stereo, C::stereo), stereo), "Stereo: untouched");
    check (equalSides (run (stereo, C::left, &playing), 0) && playing == C::left && same (run (guitar, C::left), guitar), "Left: on both");
    const auto right = run (stereo, C::right);
    check (equalSides (right, 0) && std::memcmp (right.getReadPointer (0), stereo.getReadPointer (1), sizeof (float) * (size_t) length) == 0, "Right: on both");
    check (same (out, run (hissy, C::automatic, nullptr, 512)) && same (out, run (hissy, C::automatic, nullptr, 7)), "the same for every block size");
    // the lead changes sides after two seconds, then somebody plays on both
    {
        auto in = on (1.0f, 0.0f, 0.0003f);
        for (int i = (int) (1.98 * rate); i < length; ++i) { in.setSample (1, i, in.getSample (0, i)); in.setSample (0, i, 0.0001f * (r.nextFloat() - 0.5f)); }
        const auto moved = run (in, C::automatic, &playing);
        double lost = 0.0;
        for (double t = 2.12; t < 3.9; t += 0.02) lost = juce::jmin (lost, (double) gainToDb (rms (moved, 1, t, t + 0.02, rate) / rms (guitar, 1, t, t + 0.02, rate)));
        check (lost > -0.5, "the lead on the other side: heard at once, " + num (lost) + " dB");
        float step = 0.0f, own = 0.0f;
        for (int c = 0; c < 2; ++c) for (int i = 1; i < length; ++i) { step = juce::jmax (step, std::abs (moved.getSample (c, i) - moved.getSample (c, i - 1))); own = juce::jmax (own, std::abs (guitar.getSample (c, i) - guitar.getSample (c, i - 1))); }
        check (step < 1.2f * own, "no click on the way, a step of " + num (step, 3) + " where the guitar has " + num (own, 3));
    }
    // a rest and hum change nothing
    {
        auto in = on (1.0f, 0.0f, 0.0f);
        for (int i = 0; i < length; ++i) in.setSample (1, i, 0.003f * (float) std::sin (kTwoPi * 50.0 * i / rate));
        in.clear (0, (int) (2.0 * rate), (int) rate);
        run (in, C::automatic, &playing);
        check (playing == C::left, "a rest with hum on the other side keeps the guitar's");
    }

    // in the plug-in: as loud as a mono track, and the bypass passes what the host sent
    const auto one = on (0, 1);
    const auto settings = bare();
    auto a = plugin (settings);
    check (same (play (*a, one), play (*plugin (settings), guitar)) && a->getEngine().getInputPlaying() == C::right, "in the plug-in: the same as a mono track");
    auto past = bare ({ { 0, ids::bypass, 1 } });
    auto b = plugin (past);
    const auto dry = play (*b, one);
    const int late = b->getLatencySamples();
    float most = 0.0f;
    for (int i = late; i < length; ++i) most = juce::jmax (most, std::abs (dry.getSample (0, i)), std::abs (dry.getSample (1, i) - one.getSample (1, i - late)));
    check (most < 1.0e-6f, "bypassed, a guitar on one side stays there: " + num (gainToDb (most), 0) + " dB");
});
} // namespace
