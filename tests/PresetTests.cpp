#include "Harness.h"
#include "Loudness.h"
#include "Phrases.h"
#include <FactoryPresets.h>

using namespace stg;

namespace
{
int placeOf (StGuitarProcessor& p, const juce::String& name)
{
    const auto& all = p.presets.getPresets();
    for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].isFactory && all[(size_t) i].name == name) return i;
    return -1;
}

/** The pedal that a preset is about, where it is another one than the Drive. */
PedalId mainPedal (const juce::String& name)
{
    static const std::pair<const char*, PedalId> others[] {
        { "Growl Wall", PedalId::growl }, { "Low Tuned", PedalId::transpose }, { "Reaper Drop", PedalId::transpose }, { "Octave Below", PedalId::thicken },
        { "Treadle Lead", PedalId::bend }, { "Slow Swirl", PedalId::phaser }, { "Storm Swirl", PedalId::phaser }, { "Ember Blues", PedalId::soft },
        { "Ember Glow", PedalId::soft }, { "Tape Slap", PedalId::soft }, { "Reverse Tide", PedalId::soft }, { "Clean Space", PedalId::squeeze },
        { "Chime Cloud", PedalId::squeeze }, { "Glass Clean", PedalId::squeeze }, { "Glass Chorus", PedalId::squeeze }, { "Glass Shimmer", PedalId::squeeze },
        { "Swell Pad", PedalId::squeeze }, { "Smear Drift", PedalId::squeeze } };
    for (auto& [preset, pedal] : others) if (name == preset) return pedal;
    return PedalId::drive;
}

/** Everything another way round than a new session has it: every switch, every knob at an end, all pedals and units, files on
    both sides. */
void turnEverything (StGuitarProcessor& p)
{
    const auto keep = getSessionParameters();
    for (auto* prm : p.getParameters())
        if (auto* q = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm); q != nullptr && ! keep.contains (q->paramID))
            q->setValueNotifyingHost (q->getDefaultValue() > 0.5f ? 0.0f : 1.0f);
    p.setBoard (boardFromText ("transpose,bend,thicken,squeeze,phaser,chug,growl,soft,drive"));
    p.setRack (rackFromText ("reverb,chorus,delay,comp"));
    for (int side = 0; side < limits::numSides; ++side) p.setImpulseResponse (side, "Left over", 48000.0, std::vector<float> (64, 0.1f));
}

juce::AudioBuffer<float> heard (StGuitarProcessor& p, const std::vector<float>& in)
{
    juce::AudioBuffer<float> out (2, (int) in.size()), b (2, 512);
    juce::MidiBuffer midi;
    for (int at = 0; at < (int) in.size(); at += 512)
    {
        const int n = juce::jmin (512, (int) in.size() - at);
        b.clear();
        for (int c = 0; c < p.getTotalNumInputChannels(); ++c) b.copyFrom (c, 0, in.data() + at, n);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, at, b, c, 0, n);
    }
    return out;
}
}

static test::Suite load ("presets: the factory presets load", []
{
    auto p = test::prepared();
    {
        // what a new instance opens on: the red amp with little gain on its cab, no pedals, two cuts, a compressor that does nothing yet
        StGuitarProcessor first;
        const auto s = first.readSettings();
        test::check (first.presets.getCurrentName() == "Just the Amp", "a new instance plays Just the Amp: " + first.presets.getCurrentName());
        test::check (first.getBoard().size == 0 && toText (first.getRack()) == "comp", "an empty board, only a compressor in the rack: " + toText (first.getRack()));
        test::check (s.amp.model == AmpModel::tight && s.cab.mics[0].cab == CabModel::modern4x12 && s.cab.mics[1].cab == CabModel::modern4x12 && s.amp.gain < 4.0f, "Tight with little gain, on its cab");
        int cuts = 0;
        for (const auto& b : s.eq.bands) if (b.used) cuts += (b.shape == Shape::lowCut && std::abs (b.freq - 80.0f) < 0.5f) || (b.shape == Shape::highCut && std::abs (b.freq - 14000.0f) < 20.0f) ? 1 : 100;
        test::check (cuts == 2 && s.eq.on, "a low cut at 80 Hz, a high cut at 14 kHz, nothing else in the EQ");
        test::check (test::get (first, ids::compOn) > 0.5f && std::abs (test::get (first, ids::compRatio) - 1.0f) < 0.001f && std::abs (test::get (first, ids::compMakeup)) < 0.001f && test::get (first, ids::doublerOn) < 0.5f, "the compressor doesn't compress");
    }
    test::check (test::get (*p, ids::mic (1, "phase")) < 0.5f, "with both mics the same way round");
    juce::StringArray found;
    for (auto& preset : p->presets.getPresets()) if (preset.isFactory && preset.name != "Init") found.add (preset.name);
    test::check (found == factoryPresetNames, "the factory presets in their order: " + found.joinIntoString (", "));

    test::set (*p, ids::oversampling, 2.0f);
    for (auto& name : factoryPresetNames)
    {
        p->setImpulseResponse (0, "Left over", 48000.0, std::vector<float> (64, 0.1f));
        test::check (p->presets.loadPreset (placeOf (*p, name)), "loads " + name);
        test::check (p->presets.getCurrentName() == name, "is called " + name);
        const auto board = p->getBoard();
        const auto rack = p->getRack();
        const bool bare = name == "Just the Amp";
        test::check (bare ? board.size == 0 : board.contains (mainPedal (name)), name + ": its board is " + toText (board));
        for (int k = 1; k < board.size; ++k)
            test::check (pedalRank (board.slots[(size_t) k - 1]) < pedalRank (board.slots[(size_t) k]), name + ": its pedals stand where they belong");
        test::check (bare || (rack.contains (RackId::comp) && rack.contains (RackId::delay) && rack.contains (RackId::reverb)), name + ": its rack is " + toText (rack));
        test::check (! p->hasImpulseResponse (0), name + " leaves no impulse response behind");
        test::check (juce::roundToInt (test::get (*p, ids::oversampling)) == 2, name + " keeps the oversampling");
        test::runGuitar (*p, 20);
    }
    p->presets.loadPreset (placeOf (*p, "Lead Echo"));
    test::check (toText (p->getRack()) == "comp,reverb,delay", "Lead Echo's rack: " + toText (p->getRack()));
});

