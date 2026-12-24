#include "Harness.h"
#include "Guitar.h"
#include <complex>

// The stereo image (build/cab): what the two mics, the room, the rack and the Doubler make of one guitar. The two sides of
// the default and of every factory preset have to agree: no side in opposite polarity, no image that leans or moves with
// frequency, solid lows in mono. STG_IMAGE=1 prints every third octave.

using namespace stg;

namespace
{
    constexpr double fs = 48000.0;
    float db10 (double v) { return (float) (10.0 * std::log10 (juce::jmax (1.0e-20, v))); }

    /** How two channels relate in a band: 1 = the same, 0 = nothing in common, -1 = opposite polarity; left over right (dB);
        what a mono sum loses against two sides that agree (dB, <= 0). */
    struct Image
    {
        double ll = 0.0, rr = 0.0, lr = 0.0;
        float correlation() const { return (float) (lr / std::sqrt (juce::jmax (1.0e-30, ll * rr))); }
        float balance() const { return db10 (ll) - db10 (rr); }
        float mono() const { return db10 ((ll + rr + 2.0 * lr) / juce::jmax (1.0e-30, 2.0 * (ll + rr))); }
        Image& operator+= (const Image& o) { ll += o.ll; rr += o.rr; lr += o.lr; return *this; }
    };

    /** The image per third octave, 63 Hz .. 8 kHz. */
    struct Thirds
    {
        static constexpr int count = 22;
        std::array<Image, (size_t) count> at;
        Image all, lows;                                        // everything; 60 .. 180 Hz

        static double hz (int i) { return 62.5 * std::exp2 (i / 3.0); }

        Thirds (const std::vector<float>& l, const std::vector<float>& r, double rate = fs)
        {
            constexpr int order = 14, size = 1 << order;        // 3 Hz a bin
            juce::dsp::FFT fft (order);
            std::vector<float> a ((size_t) size * 2), b ((size_t) size * 2);
            const int n = (int) l.size();
            for (int start = 0; start < n; start += size / 2)
            {
                std::fill (a.begin(), a.end(), 0.0f);
                std::fill (b.begin(), b.end(), 0.0f);
                for (int i = 0; i < size && start + i < n; ++i)
                {
                    const float w = n <= size ? 1.0f : 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
                    a[(size_t) i] = w * l[(size_t) (start + i)];
                    b[(size_t) i] = w * r[(size_t) (start + i)];
                }
                fft.performRealOnlyForwardTransform (a.data(), true);
                fft.performRealOnlyForwardTransform (b.data(), true);
                for (int k = 1; k < size / 2; ++k)
                {
                    const double f = k * rate / size;
                    const std::complex<double> x (a[(size_t) (2 * k)], a[(size_t) (2 * k + 1)]), y (b[(size_t) (2 * k)], b[(size_t) (2 * k + 1)]);
                    const Image here { std::norm (x), std::norm (y), (x * std::conj (y)).real() };
                    if (f > 60.0 && f < 180.0) lows += here;
                    const int band = (int) std::lround (3.0 * std::log2 (f / 62.5));
                    if (band < 0 || band >= count) continue;
                    at[(size_t) band] += here;
                    all += here;
                }
                if (n <= size) break;
            }
        }
        /** The bands that can be heard (no more than 40 dB under the loudest). */
        bool heard (int i) const
        {
            double most = 0.0;
            for (auto& b : at) most = juce::jmax (most, b.ll + b.rr);
            return at[(size_t) i].ll + at[(size_t) i].rr > 1.0e-4 * most;
        }
        template <typename F> std::pair<float, double> lowest (F f) const
        {
            std::pair<float, double> v { 1.0e9f, 0.0 };
            for (int i = 0; i < count; ++i) if (heard (i)) if (const float x = f (at[(size_t) i]); x < v.first) v = { x, hz (i) };
            return v;
        }
        std::pair<float, double> correlation() const { return lowest ([] (const Image& i) { return i.correlation(); }); }
        std::pair<float, double> mono() const { return lowest ([] (const Image& i) { return i.mono(); }); }
        std::pair<float, double> lean() const { auto v = lowest ([] (const Image& i) { return -std::abs (i.balance()); }); v.first = -v.first; return v; }

