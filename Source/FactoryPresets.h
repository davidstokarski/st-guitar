#pragma once
#include <st_shell/st_shell.h>

namespace stg
{
/** Heavy Rhythm (the approved pictures) first, then the others of our own. The board and the rack of a preset go in its
    CHAIN child (see PluginProcessor.h); presets without one play the default board and rack. */
void registerFactoryPresets (st::PresetManager&);
inline const juce::StringArray factoryPresetNames { "Heavy Rhythm", "Tight Doubled", "Crunch Room", "Clean Space", "Lead Echo", "Ribbon Edge",
                                                   "Low Tuned", "Growl Wall", "Octave Below", "Treadle Lead", "Reaper Rhythm", "Reaper Drop",
                                                   "Chime Jangle", "Chime Pushed", "Glass Clean", "Glass Tremolo", "Glass Edge", "Storm Crunch", "Storm Lead", "Storm Breaks", "Ember Blues", "Ember Glow" };
}
