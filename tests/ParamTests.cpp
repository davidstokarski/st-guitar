#include "Harness.h"
#include "FrozenParameters.h"

using namespace stg;

namespace
{
    const juce::String minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
}

static test::Suite ids_ ("parameters: every id, once", []
{
    StGuitarProcessor p;
    juce::StringArray all;
    for (auto* a : p.getParameters())
        if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (a)) all.add (w->paramID);
    juce::StringArray unique (all);
    unique.removeDuplicates (false);
    test::check (unique.size() == all.size(), "ids twice: " + juce::String (all.size() - unique.size()));

    juce::StringArray expected { ids::inputGain, ids::gateOn, ids::gateThreshold, ids::gateStrength, ids::gateRelease, ids::gateListen, ids::doublerOn, ids::doublerTime, ids::outputGain, ids::oversampling, ids::bypass,
                                 ids::pedalsOn, ids::cabOn, ids::rackOn,
                                 ids::driveOn, ids::driveDrive, ids::driveTone, ids::driveLevel,
                                 ids::growlOn, ids::growlAmount, ids::growlLevel, ids::chugOn, ids::chugAmount, ids::chugFreq,
                                 ids::transposeOn, ids::transposeSemitones, ids::thickenOn, ids::thickenAmount, ids::thickenCut,
                                 ids::bendOn, ids::bendRange, ids::bendPosition,
                                 ids::ampModel, ids::ampPower, ids::ampStandby, ids::ampInput, ids::ampGain, ids::ampBright, ids::ampCrunch,
                                 ids::ampLow, ids::ampMid, ids::ampHigh, ids::ampPresence, ids::ampResonance, ids::ampMaster, ids::eqOn,
                                 ids::reaperDrive, ids::reaperLow, ids::reaperMid, ids::reaperHigh, ids::reaperPresence, ids::reaperVolume,
                                 ids::chimeNormal, ids::chimeBrilliant, ids::chimeLow, ids::chimeHigh, ids::chimeCut, ids::chimeVolume,
                                 ids::glassGain, ids::glassBright, ids::glassLow, ids::glassMid, ids::glassHigh, ids::glassReverb, ids::glassSpeed, ids::glassDepth, ids::glassVolume,
                                 ids::britInput, ids::britGain, ids::britLow, ids::britMid, ids::britHigh, ids::britPresence, ids::britMaster,
                                 ids::squeezeOn, ids::squeezeInput, ids::squeezeOutput, ids::squeezeRatio, ids::squeezeAttack, ids::squeezeRelease, ids::squeezeDry,
                                 ids::softOn, ids::softGain, ids::softTone, ids::softVolume,
                                 ids::compOn, ids::compThresh, ids::compRatio, ids::compAttack, ids::compRelease, ids::compMakeup, ids::compMix,
                                 ids::delayOn, ids::delayTime, ids::delaySync, ids::delayNote, ids::delayFeedback, ids::delayTone, ids::delayMix, ids::delayPingPong,
                                 ids::reverbOn, ids::reverbType, ids::reverbPre, ids::reverbSize, ids::reverbDecay, ids::reverbDamp, ids::reverbMix,
                                 ids::phaserOn, ids::phaserSpeed, ids::phaserFeedback, ids::delayType, ids::delayMod, ids::delayDuck, ids::reverbMod, ids::reverbDuck, ids::reverbHold, ids::reverbLow, ids::reverbDiffusion, ids::reverbShimmer, ids::reverbDwell,
                                 ids::doublerWidth, ids::doublerLoose, ids::inputChannel,
                                 ids::chorusOn, ids::chorusMode, ids::chorusRate, ids::chorusDepth, ids::chorusTone, ids::chorusWidth, ids::chorusMix };
    for (int s = 0; s < limits::numSides; ++s)
    {
        for (auto& x : ids::micSuffixes) expected.add (ids::mic (s, x.toRawUTF8()));
        expected.add (ids::cab (s));
    }
    for (int b = 0; b < limits::numBands; ++b)
        for (auto& x : ids::bandSuffixes) expected.add (ids::band (b, x.toRawUTF8()));
    juce::StringArray missing, extra;
    for (auto& e : expected) if (! all.contains (e)) missing.add (e);
    for (auto& a : all) if (! expected.contains (a)) extra.add (a);
    test::check (missing.isEmpty(), "missing: " + missing.joinIntoString (", "));
    test::check (extra.isEmpty(), "not in the list: " + extra.joinIntoString (", "));
    test::check (ids::mic (0, "pos") == "micl_pos" && ids::mic (1, "room") == "micr_room", "mic ids: " + ids::mic (0, "pos"));
    test::check (ids::cab (0) == "cabl_model" && ids::cab (1) == "cabr_model", "cab ids");
    test::check (ids::band (0, "freq") == "eq_b1_freq" && ids::band (7, "dyn_tilt") == "eq_b8_dyn_tilt", "band ids: " + ids::band (0, "freq"));
});

