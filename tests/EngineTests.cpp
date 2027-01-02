#include "Harness.h"

using namespace stg;

namespace
{
    struct Result { float peak = 0.0f; bool finite = true; };

    Result play (StGuitarProcessor& p, int blocks, std::function<float (int64_t)> signal, int blockSize = 512, int channels = 2)
    {
        Result r;
        juce::AudioBuffer<float> b (2, blockSize);
        juce::MidiBuffer midi;
        int64_t t = 0;
        for (int k = 0; k < blocks; ++k)
        {
            b.clear();
            for (int i = 0; i < blockSize; ++i, ++t)
            {
                const float v = signal (t);
                for (int c = 0; c < channels; ++c) b.setSample (c, i, v);
            }
            p.processBlock (b, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < blockSize; ++i)
                {
                    const float v = b.getSample (c, i);
                    r.finite = r.finite && std::isfinite (v);
                    r.peak = juce::jmax (r.peak, std::abs (v));
                }
        }
        return r;
    }

    float noise (int64_t t) { return 0.3f * (float) std::sin ((double) t * 0.031) + 0.2f * (float) std::sin ((double) t * 0.0071 + 1.0); }
}

static test::Suite silence ("engine: silence in, silence out", []
{
    for (int os = 0; os <= kMaxOversamplingIndex; ++os)
    {
        auto p = test::prepared();
        test::set (*p, ids::oversampling, (float) os);
        p->applyPendingChanges();
        const auto r = play (*p, 60, [] (int64_t) { return 0.0f; });
        test::check (r.finite && r.peak < 1.0e-7f, oversamplingNames[os] + ": silence gives " + juce::String (r.peak));
    }
});

static test::Suite finiteSuite ("engine: never NaN, also after broken input", []
{
    auto p = test::prepared();
    auto r = play (*p, 40, [] (int64_t t) { return 4.0f * noise (t); });
    test::check (r.finite && r.peak > 0.0f, "loud input: finite and not silent");
    r = play (*p, 2, [] (int64_t t) { return t == 300 ? std::numeric_limits<float>::quiet_NaN() : (t == 600 ? std::numeric_limits<float>::infinity() : noise (t)); });
    test::check (r.finite, "NaN and inf in the input don't come out");
    r = play (*p, 40, noise);
    test::check (r.finite && r.peak > 0.01f, "and it plays again afterwards: " + juce::String (r.peak));
    for (auto id : { ids::driveOn, ids::eqOn, ids::compOn, ids::delayOn, ids::reverbOn, ids::doublerOn })
    {
        test::set (*p, id, test::get (*p, id) > 0.5f ? 0.0f : 1.0f);
        r = play (*p, 8, noise);
        test::check (r.finite, "switching " + id);
    }
});

static test::Suite rates ("engine: 44.1 to 192 kHz, every oversampling, mono and stereo", []
{
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        for (int os = 0; os <= kMaxOversamplingIndex; ++os)
            for (int ins : { 1, 2 })
            {
                auto p = test::prepared (fs, 480, ins);
                test::set (*p, ids::oversampling, (float) os);
                p->applyPendingChanges();
                const auto what = juce::String (fs / 1000.0, 1) + " kHz " + oversamplingNames[os] + (ins == 1 ? " mono" : " stereo");
                const auto r = play (*p, (int) (fs / 480.0 * 0.25), noise, 480, ins);
                test::check (r.finite && r.peak > 0.01f && r.peak < 10.0f, what + ": peak " + juce::String (r.peak));
                test::check (p->getLatencySamples() == p->getEngine().getLatencySamples(), what + ": latency reported");
                test::check (p->getEngine().getOversampling() == os, what + ": oversampling in the engine");
            }
});

static test::Suite layouts ("engine: bus layouts", []
{
    StGuitarProcessor p;
    using L = juce::AudioProcessor::BusesLayout;
    auto layout = [] (juce::AudioChannelSet in, juce::AudioChannelSet out) { L l; l.inputBuses.add (in); l.outputBuses.add (out); return l; };
    test::check (p.checkBusesLayoutSupported (layout (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo())), "mono in, stereo out");
    test::check (p.checkBusesLayoutSupported (layout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())), "stereo in, stereo out");
    test::check (! p.checkBusesLayoutSupported (layout (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono())), "no mono out");
});

