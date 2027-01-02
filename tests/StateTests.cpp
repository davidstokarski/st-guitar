#include "Harness.h"
#include <thread>

using namespace stg;

namespace
{
    std::vector<float> testImpulse (int n)
    {
        std::vector<float> s ((size_t) n);
        juce::Random rng (5);
        for (int i = 0; i < n; ++i) s[(size_t) i] = (rng.nextFloat() * 2.0f - 1.0f) * std::exp (-0.01f * (float) i);
        s[0] = 1.0f;
        return s;
    }
}

static test::Suite roundTrip ("state: parameters, board, rack and impulse response come back", []
{
    auto a = test::prepared();
    test::set (*a, ids::inputGain, 3.5f);
    test::set (*a, ids::mic (0, "model"), (float) MicModel::ribbon121);
    test::set (*a, ids::mic (1, "on"), 0.0f);
    test::set (*a, ids::band (6, "used"), 1.0f);
    test::set (*a, ids::band (6, "freq"), 900.0f);
    test::set (*a, ids::delayTime, 512.0f);
    a->setRack (rackFromText ("reverb,delay,comp"));
    a->setBoard (BoardOrder());
    const auto ir = testImpulse (4410);
    a->setImpulseResponse (1, "Room 4x12", 44100.0, ir);

    juce::MemoryBlock data;
    a->getStateInformation (data);

    auto b = test::prepared();
    b->setStateInformation (data.getData(), (int) data.getSize());
    auto same = [&] (const juce::String& id) { test::check (std::abs (test::get (*a, id) - test::get (*b, id)) < 1.0e-4f, id + " after the round trip: " + juce::String (test::get (*b, id))); };
    for (auto id : { ids::inputGain, ids::mic (0, "model"), ids::mic (1, "on"), ids::band (6, "used"), ids::band (6, "freq"), ids::delayTime }) same (id);
    test::check (toText (b->getRack()) == "reverb,delay,comp", "rack: " + toText (b->getRack()));
    test::check (b->getBoard().size == 0, "board: " + toText (b->getBoard()));
    test::check (b->hasImpulseResponse (1) && ! b->hasImpulseResponse (0), "which side has the impulse response");
    test::check (b->getImpulseResponseName (1) == "Room 4x12", "its name: " + b->getImpulseResponseName (1));
    auto given = b->getEngine().cab.getImpulseResponse (1);
    bool equal = given != nullptr && given->samples.size() == ir.size() && std::abs (given->sampleRate - 44100.0) < 1.0e-6;
    if (equal) for (size_t i = 0; i < ir.size(); ++i) equal = equal && juce::exactlyEqual (given->samples[i], ir[i]);
    test::check (equal, "the cab has the same samples");
    test::check (b->getEngine().cab.getImpulseResponse (0) == nullptr, "the other side plays the designed cab");

    // the audio thread takes the new orders
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, 512);
    buf.clear();
    for (int k = 0; k < 20; ++k) b->processBlock (buf, midi);
    test::check (toText (b->getEngine().playingRack()) == "reverb,delay,comp" && b->getEngine().playingBoard().size == 0, "what the engine plays: " + toText (b->getEngine().playingRack()));
});

