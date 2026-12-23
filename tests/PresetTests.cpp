#include "Harness.h"
#include <FactoryPresets.h>

using namespace stg;

static test::Suite load ("presets: the factory presets load", []
{
    auto p = test::prepared();
    test::check (p->presets.getCurrentName() == "Heavy Rhythm", "a new instance plays Heavy Rhythm: " + p->presets.getCurrentName());
    test::check (test::get (*p, ids::mic (1, "phase")) < 0.5f, "with both mics the same way round");
    juce::StringArray found;
    for (auto& preset : p->presets.getPresets()) found.add (preset.name);
    for (auto& n : factoryPresetNames) test::check (found.contains (n), "factory preset " + n);

    test::set (*p, ids::oversampling, 2.0f);
    for (int i = 0; i < (int) p->presets.getPresets().size(); ++i)
    {
        const auto name = p->presets.getPresets()[(size_t) i].name;
        if (! factoryPresetNames.contains (name)) continue;
        p->setImpulseResponse (0, "Left over", 48000.0, std::vector<float> (64, 0.1f));
        test::check (p->presets.loadPreset (i), "loads " + name);
        test::check (p->presets.getCurrentName() == name, "is called " + name);
        test::check (p->getRack().size == 3 && (name == "Growl Wall" ? p->getBoard().contains (PedalId::growl) : name.startsWith ("Ember") ? p->getBoard().contains (PedalId::soft) : p->getBoard().contains (PedalId::drive)), name + ": board " + toText (p->getBoard()) + ", rack " + toText (p->getRack()));
        for (int k = 0; k < p->getBoard().size; ++k)
            test::check (k == 0 || pedalRank (p->getBoard().slots[(size_t) k - 1]) < pedalRank (p->getBoard().slots[(size_t) k]), name + ": its pedals stand where they belong");
        test::check (! p->hasImpulseResponse (0), name + " leaves no impulse response behind");
        test::check (juce::roundToInt (test::get (*p, ids::oversampling)) == 2, name + " keeps the oversampling");
        test::runGuitar (*p, 20);
    }
    const int lead = factoryPresetNames.indexOf ("Lead Echo");
    for (int i = 0; i < (int) p->presets.getPresets().size(); ++i)
        if (p->presets.getPresets()[(size_t) i].name == factoryPresetNames[lead]) p->presets.loadPreset (i);
    test::check (toText (p->getRack()) == "comp,reverb,delay", "Lead Echo's rack: " + toText (p->getRack()));
});
