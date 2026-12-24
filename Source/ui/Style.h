#pragma once
#include "../dsp/Settings.h"

/** ST Guitar's colours and the few backgrounds every view shares. The only place with colour values: everything else asks
    for a colour by what it is for. */
namespace stg::style
{

/** The family's graphite in the silk style, with the bar's red as the accent. Called once from the processor constructor. */
void applyTheme();

// ---- by what they are for
/** The thin lines all hardware is drawn in (each line with its own opacity). */
juce::Colour lines();
/** The Tight amp, the 4x12 Modern cab, the EQ, the notch and the global controls. */
juce::Colour red();
juce::Colour reaperColour();         // the Reaper amp and cab: a dark green
juce::Colour chimeColour();          // the Chime amp and cab: copper
juce::Colour glassColour();          // the Glass amp and cab: ice
juce::Colour britColour();           // the Storm head and its cab: electric violet
juce::Colour driveColour();          // the Drive pedal
juce::Colour growlColour();
juce::Colour chugColour();
juce::Colour transposeColour();
juce::Colour thickenColour();
juce::Colour bendColour();
juce::Colour squeezeColour();
juce::Colour emberColour();
juce::Colour swirlColour();          // the Swirl pedal (a phaser)
juce::Colour compColour();           // the Compressor
juce::Colour delayColour();          // the Delay
juce::Colour reverbColour();         // the Reverb
juce::Colour chorusColour();         // the Chorus
juce::Colour inTune();               // the tuner, when the string is
juce::Colour inTarget();             // the input meter's target zone, when the playing is in it
juce::Colour clipped();              // the meters' clip light
/** The pedal board, the rack rails, a side that is off, an impulse-response cab: lines only, no glow. */
juce::Colour grey();

juce::Colour ampColour (AmpModel);
/** What a head is covered in, under its lines. */
juce::Colour ampFace (AmpModel);
juce::Colour cabColour (CabModel);
/** What a cab is covered in, under its lines. */
juce::Colour cabFace (CabModel);
juce::Colour pedalColour (PedalId);
juce::Colour rackColour (RackId);
juce::Colour partColour (Part);
/** The colour of a mic side's cab: its cab's, or grey for an impulse response from a file. */
juce::Colour sideColour (CabModel, bool impulseResponse);

/** A colour mixed toward white: lit things (on, the value, the chosen one). */
juce::Colour hot (juce::Colour, float amount);
/** The thin lines of a part at rest: a very low tint of its own colour, which grows into the full colour with its level.
    What has no colour of its own (grey(): the board, the rails, a side that is off) keeps plain lines(). */
juce::Colour rest (juce::Colour part);
/** Ink of engraved captions: tinted a little at rest, and a little more as the part glows. */
juce::Colour ink (juce::Colour part, float level);
constexpr float inkGrowth = 0.24f;   // how much of the part's colour the ink takes on, from rest to full level

// ---- text
juce::Colour text();                 // values
juce::Colour textDim();              // labels
juce::Colour textFaint();            // units, the footer's quiet text
juce::Colour textFooter();           // Bypass, Tuner
juce::Colour white();                // marks, the knob's dot of a switch

// ---- surfaces
juce::Colour well();                 // the dark inside of sliders and slots
juce::Colour notchTop();
juce::Colour notchBottom();
juce::Colour meterTop();             // the meters' fill, top and bottom
juce::Colour meterBottom();
juce::Colour switchOffKnob();
juce::Colour hardwareFace();         // inside drawn hardware: knob faces, bodies, panels
juce::Colour hardwareBox();          // inside line boxes (menus, buttons, sliders)
juce::Colour pointer();              // the pointer of a knob
juce::Colour shadow();               // shadows under knobs
juce::Colour offVeil();              // laid over a view whose section is off (the notch's double-click)

/** The window behind everything: graphite, lighter under the header, near-black towards the footer. */
void paintBackdrop (juce::Graphics&, juce::Rectangle<float> area);
/** The header's strip (the shell draws its contents). */
void paintHeader (juce::Graphics&, juce::Rectangle<float> area);
/** The footer: flat, with a hairline on top. */
void paintTray (juce::Graphics&, juce::Rectangle<float> area);

} // namespace stg::style