static test::Suite damagedFile ("state: a damaged impulse response is left out, and the host lives on", []
{
    auto a = test::prepared();
    const auto ir = testImpulse (4410);
    a->setImpulseResponse (1, "Room", 44100.0, ir);
    juce::MemoryBlock saved;
    a->getStateInformation (saved);
    const auto with = [&] (const char* attribute, const juce::String& text)
    {
        return test::changed (saved, [&] (juce::XmlElement& root)
        {
            for (auto* state : root.getChildIterator())
                if (auto* files = state->getChildByName (StGuitarProcessor::irsType)) files->getFirstChildElement()->setAttribute (attribute, text);
        });
    };
    {
        // numbers that no sound has: their loudness can't be worked out, and what follows the cab would be silent for a long time
        auto wild = ir;
        for (size_t i : { 100u, 200u, 300u }) wild[i] = i == 100 ? 3.0e38f : i == 200 ? -1.0e20f : std::numeric_limits<float>::quiet_NaN();
        auto p = test::prepared();
        const auto state = with ("samples", juce::MemoryBlock (wild.data(), wild.size() * sizeof (float)).toBase64Encoding());
        p->setStateInformation (state.getData(), (int) state.getSize());
        auto left = ir;
        left[100] = left[200] = left[300] = 0.0f;
        const auto given = p->getEngine().cab.getImpulseResponse (1);
        test::check (given != nullptr && given->samples == left, "single samples that can't be are left out");
    }
    // the number of bytes that stands before the dot, below nothing, far too large, and none at all
    for (const juce::String text : { "-4.AAAA", "999999999.AAAA", "9999999999999999.AAAA", "nan", "" })
    {
        auto p = test::prepared();
        const auto state = with ("samples", text);
        p->setStateInformation (state.getData(), (int) state.getSize());
        const auto given = p->getEngine().cab.getImpulseResponse (1);
        test::check (given != nullptr && given->samples.empty() && p->getTailLengthSeconds() < 20.0, "samples \"" + text + "\": " + juce::String (given != nullptr ? (int) given->samples.size() : -1)
                         + " of them, a tail of " + juce::String (p->getTailLengthSeconds(), 1) + " s");
    }
    for (const juce::String text : { "nan", "inf", "-inf", "0", "abc" })
    {
        auto p = test::prepared();
        const auto state = with ("rate", text);
        p->setStateInformation (state.getData(), (int) state.getSize());
        const auto given = p->getEngine().cab.getImpulseResponse (1);
        test::check (given != nullptr && given->samples.size() == ir.size() && given->sampleRate >= 8000.0 && given->sampleRate <= 768000.0, "a rate of \"" + text + "\": " + juce::String (given != nullptr ? given->sampleRate : -1.0));
        p->getEngine().cab.waitForDesigns (2000);
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer midi;
        float sum = 0.0f;
        for (int k = 0; k < 40; ++k) { b.clear(); b.setSample (0, 0, 0.5f); b.setSample (1, 0, 0.5f); p->processBlock (b, midi); sum += b.getMagnitude (0, 512); }
        test::check (std::isfinite (sum) && sum > 0.0f, "and it plays: " + juce::String (sum));
    }
});

static test::Suite noNumber ("state: a value that is no number, or far out of range, never reaches the sound or the next save", []
{
    juce::MemoryBlock good;
    auto a = test::prepared();
    a->presets.loadPreset (4);
    a->getStateInformation (good);
    const auto saved = [] (StGuitarProcessor& p)
    {
        juce::MemoryBlock m;
        p.getStateInformation (m);
        return juce::AudioProcessor::getXmlFromBinary (m.getData(), (int) m.getSize())->getChildByName ("STATE")->getChildByAttribute ("id", ids::ampGain)->getStringAttribute ("value");
    };
    const auto isRight = [&saved] (StGuitarProcessor& p)
    {
        const auto text = saved (p);
        const float v = test::get (p, ids::ampGain);
        return std::isfinite (v) && v >= 0.0f && v <= 10.0f && text.containsOnly ("0123456789.-e") && std::abs (text.getFloatValue() - v) < 0.01f;
    };
    for (const char* bad : { "nan", "inf", "-inf", "1e39" })
    {
        const auto session = test::changed (good, [bad] (juce::XmlElement& root) { root.getChildByName ("STATE")->getChildByAttribute ("id", ids::ampGain)->setAttribute ("value", bad); });
        for (const bool here : { true, false })
        {
            auto p = test::prepared();
            const auto restore = [&] { p->setStateInformation (session.getData(), (int) session.getSize()); };
            if (here) restore(); else std::thread (restore).join();
            const bool atOnce = isRight (*p);
            test::runMessages (0.05);
            test::check (atOnce && isRight (*p), juce::String (bad) + " in a session on " + (here ? "the message thread" : "another thread") + ": " + juce::String (test::get (*p, ids::ampGain)) + ", saved as " + saved (*p));
        }
    }
    if (! test::homeIsScratch()) return test::skip ("one of the user's presets");
    a->presets.saveUserPreset ("Broken");
    const int index = a->presets.getCurrentIndex();
    const auto path = a->presets.getPresets()[(size_t) index].file;
    const auto file = juce::XmlDocument::parse (path);
    file->getFirstChildElement()->getChildByAttribute ("id", ids::ampGain)->setAttribute ("value", "nan");
    file->writeTo (path);
    a->presets.loadPreset (2);
    a->presets.loadPreset (index);
    test::check (isRight (*a), "nan in a preset: " + juce::String (test::get (*a, ids::ampGain)) + ", saved as " + saved (*a));
    a->presets.deleteUserPreset (index);
});

