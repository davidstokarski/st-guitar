#include "Harness.h"
#include "Guitar.h"
#include <dsp/CabFile.h>
#include <future>
#include <thread>
#if JUCE_MAC
 #include <malloc/malloc.h>
 #include <sys/resource.h>
#endif

// What a host does to the plug-in: it closes the window, stops and jumps, renders faster than real time, prepares again and
// again, asks how long it rings, and wants to know when there is something to save. And what a change costs while it plays.

using namespace stg;

namespace
{
    constexpr double rate = 48000.0;

    struct Stereo
    {
        std::vector<float> l, r;
        size_t size() const { return l.size(); }
        /** RMS between two times (dB). */
        float db (double from, double to, double fs = rate) const
        {
            double sum = 1.0e-20;
            const auto a = (size_t) (from * fs), b = juce::jmin (l.size(), (size_t) (to * fs));
            for (size_t i = a; i < b; ++i) sum += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]);
            return (float) (10.0 * std::log10 (sum / (double) juce::jmax ((size_t) 1, b - a)));
        }
    };
    /** How far two renders are apart, against how loud they are (dB). */
    float apart (const Stereo& x, const Stereo& y, double from = 0.0, double to = 1.0e6)
    {
        double off = 0.0, all = 1.0e-20;
        const auto end = juce::jmin (x.size(), y.size(), (size_t) (to * rate));
        for (auto i = (size_t) (from * rate); i < end; ++i)
        {
            off += std::pow ((double) x.l[i] - y.l[i], 2) + std::pow ((double) x.r[i] - y.r[i], 2);
            all += std::pow ((double) y.l[i], 2) + std::pow ((double) y.r[i], 2);
        }
        return (float) (10.0 * std::log10 (juce::jmax (1.0e-30, off / all)));
    }

    std::vector<float> guitar (double seconds, double fs = rate)
    {
        TestGuitar g;
        juce::AudioBuffer<float> b (1, (int) (seconds * fs));
        g.render (b, fs);
        return { b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples() };
    }

    /** Plays `in`, then silence, for so many blocks, as the plug-in formats do it: with the callback lock, and silent while
        the plug-in has asked for that. `before` each block: its first sample. */
    Stereo play (StGuitarProcessor& p, const std::vector<float>& in, int samples, int block = 512, std::function<void (int)> before = {})
    {
        Stereo out;
        juce::AudioBuffer<float> b (2, block);
        juce::MidiBuffer midi;
        for (int at = 0; at + block <= samples; at += block)
        {
            if (before) before (at);
            for (int i = 0; i < block; ++i)
            {
                const auto k = (size_t) (at + i);
                for (int c = 0; c < 2; ++c) b.setSample (c, i, k < in.size() ? in[k] : 0.0f);
            }
            {
                const juce::ScopedLock sl (p.getCallbackLock());
                if (p.isSuspended()) b.clear();
                else p.processBlock (b, midi);
            }
            out.l.insert (out.l.end(), b.getReadPointer (0), b.getReadPointer (0) + block);
            out.r.insert (out.r.end(), b.getReadPointer (1), b.getReadPointer (1) + block);
        }
        return out;
    }
    Stereo playGuitar (StGuitarProcessor& p, double seconds) { return play (p, guitar (seconds, p.getSampleRate()), (int) (seconds * p.getSampleRate())); }
    Stereo playSilence (StGuitarProcessor& p, double seconds) { return play (p, std::vector<float>(), (int) (seconds * p.getSampleRate())); }

    void setAll (StGuitarProcessor& p, std::initializer_list<std::pair<juce::String, float>> values) { for (auto& [id, v] : values) test::set (p, id, v); }

    /** A host's audio thread, which plays the guitar as long as it lives, faster than real time. */
    struct AudioThread
    {
        /** `automate`: after each block, on this thread. */
        explicit AudioThread (StGuitarProcessor& proc, std::function<void (int block)> automate = {})
            : p (proc), after (std::move (automate)), thread ([this] { run(); }) {}
        ~AudioThread() { stop(); }
        void stop() { ends = true; if (thread.joinable()) thread.join(); }
        std::atomic<int> blocks { 0 }, broken { 0 };
        std::atomic<bool> pauses { false };         // the host has stopped

    private:
        void run()
        {
            TestGuitar g;
            juce::AudioBuffer<float> b (2, 128);
            juce::MidiBuffer midi;
            for (; ! ends.load(); std::this_thread::sleep_for (std::chrono::microseconds (300)))
            {
                if (pauses.load()) continue;
                g.render (b, rate);
                {
                    const juce::ScopedLock sl (p.getCallbackLock());
                    if (! p.isSuspended()) p.processBlock (b, midi);
                }
                for (int i = 0; i < b.getNumSamples(); ++i) if (! std::isfinite (b.getSample (0, i) + b.getSample (1, i))) ++broken;
                if (after) after (blocks.load());
                ++blocks;
            }
        }
        StGuitarProcessor& p;
        std::function<void (int)> after;
        std::atomic<bool> ends { false };
        std::thread thread;
    };

    using test::runMessages;

    std::vector<float> response (double seconds, double fs, int seed)
    {
        juce::Random rng (seed);
        std::vector<float> v ((size_t) (seconds * fs));
        for (size_t i = 0; i < v.size(); ++i) v[i] = (rng.nextFloat() - 0.5f) * std::exp (-(float) i / (float) (0.12 * fs));
        v[0] = 4.0f;
        return v;
    }

    /** The largest step of a tone's slope, against the tone's own: 1 = it moves as smoothly as the tone itself. */
    float kink (const std::vector<float>& x, double hz, float amplitude, size_t from = 2)
    {
        const double w = juce::MathConstants<double>::twoPi * hz / rate;
        float most = 0.0f;
        for (size_t i = from; i < x.size(); ++i) most = juce::jmax (most, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
        return most / (float) (amplitude * w * w);
    }
}

//==============================================================================
static test::Suite window ("robust: a closed window leaves no tuner, no Delta and no band alone behind", []
{
    auto p = test::prepared();
    const float normal = playGuitar (*p, 1.0).db (0.4, 1.0);

    {
        std::unique_ptr<juce::AudioProcessorEditor> e (p->createEditor());
        p->getEngine().tunerOpen = true;
        test::set (*p, ids::gateListen, 1.0f);
        test::check (playGuitar (*p, 0.3).db (0.2, 0.3) < normal - 40.0f, "the open tuner mutes");
        // ... but not a render, and neither the gate's Delta nor a band alone gets into one
        p->getEngine().eq.soloBand = 2;
        p->setNonRealtime (true);
        const float rendered = playGuitar (*p, 1.0).db (0.4, 1.0);
        test::check (std::abs (rendered - normal) < 0.5f, "a render with the tuner, Delta and a band alone on: " + juce::String (rendered, 1) + " dB, normally " + juce::String (normal, 1));
        p->getEngine().eq.soloBand = -1;
        p->setNonRealtime (false);
    }
    test::check (! p->getEngine().tunerOpen.load() && test::get (*p, ids::gateListen) < 0.5f, "both end with the window");
    const float after = playGuitar (*p, 1.0).db (0.4, 1.0);
    test::check (std::abs (after - normal) < 0.5f, "after the window: " + juce::String (after, 1) + " dB, normally " + juce::String (normal, 1));

    // a session that was saved while Delta was on (older ones may have been)
    test::set (*p, ids::gateListen, 1.0f);
    juce::MemoryBlock saved;
    p->getStateInformation (saved);
    auto q = test::prepared();
    q->setStateInformation (saved.getData(), (int) saved.getSize());
    test::check (test::get (*q, ids::gateListen) < 0.5f, "Delta comes back off");
    const float reopened = playGuitar (*q, 1.0).db (0.4, 1.0);
    test::check (std::abs (reopened - normal) < 0.5f, "a reopened session: " + juce::String (reopened, 1) + " dB, normally " + juce::String (normal, 1));
});

static test::Suite reset ("robust: the host's reset empties every tail", []
{
    for (double fs : { 48000.0, 192000.0 })
    {
        auto p = test::prepared (fs);
        setAll (*p, { { ids::reverbOn, 1.0f }, { ids::reverbDecay, 6.0f }, { ids::reverbMix, 50.0f }, { ids::delayOn, 1.0f }, { ids::delayMix, 50.0f }, { ids::delayFeedback, 60.0f } });
        playGuitar (*p, 0.6);
        const float ringing = playSilence (*p, 0.2).db (0.1, 0.2, fs);
        const auto profile = p->getEngine().gate.getProfile();
        p->reset();
        const float after = playSilence (*p, 0.2).db (0.0, 0.2, fs);
        test::check (ringing > -45.0f && after < -120.0f, juce::String (fs / 1000.0, 0) + " kHz: it rings at " + juce::String (ringing, 1) + " dB, after reset() at " + juce::String (after, 1));
        test::check (p->getEngine().gate.getProfile() == profile, "the gate keeps the noise it has learned");
        playGuitar (*p, 0.4);
        p->releaseResources();
        test::check (playSilence (*p, 0.2).db (0.0, 0.2, fs) < -120.0f, "and after releaseResources()");

        // what the audio thread spends on it
        const double best = test::leastMs ([&] { p->getEngine().reset(); }, 5);
        std::cout << "    " << fs / 1000.0 << " kHz: a reset takes " << juce::String (best * 1000.0, 0) << " us" << std::endl;
    }
});

static test::Suite bounces ("robust: after the host's reset a bounce is the same again", []
{
    // everything that sways or draws random numbers starts again, on whatever turn it was
    struct Case { const char* name; const char* board; const char* rack; std::vector<std::pair<juce::String, float>> settings; };
    const Case cases[] { { "Chorus, Classic", "", "chorus", { { ids::chorusOn, 1.0f }, { ids::chorusMode, 0.0f } } },
                         { "Chorus, Ensemble", "", "chorus", { { ids::chorusOn, 1.0f }, { ids::chorusMode, 1.0f } } },
                         { "Swirl", "phaser", "", { { ids::phaserOn, 1.0f }, { ids::phaserFeedback, 1.0f } } },
                         { "the Doubler, the delay and the reverb", "", "delay,reverb", { { ids::doublerOn, 1.0f }, { ids::delayOn, 1.0f }, { ids::delayMod, 60.0f }, { ids::reverbOn, 1.0f }, { ids::reverbMod, 60.0f } } } };
    const auto in = guitar (1.1);
    for (auto& c : cases)
    {
        auto p = test::prepared();
        p->setBoard (boardFromText (c.board));
        p->setRack (rackFromText (c.rack));
        for (auto& [id, v] : c.settings) test::set (*p, id, v);
        p->prepareToPlay (rate, 512);
        const auto first = play (*p, in, (int) in.size());
        p->reset();
        const float off = apart (play (*p, in, (int) in.size()), first);
        test::check (off < -120.0f, juce::String (c.name) + ": the second bounce is " + juce::String (off, 1) + " dB away from the first");
    }
});

