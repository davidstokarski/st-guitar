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

static test::Suite finite ("engine: never NaN, also after broken input", []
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
        p->presets.loadPreset (0);                     // Init: no phase turned, nothing in the rack that would move the peak
        test::set (*p, ids::driveOn, 0.0f);            // the pedal and the amp move an impulse's peak (filters, clipping):
        test::set (*p, ids::ampPower, 0.0f);           // without them this measures the plumbing (the oversampler stays in)
        test::set (*p, ids::oversampling, (float) os);
        p->applyPendingChanges();
        // the mics hear the speaker a little later (the air between them) and a cab has a peak of its own: a plain impulse
        // as the cab of both sides keeps the timing of the rest in view
        for (int side = 0; side < limits::numSides; ++side) p->setImpulseResponse (side, "Impulse", 48000.0, { 1.0f });
        p->getEngine().cab.waitForDesigns (5000);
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
    p->getEngine().tunerOpen.store (false);
});