        juce::String text() const
        {
            auto f = [] (std::pair<float, double> v, int d) { return juce::String (v.first, d) + " @" + juce::String (juce::roundToInt (v.second)); };
            return "agree " + juce::String (all.correlation(), 2) + ", least " + f (correlation(), 2) + " | left over right " + juce::String (all.balance(), 1) + " dB, most " + f (lean(), 1)
                 + " | mono " + juce::String (all.mono(), 1) + " dB, worst " + f (mono(), 1) + " | lows: agree " + juce::String (lows.correlation(), 2) + ", mono " + juce::String (lows.mono(), 1) + " dB";
        }
        void print() const
        {
            for (int i = 0; i < count; ++i)
                std::cout << "        " << juce::String (hz (i), 0).paddedLeft (' ', 5) << " Hz  agree " << juce::String (at[(size_t) i].correlation(), 2).paddedLeft (' ', 5) << "  balance "
                          << juce::String (at[(size_t) i].balance(), 1).paddedLeft (' ', 5) << "  mono " << juce::String (at[(size_t) i].mono(), 1).paddedLeft (' ', 5) << std::endl;
        }
    };
    bool wordy() { return std::getenv ("STG_IMAGE") != nullptr; }

    /** One guitar (mono in) through a preset, with only some of what makes it stereo. */
    Thirds played (int preset, bool room, bool rack, bool doubler, double seconds = 3.0, const std::function<void (StGuitarProcessor&)>& more = {})
    {
        auto p = test::prepared (fs, 512, 1);
        p->presets.loadPreset (preset);
        if (! room) for (int s = 0; s < 2; ++s) test::set (*p, ids::mic (s, "room"), limits::roomOffDb);
        if (! rack) test::set (*p, ids::rackOn, 0.0f);
        if (! doubler) test::set (*p, ids::doublerOn, 0.0f);
        if (more) more (*p);
        p->applyPendingChanges();
        p->getEngine().cab.waitForDesigns (5000);
        TestGuitar g;
        juce::AudioBuffer<float> in (1, 512), b (2, 512);
        juce::MidiBuffer midi;
        std::vector<float> l, r;
        for (int k = 0; k < (int) ((seconds + 0.5) * fs / 512.0); ++k)
        {
            g.render (in, fs);
            b.clear();
            b.copyFrom (0, 0, in, 0, 0, 512);
            p->processBlock (b, midi);
            if (k < (int) (0.5 * fs / 512.0)) continue;
            l.insert (l.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
            r.insert (r.end(), b.getReadPointer (1), b.getReadPointer (1) + 512);
        }
        return Thirds (l, r);
    }
}

static test::Suite presetImage ("image: the default and every factory preset", []
{
    auto names = test::prepared();
    const auto& all = names->presets.getPresets();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto name = i == 0 ? juce::String ("the defaults") : all[(size_t) i].name;
        names->presets.loadPreset (i);
        const bool doubled = test::get (*names, ids::doublerOn) > 0.5f, space = test::get (*names, ids::reverbOn) > 0.5f && test::get (*names, ids::reverbMix) > 50.0f;
        std::cout << "    " << name << (doubled ? " (Doubler)" : "") << std::endl;
        const auto mics = played (i, false, false, false);
        std::cout << "      mics:       " << mics.text() << std::endl;
        if (wordy()) mics.print();
        const auto rack = played (i, true, true, false), all4 = doubled ? played (i, true, true, true) : rack;
        if (wordy()) std::cout << "      and room:   " << played (i, true, false, false).text() << std::endl;
        std::cout << "      all:        " << all4.text() << std::endl;
        auto low = [&names] (int side) { return test::get (*names, ids::mic (side, "phase")); };
        test::check (low (0) < 0.5f && low (1) < 0.5f, name + ": Phase is off");
        test::check (mics.correlation().first > 0.95f, name + ": the mics agree in every band: " + mics.text());
        test::check (std::abs (mics.all.balance()) < 1.0f && mics.lean().first < 4.0f, name + ": the image is in the middle, and stays there: " + mics.text());
        test::check (mics.lows.mono() > -0.3f && mics.mono().first > -0.5f, name + ": mono loses nothing: " + mics.text());
        // Where there is more space than guitar, the two sides have little in common, as in any room: that is 3 dB less in mono,
        // a little more in an unlucky band. The lows still have to agree more than not.
        test::check (rack.lows.correlation() > (space ? 0.4f : 0.6f) && rack.mono().first > (space ? -3.5f : -2.5f) && std::abs (rack.all.balance()) < 1.5f, name + ": nor with room and rack: " + rack.text());
        // Two takes lose 3 dB in mono as well, and real ones up to 4.6 dB in their unluckiest third of an octave. The Doubler keeps
        // what is below 120 Hz in the middle, so of 60 .. 180 Hz a guitar loses about 1 dB, 2 dB if all of it lies above that corner,
        // and chance adds a little.
        if (doubled) test::check (all4.lows.mono() > -2.2f && all4.mono().first > -4.6f && std::abs (all4.all.balance()) < 1.5f, name + ": no more than two players would, doubled: " + all4.text());
    }
});