static test::Suite firstNote ("robust: the first note after a start or a reset gets its echo and its space like any other", []
{
    // nothing but the unit: a pick at the very start, and the same one three seconds later
    const auto only = [] (std::initializer_list<std::pair<juce::String, float>> values)
    {
        auto p = test::prepared();
        for (const auto& id : { ids::gateOn, ids::pedalsOn, ids::ampPower, ids::cabOn, ids::eqOn, ids::doublerOn, ids::compOn, ids::delayOn, ids::reverbOn }) test::set (*p, id, 0.0f);
        setAll (*p, { { ids::delayTime, 500.0f }, { ids::delaySync, 0.0f }, { ids::delayFeedback, 0.0f }, { ids::reverbPre, 100.0f } });
        setAll (*p, values);
        p->prepareToPlay (rate, 512);
        return p;
    };
    std::vector<float> picks ((size_t) (5.0 * rate), 0.0f);
    for (double at : { 0.0, 3.0 })
        for (int i = 0; i < 240; ++i) picks[(size_t) (at * rate) + (size_t) i] = 0.35f * std::sin (juce::MathConstants<float>::twoPi * 600.0f * (float) i / (float) rate);
    for (float mix : { 30.0f, 100.0f })
    {
        auto p = only ({ { ids::delayOn, 1.0f }, { ids::delayMix, mix } });
        for (bool again : { false, true })
        {
            if (again) p->reset();
            const auto out = play (*p, picks, (int) picks.size());
            const float first = out.db (0.5, 0.52), later = out.db (3.5, 3.52), dry = out.db (0.0, 0.1);
            const juce::String what = "Mix " + juce::String (mix, 0) + (again ? " %, after a reset: " : " %: ");
            test::check (later > -50.0f && std::abs (first - later) < 0.1f, what + "the first echo is at " + juce::String (first, 1) + " dB, a later one at " + juce::String (later, 1));
            if (mix > 99.0f) test::check (dry < -100.0f, what + "the first pick itself comes through at " + juce::String (dry, 1) + " dB");
        }
    }
    {
        auto p = only ({ { ids::reverbOn, 1.0f }, { ids::reverbMix, 100.0f } });
        const auto out = play (*p, picks, (int) picks.size());
        const float dry = out.db (0.0, 0.09), first = out.db (0.1, 0.5), later = out.db (3.1, 3.5);
        test::check (dry < -100.0f, "reverb, Mix 100 %: the first pick itself comes through at " + juce::String (dry, 1) + " dB");
        test::check (std::abs (first - later) < 1.0f, "reverb: the first pick rings at " + juce::String (first, 1) + " dB, a later one at " + juce::String (later, 1));
    }

    // the compressor's attack lets it through like any other
    {
        auto p = only ({ { ids::compOn, 1.0f }, { ids::compThresh, -40.0f }, { ids::compAttack, 30.0f } });
        const auto out = play (*p, picks, (int) picks.size());
        const float first = out.db (0.0, 0.005), later = out.db (3.0, 3.005);
        test::check (std::abs (first - later) < 0.1f, "compressor: the first pick is at " + juce::String (first, 1) + " dB, a later one at " + juce::String (later, 1));
    }

    // switched on while a note sounds, they come in softly all the same
    constexpr double hz = 220.0;
    std::vector<float> note ((size_t) (2.0 * rate));
    for (size_t i = 0; i < note.size(); ++i) note[i] = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / rate);
    for (const auto& [on, mix] : { std::pair<const juce::String&, const juce::String&> { ids::delayOn, ids::delayMix }, { ids::reverbOn, ids::reverbMix } })
    {
        auto p = only ({ { mix, 100.0f } });
        const auto out = play (*p, note, (int) note.size(), 512, [&, &id = on] (int at) { if (at == 48 * 512) test::set (*p, id, 1.0f); });
        const float bend = kink (out.l, hz, 0.25f, (size_t) (0.2 * rate));
        test::check (bend < 4.0f, on + " switched on in a note: a kink " + juce::String (bend, 1) + " times the note's own");
    }
    // and the compressor without a burst: its makeup never stands alone while the attack is still on its way
    for (double low : { 41.2, 82.4, 220.0 })
    {
        for (size_t i = 0; i < note.size(); ++i) note[i] = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * low * (double) i / rate);
        auto p = only ({ { ids::compThresh, -26.0f }, { ids::compAttack, 30.0f }, { ids::compMakeup, 10.5f } });
        const auto out = play (*p, note, (int) note.size(), 512, [&] (int at) { if (at == 48 * 512) test::set (*p, ids::compOn, 1.0f); });
        const auto top = [&out] (double from, double to) { float t = 0.0f; for (auto i = (size_t) (from * rate); i < (size_t) (to * rate); ++i) t = juce::jmax (t, std::abs (out.l[i])); return juce::Decibels::gainToDecibels (t); };
        const float burst = top (0.5, 0.7) - juce::jmax (top (0.2, 0.5), top (1.5, 1.9));
        test::check (burst < 1.0f, "the compressor switched on in a note of " + juce::String (low, 0) + " Hz: a burst of " + juce::String (burst, 1) + " dB");
    }
});

static test::Suite outputDown ("robust: Output is down before a louder preset has faded in", []
{
    auto p = test::prepared();
    for (const auto& id : { ids::gateOn, ids::pedalsOn, ids::ampPower, ids::cabOn, ids::eqOn, ids::doublerOn, ids::rackOn }) test::set (*p, id, 0.0f);
    constexpr double hz = 400.0;           // whole waves in every stretch that is measured
    std::vector<float> note ((size_t) (0.5 * rate));
    for (size_t i = 0; i < note.size(); ++i) note[i] = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / rate);
    const auto after = [&] (float from, float to)      // how far it still is from where it goes, 5 to 10 ms after the change
    {
        test::set (*p, ids::outputGain, from);
        p->reset();
        constexpr int change = 20 * 480;
        const auto out = play (*p, note, (int) note.size(), 480, [&] (int at) { if (at == change) test::set (*p, ids::outputGain, to); });
        const double t = change / rate + 1.0e-3 * p->getLatencySamples() / 48.0;
        return out.db (t + 0.005, t + 0.010) - out.db (0.4, 0.45);
    };
    const float down = after (0.0f, -12.0f), little = after (0.0f, -1.0f), up = after (-12.0f, 0.0f);
    test::check (std::abs (down) < 0.2f, "12 dB down at once are there after 5 ms: " + juce::String (down, 2) + " dB to go");
    test::check (little > 0.3f, "a decibel, as from a hand on the fader, glides: " + juce::String (little, 2) + " dB to go");
    test::check (up < -2.0f, "and up it glides: " + juce::String (up, 2) + " dB to go");
});

static test::Suite ceiling ("robust: the app keeps its output below full scale, a host gets it as it is", []
{
    const auto make = [] (bool app, double fs)
    {
        if (app) juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        auto p = test::prepared (fs);
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        for (const auto& id : { ids::gateOn, ids::pedalsOn, ids::ampPower, ids::cabOn, ids::eqOn, ids::doublerOn, ids::rackOn, ids::outputGain }) test::set (*p, id, 0.0f);
        return p;
    };
    const auto most = [] (const Stereo& x, double from, double to, double fs)
    {
        float peak = 0.0f;
        for (auto i = (size_t) (from * fs); i < juce::jmin (x.size(), (size_t) (to * fs)); ++i) peak = juce::jmax (peak, std::abs (x.l[i]), std::abs (x.r[i]));
        return juce::Decibels::gainToDecibels (peak);
    };
    for (double fs : { 44100.0, 192000.0 })
    {
        // a second at -6 dBFS, one at +5, two at -6 again
        std::vector<float> in ((size_t) (4.0 * fs));
        for (size_t i = 0; i < in.size(); ++i)
        {
            const double t = (double) i / fs;
            in[i] = (t >= 1.0 && t < 2.0 ? 1.7783f : 0.5f) * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * t);
        }
        auto app = make (true, fs), host = make (false, fs);
        const auto held = play (*app, in, (int) in.size()), free = play (*host, in, (int) in.size());
        const juce::String at = juce::String (fs / 1000.0, 1) + " kHz: ";
        const float up = most (free, 1.0, 2.0, fs), kept = most (held, 0.0, 4.0, fs);
        test::check (std::abs (up - 5.0f) < 0.1f, at + "in a host +5 dBFS stays: " + juce::String (up, 2));
        test::check (kept < -0.29f && kept > -0.4f, at + "the app keeps the peaks at " + juce::String (kept, 2) + " dBFS");
        size_t first = in.size(), last = 0;
        for (size_t i = 0; i < held.size(); ++i)
            if (! juce::exactlyEqual (held.l[i], free.l[i]) || ! juce::exactlyEqual (held.r[i], free.r[i])) { first = juce::jmin (first, i); last = i; }
        test::check (first >= (size_t) fs && last > first, at + "bit for bit until something goes over (first difference at " + juce::String ((double) first / fs, 3) + " s)");
        test::check ((double) last / fs < 2.0 + 15.0 * 0.15, at + "and again once the gain is back (last difference at " + juce::String ((double) last / fs, 3) + " s)");
        const float after = most (held, 2.4, 2.5, fs) - most (free, 2.4, 2.5, fs);
        test::check (after > -0.4f, at + "0.4 s later it is " + juce::String (after, 2) + " dB down");
    }
    // one gain for both sides: the picture stays; and a bypass is the input
    {
        auto app = make (true, rate);
        test::set (*app, ids::inputChannel, (float) (int) InputChannel::stereo);
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        float off = 0.0f, peak = 0.0f, bypassed = 0.0f;
        for (int k = 0; k < 120; ++k)
        {
            if (k == 60) test::set (*app, ids::bypass, 1.0f);
            for (int i = 0; i < 512; ++i)
            {
                const float x = 1.6f * (float) std::sin (juce::MathConstants<double>::twoPi * 330.0 * (k * 512 + i) / rate);
                b.setSample (0, i, x);
                b.setSample (1, i, 0.5f * x);
            }
            app->processBlock (b, midi);
            if (k > 20 && k < 60) for (int i = 0; i < 512; ++i)
            {
                off = juce::jmax (off, std::abs (b.getSample (1, i) - 0.5f * b.getSample (0, i)));
                peak = juce::jmax (peak, std::abs (b.getSample (0, i)));
            }
            if (k > 100) bypassed = juce::jmax (bypassed, b.getMagnitude (0, 0, 512));
        }
        test::check (off < 1.0e-6f && peak < 0.967f, "both sides go down together (" + juce::String (off, 8) + ")");
        test::check (std::abs (bypassed - 1.6f) < 0.01f, "bypass leaves the input alone: " + juce::String (bypassed, 3));
    }
});

