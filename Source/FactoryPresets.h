#pragma once
#include <st_shell/st_shell.h>

namespace stg
{
/** Just the Amp (a new instance starts on it) first, then the others by their amp. Categories: Rhythm, Clean, Lead, and Ambient,
    whose sounds are meant to ring on. The board and the rack of a preset go in its CHAIN child (see PluginProcessor.h). The order
    is only the menu's: a session finds its preset by name. */
void registerFactoryPresets (st::PresetManager&);

/** Its child GAINS is in every state since Tight's Gain and the Reaper's Drive have the scales they have now. */
inline const juce::Identifier gainsType { "GAINS" };
void markGains (juce::ValueTree state);
/** Its child FLAT is in every state since the cabs carry their body and their top themselves, and the EQ starts flat. */
inline const juce::Identifier flatType { "FLAT" };
void markFlat (juce::ValueTree state);
inline const juce::StringArray factoryPresetNames {
    "Just the Amp", "Heavy Rhythm", "Tight Doubled", "Crunch Room", "Clean Space", "Lead Echo", "Dark Repeats", "Ribbon Edge", "Low Tuned", "Growl Wall", "Octave Below", "Treadle Lead",
    "Reaper Rhythm", "Reaper Wide", "Reaper Drop", "Ducked Lead",
    "Chime Jangle", "Slow Swirl", "Chime Pushed", "Chime Cloud",
    "Glass Clean", "Glass Chorus", "Glass Tremolo", "Surf Springs", "Glass Edge", "Glass Shimmer", "Swell Pad",
    "Storm Crunch", "Storm Lead", "Storm Swirl", "Storm Breaks", "Tape Slap", "Reverse Tide",
    "Ember Blues", "Ember Glow", "Smear Drift" };
}