namespace
{
    /** A parameter in the words of the frozen list. */
    juce::String describe (juce::RangedAudioParameter& p)
    {
        const auto n = [] (float v) { return juce::String (std::abs (v) < 5.0e-5f ? 0.0f : v, 3); };
        juce::String choices;
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (&p)) choices = juce::String (p.getNumSteps()) + ":" + c->choices.joinIntoString ("|");
        if (dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr) choices = "off|on";
        return p.paramID + ";" + p.getName (100) + ";" + n (p.convertFrom0to1 (0.0f)) + ";" + (choices.isEmpty() ? n (p.convertFrom0to1 (0.5f)) : juce::String()) + ";"
               + n (p.convertFrom0to1 (1.0f)) + ";" + n (p.convertFrom0to1 (p.getDefaultValue())) + ";" + choices;
    }
}

static test::Suite frozenSuite ("parameters: frozen", []
{
    StGuitarProcessor p;
    const int known = (int) std::size (frozen::parameters);
    for (int i = 0; i < p.getParameters().size(); ++i)
    {
        auto* prm = dynamic_cast<juce::RangedAudioParameter*> (p.getParameters()[i]);
        if (prm == nullptr) { test::check (false, "parameter " + juce::String (i) + " has no range"); continue; }
        const auto now = describe (*prm);
        if (i >= known) test::check (false, "new parameter, append it to FrozenParameters.h:\n    \"" + now + "\",");
        else test::check (now == frozen::parameters[i], "parameter " + juce::String (i) + " should be\n    " + frozen::parameters[i] + "\nit now is\n    " + now);
    }
    test::check (p.getParameters().size() >= known, "no parameter is missing");
});

static test::Suite growing ("parameters: a list that grows moves no automation", []
{
    StGuitarProcessor p;
    for (const auto& id : { ids::ampModel, ids::cab (0), ids::cab (1), ids::mic (0, "model"), ids::mic (1, "model"), ids::reverbType, ids::delayType, ids::chorusMode })
    {
        auto& prm = p.param (id);
        auto* choice = dynamic_cast<juce::AudioParameterChoice*> (&prm);
        if (choice == nullptr) { test::check (false, id + " is a choice"); continue; }
        const int last = choice->choices.size() - 1;
        test::check (prm.getNumSteps() == 16, id + " has 16 steps for the host: " + juce::String (prm.getNumSteps()));
        bool places = true, names = true;
        for (int i = 0; i < 16; ++i)
        {
            const float v = (float) i / 15.0f;             // what a host has stored for entry i
            prm.setValueNotifyingHost (v);
            const int wanted = juce::jmin (i, last);
            places = places && choice->getIndex() == wanted && juce::roundToInt (test::get (p, id)) == wanted;
            names = names && prm.getText (v, 100) == choice->choices[wanted] && std::abs (prm.getValueForText (choice->choices[wanted]) - (float) wanted / 15.0f) < 1.0e-6f;
        }
        test::check (places, id + ": entry i is at i / 15, and past the last one it stays the last");
        test::check (names, id + ": and so do the names");
    }
});