//==============================================================================
static test::Suite offline ("robust: a render waits for the cab and is the same every time", []
{
    const auto in = guitar (1.0);
    const int length = (int) in.size();
    // both mics on the move, and another amp with its cab in the middle
    auto bounce = [&] (int block)
    {
        auto p = test::prepared();
        p->presets.loadPreset (0);
        setAll (*p, { { ids::delayOn, 0.0f }, { ids::reverbOn, 0.0f }, { ids::doublerOn, 0.0f } });
        p->setNonRealtime (true);
        p->prepareToPlay (rate, block);
        return play (*p, in, length, block, [&] (int at)
        {
            if (at % 1920 != 0) return;
            const float turn = std::cos (juce::MathConstants<float>::twoPi * (float) at / (float) rate);
            setAll (*p, { { ids::mic (0, "pos"), 0.5f - 0.45f * turn }, { ids::mic (1, "dist"), 15.0f + 12.0f * turn } });
            if (at == 1920 * 12) setAll (*p, { { ids::ampModel, 2.0f }, { ids::cab (0), 2.0f }, { ids::cab (1), 2.0f } });
        });
    };
    const auto first = bounce (480), second = bounce (480), fine = bounce (64), odd = bounce (384);
    const float same = apart (second, first), blocks = apart (fine, odd), others = apart (fine, first);
    std::cout << "    twice " << juce::String (same, 1) << " dB apart, blocks of 64 and 384 " << juce::String (blocks, 1) << ", of 64 and 480 " << juce::String (others, 1) << " dB" << std::endl;
    test::check (same < -200.0f, "two renders of a moving mic: " + juce::String (same, 1) + " dB apart");
    test::check (blocks < -30.0f && others < -30.0f, "renders at other block sizes: " + juce::String (blocks, 1) + " and " + juce::String (others, 1) + " dB apart");
});

static test::Suite reopened ("robust: a session that is rendered at once sounds right from the first sample", []
{
    juce::MemoryBlock saved;
    {
        auto a = test::prepared();
        a->presets.loadPreset (0);
        setAll (*a, { { ids::cab (0), 2.0f }, { ids::cab (1), 3.0f }, { ids::mic (0, "model"), 4.0f }, { ids::oversampling, 2.0f },
                      { ids::band (3, "dyn_spectral"), 1.0f }, { ids::band (3, "used"), 1.0f }, { ids::band (3, "dyn_range"), -6.0f } });
        a->setImpulseResponse (0, "x", 44100.0, response (1.0, 44100.0, 5));
        a->getStateInformation (saved);
    }
    const auto in = guitar (0.8);
    auto ref = test::prepared();
    ref->setStateInformation (saved.getData(), (int) saved.getSize());
    ref->prepareToPlay (rate, 512);
    const auto want = play (*ref, in, (int) in.size());

    // prepared first, the session after it, on a thread of the host; no message loop gets a turn
    auto p = test::prepared();
    Stereo got;
    int latency = 0;
    std::thread host ([&]
    {
        p->setNonRealtime (true);
        p->setStateInformation (saved.getData(), (int) saved.getSize());
        got = play (*p, in, 512);
        latency = p->getLatencySamples();
        const auto rest = play (*p, { in.begin() + 512, in.end() }, (int) in.size() - 512);
        got.l.insert (got.l.end(), rest.l.begin(), rest.l.end());
        got.r.insert (got.r.end(), rest.r.begin(), rest.r.end());
    });
    host.join();
    test::check (latency == ref->getLatencySamples(), "its latency is there after the first block: " + juce::String (latency) + " of " + juce::String (ref->getLatencySamples()));
    const float off = apart (got, want, 0.0, 0.7);
    test::check (off < -90.0f, "against one that was prepared with it: " + juce::String (off, 1) + " dB apart");
});

namespace
{
    /** Counts what a tree hears on another thread than the one it was made on. */
    struct Elsewhere : public juce::ValueTree::Listener
    {
        const juce::Thread::ThreadID home = juce::Thread::getCurrentThreadId();
        std::atomic<int> count { 0 };
        void heard() { if (juce::Thread::getCurrentThreadId() != home) ++count; }
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { heard(); }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { heard(); }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override { heard(); }
        void valueTreeRedirected (juce::ValueTree&) override { heard(); }
    };
    /** Restores a session on a thread of the host, and waits for that. */
    void restoreElsewhere (StGuitarProcessor& p, const juce::MemoryBlock& saved, const std::function<void()>& then = {})
    {
        std::thread ([&] { p.setStateInformation (saved.getData(), (int) saved.getSize()); if (then) then(); }).join();
    }
    /** The parameters that aren't the same in two instances. */
    juce::StringArray different (StGuitarProcessor& a, StGuitarProcessor& b)
    {
        juce::StringArray ids;
        for (int i = 0; i < a.getParameters().size(); ++i)
            if (std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) > 1.0e-5f)
                ids.add (dynamic_cast<juce::AudioProcessorParameterWithID&> (*a.getParameters()[i]).paramID);
        return ids;
    }
    juce::String boardInState (StGuitarProcessor& p) { return p.apvts.state.getChildWithName (StGuitarProcessor::chainType)[StGuitarProcessor::pedalsProperty].toString(); }
    /** What isn't as in another instance: what can be heard, and what the state says. */
    juce::String notAs (StGuitarProcessor& p, StGuitarProcessor& w, bool state)
    {
        auto what = different (p, w);
        const auto name = [] (StGuitarProcessor& q) { const auto file = q.getEngine().cab.getImpulseResponse (0); return file != nullptr ? file->name : juce::String(); };
        if (p.getBoard() != w.getBoard() || p.getRack() != w.getRack()) what.add ("the board or the rack");
        if (name (p) != w.getImpulseResponseName (0)) what.add ("the file");
        if (state && p.getImpulseResponseName (0) != w.getImpulseResponseName (0)) what.add ("the file in the state");
        if (state && boardInState (p) != toText (w.getBoard())) what.add ("the board in the state");
        return what.joinIntoString (", ");
    }
}

static test::Suite elsewhere ("robust: a session restored on a thread of the host is heard at once, and touches the state on the message thread alone", []
{
    // one from before the mics were lined up and the repeats moved: what has to be put right in it must be so at once, too
    juce::MemoryBlock old, today;
    {
        auto a = test::prepared();
        setAll (*a, { { ids::ampGain, 8.0f }, { ids::delayTime, 512.0f }, { ids::mic (1, "phase"), 1.0f }, { ids::gateListen, 1.0f }, { ids::delayMod, 5.0f } });
        a->setBoard (boardFromText ("growl,drive"));
        a->setRack (rackFromText ("reverb,comp"));
        a->setImpulseResponse (1, "Room", 44100.0, response (0.1, 44100.0, 5));
        a->uiState.setProperty ("eqBand", 5, nullptr);
        a->getStateInformation (old);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (old.getData(), (int) old.getSize());
        auto& state = *xml->getChildByName (a->apvts.state.getType());
        state.removeChildElement (state.getChildByName ("MICS"), true);
        state.removeChildElement (state.getChildByAttribute ("id", ids::delayMod), true);
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        a->presets.loadPreset (5);
        a->getStateInformation (today);
    }
    auto want = test::prepared(), p = test::prepared();
    want->setStateInformation (old.getData(), (int) old.getSize());
    runMessages (0.1);
    p->undoManager.clearUndoHistory();
    Elsewhere state, ui;
    p->apvts.state.addListener (&state);
    p->uiState.addListener (&ui);

    // no message loop gets a turn before the host's thread has gone on
    juce::StringArray off;
    juce::String chain;
    juce::MemoryBlock again;
    bool file = false;
    restoreElsewhere (*p, old, [&]
    {
        off = different (*p, *want);
        chain = toText (p->getBoard()) + " | " + toText (p->getRack());
        file = p->getEngine().cab.getImpulseResponse (1) != nullptr;
        p->getStateInformation (again);
        test::set (*p, ids::ampMaster, 2.5f);               // and its automation goes on
    });
    test::check (off.isEmpty(), "at once: these parameters aren't there yet: " + off.joinIntoString (", "));
    test::check (chain == "growl,drive | reverb,comp" && file, "at once: the board, the rack and the file: " + chain);
    runMessages (0.2);
    test::check (state.count.load() == 0 && ui.count.load() == 0, "the state was touched " + juce::String (state.count.load()) + " times on the host's thread, the window's " + juce::String (ui.count.load()));
    auto settled = [&chain] (StGuitarProcessor& q, const juce::String& what)
    {
        int marks = 0;
        for (auto c : q.apvts.state) marks += c.hasType ("MICS");
        test::check (q.apvts.state.getChildWithName (StGuitarProcessor::chainType)[StGuitarProcessor::pedalsProperty].toString() == "growl,drive" && toText (q.getBoard()) + " | " + toText (q.getRack()) == chain
                         && q.getImpulseResponseName (1) == "Room" && (int) q.uiState["eqBand"] == 5 && marks == 1, what + ": the state has it all, and one mark: " + juce::String (marks));
    };
    settled (*p, "a moment later");
    test::check (different (*p, *want).joinIntoString (",") == ids::ampMaster && std::abs (test::get (*p, ids::ampMaster) - 2.5f) < 0.01f,
                 "what the host has automated since stays: " + different (*p, *want).joinIntoString (", ") + ", " + juce::String (test::get (*p, ids::ampMaster)));
    test::check (! p->undoManager.canUndo(), "nothing of it can be undone");
    auto q = test::prepared();
    q->setStateInformation (again.getData(), (int) again.getSize());
    settled (*q, "saved again before the message thread had its turn");
    test::check (different (*q, *want).isEmpty(), "and with every value: " + different (*q, *want).joinIntoString (", "));

    // one after the other, quicker than the message thread follows, and into the middle of what it is doing: the last one counts
    std::unique_ptr<juce::AudioProcessorEditor> open (p->createEditor());
    const int times = juce::jmax (60, juce::SystemStats::getEnvironmentVariable ("STG_RESTORES", "0").getIntValue());
    std::atomic<bool> done { false };
    std::thread host ([&]
    {
        juce::Random rng (3);
        for (int i = 0; i < times; ++i)
        {
            const auto& s = i % 2 == times % 2 ? today : old;
            p->setStateInformation (s.getData(), (int) s.getSize());
            std::this_thread::sleep_for (std::chrono::microseconds (rng.nextInt (3000)));
        }
        done = true;
    });
    while (! done.load()) runMessages (0.005);
    host.join();
    runMessages (0.2);
    settled (*p, "the last of many");
    test::check (different (*p, *want).isEmpty(), "with every value: " + different (*p, *want).joinIntoString (", "));
    test::check (state.count.load() == 0 && ui.count.load() == 0, "and still nothing on the host's thread");
    open.reset();
    p->apvts.state.removeListener (&state);
    p->uiState.removeListener (&ui);
});

