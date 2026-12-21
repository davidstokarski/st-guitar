#include "PedalArt.h"
#include "../ui/Style.h"

namespace stg::art
{

juce::Rectangle<float> PedalArt::size (PedalId) { return { 0.0f, 0.0f, 190.0f, 320.0f }; }

void PedalArt::build (PedalId p)
{
    pedal = p;
    art.clear();
    knobs.clear();
    art.setColour (style::pedalColour (p));
    body (art, roundedBox (size (p), 16.0f));
}

void PedalArt::paint (juce::Graphics& g, const juce::AffineTransform& toView, bool on, float level)
{
    if (! (toView == mapping)) { mapping = toView; art.setTransform (toView); }
    art.paint (g, on ? level : 0.0f);
}

} // namespace stg::art