static test::Suite learned ("state: the noise the gate has learned is the session's, also when that has none", []
{
    juce::MemoryBlock without, with;
    auto a = test::prepared();
    a->getStateInformation (without);
    a->getEngine().gate.setProfile ("-73.7 -80.0 -81.0 -82.0 -83.0 -84.0|-73.7 -80.0 -81.0 -82.0 -83.0 -84.0");
    const auto profile = a->getEngine().gate.getProfile();
    a->getStateInformation (with);
    auto b = test::prepared();
    b->setStateInformation (with.getData(), (int) with.getSize());
    test::check (profile.isNotEmpty() && b->getEngine().gate.getProfile() == profile, "it comes back: " + b->getEngine().gate.getProfile());
    // (hosts save on threads of their own, and what the window shows belongs to the message thread)
    struct Changes : juce::ValueTree::Listener
    {
        std::atomic<int> n { 0 };
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { ++n; }
    } changes;
    a->uiState.addListener (&changes);
    juce::MemoryBlock elsewhere;
    std::thread ([&] { a->getEngine().gate.setProfile ("-70.0 -80.0 -81.0 -82.0 -83.0 -84.0|-70.0 -80.0 -81.0 -82.0 -83.0 -84.0"); a->getStateInformation (elsewhere); }).join();
    a->uiState.removeListener (&changes);
    const auto newer = a->getEngine().gate.getProfile();
    b->setStateInformation (elsewhere.getData(), (int) elsewhere.getSize());
    test::check (newer != profile && b->getEngine().gate.getProfile() == newer, "saved on another thread it is what the gate knows by then: " + b->getEngine().gate.getProfile());
    test::check (changes.n == 0, "and saving there leaves what the window shows alone: " + juce::String (changes.n.load()) + " changes");
    b->getEngine().gate.setProfile (profile);
    b->getStateInformation (elsewhere);
    a->setStateInformation (elsewhere.getData(), (int) elsewhere.getSize());
    test::check (a->getEngine().gate.getProfile() == profile, "what is learned after a session was opened is saved, not what came with it: " + a->getEngine().gate.getProfile());
    b->setStateInformation (without.getData(), (int) without.getSize());
    test::check (b->getEngine().gate.getProfile().isEmpty(), "a session without one forgets it: " + b->getEngine().gate.getProfile());
    // (one from before there was a window's part in it)
    b->setStateInformation (with.getData(), (int) with.getSize());
    const auto bare = test::changed (with, [] (juce::XmlElement& root) { root.removeChildElement (root.getChildByName ("UI"), true); });
    b->setStateInformation (bare.getData(), (int) bare.getSize());
    test::check (b->getEngine().gate.getProfile().isEmpty(), "and so does one without the window's part: " + b->getEngine().gate.getProfile());
});

static test::Suite undo ("state: board, rack and impulse responses undo", []
{
    StGuitarProcessor p;
    test::loadFactoryPreset (p, "Heavy Rhythm");
    p.undoManager.clearUndoHistory();
    auto r = p.getRack();
    r.move (RackId::comp, 2);
    p.setRack (r, "Move the compressor");
    test::check (toText (p.getRack()) == "delay,reverb,comp", "moved: " + toText (p.getRack()));
    p.undoManager.undo();
    test::check (toText (p.getRack()) == defaultRack, "undone: " + toText (p.getRack()));
    p.undoManager.redo();
    test::check (toText (p.getRack()) == "delay,reverb,comp", "redone: " + toText (p.getRack()));

    p.undoManager.beginNewTransaction();
    p.setImpulseResponse (0, "Test", 48000.0, testImpulse (100));
    test::check (p.hasImpulseResponse (0) && p.getEngine().cab.getImpulseResponse (0) != nullptr, "loaded");
    p.undoManager.beginNewTransaction();
    p.clearImpulseResponse (0);
    test::check (! p.hasImpulseResponse (0) && p.getEngine().cab.getImpulseResponse (0) == nullptr, "cleared");
    p.undoManager.undo();
    test::check (p.hasImpulseResponse (0) && p.getEngine().cab.getImpulseResponse (0) != nullptr, "clearing undone");
});