static test::Suite overlapping ("robust: whatever a host does while a session is being taken over, one session is left, and all of it", []
{
    std::array<juce::MemoryBlock, 2> saved;
    std::array<std::unique_ptr<StGuitarProcessor>, 2> want;
    for (size_t k = 0; k < 2; ++k)
    {
        auto a = test::prepared();
        a->presets.loadPreset (k == 0 ? 2 : 9);
        test::set (*a, ids::ampHigh, 7.5f);
        a->setBoard (boardFromText (k == 0 ? "growl,drive" : "chug,bend"));
        a->setImpulseResponse (0, k == 0 ? "A" : "B", 96000.0, response (0.5, 96000.0, (int) k));
        a->getStateInformation (saved[k]);
        want[k] = test::prepared();
        want[k]->setStateInformation (saved[k].getData(), (int) saved[k].getSize());
    }
    const auto set = [&saved] (StGuitarProcessor& p, size_t k) { p.setStateInformation (saved[k].getData(), (int) saved[k].getSize()); };
    const auto wrong = [&want] (StGuitarProcessor& p, size_t k, bool state) { return notAs (p, *want[k], state); };
    const auto waitFor = [] (const std::atomic<bool>& done)
    {
        for (int ms = 0; ms < 3000 && ! done.load(); ++ms) juce::Thread::sleep (1);
        return done.load();
    };

    // in the middle of it the message thread waits for the host's thread, which saves, and sets another one
    {
        struct Middle : public juce::ValueTree::Listener
        {
            std::function<void()> then;
            void valueTreeRedirected (juce::ValueTree&) override { if (then) std::exchange (then, {})(); }
        } middle;
        auto p = test::prepared(), q = test::prepared();
        juce::MemoryBlock between;
        std::atomic<bool> done { false };
        bool inTime = false;
        std::thread host;
        middle.then = [&]
        {
            host = std::thread ([&] { p->getStateInformation (between); set (*p, 1); done = true; });
            inTime = waitFor (done);
        };
        p->apvts.state.addListener (&middle);
        restoreElsewhere (*p, saved[0]);
        runMessages (0.3);
        p->apvts.state.removeListener (&middle);
        test::check (inTime, "nobody waits for the other for good");
        if (host.joinable()) host.join();
        runMessages (0.1);
        test::check (wrong (*p, 1, true).isEmpty(), "the newer one counts, not there: " + wrong (*p, 1, true));
        q->setStateInformation (between.getData(), (int) between.getSize());
        test::check (wrong (*q, 0, true).isEmpty(), "what was saved is the one before, not there: " + wrong (*q, 0, true));
    }

    // two threads: the first is held up in the middle of its parameters until the second and the message thread are through
    {
        struct Holds : public juce::AudioProcessorListener
        {
            std::atomic<bool> reached { false }, go { false };
            int index = -1;
            std::function<bool (const std::atomic<bool>&)> wait;
            void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override { if (i == index && ! reached.exchange (true)) wait (go); }
            void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        } holds;
        auto p = test::prepared();
        test::set (*p, ids::ampHigh, 2.0f);             // (the same in both sessions: only the first one sets it)
        holds.index = p->param (ids::ampHigh).getParameterIndex();
        holds.wait = waitFor;
        p->addListener (&holds);
        std::thread first ([&] { set (*p, 0); });
        const bool reached = waitFor (holds.reached);
        restoreElsewhere (*p, saved[1]);
        runMessages (0.1);
        holds.go = true;
        first.join();
        runMessages (0.1);
        p->removeListener (&holds);
        test::check (reached && wrong (*p, 1, true).isEmpty(), "the one that was set last counts, not there: " + wrong (*p, 1, true));
    }

    // at any moment: two in a row, heard at once and saved, and the host's automation goes on
    auto p = test::prepared();
    struct Round { size_t k = 0; juce::MemoryBlock state; juce::String heard; bool lost = false; };
    std::vector<Round> rounds (30);
    std::atomic<bool> done { false };
    std::thread host ([&]
    {
        juce::Random rng (3);
        const auto rest = [&rng] (int most) { std::this_thread::sleep_for (std::chrono::microseconds (rng.nextInt (most))); };
        for (size_t i = 0; i < rounds.size(); ++i)
        {
            auto& r = rounds[i];
            r.k = i % 2;
            set (*p, 1 - r.k);
            rest (3000);
            set (*p, r.k);
            r.heard = wrong (*p, r.k, false);
            rest (4000);
            p->getStateInformation (r.state);
            r.heard << wrong (*p, r.k, false);
            rest (4000);
            auto& master = p->param (ids::ampMaster);
            master.setValueNotifyingHost (0.1f + 0.8f * rng.nextFloat());
            const float now = master.getValue();
            std::this_thread::sleep_for (std::chrono::milliseconds (25));
            r.lost = std::abs (master.getValue() - now) > 1.0e-4f;
        }
        done = true;
    });
    while (! done.load()) runMessages (0.005);
    host.join();
    auto q = test::prepared();
    int lost = 0;
    juce::StringArray heard, kept;
    for (auto& r : rounds)
    {
        lost += r.lost;
        heard.add (r.heard);
        q->setStateInformation (r.state.getData(), (int) r.state.getSize());
        kept.add (wrong (*q, r.k, true));
    }
    for (auto* list : { &heard, &kept }) list->removeEmptyStrings();
    test::check (heard.isEmpty(), "not heard at once " + juce::String (heard.size()) + " times: " + heard[0]);
    test::check (kept.isEmpty(), "saved without all of it " + juce::String (kept.size()) + " times: " + kept[0]);
    test::check (lost == 0, "automation was lost " + juce::String (lost) + " times");
});