static test::Suite wideImage ("image: the Doubler with the Chorus's Wide has no more side than middle", []
{
    auto names = test::prepared();
    const auto& all = names->presets.getPresets();
    for (const char* name : { "Heavy Rhythm", "Clean Space", "Glass Clean" })
    {
        int preset = 0;
        while (preset < (int) all.size() - 1 && all[(size_t) preset].name != name) ++preset;
        const auto with = [&] (bool doubler, float width)
        {
            return played (preset, false, true, true, 6.0, [&] (StGuitarProcessor& p)
            {
                p.setRack (rackFromText ("chorus"));
                test::set (p, ids::chorusOn, 1.0f);
                test::set (p, ids::chorusMode, (float) ChorusMode::wide);
                test::set (p, ids::doublerOn, doubler ? 1.0f : 0.0f);
                test::set (p, ids::doublerWidth, width);
            }).all.correlation();
        };
        const float alone = with (false, 100.0f), both = with (true, 100.0f), middle = with (true, 0.0f);
        std::cout << "    " << name << ": Wide alone agrees by " << juce::String (alone, 2) << ", with the Doubler " << juce::String (both, 2) << ", with its takes in the middle " << juce::String (middle, 2) << std::endl;
        test::check (both > -0.05f, juce::String (name) + ": the sides agree by " + juce::String (both, 2));
        test::check (alone > 0.3f && alone < 0.7f, juce::String (name) + ": Wide without the Doubler agrees by " + juce::String (alone, 2));
        test::check (std::abs (middle - alone) < 0.05f, juce::String (name) + ": Wide is not as wide when the Doubler's takes are in the middle, " + juce::String (middle, 2) + " instead of " + juce::String (alone, 2));
    }
});