static test::Suite files ("state: impulse responses from files", []
{
    StGuitarProcessor p;
    auto dir = juce::File::createTempFile ("stg-ir");
    dir.createDirectory();
    auto wav = dir.getChildFile ("Short Room.wav");
    {
        juce::AudioBuffer<float> b (2, 96000);      // two seconds, stereo: the first second, mixed, is kept
        for (int i = 0; i < b.getNumSamples(); ++i) { b.setSample (0, i, i == 0 ? 0.5f : 0.0f); b.setSample (1, i, i == 0 ? 0.3f : 0.0f); }
        std::unique_ptr<juce::OutputStream> out (wav.createOutputStream().release());
        juce::WavAudioFormat format;
        auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24));
        test::check (writer != nullptr, "a wav file to read");
        if (writer != nullptr) writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    test::check (p.loadImpulseResponse (1, wav), "read");
    test::check (p.getImpulseResponseName (1) == "Short Room", "named by its file: " + p.getImpulseResponseName (1));
    auto ir = p.getEngine().cab.getImpulseResponse (1);
    test::check (ir != nullptr && (int) ir->samples.size() <= 48000 && std::abs (ir->samples[0] - 0.4f) < 1.0e-3f,
                 "first second, channels mixed: " + (ir != nullptr ? juce::String ((int) ir->samples.size()) + " samples, " + juce::String (ir->samples[0]) : juce::String ("none")));
    test::check (! p.loadImpulseResponse (0, dir.getChildFile ("missing.wav")), "a missing file is refused");
    dir.deleteRecursively();
});

static test::Suite oldPhases ("state: Phase from before the mics were lined up starts off, and is kept from then on", []
{
    auto a = test::prepared();
    test::set (*a, ids::mic (1, "phase"), 1.0f);
    test::set (*a, ids::mic (1, "dist"), 15.0f);
    juce::MemoryBlock now;
    a->getStateInformation (now);
    auto b = test::prepared();
    b->setStateInformation (now.getData(), (int) now.getSize());
    test::check (test::get (*b, ids::mic (1, "phase")) > 0.5f, "a session of today keeps Phase on");

    // the same as an older version saved it: without the mark
    auto xml = juce::AudioProcessor::getXmlFromBinary (now.getData(), (int) now.getSize());
    auto* params = xml->getChildByName (a->apvts.state.getType());
    params->removeChildElement (params->getChildByName ("MICS"), true);
    juce::MemoryBlock old;
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    auto c = test::prepared();
    c->setStateInformation (old.getData(), (int) old.getSize());
    test::check (test::get (*c, ids::mic (1, "phase")) < 0.5f, "an older one starts with Phase off");
    test::check (std::abs (test::get (*c, ids::mic (1, "dist")) - 15.0f) < 0.01f, "and keeps the rest");
    test::set (*c, ids::mic (1, "phase"), 1.0f);
    juce::MemoryBlock again;
    c->getStateInformation (again);
    auto d = test::prepared();
    d->setStateInformation (again.getData(), (int) again.getSize());
    test::check (test::get (*d, ids::mic (1, "phase")) > 0.5f, "turned on by hand and saved again, it stays on");
});