static test::Suite sensible ("presets: nothing is on that shouldn't be, and rhythm has no echo", []
{
    auto p = test::prepared();
    const auto& all = p->presets.getPresets();
    for (int i = 1; i < (int) all.size(); ++i)
    {
        if (! all[(size_t) i].isFactory) continue;
        const auto& name = all[(size_t) i].name;
        p->presets.loadPreset (i);
        auto is = [&p] (const juce::String& id) { return test::get (*p, id) > 0.5f; };
        test::check (! is (ids::reverbHold), name + ": Hold is the player's to press");
        test::check (! is (ids::gateListen), name + ": Delta is off");
        test::check (is (ids::ampPower) && ! is (ids::ampStandby) && is (ids::pedalsOn) && is (ids::cabOn) && is (ids::rackOn) && is (ids::eqOn), name + ": the amp and every section play");
        if (is (ids::doublerOn))
            test::check (test::get (*p, ids::doublerTime) < 10.0f && test::get (*p, ids::doublerWidth) > 99.0f, name + ": two takes as close and as wide as they sound best");
        if (all[(size_t) i].category != "Rhythm") continue;
        const bool room = is (ids::reverbOn);
        test::check (! is (ids::delayOn), name + ": no echo");
        test::check (! room || (juce::roundToInt (test::get (*p, ids::reverbType)) == (int) ReverbType::room && test::get (*p, ids::reverbDecay) < 1.0f && test::get (*p, ids::reverbMix) < 12.5f),
                     name + ": at most a short room");
    }
});

static test::Suite leftOver ("presets: nothing is left over from the sound before", []
{
    // every value, the board and the rack are the preset's own, wherever they stood
    auto p = test::prepared();
    const auto& all = p->presets.getPresets();
    const auto keep = getSessionParameters();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& preset = all[(size_t) i];
        if (! preset.isFactory) continue;
        turnEverything (*p);
        p->presets.loadPreset (i);
        juce::StringArray other;
        for (auto child : preset.state)
        {
            const auto id = child["id"].toString();
            if (! child.hasType ("PARAM") || keep.contains (id)) continue;
            if (preset.name == "Init" && (id.endsWith ("_gain") || id.endsWith ("_dyn_range")) && id.startsWith ("eq_")) continue;      // (its bells go flat as it opens)
            auto& prm = p->param (id);
            if (std::abs (prm.getValue() - prm.convertTo0to1 ((float) child["value"])) > 1.0e-4f) other.add (id);
        }
        test::check (other.isEmpty(), preset.name + " doesn't set " + other.joinIntoString (", "));
        const auto chain = preset.state.getChildWithName ("CHAIN");
        if (chain.isValid())
            test::check (toText (p->getBoard()) == chain["pedals"].toString() && toText (p->getRack()) == chain["rack"].toString(), preset.name + ": board " + toText (p->getBoard()) + ", rack " + toText (p->getRack()));
        test::check (! p->hasImpulseResponse (0) && ! p->hasImpulseResponse (1), preset.name + ": no file is left");
    }

    // and it sounds the same: in a new instance, and after all of that has been playing (what sweeps and drifts stands still for
    // this, as it goes on from wherever it was)
    test::Phrase g (48000.0, 1.6);
    g.strum (0.02, test::openE, 0.7, 0.8);
    for (int k = 0; k < 4; ++k) g.pluck (0.76 + 0.2 * k, 64 + 3 * k, 0.9, 0.19);
    const auto in = g.played (-9.0, -120.0, -120.0);
    for (auto* name : { "Heavy Rhythm", "Reaper Wide", "Ducked Lead", "Chime Cloud", "Swell Pad", "Tape Slap", "Storm Swirl", "Glass Chorus" })
    {
        auto play = [&in] (StGuitarProcessor& q, const juce::String& preset)
        {
            q.presets.loadPreset (placeOf (q, preset));
            for (auto& moves : { ids::delayMod, ids::reverbMod, ids::chorusOn, ids::phaserOn }) test::set (q, moves, 0.0f);
            q.applyPendingChanges();
            juce::AudioBuffer<float> b (2, 512);
            juce::MidiBuffer midi;
            const auto silence = [&] (int blocks) { for (int k = 0; k < blocks; ++k) { b.clear(); q.processBlock (b, midi); } };
            silence (10);                                       // the cab asks for what it needs now, and has it before the next step
            q.getEngine().cab.waitForDesigns (5000);
            silence (100);                                      // what fades out does so
            q.reset();
            silence (10);
            return heard (q, in);
        };
        auto fresh = test::prepared();
        const auto want = play (*fresh, name);
        turnEverything (*p);
        p->applyPendingChanges();
        test::runGuitar (*p, 15);
        const auto got = play (*p, name);
        const float a = test::Loudness (want, 48000.0).integrated(), b = test::Loudness (got, 48000.0).integrated();
        std::cout << "    " << name << ": " << juce::String (a, 2) << " LUFS in a new instance, " << juce::String (b, 2) << " after another sound" << std::endl;
        test::check (std::abs (a - b) < 0.1f, juce::String (name) + ": " + juce::String (a, 2) + " LUFS in a new instance, " + juce::String (b, 2) + " after another sound");
    }
});