static test::Suite gridImage ("image: any two mics", []
{
    for (int which = 0; which < (int) CabModel::count; ++which)
    {
    const auto cab = (CabModel) which;
    const bool first = which == 0;
    struct One { CabDesignInput in; std::vector<std::complex<float>> h; };
    std::vector<One> all;
    constexpr int order = 13, size = 1 << order;
    juce::dsp::FFT fft (order);
    CabDesigner designer;
    designer.prepare (fs, (int) (CabDesign::responseSeconds * fs));
    std::vector<float> w ((size_t) size * 2);
    std::vector<CabDesignInput> wanted;                         // the first cab in full, the others at fewer places
    for (int m = 0; m < (int) MicModel::count; ++m)
        for (float cm : first ? std::vector<float> { 0.0f, 2.0f, 8.0f, 15.0f, 30.0f } : std::vector<float> { 0.0f, 2.0f, 15.0f, 30.0f })
            for (float pos : first ? std::vector<float> { 0.0f, 0.3f, 0.7f, 1.0f } : std::vector<float> { 0.0f, 0.48f, 1.0f })
                for (int sp : { 0, 3 }) wanted.push_back ({ cab, sp, (MicModel) m, pos, cm });
    for (auto& in : wanted)
    {
                    One o { in, {} };
                    std::fill (w.begin(), w.end(), 0.0f);
                    designer.design (o.in, w.data());
                    fft.performRealOnlyForwardTransform (w.data(), true);
                    for (int k = 0; k < size / 2; ++k) o.h.push_back ({ w[(size_t) (2 * k)], w[(size_t) (2 * k + 1)] });
                    all.push_back (std::move (o));
    }
    auto name = [] (const CabDesignInput& i) { return juce::String (cabName (i.cab)) + " " + micName (i.mic) + " sp" + juce::String (i.speaker) + " pos " + juce::String (i.position, 1) + " " + juce::String (i.distanceCm, 0) + " cm"; };
    constexpr int bands = 22;
    std::array<std::vector<float>, bands> corr;
    std::array<std::pair<float, juce::String>, bands> worst;
    worst.fill ({ 2.0f, {} });
    for (size_t a = 0; a < all.size(); ++a)
        for (size_t b = a + 1; b < all.size(); ++b)
        {
            std::array<Image, bands> at {};
            for (int k = 8; k < size / 2; ++k)
            {
                const int band = (int) std::lround (3.0 * std::log2 (k * fs / size / 62.5));
                if (band < 0 || band >= bands) continue;
                const auto x = all[a].h[(size_t) k], y = all[b].h[(size_t) k];
                at[(size_t) band] += Image { std::norm (x), std::norm (y), (x * std::conj (y)).real() };
            }
            for (size_t i = 0; i < bands; ++i)
            {
                const float c = at[i].correlation();
                corr[i].push_back (c);
                if (c < worst[i].first) worst[i] = { c, name (all[a].in) + " / " + name (all[b].in) };
            }
        }
    // how far each design is from its own curve
    std::vector<float> err;
    std::array<float, 4> top; top.fill (-200.0f);
    std::pair<float, juce::String> most { 0.0f, {} };
    float hiss = -200.0f;
    for (auto& o : all)
    {
        std::array<float, bands + 4> got {}, want {};
        for (int b = 0; b < bands + 4; ++b)
        {
            const double f = Thirds::hz (b);
            double g = 0.0, w2 = 0.0;
            for (int k = (int) std::ceil (f * 0.891 * size / fs); k <= (int) (f * 1.122 * size / fs); ++k) { g += std::norm (o.h[(size_t) k]); w2 += std::pow (10.0, 0.1 * CabDesign::magnitudeDb (o.in, (float) (k * fs / size))); }
            got[(size_t) b] = db10 (g);
            want[(size_t) b] = db10 (w2);
        }
        const float loudest = *std::max_element (want.begin(), want.end());
        for (size_t b = 0; b < got.size(); ++b)
        {
            const float e = got[b] - want[b];
            if (b >= (size_t) bands)
            {
                top[b - (size_t) bands] = juce::jmax (top[b - (size_t) bands], got[b] - db10 (size));
                hiss = juce::jmax (hiss, got[b] - juce::jmax (want[b], loudest - 45.0f));
                continue;
            }
            // the later cabs have next to nothing in their lowest octave: there only what can be heard beside the rest counts
            if (! first && want[b] < loudest - 20.0f && got[b] < loudest - 20.0f) continue;
            err.push_back (std::abs (e));
            if (std::abs (e) > std::abs (most.first)) most = { e, name (o.in) + " " + juce::String (Thirds::hz ((int) b), 0) + " Hz" };
        }
    }
    std::sort (err.begin(), err.end());
    std::cout << "    " << cabName (cab) << std::endl << "    10k 12.7k 16k 20k most: " << top[0] << " " << top[1] << " " << top[2] << " " << top[3] << ", over its curve by " << hiss << std::endl;
    std::cout << "    off its curve: median " << err[err.size() / 2] << ", 90 % " << err[err.size() * 9 / 10] << ", 99 % " << err[err.size() * 99 / 100] << ", most " << most.first << " " << most.second << std::endl;
    float least = 1.0f, usual = 1.0f;
    juce::String who;
    for (int i = 0; i < bands; ++i)
    {
        auto& c = corr[(size_t) i];
        std::sort (c.begin(), c.end());
        if (wordy())
            std::cout << "    " << juce::String (Thirds::hz (i), 0).paddedLeft (' ', 5) << " Hz: median " << juce::String (c[c.size() / 2], 2) << ", 1 % " << juce::String (c[c.size() / 100], 2) << ", worst "
                      << juce::String (worst[(size_t) i].first, 2) << "  " << worst[(size_t) i].second << std::endl;
        usual = juce::jmin (usual, c[c.size() / 2]);
        if (worst[(size_t) i].first < least) { least = worst[(size_t) i].first; who = worst[(size_t) i].second + " at " + juce::String (Thirds::hz (i), 0) + " Hz"; }
    }
    std::cout << "    " << (int) corr[0].size() << " pairs: usually " << usual << " or more in every band, the least " << least << " (" << who << ")" << std::endl;
    test::check (usual > 0.93f && least > 0.25f, "any two mics agree in every band");
    test::check (err[err.size() * 99 / 100] < (first ? 2.0f : 4.0f), "lining them up leaves each its tone: 99 % within " + juce::String (err[err.size() * 99 / 100], 2) + " dB");
    test::check (hiss < 1.0f && (! first || (top[0] < -30.0f && top[2] < -45.0f)), "and adds no hiss above the cab: " + juce::String (top[0], 1) + " dB at 10 kHz, " + juce::String (top[2], 1) + " dB at 16 kHz");
    }
});

