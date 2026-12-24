#include "Harness.h"
#include "Guitar.h"
#include <thread>

// The reverb's Hold through the whole plug-in: what brings a held tail about, what ends it, and that nothing brings it back.

using namespace stg;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    /** The plug-in with a Cloud that is easy to hear, and nothing else in the rack. */
    struct Player
    {
        std::unique_ptr<StGuitarProcessor> p = test::prepared (rate, block);
        TestGuitar guitar;

        Player()
        {
            p->presets.loadPreset (0);
            p->setRack (rackFromText ("reverb"));
            for (const auto& [id, v] : { std::pair<juce::String, float> { ids::rackOn, 1.0f }, { ids::reverbOn, 1.0f }, { ids::reverbType, (float) ReverbType::cloud },
                                         { ids::reverbMix, 50.0f }, { ids::reverbDecay, 2.0f }, { ids::oversampling, 0.0f } })
                test::set (*p, id, v);
            p->applyPendingChanges();
        }
        /** The level of the last quarter of so many seconds (dB). */
        float play (double seconds, bool guitarPlays)
        {
            const int blocks = juce::jmax (1, juce::roundToInt (seconds * rate / block));
            juce::AudioBuffer<float> b (2, block);
            juce::MidiBuffer midi;
            double sum = 1.0e-20;
            int counted = 0;
            for (int k = 0; k < blocks; ++k)
            {
                if (guitarPlays) guitar.render (b, rate); else b.clear();
                p->processBlock (b, midi);
                if (4 * k < 3 * blocks) continue;
                for (int c = 0; c < 2; ++c) sum += juce::square ((double) b.getRMSLevel (c, 0, block));
                counted += 2;
            }
            return (float) (10.0 * std::log10 (sum / juce::jmax (1, counted)));
        }
        void strum (double seconds = 1.0) { play (seconds, true); }
        void rest (double seconds = 0.1) { play (seconds, false); }
        bool on() const { return test::get (*p, ids::reverbHold) >= 0.5f; }
        bool held() const { return p->isTailHeld(); }
        bool endless() const { return std::isinf (p->getTailLengthSeconds()); }
        /** A tail that is held. */
        void hold()
        {
            test::set (*p, ids::reverbHold, 0.0f);
            strum();
            test::set (*p, ids::reverbHold, 1.0f);
            rest();
        }
        /** As the host's automation does it, on the audio thread. */
        void automate (const juce::String& id, float v) { std::thread ([&] { test::set (*p, id, v); }).join(); }
        /** Long enough for the plug-in's own timers. */
        void wait() { test::runMessages (0.25); }
    };
}

static test::Suite press ("hold: a press keeps what rings, and holds nothing where nothing rings", []
{
    Player a;
    a.rest (0.5);
    test::set (*a.p, ids::reverbHold, 1.0f);
    a.rest();
    test::check (a.on() && ! a.held() && ! a.endless(), "pressed into silence: nothing is held, and the told tail ends");
    a.strum();
    const float after = a.play (0.3, false);
    test::check (! a.held() && after > -60.0f, "and the space goes on answering: " + juce::String (after, 1) + " dB");
    test::check (a.p->holdAfresh(), "a press while nothing is held takes hold of what rings now");
    a.rest();
    test::check (a.held() && a.on() && a.endless(), "it is held, and told without an end");
    a.play (4.0, false);
    const float early = a.play (4.0, false), late = a.play (16.0, false);
    test::check (std::abs (late - early) < 1.0f && early > -60.0f, "20 s on it is as loud: " + juce::String (early, 1) + " dB, then " + juce::String (late, 1));
    test::check (! a.p->holdAfresh() && a.held(), "a press on a held tail is for the parameter");
    test::set (*a.p, ids::reverbMix, 0.0f);
    test::check (! a.endless(), "at Mix 0 nobody hears it: the told tail ends");
    test::set (*a.p, ids::reverbMix, 50.0f);
    test::set (*a.p, ids::reverbHold, 0.0f);
    const float gone = a.play (6.0, false);
    test::check (! a.held() && ! a.endless() && gone < early - 40.0f, "let go it dies away: " + juce::String (gone, 1) + " dB");

    // a host that stops or jumps
    a.hold();
    test::check (a.held(), "held again");
    a.p->reset();
    a.rest();
    a.wait();
    test::check (! a.held() && a.on() && ! a.endless(), "after a reset nothing rings: nothing is held");
    a.strum();
    test::check (a.p->holdAfresh(), "a press then");
    a.rest();
    test::check (a.held(), "holds the new sound");
});

