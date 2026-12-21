#pragma once
#include "Layers.h"

/** The parts the hardware of ST Guitar is drawn from, added to a LineArt in art units (the pictures' own numbers: see
    kMockupUnit). Ports of `kit` in mockup/gtr/ui10.mjs and `hwKit` in mockup/gtr/hw.mjs; the same numbers give the same
    drawing. Lines go in grey (and the part's colour), lit things in the lit layer, text last. */
namespace stg::art
{

/** Angle of a knob's value (degrees clockwise from straight up): -135 .. 135. */
inline float knobAngle (float value) noexcept { return -135.0f + 270.0f * value; }
/** The point at `radius` and `degrees` (clockwise from up) round a centre. */
inline juce::Point<float> polar (float cx, float cy, float radius, float degrees) noexcept
{
    const float a = juce::degreesToRadians (degrees);
    return { cx + radius * std::sin (a), cy - radius * std::cos (a) };
}
/** An arc from a0 to a1 degrees (clockwise from up). */
juce::Path arc (float cx, float cy, float radius, float a0, float a1);
/** A rounded rectangle (rr). */
juce::Path roundedBox (juce::Rectangle<float>, float radius);
juce::Path segment (float x0, float y0, float x1, float y1);
juce::Path circle (float cx, float cy, float radius);
juce::Path hexagon (float cx, float cy, float radius);

/** A knob as on the amp: its scale on the plate (lit up to the value; from the middle when bipolar), the knob standing out
    with its ribbed side, rings on its face, the pointer. Returns the bottom of the knob (where its value text goes below). */
float ampKnob (LineArt&, float x, float y, float r, float value, bool bipolar = false, bool dim = false);
/** A lamp: bezel, faceted jewel, and its light when on (`level` brightens it). */
void led (LineArt&, float x, float y, bool on, float r = 6.0f, float level = 0.7f);
/** A small bat toggle: nut, lever, ball (lever up when on). */
void miniToggle (LineArt&, float x, float y, bool on);
/** A jack: nut and socket. */
void jack (LineArt&, float x, float y, float r = 8.0f);
void screw (LineArt&, float x, float y, float r = 4.5f);
/** Grip dots: what you drag by. */
void grip (LineArt&, float x, float y, int columns = 2, int rows = 3);
/** An outline with the amp's soft glow round it, filled dark. */
void body (LineArt&, const juce::Path&);
/** A box drawn like the amp's edges: a line, a fainter one inside, a little glow; lit when it is on. */
void lineBox (LineArt&, juce::Rectangle<float>, float radius, bool lit);
/** A filled slider in the same lines: the box, filled up to `fraction` with a lit line along its foot; empty reads "Off". */
void lineSlider (LineArt&, juce::Rectangle<float>, float fraction, const juce::String& value, const juce::String& unit);
/** Engraved lettering (upper case, spaced): captions under knobs. `ink` from style::ink (part colour, level). */
void caption (LineArt&, float x, float baseline, const juce::String&, juce::Colour ink, float size = 10.5f,
              juce::Justification = juce::Justification::horizontallyCentred, float tracking = 0.14f);
/** A value with its unit in grey after it: "−3.0 dB". */
void valueText (LineArt&, float x, float baseline, const juce::String& value, const juce::String& unit, float size = 15.0f,
                juce::Justification = juce::Justification::horizontallyCentred);
/** A divider across (or down) that fades at both ends. */
void fadingLine (LineArt&, float x0, float x1, float y, float opacity = 0.16f);
void fadingLineDown (LineArt&, float x, float y0, float y1, float opacity = 0.4f);
/** Faint contour lines inside a shape, from just inside its edge in to its features (melted with k = 14), each line at
    o0 - o1 x its level. */
void field (LineArt&, juce::Rectangle<float> box, const Field& inside, const std::vector<Feature>&, int count = 8,
            float o0 = 0.26f, float o1 = 0.14f, float step = 2.0f);

} // namespace stg::art