static test::Suite mixedImage ("image: two mics on two different cabs", []
{
    // here a side can be far softer than the other in the lows (an open cab beside a closed one), and what is far softer can't
    // take anything away: what counts is what their sum loses against two that agree
    constexpr int order = 13, size = 1 << order, bands = 22;
    juce::dsp::FFT fft (order);
    CabDesigner designer;
    designer.prepare (fs, (int) (CabDesign::responseSeconds * fs));
    std::vector<float> w ((size_t) size * 2);
    struct One { CabDesignInput in; std::vector<std::complex<float>> h; };
    std::vector<One> all;
    for (int c = 0; c < (int) CabModel::count; ++c)
        for (int m = 0; m < (int) MicModel::count; ++m)
            for (float cm : { 0.0f, 2.0f, 15.0f, 30.0f })
                for (float pos : { 0.0f, 0.48f, 1.0f })
                {
                    One o { { (CabModel) c, 0, (MicModel) m, pos, cm }, {} };
                    std::fill (w.begin(), w.end(), 0.0f);
                    designer.design (o.in, w.data());
                    fft.performRealOnlyForwardTransform (w.data(), true);
                    for (int k = 0; k < size / 2; ++k) o.h.push_back ({ w[(size_t) (2 * k)], w[(size_t) (2 * k + 1)] });
                    all.push_back (std::move (o));
                }
    auto name = [] (const CabDesignInput& i) { return juce::String (cabName (i.cab)) + " " + micName (i.mic) + " pos " + juce::String (i.position, 1) + " " + juce::String (i.distanceCm, 0) + " cm"; };
    std::array<std::vector<float>, bands> loss;
    std::array<std::pair<float, juce::String>, bands> worst;
    worst.fill ({ 1.0f, {} });
    for (size_t a = 0; a < all.size(); ++a)
        for (size_t b = a + 1; b < all.size(); ++b)
        {
            if (all[a].in.cab == all[b].in.cab) continue;
            std::array<Image, bands> at {};
            for (int k = 8; k < size / 2; ++k)
            {
                const int band = (int) std::lround (3.0 * std::log2 (k * fs / size / 62.5));
                if (band < 0 || band >= bands) continue;
                const auto x = all[a].h[(size_t) k], y = all[b].h[(size_t) k];
                at[(size_t) band] += Image { std::norm (x), std::norm (y), (x * std::conj (y)).real() };
            }
            for (size_t i = 0; i < bands; ++i)
            {
                const auto& v = at[i];
                const float l = db10 ((v.ll + v.rr + 2.0 * v.lr) / (v.ll + v.rr + 2.0 * std::sqrt (v.ll * v.rr)));
                loss[i].push_back (l);
                if (l < worst[i].first) worst[i] = { l, name (all[a].in) + " / " + name (all[b].in) };
            }
        }
    float usual = 0.0f, rare = 0.0f, most = 0.0f;
    for (int i = 0; i < bands; ++i)
    {
        auto& l = loss[(size_t) i];
        std::sort (l.begin(), l.end());
        if (wordy())
            std::cout << "    " << juce::String (Thirds::hz (i), 0).paddedLeft (' ', 5) << " Hz: median " << juce::String (l[l.size() / 2], 2) << ", 1 % " << juce::String (l[l.size() / 100], 2) << ", worst "
                      << juce::String (worst[(size_t) i].first, 2) << " dB  " << worst[(size_t) i].second << std::endl;
        usual = juce::jmin (usual, l[l.size() / 2]);
        rare = juce::jmin (rare, l[l.size() / 100]);
        most = juce::jmin (most, worst[(size_t) i].first);
    }
    std::cout << "    " << (int) loss[0].size() << " pairs: their sum usually loses " << juce::String (usual, 2) << " dB at most in any band, 1 in 100 " << juce::String (rare, 2) << ", the worst " << juce::String (most, 2) << std::endl;
    test::check (usual > -0.5f && rare > -2.5f && most > -4.0f, "two mics on two cabs add up in every band");
});