static test::Suite between ("robust: what is done in the window while a session is on its way finds that session, all of it", []
{
    juce::MemoryBlock before, session;
    auto want = test::prepared();
    {
        auto a = test::prepared();
        a->presets.loadPreset (2);
        a->setBoard (boardFromText ("chug,bend"));
        a->getStateInformation (before);
        a->presets.loadPreset (9);
        setAll (*a, { { ids::ampGain, 8.0f }, { ids::ampMaster, 3.0f }, { ids::delayTime, 512.0f } });
        a->setBoard (boardFromText ("growl,drive"));
        a->setImpulseResponse (0, "Room", 44100.0, response (0.1, 44100.0, 5));
        a->setUiScale (1.5f);
        a->getStateInformation (session);
        want->setStateInformation (session.getData(), (int) session.getSize());
    }
    const auto name = want->presets.getCurrentName();
    // another project is open, and has something to undo and to redo; then the session comes, and the message thread hasn't heard of it
    const auto after = [&] (const juce::String& what, const std::function<void (StGuitarProcessor&)>& does)
    {
        auto p = test::prepared();
        p->setStateInformation (before.getData(), (int) before.getSize());
        runMessages (0.05);
        for (float gain : { 4.0f, 5.0f })
        {
            p->beginUndoStep ("Gain");
            test::set (*p, ids::ampGain, gain);
            p->apvts.copyState();
        }
        p->undoLastStep();
        restoreElsewhere (*p, session);
        does (*p);
        runMessages (0.1);
        test::check (notAs (*p, *want, true).isEmpty() && p->presets.getCurrentName() == name, what + ": not the session's: " + notAs (*p, *want, true));
        return p;
    };
    after ("nothing", [] (StGuitarProcessor&) {});
    after ("undo", [] (StGuitarProcessor& p) { p.undoLastStep(); });
    after ("redo", [] (StGuitarProcessor& p) { p.redoLastStep(); });
    after ("A/B and back", [] (StGuitarProcessor& p) { p.ab.toggle(); test::set (p, ids::ampGain, 1.0f); p.setBoard (BoardOrder()); p.ab.toggle(); });
    int width = 0;
    after ("the window", [&width] (StGuitarProcessor& p) { std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); width = e->getWidth(); });
    std::unique_ptr<juce::AudioProcessorEditor> open (want->createEditor());
    test::check (width == open->getWidth(), "the window has the session's size: " + juce::String (width) + " of " + juce::String (open->getWidth()));
    open.reset();
    juce::String told;
    after ("the preset's name", [&told] (StGuitarProcessor& p) { std::thread ([&] { told = p.getProgramName (0); }).join(); });
    test::check (told == name, "the host is told the session's preset: " + told);

    // a preset or an A/B is the user's, and later: that counts
    auto preset = test::prepared(), p = test::prepared();
    p->setStateInformation (before.getData(), (int) before.getSize());
    preset->presets.loadPreset (5);
    restoreElsewhere (*p, session);
    p->presets.loadPreset (5);
    runMessages (0.1);
    test::check (notAs (*p, *preset, true).isEmpty(), "a preset opened just then is that preset, not there: " + notAs (*p, *preset, true));

    // a session that comes in the middle of a preset replaces it: that is no news to the host, which has just restored it
    struct Inside : juce::AudioProcessorListener
    {
        std::function<void()> then;
        int told = 0;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { if (then) std::exchange (then, {})(); }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { if (d.nonParameterStateChanged || d.programChanged) ++told; }
    } inside;
    p = test::prepared();
    p->setStateInformation (before.getData(), (int) before.getSize());
    runMessages (0.2);
    p->addListener (&inside);
    inside.then = [&] { restoreElsewhere (*p, session); };
    p->presets.loadPreset (5);
    runMessages (0.3);
    test::check (notAs (*p, *want, true).isEmpty() && inside.told == 0, "a session in the middle of a preset stays, and the host isn't told of a change: " + juce::String (inside.told) + " times; not there: " + notAs (*p, *want, true));
    p->presets.loadPreset (5);
    runMessages (0.3);
    test::check (inside.told > 0, "of a preset after it, it is");
    inside.told = 0;
    p->presets.loadPreset (4);
    restoreElsewhere (*p, session);
    runMessages (0.3);
    test::check (notAs (*p, *want, true).isEmpty() && inside.told == 0, "nor of a session right after a preset: " + juce::String (inside.told) + " times; not there: " + notAs (*p, *want, true));

    // a preset that has to wait for another one to be through is still the user's: the host is told of it
    inside.told = 0;
    inside.then = [&] { p->presets.loadPreset (5); };
    p->presets.loadPreset (4);
    runMessages (0.3);
    test::check (p->presets.getCurrentName() == preset->presets.getCurrentName() && inside.told > 0, "of a preset in the middle of another one the host is told: " + p->presets.getCurrentName() + ", " + juce::String (inside.told) + " times");
    p->removeListener (&inside);

    // what the window does to the sound itself leaves a session that waits alone
    p = test::prepared();
    restoreElsewhere (*p, session);
    p->setBoard (boardFromText ("chug"));
    p->setImpulseResponse (0, "Mine", 48000.0, response (0.02, 48000.0, 1));
    const auto plays = [&p] { const auto file = p->getEngine().cab.getImpulseResponse (0); return toText (p->getBoard()) + " " + (file != nullptr ? file->name : juce::String ("no file")); };
    const auto at = plays();
    runMessages (0.1);
    test::check (at == toText (boardFromText ("growl,drive")) + " Room" && plays() == at, "another board and file just then: " + at + ", then " + plays());

    // a session without a window part leaves the window as it is
    p = test::prepared();
    p->uiState.setProperty ("mine", "kept", nullptr);
    restoreElsewhere (*p, test::changed (session, [] (juce::XmlElement& root) { root.deleteAllChildElementsWithTagName ("UI"); }));
    runMessages (0.1);
    test::check (p->uiState["mine"] == "kept" && p->presets.getCurrentName() == name, "without a window part it stays: " + p->uiState["mine"].toString());

    if (! test::homeIsScratch()) return test::skip ("saving a preset");
    p = after ("saving a preset", [&name] (StGuitarProcessor& q) { q.presets.saveUserPreset (name); });
    auto again = test::prepared();
    const int index = p->presets.getCurrentIndex();
    test::check (again->presets.loadPresetFile (p->presets.getPresets()[(size_t) index].file), "the preset can be opened");
    test::check (notAs (*again, *want, true).isEmpty(), "and is all of the session, not there: " + notAs (*again, *want, true));
    p->presets.deleteUserPreset (index);
});

static test::Suite whole ("robust: what a host saves on a thread of its own is one state, all of it, whatever is opened meanwhile", []
{
    // what is told apart: the gain, the board, the file, the mark that says which scale the gain has, and the noise the gate has learned
    const auto look = [] (const juce::MemoryBlock& m)
    {
        const auto xml = juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize());
        const auto* s = xml->getChildByName ("STATE");
        const auto* board = s->getChildByName (StGuitarProcessor::chainType);
        const auto* files = s->getChildByName (StGuitarProcessor::irsType);
        const auto* file = files != nullptr ? files->getFirstChildElement() : nullptr;
        return juce::String (s->getChildByAttribute ("id", ids::ampGain)->getDoubleAttribute ("value"), 2) + " " + (board != nullptr ? board->getStringAttribute ("pedals") : juce::String ("-"))
             + " " + (file != nullptr ? file->getStringAttribute ("name") : juce::String ("-")) + (s->getChildByName ("GAINS") != nullptr ? " marked" : "")
             + " " + xml->getChildByName ("UI")->getStringAttribute ("gateProfile").substring (0, 5);
    };
    std::array<juce::MemoryBlock, 2> sessions;
    for (size_t k = 0; k < 2; ++k)
    {
        auto a = test::prepared();
        test::set (*a, ids::ampGain, k == 0 ? 8.0f : 2.0f);
        a->setBoard (boardFromText (k == 0 ? "growl,drive" : "chug,bend"));
        a->setImpulseResponse (0, k == 0 ? "A" : "B", 48000.0, response (0.02, 48000.0, (int) k));
        if (k == 0) a->getEngine().gate.setProfile ("-73.7 -80.0 -81.0 -82.0 -83.0 -84.0|-73.7 -80.0 -81.0 -82.0 -83.0 -84.0");
        a->getStateInformation (sessions[k]);
    }
    auto p = test::prepared();
    const auto set = [&] (int k) { p->setStateInformation (sessions[(size_t) k].getData(), (int) sessions[(size_t) k].getSize()); };
    // one of the user's from before the gain had today's scale
    int old = -1;
    if (test::homeIsScratch())
    {
        set (0);
        p->presets.saveUserPreset ("Before");
        old = p->presets.getCurrentIndex();
        const auto path = p->presets.getPresets()[(size_t) old].file;
        const auto file = juce::XmlDocument::parse (path);
        auto* state = file->getFirstChildElement();
        state->removeChildElement (state->getChildByName ("GAINS"), true);
        file->writeTo (path);
    }
    int nth = 0;                                   // (so that the two of A/B differ)
    const std::function<void()> steps[] { [&] { set (0); }, [&] { set (1); }, [&] { p->presets.loadPreset (3); }, [&] { p->presets.loadPreset (0); },
                                          [&] { p->presets.loadPreset (old >= 0 ? old : 4); }, [&] { p->ab.toggle(); }, [&] { set (nth++ % 2); }, [&] { p->ab.toggle(); } };
    juce::StringArray known;
    juce::MemoryBlock now;
    set (1);
    for (int round = 0; round < 2; ++round)
        for (auto& step : steps) { step(); p->getStateInformation (now); known.addIfNotAlreadyThere (look (now)); }

    // the host's callback waits for its saving thread
    struct Inside : juce::AudioProcessorListener
    {
        std::function<void()> then;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override { if (then) std::exchange (then, {})(); }
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    } inside;
    p->addListener (&inside);
    int stuck = 0, reached = 0;
    juce::StringArray halves;
    for (auto& step : steps)
    {
        std::thread host;
        std::atomic<bool> done { false };
        inside.then = [&]
        {
            ++reached;
            host = std::thread ([&] { juce::MemoryBlock m; p->getProgramName (0); p->getStateInformation (m); if (! known.contains (look (m))) halves.add (look (m)); done = true; });
            for (int ms = 0; ms < 3000 && ! done.load(); ++ms) juce::Thread::sleep (1);
            if (! done.load()) ++stuck;
        };
        step();
        inside.then = nullptr;
        if (host.joinable()) host.join();
    }
    p->removeListener (&inside);
    test::check (reached == (int) std::size (steps), "the host is called in " + juce::String (reached) + " of " + juce::String ((int) std::size (steps)) + " steps");
    test::check (stuck == 0, "a host that waits for its saving thread was stuck " + juce::String (stuck) + " times");

    std::atomic<bool> stop { false };
    std::atomic<int> saves { 0 };
    std::thread host ([&] { for (juce::MemoryBlock m; ! stop.load(); ++saves) { p->getStateInformation (m); if (const auto s = look (m); ! known.contains (s)) halves.add (s); } });
    const auto start = juce::Time::getMillisecondCounter();
    int changes = 0;
    const auto goesOn = [&] { const auto ms = juce::Time::getMillisecondCounter() - start; return ms < 2000 || ((changes <= 50 || saves.load() <= 50) && ms < 60000); };       // (however slow the machine)
    for (; goesOn(); ++changes) { steps[(size_t) changes % std::size (steps)](); runMessages (0.001); }
    stop = true;
    host.join();
    if (old >= 0) p->presets.deleteUserPreset (old);
    test::check (known.size() >= 4 && saves > 50 && changes > 50, juce::String (known.size()) + " states, " + juce::String (changes) + " changes, " + juce::String (saves.load()) + " saves");
    test::check (halves.isEmpty(), juce::String (halves.size()) + " of " + juce::String (saves.load()) + " saves are none of these: " + halves[0] + " (" + known.joinIntoString ("; ") + ")");
});

