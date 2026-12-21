#pragma once
#include "../art/Kit.h"
#include "../dsp/Settings.h"

namespace stg::art
{

/** The amp's drawing (picture 1B): the head on its cab, contour fields in the grille and the cab, the control panel with its
    knobs, inputs, toggles and switches. Built once per model (in the pictures' units, origin at the frame's top left), then
    painted every frame with the amp's level; the moving things (knob pointers, lit ticks, lamps) live in small LineArts per
    control, rebuilt only when their value changes.

    Stub of the foundation: draws the head's and the cab's outlines. Branch build/amp-view draws the rest. */
class AmpArt
{
public:
    /** A control drawn on the panel: where it is (pictures' units) and what it sets. */
    struct Control
    {
        enum class Kind { knob, toggle, jack, lamp, rocker } kind = Kind::knob;
        juce::String paramId;            // empty for the lamps
        juce::Point<float> centre;
        float radius = 18.0f;
        juce::String caption;
    };

    /** (Re)builds the static drawing for a model. */
    void build (AmpModel);
    AmpModel getModel() const noexcept { return model; }
    const std::vector<Control>& controls() const noexcept { return panel; }
    /** Everything the amp covers (pictures' units). */
    juce::Rectangle<float> getBounds() const;

    /** `toView` maps the pictures' units to the component; `level` 0..1 is the amp's glow. */
    void paint (juce::Graphics&, const juce::AffineTransform& toView, const AmpParams&, float level);

private:
    AmpModel model = AmpModel::tight;
    LineArt head, cab;
    std::vector<Control> panel;
    juce::AffineTransform mapping;
};

} // namespace stg::art