static test::Suite defaults ("parameters: defaults and ranges", []
{
    StGuitarProcessor p;
    p.presets.loadPreset (0);                          // Init: the parameters' own defaults
    auto near = [&p] (const juce::String& id, float v, float tol = 1.0e-3f)
    {
        const float got = test::get (p, id);
        test::check (std::abs (got - v) <= tol, id + " = " + juce::String (got, 4) + ", wanted " + juce::String (v, 4));
    };
    near (ids::inputGain, 0.0f);       near (ids::gateThreshold, -62.0f);  near (ids::doublerTime, 8.0f);   near (ids::outputGain, 0.0f);
    near (ids::gateOn, 1.0f);          near (ids::doublerOn, 0.0f);        near (ids::oversampling, 0.0f);  near (ids::bypass, 0.0f);
    near (ids::pedalsOn, 1.0f);        near (ids::cabOn, 1.0f);            near (ids::rackOn, 1.0f);
    near (ids::gateStrength, 100.0f);  near (ids::gateRelease, 15.0f, 0.01f); near (ids::gateListen, 0.0f);
    near (ids::growlAmount, 3.0f);     near (ids::growlLevel, 5.0f);       near (ids::chugAmount, 5.0f);    near (ids::chugFreq, 250.0f, 0.1f);
    near (ids::transposeSemitones, 0.0f); near (ids::thickenAmount, 5.0f); near (ids::thickenCut, 200.0f, 0.1f);
    near (ids::chimeNormal, 0.0f);     near (ids::chimeBrilliant, 5.0f);   near (ids::chimeCut, 3.0f);      near (ids::chimeVolume, 5.0f);
    near (ids::glassGain, 4.0f);       near (ids::glassReverb, 2.5f);      near (ids::glassDepth, 0.0f);    near (ids::glassVolume, 5.0f);
    near (ids::britInput, 0.0f);       near (ids::britGain, 6.0f);         near (ids::britMid, 6.0f);       near (ids::britMaster, 4.0f);
    near (ids::squeezeRatio, 4.0f, 0.01f); near (ids::squeezeAttack, 0.2f, 0.002f); near (ids::squeezeRelease, 160.0f, 0.2f); near (ids::squeezeDry, 0.0f);
    near (ids::softOn, 1.0f);          near (ids::softGain, 4.0f);         near (ids::softTone, 5.0f);       near (ids::softVolume, 5.0f);
    near (ids::bendRange, 12.0f);      near (ids::bendPosition, 0.0f);
    near (ids::driveOn, 1.0f);         near (ids::driveDrive, 3.8f);       near (ids::driveTone, 6.2f);     near (ids::driveLevel, 7.4f);
    near (ids::ampGain, 7.2f);         near (ids::ampMid, 3.8f);           near (ids::ampMaster, 4.5f);     near (ids::ampPower, 1.0f);
    near (ids::mic (0, "model"), (float) MicModel::dynamic57);             near (ids::mic (1, "model"), (float) MicModel::ribbon121);
    near (ids::mic (0, "room"), -6.0f);                                    near (ids::mic (1, "room"), limits::roomOffDb);
    near (ids::mic (0, "pan"), -30.0f);                                    near (ids::mic (1, "pan"), 30.0f);
    near (ids::mic (0, "level"), 0.0f);                                    near (ids::mic (1, "level"), 0.0f);
    near (ids::mic (0, "phase"), 0.0f);                                    near (ids::mic (1, "phase"), 0.0f);
    near (ids::compRatio, 4.0f);       near (ids::delayTime, 380.0f);      near (ids::reverbDecay, 2.4f);   near (ids::reverbType, (float) ReverbType::hall);
    near (ids::delayNote, (float) getNoteValueNames().indexOf ("1/8 dotted"));
    near (ids::delayType, (float) DelayType::clean); near (ids::delayDuck, 0.0f); near (ids::reverbDuck, 0.0f); near (ids::reverbHold, 0.0f);
    near (ids::delayMod, 3.0f);        near (ids::reverbMod, 4.0f);        near (ids::reverbLow, 5.0f);     near (ids::reverbDiffusion, 7.0f);
    near (ids::reverbShimmer, 5.0f);   near (ids::reverbDwell, 3.0f);      near (ids::doublerWidth, 100.0f); near (ids::doublerLoose, 50.0f);
    near (ids::chorusRate, 0.5f);      near (ids::inputChannel, (float) InputChannel::automatic);

    // the EQ: a low cut, a high cut and four bells that stand ready. (Their own defaults, once needed, are on hosts' lists: Init goes flat as it opens.)
    struct B { bool used; int shape; float hz, gain, q; };
    const B bands[] = { { true, (int) Shape::lowCut, 58, 0, 0.75f }, { true, (int) Shape::bell, 155, 0, 2.0f }, { true, (int) Shape::bell, 400, 0, 0.7f },
                        { true, (int) Shape::bell, 2350, 0, 1.8f }, { true, (int) Shape::bell, 3850, 0, 1.5f }, { true, (int) Shape::highCut, 10000, 0, 0.75f },
                        { false, 0, 0, 0, 0 }, { false, 0, 0, 0, 0 } };
    for (int b = 0; b < limits::numBands; ++b)
    {
        const auto& d = bands[b];
        near (ids::band (b, "used"), d.used ? 1.0f : 0.0f);
        if (! d.used) continue;
        near (ids::band (b, "shape"), (float) d.shape);
        near (ids::band (b, "freq"), d.hz, d.hz * 0.002f);
        near (ids::band (b, "gain"), d.gain, 0.01f);
        near (ids::band (b, "q"), d.q, 0.01f);
    }
    near (ids::band (3, "dyn_range"), 0.0f, 0.01f);

    auto range = [&p] (const juce::String& id, float lo, float hi)
    {
        auto* f = dynamic_cast<juce::AudioParameterFloat*> (&p.param (id));
        test::check (f != nullptr && std::abs (f->range.start - lo) < 1.0e-4f && std::abs (f->range.end - hi) < 1.0e-4f,
                     id + " range " + (f != nullptr ? juce::String (f->range.start) + " .. " + juce::String (f->range.end) : juce::String ("(not a float)")));
    };
    range (ids::inputGain, -24, 24);  range (ids::gateThreshold, -90, -20);  range (ids::doublerTime, 2, 30);  range (ids::outputGain, -24, 24);
    range (ids::mic (0, "room"), limits::roomOffDb, 0);  range (ids::mic (0, "dist"), 0, limits::maxMicDistanceCm);  range (ids::mic (1, "speaker"), 0, 3);
    range (ids::squeezeRatio, 4, 20);  range (ids::squeezeAttack, 0.02f, 0.8f);  range (ids::squeezeRelease, 50, 1100);  range (ids::compRatio, 1, 20);  range (ids::delayTime, 1, 2000);  range (ids::reverbDecay, 0.2f, 12);
});