static test::Suite oldEq ("state: the bells that made up for the first cabs go flat, what was set by hand stays", []
{
    auto a = test::prepared();
    test::pictureEq (*a);                                          // what a new session had when FLAT wasn't there yet
    test::set (*a, ids::band (2, "gain"), 2.0f);                   // one of them set by hand
    juce::MemoryBlock today, old, again;
    a->getStateInformation (today);
    auto b = test::prepared();
    b->setStateInformation (today.getData(), (int) today.getSize());
    test::check (std::abs (test::get (*b, ids::band (1, "gain")) - 1.8f) < 0.01f && std::abs (test::get (*b, ids::band (3, "dyn_range")) + 3.0f) < 0.01f, "a session of today keeps them all");
    const auto xml = juce::AudioProcessor::getXmlFromBinary (today.getData(), (int) today.getSize());
    auto& params = *xml->getChildByName (a->apvts.state.getType());
    params.removeChildElement (params.getChildByName ("FLAT"), true);
    juce::AudioProcessor::copyXmlToBinary (*xml, old);
    const auto isFlat = [] (StGuitarProcessor& p)
    {
        bool flat = true;
        for (int k : { 1, 3, 4 }) flat = flat && std::abs (test::get (p, ids::band (k, "gain"))) < 0.001f && std::abs (test::get (p, ids::band (k, "dyn_range"))) < 0.001f && test::get (p, ids::band (k, "used")) > 0.5f;
        return flat && std::abs (test::get (p, ids::band (2, "gain")) - 2.0f) < 0.01f;
    };
    b->setStateInformation (old.getData(), (int) old.getSize());
    test::check (isFlat (*b), "in one from before, what was never touched is flat, the bell set by hand as it was");
    b->getStateInformation (again);
    auto d = test::prepared();
    test::set (*b, ids::band (1, "gain"), 1.8f);                   // the same by hand, and saved
    b->getStateInformation (again);
    d->setStateInformation (again.getData(), (int) again.getSize());
    test::check (std::abs (test::get (*d, ids::band (1, "gain")) - 1.8f) < 0.01f, "and flattened once");
    d->presets.loadPreset (0);
    test::check (std::abs (test::get (*d, ids::band (2, "gain"))) < 0.001f && ! d->presets.isModified(), "Init opens flat, and isn't a changed one");
});