//==============================================================================
static test::Suite changes ("robust: another oversampling or a spectral band leaves the tails alone", []
{
    auto p = test::prepared();
    setAll (*p, { { ids::reverbOn, 1.0f }, { ids::reverbDecay, 6.0f }, { ids::reverbMix, 50.0f }, { ids::oversampling, 1.0f } });
    p->applyPendingChanges();
    for (auto& [id, value] : std::initializer_list<std::pair<juce::String, float>> { { ids::oversampling, 2.0f }, { ids::band (2, "dyn_spectral"), 1.0f }, { ids::band (2, "dyn_spectral"), 0.0f }, { ids::oversampling, 0.0f } })
    {
        playGuitar (*p, 0.6);
        const float before = playSilence (*p, 0.3).db (0.2, 0.3);
        const int latency = p->getLatencySamples();
        test::set (*p, ids::band (2, "used"), 1.0f);
        test::set (*p, id, value);
        p->applyPendingChanges();
        const float after = playSilence (*p, 0.3).db (0.1, 0.2);
        test::check (p->getLatencySamples() != latency && p->getLatencySamples() == p->getEngine().getLatencySamples(), id + ": the latency changes");
        test::check (before > -50.0f && after > before - 6.0f, id + ": the reverb rings at " + juce::String (before, 1) + " dB before and " + juce::String (after, 1) + " after");
    }

    // a band that is set to spectral dynamics keeps its latency, whatever is switched on and off
    setAll (*p, { { ids::band (2, "dyn_spectral"), 1.0f }, { ids::band (2, "dyn_range"), -6.0f }, { ids::band (2, "dyn_on"), 1.0f } });
    p->applyPendingChanges();
    const int latency = p->getLatencySamples();
    juce::StringArray moved;
    for (auto& id : { ids::eqOn, ids::band (2, "on"), ids::band (2, "dyn_on"), ids::band (2, "dyn_range") })
    {
        const float was = test::get (*p, id);
        for (float v : { 0.0f, was })
        {
            test::set (*p, id, v);
            p->applyPendingChanges();
            if (p->getLatencySamples() != latency) moved.addIfNotAlreadyThere (id);
        }
    }
    test::check (moved.isEmpty(), "these re-time the track: " + moved.joinIntoString (", "));

    // ... and with the EQ off the sound comes through untouched, as late as it was told
    p->presets.loadPreset (0);
    setAll (*p, { { ids::band (2, "used"), 1.0f }, { ids::band (2, "dyn_spectral"), 1.0f }, { ids::ampPower, 0.0f }, { ids::cabOn, 0.0f }, { ids::pedalsOn, 0.0f },
                  { ids::rackOn, 0.0f }, { ids::gateOn, 0.0f }, { ids::doublerOn, 0.0f }, { ids::oversampling, 0.0f }, { ids::eqOn, 0.0f } });
    p->applyPendingChanges();
    p->reset();
    const auto in = guitar (0.5);
    const auto out = play (*p, in, (int) in.size());
    float off = 0.0f;
    const auto late = (size_t) p->getLatencySamples();
    for (size_t i = late; i < out.size(); ++i) off = juce::jmax (off, std::abs (out.l[i] - in[i - late]));
    test::check (late > 2000 && off < 1.0e-6f, "the EQ off, " + juce::String ((int) late) + " samples late: off by " + juce::String (off, 7));
});

static test::Suite breaks ("robust: a change while it plays fades, and never clicks", []
{
    constexpr float level = 0.25f;
    constexpr double hz = 220.0;
    for (bool bypassed : { false, true })
    {
        // a tone that nothing touches, on an audio thread of its own; the changes come from this one
        auto p = test::prepared();
        p->presets.loadPreset (0);
        setAll (*p, { { ids::ampPower, 0.0f }, { ids::cabOn, 0.0f }, { ids::pedalsOn, 0.0f }, { ids::rackOn, 0.0f }, { ids::gateOn, 0.0f }, { ids::doublerOn, 0.0f },
                      { ids::band (4, "used"), 1.0f }, { ids::band (4, "gain"), 0.0f }, { ids::band (4, "dyn_range"), 0.0f }, { ids::oversampling, 1.0f }, { ids::bypass, bypassed ? 1.0f : 0.0f } });
        for (int b = 0; b < limits::numBands; ++b) if (b != 4) test::set (*p, ids::band (b, "used"), 0.0f);
        p->prepareToPlay (rate, 256);
        std::vector<float> tone ((size_t) (rate * 60.0));
        for (size_t i = 0; i < tone.size(); ++i) tone[i] = level * (float) std::sin (juce::MathConstants<double>::twoPi * hz * (double) i / rate);
        std::atomic<bool> stop { false };
        std::vector<float> heard;
        std::thread audio ([&]
        {
            juce::AudioBuffer<float> b (2, 256);
            juce::MidiBuffer midi;
            for (size_t at = 0; ! stop.load() && at + 256 <= tone.size(); at += 256)
            {
                for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, tone.data() + at, 256);
                {
                    const juce::ScopedLock sl (p->getCallbackLock());
                    if (p->isSuspended()) b.clear();
                    else p->processBlock (b, midi);
                }
                heard.insert (heard.end(), b.getReadPointer (0), b.getReadPointer (0) + 256);
                std::this_thread::sleep_for (std::chrono::microseconds (100));
            }
        });
        juce::Thread::sleep (15);
        int took = 0;
        for (auto& [id, value] : std::initializer_list<std::pair<juce::String, float>> { { ids::oversampling, 2.0f }, { ids::band (4, "dyn_spectral"), 1.0f }, { ids::oversampling, 0.0f }, { ids::band (4, "dyn_spectral"), 0.0f } })
        {
            const int before = p->getLatencySamples();
            test::set (*p, id, value);
            for (int i = 0; i < 100 && p->getLatencySamples() == before; ++i) p->applyPendingChanges();
            if (p->getLatencySamples() != before) ++took;
            juce::Thread::sleep (25);
        }
        stop = true;
        audio.join();
        const juce::String what = bypassed ? "bypassed" : "playing";
        test::check (took == 4, what + ": " + juce::String (took) + " of 4 changes were made");
        const float worst = kink (heard, hz, level, (size_t) (rate * 0.05));
        test::check (worst < 2.5f, what + ": a change bends the tone " + juce::String (worst, 1) + " times as much as it bends itself");
        // it is back afterwards
        float peak = 0.0f;
        for (size_t i = heard.size() - 480; i < heard.size(); ++i) peak = juce::jmax (peak, std::abs (heard[i]));
        test::check (std::abs (peak - level) < 0.01f, what + ": back at " + juce::String (peak, 3));
    }
});

static test::Suite turns ("robust: whatever the settings do while the engine changes, the audio thread gets its part back", []
{
    // one step after the other: the settings are back, or others, at each point of the hand-over
    enum class When { asked, takenBack, free, back };
    for (const bool eq : { false, true })
        for (const auto when : { When::asked, When::takenBack, When::free, When::back })
            for (const bool other : { false, true })
            {
                const juce::String name = juce::String (eq ? "a spectral band" : "the oversampling") + (other ? ", and 1x" : ", back")
                                        + (when == When::asked ? " when it was asked" : when == When::takenBack ? " when it was taken back" : when == When::free ? " when it was free" : " when it was made");
                Engine e;
                EngineSettings start;
                start.eq.on = true;
                start.oversampling = 1;
                e.prepare (rate, start);
                TestGuitar g;
                juce::AudioBuffer<float> b (2, kMaxChunk);
                const auto play = [&] (const EngineSettings& s, int chunks)
                {
                    float loudest = 0.0f;
                    for (int k = 0; k < chunks; ++k)
                    {
                        g.render (b, rate);
                        e.process (b.getWritePointer (0), b.getWritePointer (1), kMaxChunk, s);
                        loudest = juce::jmax (loudest, b.getMagnitude (0, kMaxChunk));
                    }
                    return loudest;
                };
                const float normal = play (start, 400);
                auto changed = start, then = start;
                if (eq) changed.eq.bands[4].used = changed.eq.bands[4].spectral = true;
                else changed.oversampling = 2;
                if (other) then.oversampling = 0;
                const bool asked = e.needsChange (changed) && e.askForChange (changed);
                if (when == When::takenBack) test::check (e.takeBackChange() && (other || ! e.needsChange (then)), name + ": nothing has happened yet");
                if (when == When::free || when == When::back) play (changed, 10);
                const bool free = e.isFreeToChange();
                if (when == When::free) test::check (! e.takeBackChange() && e.needsChange (then), name + ": it still has to be made");
                if (when == When::back) e.change (changed);
                // what the plug-in's timer does, a few times over
                int rounds = 0;
                for (; rounds < 4 && e.needsChange (then); ++rounds)
                {
                    if (e.askForChange (then)) play (then, 10);
                    if (e.isFreeToChange()) e.change (then);
                    else if (when != When::back || rounds > 0) e.takeBackChange();
                    play (then, 1);
                }
                const float after = play (then, 400);
                test::check (asked && free == (when == When::free || when == When::back) && ! e.needsChange (then) && ! e.isFreeToChange()
                                 && e.getOversampling() == then.oversampling && after > 0.5f * normal && after < 2.0f * normal,
                             name + ": peaks of " + juce::String (after, 3) + " after " + juce::String (rounds) + " rounds, before it " + juce::String (normal, 3));
            }

    // two changes before the audio thread takes the first one (it had stopped) are heard as if they had been one
    std::array<std::vector<float>, 2> heard;
    for (size_t apart = 0; apart < 2; ++apart)
    {
        Engine e;
        EngineSettings s;
        s.oversampling = 1;
        e.prepare (rate, s);
        TestGuitar g;
        juce::AudioBuffer<float> b (2, kMaxChunk);
        for (int k = 0; k < 400; ++k)
        {
            if (k == 200)
            {
                s.oversampling = 2;
                if (apart == 1) e.change (s);
                s.eq.on = s.eq.bands[4].used = s.eq.bands[4].spectral = true;
                e.change (s);
            }
            g.render (b, rate);
            e.process (b.getWritePointer (0), b.getWritePointer (1), kMaxChunk, s);
            heard[apart].insert (heard[apart].end(), b.getReadPointer (0), b.getReadPointer (0) + kMaxChunk);
        }
    }
    test::check (heard[0] == heard[1], "two changes in a row come in like one");
});