static test::Suite choices ("parameters: choices in their order", []
{
    StGuitarProcessor p;
    auto names = [&p] (const juce::String& id)
    {
        auto* c = dynamic_cast<juce::AudioParameterChoice*> (&p.param (id));
        return c != nullptr ? c->choices : juce::StringArray();
    };
    test::check (names (ids::oversampling) == juce::StringArray { "1x", "2x", "4x" }, "oversampling: " + names (ids::oversampling).joinIntoString (", "));
    test::check (names (ids::ampInput) == juce::StringArray { "High", "Low" }, "inputs: " + names (ids::ampInput).joinIntoString (", "));
    test::check (names (ids::reverbType) == juce::StringArray { "Room", "Hall", "Plate", "Cloud", "Spring", "Shimmer" }, "reverbs: " + names (ids::reverbType).joinIntoString (", "));
    test::check (names (ids::delayType) == juce::StringArray { "Clean", "Tape", "Analog", "Smear", "Reverse" }, "delays: " + names (ids::delayType).joinIntoString (", "));
    test::check (names (ids::chorusMode) == juce::StringArray { "Classic", "Ensemble", "Wide" }, "choruses: " + names (ids::chorusMode).joinIntoString (", "));
    test::check (names (ids::mic (0, "model")) == micNames() && names (ids::mic (1, "model")) == micNames(), "mics: " + names (ids::mic (0, "model")).joinIntoString (", "));
    test::check (micNames().size() == 5 && micNames()[(int) MicModel::dynamic57] == micName (MicModel::dynamic57), "mic names");
    test::check (names (ids::cab (0)) == juce::StringArray { "4x12 Modern", "4x12 Reaper", "2x12 Chime", "2x12 Glass", "4x12 Storm" } && names (ids::cab (1)) == cabNames() && cabNames().size() == (int) CabModel::count, "the cabs, in the order sessions store");
    test::check ( names (ids::ampModel) == juce::StringArray { "Tight", "Reaper", "Chime", "Glass", "Storm" } && ampNames().size() == (int) AmpModel::count, "cabs and amps");
    test::check (names (ids::band (0, "shape")).size() == 8 && names (ids::band (0, "slope"))[1] == "12 dB/oct", "band shapes and slopes");
    test::check (getNoteValueNames().size() == 15 && getNoteValueNames()[0] == "1/32 triplet", "note values: " + getNoteValueNames().joinIntoString (", "));
});