static test::Suite ends ("hold: a kind without it, the unit off or taken out end it, without a window", []
{
    struct End { const char* what; std::function<void (StGuitarProcessor&)> go, back; };
    const End all[] {
        { "a Hall", [] (auto& p) { test::set (p, ids::reverbType, (float) ReverbType::hall); }, [] (auto& p) { test::set (p, ids::reverbType, (float) ReverbType::cloud); } },
        { "the unit off", [] (auto& p) { test::set (p, ids::reverbOn, 0.0f); }, [] (auto& p) { test::set (p, ids::reverbOn, 1.0f); } },
        { "the rack off", [] (auto& p) { test::set (p, ids::rackOn, 0.0f); }, [] (auto& p) { test::set (p, ids::rackOn, 1.0f); } },
        { "taken out of the rack", [] (auto& p) { p.setRack (rackFromText ("comp")); }, [] (auto& p) { p.setRack (rackFromText ("reverb")); } } };
    for (auto& e : all)
    {
        const juce::String what = juce::String (e.what) + ": ";
        Player a;
        a.wait();
        a.hold();
        test::check (a.held(), what + "held before");
        e.go (*a.p);
        test::check (! a.held() && ! a.endless(), what + "at once nothing is held");
        a.rest();
        test::check (! a.p->getEngine().reverb.isHolding() && a.p->getEngine().reverb.getDucking() <= 0.0f, what + "the engine has let go");
        a.wait();
        test::check (! a.on(), what + "and so has the parameter");
        // the host switches it on where nothing can be held: it stays on, and does nothing
        a.automate (ids::reverbHold, 1.0f);
        a.rest();
        a.wait();
        test::check (a.on() && ! a.held(), what + "what the host sets then stays");
        e.back (*a.p);
        a.strum();
        a.wait();
        const float after = a.play (0.3, false);
        test::check (a.on() && ! a.held() && ! a.endless() && after > -60.0f, what + "back again it plays as if nothing were held: " + juce::String (after, 1) + " dB");
    }

    // Cloud and Shimmer are one space
    Player a;
    a.wait();
    a.hold();
    const float cloud = a.play (3.0, false);
    test::set (*a.p, ids::reverbType, (float) ReverbType::shimmer);
    const float shimmer = a.play (3.0, false);
    a.wait();
    test::check (a.on() && a.held() && std::abs (shimmer - cloud) < 1.0f, "from Cloud to Shimmer it stays: " + juce::String (cloud, 1) + " dB, then " + juce::String (shimmer, 1));
});

static test::Suite returns ("hold: sessions, presets, A/B and undo never bring it back", []
{
    Player a;
    a.wait();
    a.hold();
    a.p->apvts.copyState();
    juce::MemoryBlock saved;
    a.p->getStateInformation (saved);

    // a session, into a new instance and into the one that holds
    auto other = test::prepared();
    other->setStateInformation (saved.getData(), (int) saved.getSize());
    test::check (test::get (*other, ids::reverbHold) < 0.5f && juce::roundToInt (test::get (*other, ids::reverbType)) == (int) ReverbType::cloud, "a session saved with it on opens with it off");
    test::runMessages (0.2);
    test::check (test::get (*other, ids::reverbHold) < 0.5f && ! other->undoManager.canUndo(), "and stays so, with nothing to undo");
    a.p->setStateInformation (saved.getData(), (int) saved.getSize());
    a.rest();
    test::check (! a.on() && ! a.held(), "a session restored while a tail is held ends it");
    a.wait();

    // a preset: it leaves Hold alone, on or off, and isn't changed by it
    a.hold();
    a.wait();
    const int index = a.p->presets.getCurrentIndex();
    a.p->presets.loadPreset (index >= 0 ? index : 0);
    const bool modified = a.p->presets.isModified();
    test::set (*a.p, ids::reverbHold, a.on() ? 0.0f : 1.0f);
    test::check (! modified && ! a.p->presets.isModified(), "Hold doesn't make a preset a changed one");
    test::set (*a.p, ids::reverbHold, 0.0f);
    if (test::homeIsScratch())
    {
        test::set (*a.p, ids::reverbType, (float) ReverbType::cloud);
        test::set (*a.p, ids::reverbHold, 1.0f);
        test::check (a.p->presets.saveUserPreset ("Held"), "a preset saved with it on");
        test::set (*a.p, ids::reverbHold, 0.0f);
        const auto& all = a.p->presets.getPresets();
        for (int i = 0; i < (int) all.size(); ++i)
            if (all[(size_t) i].name == "Held") { a.p->presets.loadPreset (i); test::check (! a.on(), "doesn't bring it back"); a.p->presets.deleteUserPreset (i); break; }
    }
    else test::skip ("a preset of the user's");

    // A / B
    Player b;
    b.wait();
    b.hold();
    b.p->ab.copyActiveToOther();
    test::set (*b.p, ids::reverbHold, 0.0f);
    b.p->ab.toggle();
    test::check (! b.on(), "the other slot was filled with it on, and doesn't bring it back");

    // undo and redo: switched by hand there is nothing in the history, and what the host automated stays as it is now
    Player c;
    c.wait();
    c.strum();
    c.p->undoManager.clearUndoHistory();
    test::set (*c.p, ids::reverbHold, 1.0f);
    c.p->apvts.copyState();
    test::check (! c.p->undoManager.canUndo(), "Hold is no undo step");
    c.rest();
    c.p->beginUndoStep ("Size");
    test::set (*c.p, ids::reverbSize, 9.0f);
    c.automate (ids::reverbHold, 0.0f);
    c.p->apvts.copyState();
    c.p->undoManager.undo();
    c.p->apvts.copyState();
    test::check (test::get (*c.p, ids::reverbSize) < 8.9f && ! c.on(), "undo takes the knob back, but not what the host did to Hold");
    c.automate (ids::reverbHold, 1.0f);
    c.p->undoManager.redo();
    c.p->apvts.copyState();
    test::check (test::get (*c.p, ids::reverbSize) > 8.9f && c.on(), "and so does redo");
    c.automate (ids::reverbHold, 0.0f);
    c.p->undoManager.undo();
    test::check (! c.on(), "and undo once more");
});