static test::Suite takenBack ("robust: a setting that is back before its change is made leaves nothing silent", []
{
    for (const auto& id : { ids::band (4, "used"), ids::oversampling })
    {
        auto p = test::prepared();
        p->presets.loadPreset (0);
        setAll (*p, { { ids::band (4, "used"), 1.0f }, { ids::band (4, "dyn_spectral"), 1.0f }, { ids::oversampling, 1.0f } });
        p->applyPendingChanges();
        const float normal = playGuitar (*p, 1.0).db (0.5, 1.0), was = test::get (*p, id);
        std::atomic<int> back { 0 };
        {
            // the host automates it: off, and as it was at the moment the engine has let go (or when that has been missed)
            AudioThread audio (*p, [&, since = 0] (int block) mutable
            {
                if (back.load() >= 5) return;
                const bool off = test::get (*p, id) < 0.5f, free = p->getEngine().isFreeToChange();
                if (off ? ! free && block - since < 100 : block - since < 40) return;
                test::set (*p, id, off ? was : 0.0f);
                since = block;
                if (off && free) ++back;
            });
            for (const auto end = juce::Time::getMillisecondCounterHiRes() + 5000.0; back.load() < 5 && juce::Time::getMillisecondCounterHiRes() < end;) p->applyPendingChanges();
        }
        test::check (back.load() >= 5, id + ": it was back in time " + juce::String (back.load()) + " times");
        p->applyPendingChanges();
        const float after = playGuitar (*p, 1.0).db (0.5, 1.0);
        test::check (std::abs (after - normal) < 1.0f, id + ": it plays at " + juce::String (after, 1) + " dB afterwards, normally " + juce::String (normal, 1));
        p->setNonRealtime (true);
        const float bounced = playGuitar (*p, 1.0).db (0.5, 1.0);
        test::check (std::abs (bounced - normal) < 1.0f, id + ": and a render at " + juce::String (bounced, 1) + " dB");
    }
});

//==============================================================================
static test::Suite locks ("robust: preparing and changing at the same moment never wait for each other", []
{
    // what one plug-in format does when the host switches to rendering, against the timer: on another thread, with the callback
    // lock held, it prepares. On its own copy, which is left behind should the two threads ever stand still.
    struct Both { std::unique_ptr<StGuitarProcessor> p = test::prepared(); std::atomic<bool> stop { false }; std::atomic<int> prepared { 0 }, done { 0 }; };
    auto both = std::make_shared<Both>();
    std::thread ([both]
    {
        while (! both->stop.load())
        {
            {
                const juce::ScopedLock sl (both->p->getCallbackLock());
                both->p->prepareToPlay (rate, 512);
                ++both->prepared;
            }
            std::this_thread::sleep_for (std::chrono::microseconds (500));      // (the other one gets its turn)
        }
        ++both->done;
    }).detach();
    std::thread ([both]
    {
        for (int i = 0; ! both->stop.load(); ++i)
        {
            test::set (*both->p, ids::oversampling, (float) (i % 3));
            both->p->applyPendingChanges();
        }
        ++both->done;
    }).detach();
    juce::Thread::sleep (400);
    both->stop = true;
    for (int i = 0; i < 1000 && both->done.load() < 2; ++i) juce::Thread::sleep (5);
    test::check (both->done.load() == 2, "they wait for each other for good, after " + juce::String (both->prepared.load()) + " times");
    if (both->done.load() < 2) new std::shared_ptr<Both> (both);
});

static test::Suite everything ("robust: everything at once", []
{
    // the host's audio thread, which stops and starts and automates, a second thread of the host, and the message thread with
    // its hands on everything (STG_STRESS_SECONDS: longer, for a sanitizer)
    const double seconds = juce::jmax (0.6, juce::SystemStats::getEnvironmentVariable ("STG_STRESS_SECONDS", "0").getDoubleValue());
    auto p = test::prepared();
    std::array<juce::MemoryBlock, 2> sessions;
    for (auto& s : sessions)
    {
        p->setImpulseResponse (0, "session", 44100.0, response (0.1, 44100.0, &s == &sessions[0] ? 1 : 2));
        p->setBoard (boardFromText (&s == &sessions[0] ? "growl,drive" : "chug"));
        p->getStateInformation (s);
    }
    std::atomic<bool> stop { false };
    // a spectral band comes and goes in moments of any length, from shorter than a hand-over to longer
    AudioThread audio (*p, [&, automation = juce::Random (7), next = 0] (int block) mutable
    {
        if (block < next) return;
        test::set (*p, ids::band (1, "used"), test::get (*p, ids::band (1, "used")) < 0.5f ? 1.0f : 0.0f);
        next = block + 1 + automation.nextInt (1 << automation.nextInt (9));
    });
    std::thread host ([&]
    {
        for (int i = 0; ! stop.load(); ++i)
        {
            if (i % 5 == 4)
            {
                const juce::ScopedLock sl (p->getCallbackLock());
                p->setNonRealtime (i % 10 == 9);
                p->prepareToPlay (i % 20 == 19 ? 96000.0 : rate, 512);
            }
            if (i % 9 == 4) { const auto& s = sessions[(size_t) (i % 2)]; p->setStateInformation (s.getData(), (int) s.getSize()); }
            audio.pauses = i % 120 > 70;            // (long enough that nobody waits for it)
            p->reset();
            juce::ignoreUnused (p->getTailLengthSeconds(), p->getLatencySamples());
            std::this_thread::sleep_for (std::chrono::milliseconds (7));
        }
    });
    juce::Random rng (4);
    // every entry of a list by its name, so that what is added to it comes along by itself
    auto any = [&] (const juce::String& id) { test::set (*p, id, (float) rng.nextInt (dynamic_cast<juce::AudioParameterChoice&> (p->param (id)).choices.size())); };
    auto flip = [&] (const juce::String& id) { test::set (*p, id, (float) rng.nextInt (2)); };
    auto some = [&] (auto order)                                // a few of what there is, in any order
    {
        using Id = std::decay_t<decltype (order.slots[0])>;
        for (int i = 0; i < (int) Id::count; ++i) if (rng.nextInt (3) == 0) order.add ((Id) i, rng.nextInt (order.size + 1));
        return order;
    };
    int rounds = 0;
    for (const auto end = juce::Time::getMillisecondCounterHiRes() + 1000.0 * seconds; juce::Time::getMillisecondCounterHiRes() < end; ++rounds)
    {
        for (auto& id : { ids::ampModel, ids::delayType, ids::reverbType, ids::chorusMode }) any (id);
        test::set (*p, ids::oversampling, (float) rng.nextInt (3));
        test::set (*p, ids::mic (rng.nextInt (2), "pos"), rng.nextFloat());
        for (auto& id : { ids::band (1, "dyn_spectral"), ids::doublerOn, ids::phaserOn, ids::chorusOn, ids::delayOn, ids::reverbOn, ids::reverbHold }) flip (id);
        if (rounds % 3 == 0) p->setImpulseResponse (rng.nextInt (2), "file", 44100.0, response (0.3, 44100.0, rounds));
        if (rounds % 3 == 2) p->clearImpulseResponse (rng.nextInt (2));
        p->setBoard (some (BoardOrder()));
        p->setRack (some (RackOrder()));
        p->applyPendingChanges();
        runMessages (0.004);
    }
    stop = true;
    host.join();
    audio.stop();
    std::cout << "    " << rounds << " rounds, " << audio.blocks.load() << " blocks" << std::endl;
    test::check (audio.blocks.load() > 10 && rounds > 3 && audio.broken.load() == 0, juce::String (audio.blocks.load()) + " blocks, " + juce::String (audio.broken.load()) + " samples broken");

    // whatever it was in the middle of, it plays on as a new one does (without being prepared again)
    p->setNonRealtime (false);
    runMessages (0.05);
    p->applyPendingChanges();
    test::check (! p->getEngine().isFreeToChange(), "nothing stays away from the audio thread");
    auto fresh = test::prepared (p->getSampleRate());
    std::array<float, 2> levels {};
    for (size_t i = 0; i < 2; ++i)
    {
        auto& one = i == 0 ? *p : *fresh;
        one.presets.loadPreset (0);
        test::set (one, ids::oversampling, 1.0f);
        test::set (one, ids::reverbHold, 0.0f);
        one.applyPendingChanges();
        test::waitForCab (one);
        levels[i] = playGuitar (one, 1.0).db (0.5, 1.0, one.getSampleRate());
    }
    test::check (std::abs (levels[0] - levels[1]) < 1.0f, "afterwards it plays at " + juce::String (levels[0], 1) + " dB, a new one at " + juce::String (levels[1], 1));
});

//==============================================================================
static test::Suite files ("robust: impulse responses load fast, and never hold anyone up", []
{
    // (work of this thread, so that a busy machine doesn't matter)
    for (double fs : { 48000.0, 192000.0 })
    {
        auto file = std::make_shared<ImpulseResponse>();
        file->samples = response (1.0, 48000.0, 3);
        std::vector<float> out ((size_t) (1.1 * fs));
        CabFile ready;
        bool read = false;
        int n = 0;
        const double reading = test::leastMs ([&] { read = ready.read (file); }), writing = test::leastMs ([&] { n = ready.write (fs, out.data(), (int) out.size()); });
        std::cout << "    a second at " << fs / 1000.0 << " kHz: read in " << juce::String (reading, 1) << " ms, written in " << juce::String (writing, 1) << " ms" << std::endl;
        test::check (read && n > (int) (0.99 * fs) && test::within (reading + writing, 150.0), "a second at " + juce::String (fs / 1000.0, 0) + " kHz takes " + juce::String (reading + writing, 0) + " ms");
    }
    // away while it loads, and prepared while it loads
    for (int round = 0; round < 3; ++round)
    {
        auto p = test::prepared (192000.0);
        for (int side = 0; side < 2; ++side) p->setImpulseResponse (side, "f" + juce::String (round), 48000.0, response (1.0, 48000.0, 10 + round + side));
        juce::Thread::sleep (2 + 7 * round);
        if (round == 1) p->prepareToPlay (96000.0, 512);
        const double t = juce::Time::getMillisecondCounterHiRes();
        p.reset();
        test::check (juce::Time::getMillisecondCounterHiRes() - t < 2000.0, "gone at once, whatever it was loading");
    }
});