static test::Suite texts ("parameters: what they show", []
{
    StGuitarProcessor p;
    auto is = [&p] (const juce::String& id, float v, const juce::String& wanted)
    {
        const auto got = test::text (p, id, v);
        test::check (got == wanted, id + " at " + juce::String (v) + " shows \"" + got + "\", wanted \"" + wanted + "\"");
    };
    is (ids::inputGain, 0.0f, "0.0 dB");
    is (ids::inputGain, -3.0f, minus + "3.0 dB");
    is (ids::gateThreshold, -62.0f, minus + "62 dB");
    is (ids::doublerTime, 8.0f, "8.0 ms");
    is (ids::outputGain, 0.0f, "0.0 dB");
    is (ids::mic (1, "room"), limits::roomOffDb, "Off");
    is (ids::mic (0, "room"), -6.0f, minus + "6.0 dB");
    is (ids::mic (0, "pan"), -60.0f, "60 L");
    is (ids::mic (0, "pan"), 0.0f, "C");
    is (ids::mic (1, "pan"), 60.0f, "60 R");
    is (ids::mic (0, "speaker"), 0.0f, "Speaker 1");
    is (ids::mic (0, "dist"), 2.0f, "2 cm");
    is (ids::delayTime, 380.0f, "380 ms");
    is (ids::delayTime, 1200.0f, "1.20 s");
    is (ids::driveDrive, 3.8f, "3.8");
    is (ids::delayNote, (float) getNoteValueNames().indexOf ("1/8 dotted"), "1/8 dotted");
    test::check (positionName (0.05f) == juce::String ("Cap centre") && positionName (0.2f) == juce::String ("Cap edge")
                 && positionName (0.5f) == juce::String ("Cone") && positionName (0.9f) == juce::String ("Cone edge"), "places on the speaker");

    // typed values come back, with either minus
    auto parses = [&p] (const juce::String& id, const juce::String& typed, float wanted)
    {
        auto& prm = p.param (id);
        const float got = prm.convertFrom0to1 (prm.getValueForText (typed));
        test::check (std::abs (got - wanted) < 0.06f, id + ": \"" + typed + "\" -> " + juce::String (got));
    };
    parses (ids::inputGain, minus + "3 dB", -3.0f);
    parses (ids::inputGain, "-3", -3.0f);
    parses (ids::gateThreshold, "-50 dB", -50.0f);
    parses (ids::mic (0, "room"), "Off", limits::roomOffDb);
    parses (ids::mic (0, "room"), "-12", -12.0f);
    parses (ids::mic (0, "speaker"), "Speaker 3", 2.0f);
});

static test::Suite orders ("parameters: board and rack orders", []
{
    auto rack = rackFromText ("comp,delay,reverb");
    test::check (rack.size == 3 && rack.placeOf (RackId::delay) == 1, "rack from text");
    test::check (RackOrder::unpack (rack.pack()) == rack, "rack through its number");
    rack.move (RackId::reverb, 0);
    test::check (toText (rack) == "reverb,comp,delay", "moving a unit: " + toText (rack));
    rack.remove (RackId::comp);
    test::check (rack.size == 2 && ! rack.contains (RackId::comp), "removing a unit");
    test::check (rackFromText ("nonsense,delay,delay").size == 1, "unknown and doubled names are left out");
    auto board = boardFromText (defaultBoard);
    test::check (board.size == 1 && board.contains (PedalId::drive) && BoardOrder::unpack (board.pack()) == board, "the board");
    test::check (BoardOrder::unpack (0).size == 0, "an empty board");
});

static test::Suite hosts ("parameters: hosts can set every one (no NaN, a text for every value)", []
{
    StGuitarProcessor p;
    juce::StringArray bad;
    for (auto* a : p.getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (a);
        if (r == nullptr) continue;
        const auto def = r->getDefaultValue();
        bool ok = std::isfinite (def) && def >= 0.0f && def <= 1.0f && r->getNumSteps() >= 2;
        for (float v : { 0.0f, 0.5f, 1.0f })
        {
            r->setValue (v);
            ok = ok && std::isfinite (r->getValue()) && r->getText (r->getValue(), 64).isNotEmpty();
            const auto shown = r->getText (r->getValue(), 64);
            ok = ok && r->getText (r->getValueForText (shown), 64) == shown;            // what it shows, typed, shows the same
        }
        r->setValue (def);
        if (! ok)
        {
            juce::String why;
            why << r->paramID << " (default " << def << ", steps " << r->getNumSteps();
            for (float v : { 0.0f, 0.5f, 1.0f })
            {
                r->setValue (v);
                const auto shown = r->getText (r->getValue(), 64);
                why << "; " << v << " -> " << r->getValue() << " \"" << shown << "\" -> \"" << r->getText (r->getValueForText (shown), 64) << "\"";
            }
            r->setValue (def);
            bad.add (why + ")");
        }
    }
    test::check (bad.isEmpty(), "parameters a host can't use: " + bad.joinIntoString (", "));
    const auto s = p.readSettings();
    test::check (s.amp.model == AmpModel::tight && s.cab.mics[0].cab == CabModel::modern4x12, "Tight on the one cab");
});
