#include "RackArt.h"
#include "../ui/Style.h"

namespace stg::art
{

juce::Rectangle<float> RackArt::size (RackId) { return { 0.0f, 0.0f, 1100.0f, 170.0f }; }

void RackArt::build (RackId r)
{
    unit = r;
    art.clear();
    knobs.clear();
    art.setColour (style::rackColour (r));
    lineBox (art, size (r), 10.0f, false);
}

void RackArt::paint (juce::Graphics& g, const juce::AffineTransform& toView, bool on, float level)
{
    if (! (toView == mapping)) { mapping = toView; art.setTransform (toView); }
    art.paint (g, on ? level : 0.0f);
}

} // namespace stg::art
