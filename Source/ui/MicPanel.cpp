#include "MicPanel.h"

namespace stg
{

MicPanel::MicPanel (StGuitarProcessor& p, ViewState& v, int s) : proc (p), view (v), side (s)
{
    on.snap (proc.readMic (side).on ? 1.0f : 0.0f);
}

void MicPanel::tick (double dt)
{
    on.setTarget (proc.readMic (side).on ? 1.0f : 0.0f);
    if (on.tick (dt, 12.0f)) repaint();
}

void MicPanel::paint (juce::Graphics& g)
{
    const auto mic = proc.readMic (side);
    const auto c = style::sideColour (mic.cab, proc.hasImpulseResponse (side));
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (style::lines().interpolatedWith (c, 0.4f * on.current).withAlpha (0.25f + 0.35f * on.current));
    g.drawRoundedRectangle (r, 10.0f, 1.0f);
    g.setColour (style::textDim().withAlpha (0.4f + 0.6f * on.current));
    art::drawText (g, micName (mic.model), r.getCentreX(), r.getY() + 24.0f, art::font (12.0f), juce::Justification::horizontallyCentred);
}

} // namespace stg
