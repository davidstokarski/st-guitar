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
