#pragma once
#include "../art/Kit.h"
#include "../dsp/Settings.h"

namespace stg::art
{

/** The microphones drawn in lines, as the pictures draw them on the cab (`shape` in docs/design/mockup/ag/d.mjs; the Dynamic 421
    is our own): about 84 units tall in the drawing's own units, centred on x = 0, the capsule at the top, the plug at y = 42.

    `centre` is where the drawing's (0, 0) goes (art units), `degrees` turns it clockwise, `scale` sizes it. Outlines are 1.7
    art units wide (times `lineScale`), the fine lines inside 1 drawing unit. Everything goes over the rest of the LineArt
    (`top` strokes) in `colour`. */
void micDrawing (LineArt&, MicModel, juce::Point<float> centre, float degrees, float scale, juce::Colour, float lineScale = 1.0f);

/** Where the capsule is on the drawing (its y, in the drawing's units): the point a mic aims at. */
constexpr float micCapsuleY = -33.0f;

/** The drawing's outline (art units), for hit testing. */
juce::Path micSilhouette (MicModel, juce::Point<float> centre, float degrees, float scale);

} // namespace stg::art