namespace
{
    /** What one click gives, left and right, once the cab has settled. */
    std::pair<std::vector<float>, std::vector<float>> clicked (Cab& cab, const CabParams& p, double rate, int n = 8192)
    {
        float a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
        float* x[2] { a, b };
        float* send[2] { c, d };
        auto run = [&] (float first) { std::fill_n (a, kMaxChunk, 0.0f); std::fill_n (b, kMaxChunk, 0.0f); a[0] = b[0] = first; cab.process (x, kMaxChunk, p, send); };
        run (0.0f);
        cab.waitForDesigns (5000);
        for (int i = 0; i < (int) (0.1 * rate); i += kMaxChunk) run (0.0f);
        cab.reset();
        std::vector<float> l, r;
        for (int i = 0; i < n; i += kMaxChunk)
        {
            run (i == 0 ? 1.0f : 0.0f);
            l.insert (l.end(), a, a + kMaxChunk);
            r.insert (r.end(), b, b + kMaxChunk);
        }
        return { l, r };
    }
    MicParams aMic (MicModel m, int speaker, float pos, float cm, float pan)
    {
        MicParams p;
        p.model = m; p.speaker = speaker; p.position = pos; p.distanceCm = cm; p.pan = pan; p.levelDb = 0.0f; p.roomOn = false; p.roomDb = limits::roomOffDb;
        return p;
    }
}

static test::Suite pansImage ("image: through the cab, at any pan and rate", []
{
    juce::Random rng (5);
    float least = 1.0f, lost = 0.0f;
    juce::String who;
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        Cab cab;
        CabParams p;
        cab.prepare (rate, p);
        for (int i = 0; i < 14; ++i)
        {
            for (int s = 0; s < 2; ++s) p.mics[(size_t) s] = aMic ((MicModel) rng.nextInt ((int) MicModel::count), rng.nextInt (4), rng.nextFloat(), 30.0f * rng.nextFloat(), (s == 0 ? -1.0f : 1.0f) * (i < 5 ? 1.0f : rng.nextFloat()));
            const auto [l, r] = clicked (cab, p, rate);
            const Thirds t (l, r, rate);
            const auto c = t.correlation();
            if (c.first < least) { least = c.first; who = t.text(); }
            lost = juce::jmin (lost, t.lows.mono());
        }
    }
    std::cout << "    the least: " << who << std::endl;
    test::check (least > 0.25f, "both sides agree in every band: " + who);
    test::check (lost > -1.2f, "the lows stay in mono: at most " + juce::String (lost, 1) + " dB");
});

static test::Suite movingImage ("image: a mic on the move", []
{
    // the right mic goes from close to far and back while a chord of tones plays: never quieter in mono than its two ends
    Cab cab;
    CabParams p;
    p.mics[0] = aMic (MicModel::dynamic57, 0, 0.22f, 2.0f, 0.0f);
    p.mics[1] = aMic (MicModel::ribbon121, 3, 0.48f, 0.0f, 0.0f);
    cab.prepare (fs, p);
    std::vector<float> levels;
    float step = 0.0f, last = 0.0f, a[kMaxChunk], b[kMaxChunk], c[kMaxChunk], d[kMaxChunk];
    float* x[2] { a, b };
    float* send[2] { c, d };
    double sum = 0.0;
    int count = 0;
    for (int i = 0; i < (int) (3.0 * fs); i += kMaxChunk)
    {
        const double t = i / fs;
        p.mics[1].distanceCm = t < 0.5 ? 0.0f : t < 1.5 ? 30.0f * (float) (t - 0.5) : t < 2.5 ? 30.0f * (float) (2.5 - t) : 0.0f;
        for (int k = 0; k < kMaxChunk; ++k)
        {
            float v = 0.0f;
            for (double hz : { 82.0, 164.0, 330.0, 700.0, 1310.0, 2600.0 }) v += 0.1f * (float) std::sin (st::dsp::kTwoPi * hz * (i + k) / fs);
            a[k] = b[k] = v;
        }
        cab.process (x, kMaxChunk, p, send);
        if ((i / kMaxChunk) % 8 == 0) cab.waitForDesigns (5000);
        for (int k = 0; k < kMaxChunk; ++k)
        {
            if (i > 0) step = juce::jmax (step, std::abs (a[k] - last));
            last = a[k];
            sum += (double) a[k] * a[k];
            if (++count == 4800) { levels.push_back (db10 (sum / count)); sum = 0.0; count = 0; }
        }
    }
    const float ends = levels[2], low = *std::min_element (levels.begin() + 1, levels.end()), high = *std::max_element (levels.begin() + 1, levels.end());
    test::check (low > ends - 2.5f && high < ends + 1.5f, "the sum stays: " + juce::String (low - ends, 1) + " .. " + juce::String (high - ends, 1) + " dB against close up");
    test::check (step < 0.6f, "no clicks: the largest step is " + juce::String (step, 3));
});