static test::Suite oldGains ("state: Gain and Drive from before they had today's scales open with the sound they had", []
{
    struct Case { float gain, master, crunch, drive, gainNow, masterNow, driveNow, bright = 0.0f; };
    const Case cases[] { { 3.0f, 7.0f, 0.0f, 5.0f, 1.0f, 4.336f, 7.2f }, { 9.5f, 5.5f, 1.0f, 6.0f, 9.0f, 5.453f, 8.64f }, { 7.2f, 4.5f, 0.0f, 9.0f, 7.2f, 4.5f, 10.0f }, { 1.0f, 7.0f, 0.0f, 5.0f, 0.0f, 1.853f, 7.2f, 1.0f } };
    const auto asBefore = [] (juce::XmlElement& params) { params.removeChildElement (params.getChildByName ("GAINS"), true); };
    const auto stands = [] (StGuitarProcessor& p, const Case& c, bool now)
    {
        const auto at = [&p] (const juce::String& id, float v) { return std::abs (test::get (p, id) - v) < 0.006f; };
        return at (ids::ampGain, now ? c.gainNow : c.gain) && at (ids::ampMaster, now ? c.masterNow : c.master) && at (ids::reaperDrive, now ? c.driveNow : c.drive);
    };
    const auto values = [] (StGuitarProcessor& p) { return juce::String (test::get (p, ids::ampGain), 3) + ", " + juce::String (test::get (p, ids::ampMaster), 3) + ", " + juce::String (test::get (p, ids::reaperDrive), 3); };
    for (auto& c : cases)
    {
        auto a = test::prepared();
        test::set (*a, ids::ampBright, c.bright);
        for (auto& [id, v] : std::initializer_list<std::pair<juce::String, float>> { { ids::ampGain, c.gain }, { ids::ampMaster, c.master }, { ids::ampCrunch, c.crunch }, { ids::reaperDrive, c.drive } }) test::set (*a, id, v);
        juce::MemoryBlock today, old, again;
        a->getStateInformation (today);
        auto b = test::prepared();
        b->setStateInformation (today.getData(), (int) today.getSize());
        test::check (stands (*b, c, false), "a session of today keeps them: " + values (*b));
        const auto xml = juce::AudioProcessor::getXmlFromBinary (today.getData(), (int) today.getSize());
        asBefore (*xml->getChildByName (a->apvts.state.getType()));
        juce::AudioProcessor::copyXmlToBinary (*xml, old);
        b->setStateInformation (old.getData(), (int) old.getSize());
        test::check (stands (*b, c, true), "one from before is moved: " + values (*b));
        b->getStateInformation (again);
        auto d = test::prepared();
        d->setStateInformation (again.getData(), (int) again.getSize());
        test::runMessages (0.1);
        test::check (stands (*d, c, true), "and moved once: " + values (*d));
    }

    {
        // from before the Reaper
        auto a = test::prepared();
        juce::MemoryBlock state;
        a->getStateInformation (state);
        const auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        auto& params = *xml->getChildByName (a->apvts.state.getType());
        asBefore (params);
        params.removeChildElement (params.getChildByAttribute ("id", ids::reaperDrive), true);
        juce::AudioProcessor::copyXmlToBinary (*xml, state);
        test::set (*a, ids::reaperDrive, 3.0f);
        a->setStateInformation (state.getData(), (int) state.getSize());
        test::check (std::abs (test::get (*a, ids::reaperDrive) - 7.2f) < 0.006f, "without a Drive it gets the default: " + values (*a));
    }

    // a factory preset is one of today, a user's own may be older
    auto p = test::prepared();
    p->presets.loadPreset (0);
    test::check (std::abs (test::get (*p, ids::ampGain) - 7.2f) < 0.001f && std::abs (test::get (*p, ids::reaperDrive) - 7.2f) < 0.001f, "Init stands at the defaults: " + values (*p));
    if (! test::homeIsScratch()) return test::skip ("the user's own presets");
    const auto& c = cases[1];
    for (auto& [id, v] : std::initializer_list<std::pair<juce::String, float>> { { ids::ampGain, c.gain }, { ids::ampMaster, c.master }, { ids::ampCrunch, c.crunch }, { ids::reaperDrive, c.drive } }) test::set (*p, id, v);
    test::check (p->presets.saveUserPreset ("Old Gains"), "a preset of the user's");
    const int index = p->presets.getCurrentIndex();
    p->presets.loadPreset (0);
    p->presets.loadPreset (index);
    test::check (stands (*p, c, false), "one of today keeps them: " + values (*p));
    const auto path = p->presets.getPresets()[(size_t) index].file;
    const auto file = juce::XmlDocument::parse (path);
    asBefore (*file->getFirstChildElement());
    file->writeTo (path);
    p->presets.loadPreset (0);
    p->presets.loadPreset (index);
    test::check (stands (*p, c, true) && ! p->presets.isModified(), "one from before is moved, and isn't a changed one: " + values (*p));
    test::runMessages (0.7);
    p->apvts.copyState();
    test::check (! p->undoManager.canUndo(), "and nothing of it can be undone");

    // whatever a host saves while it opens is the preset as it was, without the mark, or as it is now, with it
    struct Watch : juce::ValueTree::Listener
    {
        std::function<void()> look;
        void valueTreeRedirected (juce::ValueTree&) override { look(); }
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { look(); }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override { look(); }
    } watch;
    const auto of = [&p] (const juce::String& id) { return (float) p->apvts.state.getChildWithProperty ("id", id)["value"]; };
    int seen = 0, wrong = 0;
    bool factory = false;
    watch.look = [&]
    {
        const bool marked = p->apvts.state.getChildWithName ("GAINS").isValid();
        const float gain = of (ids::ampGain), drive = of (ids::reaperDrive);
        ++seen;
        if (factory ? ! marked : std::abs (gain - (marked ? c.gainNow : c.gain)) > 0.006f || std::abs (drive - (marked ? c.driveNow : c.drive)) > 0.006f) ++wrong;
    };
    for (bool f : { true, false })
    {
        factory = f;
        p->presets.loadPreset (f ? index : 0);
        p->apvts.state.addListener (&watch);
        p->presets.loadPreset (f ? 3 : index);
        p->apvts.state.removeListener (&watch);
    }
    // a host that saves on a thread of its own while a factory preset opens gets the mark with it
    const auto plain = p->presets.onPresetLoaded;
    for (int i : { 0, 3 })
    {
        bool marked = false;
        p->presets.onPresetLoaded = [&]
        {
            std::thread ([&]
            {
                juce::MemoryBlock data;
                p->getStateInformation (data);
                const auto xml = juce::AudioProcessor::getXmlFromBinary (data.getData(), (int) data.getSize());
                const auto* params = xml != nullptr ? xml->getChildByName (p->apvts.state.getType()) : nullptr;
                marked = params != nullptr && params->getChildByName ("GAINS") != nullptr;
            }).join();
            plain();
        };
        p->presets.loadPreset (i);
        test::check (marked, "saved while a factory preset opens, it has its mark: " + p->presets.getCurrentName());
    }
    p->presets.onPresetLoaded = plain;
    test::check (! p->presets.getPresets().front().state.getChildWithName ("GAINS").isValid(), "Init itself, the shell's, is left alone");

    // a session that a host restores on a thread of its own just while the preset opens stays the session
    p->presets.loadPreset (0);
    juce::MemoryBlock session;
    {
        auto a = test::prepared();
        for (auto& [id, v] : std::initializer_list<std::pair<juce::String, float>> { { ids::ampGain, 8.0f }, { ids::ampMaster, 3.0f }, { ids::reaperDrive, 6.0f } }) test::set (*a, id, v);
        a->getStateInformation (session);
    }
    const auto inner = p->presets.onPresetLoaded;
    p->presets.onPresetLoaded = [&] { std::thread ([&] { p->setStateInformation (session.getData(), (int) session.getSize()); }).join(); inner(); };
    p->presets.loadPreset (index);
    juce::MemoryBlock saved;
    p->getStateInformation (saved);                                             // (here, where messages run, that also takes the session in)
    test::check (std::abs (test::get (*p, ids::ampGain) - 8.0f) < 0.006f && std::abs (test::get (*p, ids::ampMaster) - 3.0f) < 0.006f && std::abs (test::get (*p, ids::reaperDrive) - 6.0f) < 0.006f,
                 "a session restored in between is that session: " + values (*p));

    // a preset that is opened over a session the trees don't have yet counts, and what the host saves just then is all of it
    p->presets.loadPreset (0);
    std::thread ([&] { p->setStateInformation (session.getData(), (int) session.getSize()); }).join();
    p->presets.onPresetLoaded = [&] { std::thread ([&] { p->getStateInformation (saved); }).join(); inner(); };
    p->presets.loadPreset (index);
    p->presets.onPresetLoaded = inner;
    {
        auto a = test::prepared();
        a->setStateInformation (saved.getData(), (int) saved.getSize());
        test::check (stands (*p, c, true) && stands (*a, c, true), "a preset opened over a session is that preset, and saved as it: " + values (*p) + "; " + values (*a));
        test::runMessages (0.1);
        test::check (stands (*p, c, true), "a moment later, too: " + values (*p));
    }
    p->getStateInformation (saved);
    p->presets.loadPreset (index);

    test::check (seen > 1 && wrong == 0, "at no moment in between is a state marked wrongly: " + juce::String (wrong) + " of " + juce::String (seen));
    p->presets.saveUserPreset ("Old Gains");
    p->presets.loadPreset (0);
    p->presets.loadPreset (p->presets.getCurrentIndex() == index ? 0 : index);
    test::check (stands (*p, c, true), "saved again, it stays there: " + values (*p));
    p->presets.deleteUserPreset (index);
});

