#include "BarPanel.h"

namespace stg
{

BarPanel::BarPanel (juce::Rectangle<float> a, std::vector<Divider> d) : area (a), dividers (std::move (d)) { setVisible (false); place(); }

void BarPanel::setOpen (bool o)
{
    if (open == o) return;
    open = o;
    presence.setTarget (o ? 1.0f : 0.0f);
    openChanged();
}

void BarPanel::place()
{
    setBounds (area.toNearestInt().expanded (margin).translated (0, -juce::roundToInt ((1.0f - presence.current) * 9.0f)));
}

void BarPanel::tick (double dt)
{
    const bool eases = presence.tick (dt, 18.0f);
    if (eases || isVisible() != (presence.current > 0.001f))
    {
        setVisible (presence.current > 0.001f);
        setAlpha (presence.current);
        place();
    }
    if (isVisible()) tickContent (dt);
}

bool BarPanel::hitTest (int x, int y) { return getLocalBounds().reduced (margin).contains (x, y); }

void BarPanel::renderFrame (float scale)
{
    frameScale = scale;
    frame = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
    juce::Graphics g (frame);
    g.addTransform (juce::AffineTransform::scale (scale));
    const auto b = getLocalBounds().toFloat().reduced ((float) margin);
    st::paint::softShadow (g, b.translated (0.0f, 6.0f), 13.0f, 16.0f, 0.62f);
    g.setColour (style::hardwareBox());
    g.fillRoundedRectangle (b, 13.0f);
    g.setColour (style::rest (style::red()).withAlpha (0.55f));
    g.drawRoundedRectangle (b.reduced (0.5f), 12.5f, 1.0f);
    g.setColour (style::lines().withAlpha (0.1f));
    g.drawRoundedRectangle (b.reduced (3.0f), 10.0f, 0.7f);
    for (auto& d : dividers)
        st::paint::fadedLine (g, { b.getX() + 14.0f, b.getY() + d.y }, { b.getRight() - 14.0f, b.getY() + d.y }, style::lines().withAlpha (d.opacity), 0.7f, 0.1f);
}

void BarPanel::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (frame.isNull() || std::abs (scale - frameScale) > 0.01f) renderFrame (scale);
    g.setOpacity (1.0f);
    g.drawImage (frame, getLocalBounds().toFloat());
}

} // namespace stg