static test::Suite latency ("engine: the latency is what it says", []
{
    for (int os = 0; os <= kMaxOversamplingIndex; ++os)
    {
        auto p = test::prepared();
        p->presets.loadPreset (0);                     // Init: nothing in the rack that would move the peak
        test::set (*p, ids::driveOn, 0.0f);            // the pedal and the amp move an impulse's peak (filters, clipping):
        test::set (*p, ids::ampPower, 0.0f);           // without them this measures the plumbing (the oversampler stays in)
        test::set (*p, ids::oversampling, (float) os);
        p->applyPendingChanges();
        test::set (*p, ids::cabOn, 0.0f);              // the sound needs a moment (0.3 ms) to reach the mics, and a cab has a peak of its own
        const int reported = p->getLatencySamples();
        if (os == 0) test::check (reported == 0, "1x adds no latency: " + juce::String (reported));
        else test::check (reported > 0, oversamplingNames[os] + " reports some latency");

        // an impulse comes out (wet, through the stub parts) at the reported latency, and so does the bypassed signal
        for (bool bypassed : { false, true })
        {
            test::set (*p, ids::bypass, bypassed ? 1.0f : 0.0f);
            play (*p, 30, [] (int64_t) { return 0.0f; });
            juce::AudioBuffer<float> b (2, 4096);
            b.clear();
            b.setSample (0, 100, 1.0f);
            b.setSample (1, 100, 1.0f);
            juce::MidiBuffer midi;
            p->processBlock (b, midi);
            int at = 0;
            for (int i = 0; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > std::abs (b.getSample (0, at))) at = i;
            test::check (std::abs (at - 100 - reported) <= 1, oversamplingNames[os] + (bypassed ? " bypassed" : " wet") + ": the impulse comes out "
                                                              + juce::String (at - 100) + " samples later, " + juce::String (reported) + " reported");
        }
    }
});

static test::Suite opensAtOnce ("engine: a new instance adds no latency, and no factory preset does", []
{
    auto p = test::prepared();
    test::check (p->getEngine().getOversampling() == 0 && p->getLatencySamples() == 0, "opens at " + oversamplingNames[p->getEngine().getOversampling()] + " with a latency of "
                                                                                       + juce::String (p->getLatencySamples()));
    for (int i = 0; i < (int) p->presets.getPresets().size(); ++i)
    {
        p->presets.loadPreset (i);
        p->applyPendingChanges();
        test::check (p->getLatencySamples() == 0, p->presets.getCurrentName() + " adds " + juce::String (p->getLatencySamples()) + " samples");
    }

    // what is played comes out at once: a click has left the cab within a millisecond (a mic stands a little away from it)
    test::loadFactoryPreset (*p, "Just the Amp");
    test::waitForCab (*p);
    play (*p, 40, [] (int64_t) { return 0.0f; });
    juce::AudioBuffer<float> b (2, 4096);
    b.clear();
    for (int c = 0; c < 2; ++c) b.setSample (c, 1000, 0.05f);
    juce::MidiBuffer midi;
    p->processBlock (b, midi);
    const float peak = b.getMagnitude (0, b.getNumSamples());
    int at = 0;
    while (at < b.getNumSamples() - 1 && std::abs (b.getSample (0, at)) < 0.1f * peak) ++at;
    test::check (peak > 1.0e-3f && at >= 1000 && at - 1000 < 48, "a click is heard after " + juce::String ((at - 1000) / 48.0, 2) + " ms");
});

static test::Suite osChange ("engine: changing the oversampling while playing", []
{
    auto p = test::prepared();
    int last = -1;
    for (int os : { 1, 2, 0, 2, 1 })
    {
        test::set (*p, ids::oversampling, (float) os);
        p->applyPendingChanges();
        const auto r = play (*p, 10, noise);
        test::check (r.finite && r.peak > 0.01f, "plays after the change to " + oversamplingNames[os]);
        test::check (p->getEngine().getOversampling() == os && p->getLatencySamples() == p->getEngine().getLatencySamples(), "re-timed for " + oversamplingNames[os]);
        if (last >= 0 && os != last) test::check (p->getLatencySamples() != 0 || os == 0, "latency follows");
        last = os;
    }
});