static test::Suite olderOversampling ("state: a session keeps the oversampling it was saved with", []
{
    // 2x was the default up to 0.1.2; 1x is, now
    auto a = test::prepared();
    test::set (*a, ids::oversampling, 1.0f);
    juce::MemoryBlock saved;
    a->getStateInformation (saved);
    const auto without = test::changed (saved, [&a] (juce::XmlElement& root)
    {
        auto* params = root.getChildByName (a->apvts.state.getType());
        params->removeChildElement (params->getChildByAttribute ("id", ids::oversampling), true);
    });
    for (const auto* session : std::initializer_list<const juce::MemoryBlock*> { &saved, &without })
    {
        auto b = test::prepared();
        test::check (juce::roundToInt (test::get (*b, ids::oversampling)) == 0, "a new instance is at 1x");
        b->setStateInformation (session->getData(), (int) session->getSize());
        test::runMessages (0.1);
        test::check (juce::roundToInt (test::get (*b, ids::oversampling)) == 1, juce::String (session == &saved ? "saved at 2x" : "saved without it") + ": " + b->param (ids::oversampling).getCurrentValueAsText());
    }
});

static test::Suite olderSound ("state: what was saved before a parameter existed opens with the sound it had", []
{
    // saved by the version before these came
    const juce::String later[] { ids::inputChannel, ids::doublerWidth, ids::doublerLoose, ids::phaserOn, ids::phaserSpeed, ids::phaserFeedback, ids::delayType, ids::delayMod, ids::delayDuck,
                                 ids::reverbMod, ids::reverbDuck, ids::reverbHold, ids::reverbLow, ids::reverbDiffusion, ids::reverbShimmer, ids::reverbDwell,
                                 ids::chorusOn, ids::chorusMode, ids::chorusRate, ids::chorusDepth, ids::chorusTone, ids::chorusWidth, ids::chorusMix };
    const auto older = [&later] (juce::XmlElement& params) { for (auto& id : later) params.removeChildElement (params.getChildByAttribute ("id", id), true); };
    auto a = test::prepared();
    test::set (*a, ids::delayMix, 55.0f);
    test::set (*a, ids::reverbType, (float) ReverbType::plate);
    juce::MemoryBlock now, old;
    a->getStateInformation (now);
    const auto xml = juce::AudioProcessor::getXmlFromBinary (now.getData(), (int) now.getSize());
    older (*xml->getChildByName (a->apvts.state.getType()));
    juce::AudioProcessor::copyXmlToBinary (*xml, old);

    // into an instance where every one of them stands somewhere else
    auto b = test::prepared();
    for (auto& id : later) { auto& p = b->param (id); p.setValueNotifyingHost (p.getDefaultValue() > 0.5f ? 0.0f : 1.0f); }
    b->setStateInformation (old.getData(), (int) old.getSize());
    const auto check = [&later] (StGuitarProcessor& p, const juce::String& what, bool session)
    {
        test::check (std::abs (test::get (p, ids::delayMix) - 55.0f) < 0.01f && juce::roundToInt (test::get (p, ids::reverbType)) == (int) ReverbType::plate, what + ": what it knew");
        for (auto& id : later)
        {
            auto& prm = p.param (id);
            if (! session && getSessionParameters().contains (id)) continue;
            const float wanted = id == ids::delayMod ? 0.0f : id == ids::inputChannel ? (float) InputChannel::stereo : prm.convertFrom0to1 (prm.getDefaultValue());
            test::check (std::abs (test::get (p, id) - wanted) < 1.0e-3f, what + ": " + id + " is " + prm.getCurrentValueAsText());
        }
        const auto s = p.readSettings();
        test::check (s.delay.mod <= 0.0f && s.delay.type == DelayType::clean && s.delay.duck <= 0.0f, what + ": the repeats stand still");
        test::check (std::abs (s.reverb.mod - 4.0f) < 0.01f && std::abs (s.reverb.low - 5.0f) < 0.01f && s.reverb.duck <= 0.0f, what + ": the reverb is what it was");
    };
    check (*b, "a session", true);
    test::runMessages (0.2);
    check (*b, "a moment later", true);
    test::check (! b->undoManager.canUndo(), "nothing of this can be undone");

    // saved again it is one of today, and keeps what is set from now on
    test::set (*b, ids::delayMod, 6.0f);
    test::set (*b, ids::inputChannel, (float) InputChannel::automatic);
    b->getStateInformation (now);
    auto c = test::prepared();
    c->setStateInformation (now.getData(), (int) now.getSize());
    test::check (std::abs (test::get (*c, ids::delayMod) - 6.0f) < 0.01f && test::get (*c, ids::inputChannel) < 0.5f, "a session of today keeps them");

    // the user's own presets; the input's channel and Hold are the session's, and stay as they are
    if (! test::homeIsScratch()) return test::skip ("the user's own presets");
    test::check (a->presets.saveUserPreset ("Older"), "a preset of the user's");
    for (int i = 0; i < (int) a->presets.getPresets().size(); ++i)
    {
        const auto& preset = a->presets.getPresets()[(size_t) i];
        if (preset.name != "Older") continue;
        const auto file = juce::XmlDocument::parse (preset.file);
        older (*file->getFirstChildElement());
        file->writeTo (preset.file);
        for (auto& id : later) if (id != ids::inputChannel) a->param (id).setValueNotifyingHost (1.0f);
        const float channel = test::get (*a, ids::inputChannel);
        a->presets.loadPreset (i);
        check (*a, "a preset", false);
        test::check (test::get (*a, ids::reverbHold) > 0.5f && std::abs (test::get (*a, ids::inputChannel) - channel) < 0.01f, "a preset: what is the session's stays");
        test::check (! a->presets.isModified() && a->presets.getCurrentName() == "Older", "it isn't a changed one");
        a->apvts.copyState();
        test::check (! a->undoManager.canUndo(), "and nothing can be undone");
        a->presets.deleteUserPreset (i);
        break;
    }
});
