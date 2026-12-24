#include "Harness.h"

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

namespace
{
    /** A session with something in it changed. */
    juce::MemoryBlock changed (const juce::MemoryBlock& saved, const std::function<void (juce::XmlElement&)>& change)
    {
        const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
        change (*xml);
        juce::MemoryBlock to;
        juce::AudioProcessor::copyXmlToBinary (*xml, to);
        return to;
    }
}

static test::Suite damagedFile ("state: a damaged impulse response is left out, and the host lives on", []
{
    auto a = test::prepared();
    const auto ir = testImpulse (4410);
    a->setImpulseResponse (1, "Room", 44100.0, ir);
    juce::MemoryBlock saved;
    a->getStateInformation (saved);
    const auto with = [&] (const char* attribute, const juce::String& text)
    {
        return changed (saved, [&] (juce::XmlElement& root)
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
    b->setStateInformation (without.getData(), (int) without.getSize());
    test::check (b->getEngine().gate.getProfile().isEmpty(), "a session without one forgets it: " + b->getEngine().gate.getProfile());
    // (one from before there was a window's part in it)
    b->setStateInformation (with.getData(), (int) with.getSize());
    const auto bare = changed (with, [] (juce::XmlElement& root) { root.removeChildElement (root.getChildByName ("UI"), true); });
    b->setStateInformation (bare.getData(), (int) bare.getSize());
    test::check (b->getEngine().gate.getProfile().isEmpty(), "and so does one without the window's part: " + b->getEngine().gate.getProfile());
});

static test::Suite undo ("state: board, rack and impulse responses undo", []
{
    StGuitarProcessor p;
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