static test::Suite taps ("engine: meters, levels and the tuner", []
{
    auto p = test::prepared();
    play (*p, 40, noise);
    const auto in = p->inputMeter.read(), out = p->outputMeter.read();
    test::check (in.peak[0] > 0.01f && out.peak[0] > 0.0f, "the meters move");
    test::check (p->getEngine().level (Part::amp) > 0.1f && p->getEngine().level (Part::cabLeft) > 0.1f, "the amp and the cab glow: "
                 + juce::String (p->getEngine().level (Part::amp)) + ", " + juce::String (p->getEngine().level (Part::cabLeft)));
    test::set (*p, ids::driveOn, 0.0f);
    play (*p, 200, noise);
    test::check (p->getEngine().level (Part::drive) < 0.05f, "a pedal that is off doesn't glow: " + juce::String (p->getEngine().level (Part::drive)));
    p->getEngine().levelOverride.store (0.7f);
    test::check (std::abs (p->getEngine().level (Part::reverb) - 0.7f) < 1.0e-6f, "the override for pictures");
    p->getEngine().levelOverride.store (-1.0f);
    p->getEngine().tunerOpen.store (true);
    play (*p, 4, noise);                               // it fades out
    const auto r = play (*p, 20, noise);
    test::check (r.peak < 1.0e-3f, "the tuner mutes: " + juce::String (r.peak));
    p->getEngine().tunerMutes.store (false);
    play (*p, 20, noise);
    test::check (play (*p, 20, noise).peak > 1.0e-2f, "unless it is told not to");
    p->getEngine().tunerMutes.store (true);
    play (*p, 20, noise);
    p->setNonRealtime (true);
    play (*p, 20, noise);
    test::check (play (*p, 20, noise).peak > 1.0e-2f, "a bounce is never muted, even while the tuner is open");
    p->setNonRealtime (false);
    p->getEngine().tunerOpen.store (false);
});

//==============================================================================
namespace
{
    /** Plays `chunks` x 64 samples of noise() (from `t`) through an engine, stereo; returns the output, left then right. */
    std::vector<float> run (Engine& e, const EngineSettings& s, int chunks, int64_t& t)
    {
        std::vector<float> out;
        float l[kMaxChunk], r[kMaxChunk];
        for (int k = 0; k < chunks; ++k)
        {
            for (int i = 0; i < kMaxChunk; ++i, ++t) l[i] = r[i] = noise (t);
            e.process (l, r, kMaxChunk, s);
            out.insert (out.end(), l, l + kMaxChunk);
            out.insert (out.end(), r, r + kMaxChunk);
        }
        return out;
    }
    bool same (float a, float b) { return std::memcmp (&a, &b, sizeof (float)) == 0; }
    float biggestStep (const std::vector<float>& v)
    {
        float most = 0.0f;
        for (size_t i = 2 * kMaxChunk; i < v.size(); ++i)
            if (i % (2 * kMaxChunk) != 0 && i % (2 * kMaxChunk) != kMaxChunk) most = juce::jmax (most, std::abs (v[i] - v[i - 1]));
        return most;
    }
}

