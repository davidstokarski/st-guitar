#include "AmpArt.h"
#include "../ui/Style.h"

namespace stg::art
{

void AmpArt::build (AmpModel m)
{
    model = m;
    head.clear();
    cab.clear();
    panel.clear();
    const auto c = style::ampColour (m);
    head.setColour (c);
    cab.setColour (style::cabColour (CabModel::modern4x12));
    body (head, roundedBox ({ 645.0f, 345.0f, 310.0f * 2.0f, 220.0f }, 14.0f));
    body (cab, roundedBox ({ 545.0f, 570.0f, 820.0f, 320.0f }, 14.0f));
}

juce::Rectangle<float> AmpArt::getBounds() const { return head.getBounds().getUnion (cab.getBounds()); }

void AmpArt::paint (juce::Graphics& g, const juce::AffineTransform& toView, const AmpParams&, float level)
{
    if (! (toView == mapping)) { mapping = toView; head.setTransform (toView); cab.setTransform (toView); }
    cab.paint (g, level);
    head.paint (g, level);
}

} // namespace stg::art