static test::Suite fileImage ("image: impulse responses from files are in phase with the other side", []
{
    const CabDesignInput in { CabModel::modern4x12, 1, MicModel::dynamic421, 0.4f, 5.0f };
    for (double fileRate : { 44100.0, 96000.0 })
    {
        auto plain = CabDesign::design (in, fileRate, (int) fileRate);
        const auto late = (size_t) (0.0137 * fileRate);
        auto of = [&] (float gain, size_t delay) { std::vector<float> v (delay, 0.0f); for (float s : plain) v.push_back (gain * s); return v; };
        // the same tone, the same on both sides of its middle: it rings before its sound
        std::vector<float> linear (4096, 0.0f);
        {
            juce::dsp::FFT f (12);
            std::vector<float> w (8192, 0.0f);
            std::copy_n (plain.begin(), juce::jmin (plain.size(), (size_t) 4096), w.begin());
            f.performRealOnlyForwardTransform (w.data(), true);
            for (int k = 0; k <= 4096 - 1; ++k) { w[(size_t) (2 * k)] = std::hypot (w[(size_t) (2 * k)], w[(size_t) (2 * k + 1)]); w[(size_t) (2 * k + 1)] = 0.0f; }
            f.performRealOnlyInverseTransform (w.data());
            for (size_t i = 0; i < 4096; ++i) linear[i] = w[(i + 2048) & 4095];
        }
        auto noisy = of (0.7f, late);
        juce::Random rng (2);
        for (auto& v : noisy) v += 2.0e-4f * (rng.nextFloat() - 0.5f);

        struct Case { const char* name; std::vector<float> samples; };
        const Case cases[] { { "as it is", of (1.0f, 0) }, { "13.7 ms late", of (0.5f, late) }, { "reversed", of (-1.0f, 0) }, { "late, reversed, with noise in front", [&] { auto v = noisy; for (auto& s : v) s = -s; return v; }() }, { "linear phase", linear } };
        for (double rate : { 48000.0, 96000.0 })
            for (auto& c : cases)
            {
                Cab cab;
                CabParams p;
                p.head = AmpModel::count;
                p.mics[0] = aMic (MicModel::dynamic57, 0, 0.22f, 2.0f, -1.0f);
                p.mics[1] = aMic (MicModel::dynamic57, 0, 0.22f, 2.0f, 1.0f);
                cab.prepare (rate, p);
                auto file = std::make_shared<ImpulseResponse>();
                file->sampleRate = fileRate;
                file->samples = c.samples;
                cab.setImpulseResponse (1, file);
                const auto [l, r] = clicked (cab, p, rate, 16384);
                const Thirds t (l, r, rate);
                const juce::String what = juce::String (c.name) + ", " + juce::String (fileRate / 1000.0, 1) + " kHz in " + juce::String (rate / 1000.0, 0) + " kHz";
                if (wordy()) std::cout << "    " << what << ": " << t.text() << std::endl;
                test::check (t.correlation().first > 0.7f && t.lows.mono() > -0.8f, what + ": in phase: " + t.text());

                // and it still has its own tone
                float off = 0.0f;
                CabDesigner designer;
                designer.prepare (rate, (int) (CabDesign::responseSeconds * rate));
                std::vector<float> own ((size_t) designer.getLength());
                designer.design (in, own.data());
                own.resize (r.size(), 0.0f);
                const Thirds same (own, r, rate);
                const float level = same.at[12].balance();
                for (int i = 0; i < Thirds::count; ++i) off = juce::jmax (off, std::abs (same.at[(size_t) i].balance() - level));
                test::check (off < 0.6f, what + ": its tone within " + juce::String (off, 2) + " dB");

                // Phase still turns it round
                p.mics[1].phase = true;
                const auto [l2, r2] = clicked (cab, p, rate, 16384);
                test::check (Thirds (l2, r2, rate).all.correlation() < -0.7f, what + ": Phase turns it round");
            }
    }
});