static test::Suite sections ("engine: sections turned off pass the sound by; no cab when both mics are off", []
{
    const double fs = 48000.0;
    // everything off and at 1x: the input comes out bit for bit (after the fades)
    {
        EngineSettings s;
        s.oversampling = 0;
        s.gate.on = s.eq.on = s.doubler.on = false;
        s.pedalsOn = s.rackOn = false;
        s.cab.mics[0].on = s.cab.mics[1].on = false;            // the cab's section stays on: no mic, so no cab
        s.amp.power = false;
        Engine e;
        e.prepare (fs, s);
        int64_t t = 0;
        run (e, s, 40, t);
        const int64_t from = t;
        const auto out = run (e, s, 40, t);
        size_t differ = 0;
        for (size_t k = 0; k < out.size(); ++k)
        {
            const int64_t at = from + (int64_t) ((k / (2 * kMaxChunk)) * kMaxChunk + k % kMaxChunk);
            if (! same (out[k], noise (at))) ++differ;
        }
        test::check (differ == 0, "every section off, both mics off: the input bit for bit (" + juce::String ((int) differ) + " samples differ)");
    }

    // with the amp on: both mics off and the cab's section off both give the amp's own sound, the same, and no room
    {
        EngineSettings a;
        a.gate.on = a.eq.on = a.doubler.on = false;
        a.rackOn = false;
        a.cab.mics[0].on = a.cab.mics[1].on = false;
        auto b = a;
        b.cab.mics[0].on = b.cab.mics[1].on = true;
        b.cab.on = false;
        Engine ea, eb;
        ea.prepare (fs, a);
        eb.prepare (fs, b);
        int64_t ta = 0, tb = 0;
        const auto oa = run (ea, a, 200, ta), ob = run (eb, b, 200, tb);
        size_t differ = 0;
        float peak = 0.0f;
        for (size_t k = 0; k < oa.size(); ++k) { differ += same (oa[k], ob[k]) ? 0 : 1; peak = juce::jmax (peak, std::abs (oa[k])); }
        test::check (differ == 0 && peak > 0.01f, "both mics off = the cab's section off: the same sound, not silent (peak "
                     + juce::String (peak, 3) + ", " + juce::String ((int) differ) + " samples differ)");
        test::check (ea.level (Part::cabLeft) == 0.0f && ea.level (Part::cabRight) == 0.0f, "no cab, no glow on its sides");
    }

    // turning both mics off and on again while playing: no click
    {
        EngineSettings s;
        s.gate.on = s.doubler.on = false;
        Engine e;
        e.prepare (fs, s);
        int64_t t = 0;
        auto all = run (e, s, 60, t);
        const float before = biggestStep (all);
        for (int round = 0; round < 2; ++round)
        {
            s.cab.mics[0].on = false;
            auto o = run (e, s, 30, t);
            all.insert (all.end(), o.begin(), o.end());
            s.cab.mics[1].on = false;                                   // now no cab
            o = run (e, s, 60, t);
            all.insert (all.end(), o.begin(), o.end());
            s.cab.mics[0].on = s.cab.mics[1].on = true;                 // both back at once
            o = run (e, s, 60, t);
            all.insert (all.end(), o.begin(), o.end());
            s.cab.on = false;                                           // the section, from the notch
            o = run (e, s, 60, t);
            all.insert (all.end(), o.begin(), o.end());
            s.cab.on = true;
            o = run (e, s, 60, t);
            all.insert (all.end(), o.begin(), o.end());
        }
        const float most = biggestStep (all);
        test::check (most < juce::jmax (0.05f, 4.0f * before), "switching the cab by is click-free: biggest step " + juce::String (most, 4)
                     + " (playing alone " + juce::String (before, 4) + ")");
    }

    // the board's and the rack's sections: the same as their units off
    {
        EngineSettings a;
        a.gate.on = a.doubler.on = false;
        auto b = a;
        a.pedalsOn = false;
        a.rackOn = false;
        b.drive.on = false;
        b.comp.on = b.delay.on = b.reverb.on = false;
        Engine ea, eb;
        ea.prepare (fs, a);
        eb.prepare (fs, b);
        int64_t ta = 0, tb = 0;
        const auto oa = run (ea, a, 120, ta), ob = run (eb, b, 120, tb);
        size_t differ = 0;
        for (size_t k = 0; k < oa.size(); ++k) differ += same (oa[k], ob[k]) ? 0 : 1;
        test::check (differ == 0, "pedals and rack sections off = each of their units off (" + juce::String ((int) differ) + " samples differ)");
        test::check (ea.level (Part::drive) == 0.0f && ea.level (Part::comp) == 0.0f && ea.level (Part::reverb) == 0.0f, "and they don't glow");
    }
});