static test::Suite instances ("robust: what another instance costs", []
{
   #if JUCE_MAC
    const auto inUse = [] { malloc_statistics_t s {}; malloc_zone_statistics (nullptr, &s); return (double) s.size_in_use / 1048576.0; };
    for (double fs : { 48000.0, 192000.0 })
    {
        std::vector<std::unique_ptr<StGuitarProcessor>> all;
        const double before = inUse();
        all.push_back (test::prepared (fs));
        const double one = inUse() - before;
        const double making = test::leastMs ([&] { all.push_back (test::prepared (fs)); }, 4);
        const double each = (inUse() - before - one) / 4.0, again = test::leastMs ([&] { all.front()->prepareToPlay (fs, 512); }, 4);
        std::cout << "    " << fs / 1000.0 << " kHz: the first " << juce::String (one, 1) << " MB, each one more " << juce::String (each, 1) << " MB and "
                  << juce::String (making, 1) << " ms, prepared again " << juce::String (again, 1) << " ms" << std::endl;
        test::check (each < (fs > 100000.0 ? 32.0 : 17.5), juce::String (fs / 1000.0, 0) + " kHz: one more instance takes " + juce::String (each, 1) + " MB");
        test::check (test::within (again, 20.0), juce::String (fs / 1000.0, 0) + " kHz: preparing again takes " + juce::String (again, 1) + " ms");
    }
    // ... and nothing while nothing plays
    std::vector<std::unique_ptr<StGuitarProcessor>> idle;
    for (int i = 0; i < 10; ++i) idle.push_back (test::prepared());
    juce::Thread::sleep (60);
    rusage a {}, b {};
    getrusage (RUSAGE_SELF, &a);
    juce::Thread::sleep (250);
    getrusage (RUSAGE_SELF, &b);
    const long switches = b.ru_nvcsw + b.ru_nivcsw - a.ru_nvcsw - a.ru_nivcsw;
    std::cout << "    10 idle instances wake " << 4 * switches << " times a second" << std::endl;
    test::check (switches < 100, "10 idle instances wake " + juce::String (4 * switches) + " times a second");
   #endif
});

static test::Suite evenWork ("robust: the work is spread over the chunks at 192 kHz", []
{
    // the dearest chunk of 32 against the average one, each the least of several equal rounds
    constexpr double fs = 192000.0;
    constexpr int block = 32, blocks = 1200;
    std::vector<float> in = guitar (0.25, fs);
    auto measure = [&] (auto&& start, auto&& process)
    {
        std::vector<double> least ((size_t) blocks, 1.0e9);
        for (int round = 0; round < 12; ++round)
        {
            start();
            for (int k = 0; k < blocks; ++k)
            {
                float l[block], r[block];
                std::copy_n (in.data() + k * block, block, l);
                std::copy_n (l, block, r);
                const auto t = juce::Time::getHighResolutionTicks();
                process (l, r);
                least[(size_t) k] = juce::jmin (least[(size_t) k], (double) (juce::Time::getHighResolutionTicks() - t));
            }
        }
        least.erase (least.begin(), least.begin() + blocks / 2);
        double sum = 0.0;
        for (double v : least) sum += v;
        return *std::max_element (least.begin(), least.end()) * (double) least.size() / sum;
    };

    Cab cab;
    CabParams c;
    c.mics[1].cab = CabModel::chime2x12;
    cab.prepare (fs, c);
    const double cabs = measure ([&] { cab.reset(); }, [&] (float* l, float* r)
    {
        float *x[2] { l, r }, a[block], b[block], *send[2] { a, b };
        cab.process (x, block, c, send);
    });
    Eq eq;
    EqParams e;
    e.bands[0].used = e.bands[0].spectral = true;
    e.bands[0].dynRange = -6.0f;
    eq.prepare (fs, true);
    const double bands = measure ([&] { eq.reset(); }, [&] (float* l, float* r) { float* x[2] { l, r }; eq.process (x, block, e); });
    std::cout << "    the dearest chunk costs " << juce::String (cabs, 1) << " times the average in the cab, " << juce::String (bands, 1) << " times with a spectral band" << std::endl;
    test::check (cabs < 25.0, "the cab: " + juce::String (cabs, 1) + " times the average");
    test::check (bands < 25.0, "a spectral band: " + juce::String (bands, 1) + " times the average");
});

//==============================================================================
static test::Suite tail ("robust: the tail that the host is told is the one that rings", []
{
    // 0.8 s of guitar, then silence: 50 dB down when the told time is over, and not told twice too long where nothing rings
    struct Case { const char* name; int preset; std::initializer_list<std::pair<juce::String, float>> values; double most; };
    const Case cases[] {
        { "nothing rings", 0, { { ids::rackOn, 0.0f } }, 1.2 },
        { "the springs of Glass", 0, { { ids::ampModel, 3.0f }, { ids::glassReverb, 6.0f }, { ids::rackOn, 0.0f } }, 4.0 },
        { "a delay of 500 ms at 75 %", 0, { { ids::rackOn, 1.0f }, { ids::delayOn, 1.0f }, { ids::delaySync, 0.0f }, { ids::delayTime, 500.0f }, { ids::delayFeedback, 75.0f }, { ids::delayMix, 60.0f }, { ids::reverbOn, 0.0f } }, 25.0 },
        { "a reverb of 3 s", 0, { { ids::rackOn, 1.0f }, { ids::delayOn, 0.0f }, { ids::reverbOn, 1.0f }, { ids::reverbDecay, 3.0f }, { ids::reverbMix, 50.0f } }, 10.0 } };
    for (auto& c : cases)
    {
        auto p = test::prepared (44100.0);
        p->presets.loadPreset (c.preset);
        for (auto& [id, v] : c.values) test::set (*p, id, v);
        test::set (*p, ids::oversampling, 0.0f);
        p->applyPendingChanges();
        const double told = p->getTailLengthSeconds();
        const float playing = playGuitar (*p, 0.8).db (0.3, 0.8, 44100.0);
        const float left = playSilence (*p, told + 0.1).db (told, told + 0.1, 44100.0);
        std::cout << "    " << c.name << ": " << juce::String (told, 2) << " s told, then " << juce::String (playing - left, 1) << " dB down" << std::endl;
        test::check (left < playing - 50.0f, juce::String (c.name) + ": " + juce::String (told, 2) + " s told, but only " + juce::String (playing - left, 1) + " dB down by then");
        test::check (told >= 0.3 && told < c.most, juce::String (c.name) + ": " + juce::String (told, 2) + " s");
    }

    auto p = test::prepared();
    p->presets.loadPreset (0);
    setAll (*p, { { ids::rackOn, 1.0f }, { ids::reverbOn, 1.0f }, { ids::delayOn, 1.0f }, { ids::reverbType, (float) ReverbType::cloud }, { ids::reverbHold, 1.0f } });
    test::check (std::isfinite (p->getTailLengthSeconds()), "Hold alone rings no longer: a tail has to be held (HoldTests.cpp)");
    setAll (*p, { { ids::delayType, (float) DelayType::tape }, { ids::delayFeedback, 95.0f } });
    test::check (std::isinf (p->getTailLengthSeconds()), "a tape that sings by itself has no end");
    test::set (*p, ids::delayMix, 0.0f);
    test::check (std::isfinite (p->getTailLengthSeconds()), "but at Mix 0 nobody hears it");
    p->setRack (rackFromText ("comp"));
    const double without = p->getTailLengthSeconds();
    test::check (without < 1.2, "units that aren't in the rack don't ring: " + juce::String (without, 2) + " s");
    p->setImpulseResponse (1, "hall", 48000.0, response (1.0, 48000.0, 1));
    test::check (p->getTailLengthSeconds() > without + 0.8, "a long impulse response does");
});

//==============================================================================
static test::Suite undo ("robust: each action is an undo step of its own", []
{
    // a knob, and right after it something the plug-in does itself (the parameters reach the history a moment late)
    auto p = test::prepared();
    runMessages (0.05);
    const auto turned = [&] (float v) { auto& g = p->param (ids::ampGain); p->undoManager.beginNewTransaction(); g.beginChangeGesture(); g.setValueNotifyingHost (g.convertTo0to1 (v)); g.endChangeGesture(); };
    const auto isGain = [&] (float v) { return std::abs (test::get (*p, ids::ampGain) - v) < 0.05f; };
    ViewState view (*p);
    const std::pair<const char*, std::function<void()>> actions[] {
        { "the board", [&] { p->setBoard (boardFromText ("growl")); } },
        { "the rack", [&] { p->setRack (rackFromText ("comp")); } },
        { "an impulse response", [&] { p->setImpulseResponse (0, "a", 48000.0, response (0.01, 48000.0, 1)); } },
        { "taking it out", [&] { p->clearImpulseResponse (0); } },
        { "a section's switch", [&] { view.toggleSection (View::pedals); } } };
    float gain = 3.0f;
    for (auto& [name, act] : actions)
    {
        turned (gain += 1.0f);
        act();
        p->apvts.copyState();
        p->undoManager.undo();
        p->apvts.copyState();
        test::check (isGain (gain), juce::String (name) + ": undo takes the gain back as well");
        p->undoManager.redo();
        p->apvts.copyState();
    }
});

static test::Suite saving ("robust: the host hears of what it has to save", []
{
    struct Ear : juce::AudioProcessorListener
    {
        int state = 0, program = 0;
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { state += d.nonParameterStateChanged; program += d.programChanged; }
    } ear;
    auto p = test::prepared();
    runMessages (0.15);
    p->addListener (&ear);
    runMessages (0.12);
    test::check (ear.state == 0, "nothing to save in a new instance");
    const std::pair<const char*, std::function<void()>> actions[] {
        { "the board", [&] { p->setBoard (boardFromText ("growl drive")); } },
        { "the rack", [&] { p->setRack (rackFromText ("reverb comp")); } },
        { "an impulse response", [&] { p->setImpulseResponse (0, "a", 48000.0, response (0.01, 48000.0, 1)); } },
        { "undo", [&] { p->undoLastStep(); } },
        { "a preset", [&] { p->presets.loadPreset (3); } } };
    for (auto& [name, act] : actions)
    {
        ear.state = ear.program = 0;
        act();
        runMessages (0.3);                       // (the shell tells it a tenth of a second after the last change)
        test::check (ear.state == 1, juce::String (name) + ": told " + juce::String (ear.state) + " times");
        test::check ((ear.program == 1) == (juce::String (name) == "a preset"), juce::String (name) + ": another program: " + juce::String (ear.program));
    }
    // a session that the host itself restores is nothing new to it
    juce::MemoryBlock saved;
    p->getStateInformation (saved);
    p->setBoard (boardFromText ("bend"));
    ear.state = 0;
    p->setStateInformation (saved.getData(), (int) saved.getSize());
    runMessages (0.3);
    test::check (ear.state == 0, "a restored session: told " + juce::String (ear.state) + " times");
    p->removeListener (&ear);
});
