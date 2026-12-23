#include "Shelf.h"

namespace stg
{

Shelf::Shelf (Layout l, std::function<void (juce::Graphics&)> b) : layout (l), behind (std::move (b))
{
    addChildComponent (bar);
}

void Shelf::setReach (float r)
{
    reach = juce::jmax (0.0f, r);
    position.setTarget (juce::jlimit (0.0f, reach, position.target));
    barShown.setTarget (reach > 0.0f ? 1.0f : 0.0f);
    bar.repaint();
}

void Shelf::goTo (float p, bool animate)
{
    position.setTarget (juce::jlimit (0.0f, reach, p));
    if (! animate) position.snap (position.target);
}

void Shelf::reveal (float from, float to)
{
    const float start = (float) (layout.window.getStart() + ramp), end = (float) (layout.window.getEnd() - ramp);
    float p = position.target;
    if (to - p > end) p = to - end;
    if (from - p < start) p = from - start;
    goTo (p, true);
}

void Shelf::pull (float at, double dt)
{
    constexpr float zone = 70.0f, speed = 620.0f;
    const float before = (float) layout.window.getStart() + zone - at, after = at - ((float) layout.window.getEnd() - zone);
    const float amount = after > 0.0f ? juce::jmin (1.0f, after / zone) : before > 0.0f ? -juce::jmin (1.0f, before / zone) : 0.0f;
    if (! juce::exactlyEqual (amount, 0.0f)) goTo (position.current + amount * speed * (float) dt, false);
}

bool Shelf::tick (double dt)
{
    sinceWheel += dt;
    if (barShown.tick (dt, 14.0f) || bar.isVisible() != (barShown.current > 0.001f))
    {
        bar.setVisible (barShown.current > 0.001f);
        bar.setAlpha (barShown.current);
    }
    if (! juce::exactlyEqual (position.current, position.target))
    {
        position.tick (dt, 14.0f);
        if (std::abs (position.current - position.target) < 0.3f) position.snap (position.target);
    }
    if (juce::exactlyEqual (position.current, last)) return false;
    last = position.current;
    repaint();
    return true;
}

void Shelf::scrollBy (const juce::MouseWheelDetails& w)
{
    if (reach <= 0.0f) return;
    const float d = layout.axis == Axis::down || std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : w.deltaX;
    if (juce::exactlyEqual (d, 0.0f)) return;
    sinceWheel = 0.0;
    // a trackpad is followed exactly, a wheel's steps glide
    goTo ((w.isSmooth ? position.current : position.target) - d * 224.0f, ! w.isSmooth);
}

bool Shelf::takesWheel (const juce::MouseWheelDetails& w)
{
    const bool along = layout.axis == Axis::across && std::abs (w.deltaX) > std::abs (w.deltaY);
    if (reach <= 0.0f || ! (along || sinceWheel < 0.3)) return false;
    scrollBy (w);
    return true;
}

bool Shelf::hitTest (int x, int y)
{
    if (reach <= 0.0f || (bar.isVisible() && bar.getBounds().contains (x, y))) return true;
    return layout.window.contains (layout.axis == Axis::across ? x : y);           // not what is hidden beyond it
}

//==============================================================================
juce::Rectangle<int> Shelf::endArea (int end) const
{
    const bool across = layout.axis == Axis::across;
    const int size = across ? getWidth() : getHeight();
    const auto along = end == 0 ? juce::Range<int> (0, layout.window.getStart() + ramp) : juce::Range<int> (layout.window.getEnd() - ramp, size);
    const auto& band = layout.band;
    return across ? juce::Rectangle<int> (along.getStart(), band.getStart(), along.getLength(), band.getLength())
                  : juce::Rectangle<int> (band.getStart(), along.getStart(), band.getLength(), along.getLength());
}

void Shelf::renderEnds (float scale)
{
    endScale = scale;
    const bool across = layout.axis == Axis::across;
    for (int end = 0; end < 2; ++end)
    {
        const auto area = endArea (end);
        auto& image = ends[(size_t) end];
        image = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) area.getWidth() * scale)),
                             juce::jmax (1, juce::roundToInt ((float) area.getHeight() * scale)), true, juce::SoftwareImageType());
        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::translation ((float) -area.getX(), (float) -area.getY()).scaled (scale));
            behind (g);
        }
        // premultiplied: every channel times how solid it is there
        const juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
        const float length = (float) (across ? data.width : data.height), clear = (float) ramp * scale;
        for (int y = 0; y < data.height; ++y)
        {
            auto* line = data.getLinePointer (y);
            for (int x = 0; x < data.width; ++x)
            {
                const float at = (float) (across ? x : y) + 0.5f, inward = end == 0 ? length - at : at;
                const float t = juce::jlimit (0.0f, 1.0f, inward / clear);
                if (t >= 1.0f) continue;
                const int k = juce::roundToInt (t * t * (3.0f - 2.0f * t) * 256.0f);
                for (int c = 0; c < data.pixelStride; ++c)
                {
                    auto& v = line[x * data.pixelStride + c];
                    v = (juce::uint8) ((v * k) >> 8);
                }
            }
        }
    }
}

void Shelf::paintOverChildren (juce::Graphics& g)
{
    const float hidden[] = { position.current, reach - position.current };
    if (hidden[0] <= 0.0f && hidden[1] <= 0.0f) return;
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (ends[0].isNull() || std::abs (scale - endScale) > 0.001f) renderEnds (scale);
    for (int end = 0; end < 2; ++end)
    {
        if (hidden[end] <= 0.0f) continue;
        g.setOpacity (juce::jmin (1.0f, hidden[end] / (float) ramp));
        const auto at = endArea (end).getPosition().toFloat();
        g.drawImageTransformed (ends[(size_t) end], juce::AffineTransform::scale (1.0f / scale).translated (at.x, at.y));
    }
}

//==============================================================================
juce::Rectangle<float> Shelf::Bar::thumb() const
{
    const auto b = getLocalBounds().toFloat();
    const bool across = shelf.layout.axis == Axis::across;
    const float length = across ? b.getWidth() : b.getHeight(), window = (float) shelf.layout.window.getLength();
    const float size = juce::jmax (24.0f, length * window / (window + shelf.reach));
    const float start = shelf.reach > 0.0f ? (length - size) * juce::jlimit (0.0f, 1.0f, shelf.position.current / shelf.reach) : 0.0f;
    return across ? b.withX (start).withWidth (size) : b.withY (start).withHeight (size);
}

void Shelf::Bar::paint (juce::Graphics& g)
{
    // thin, in the middle of an area that is easy to hit
    auto thin = [this] (juce::Rectangle<float> r) { return shelf.layout.axis == Axis::across ? r.withSizeKeepingCentre (r.getWidth(), 3.0f) : r.withSizeKeepingCentre (3.0f, r.getHeight()); };
    g.setColour (style::lines().withAlpha (0.1f));
    g.fillRoundedRectangle (thin (getLocalBounds().toFloat()), 1.5f);
    g.setColour (style::lines().withAlpha (isMouseOverOrDragging() ? 0.7f : 0.42f));
    g.fillRoundedRectangle (thin (thumb()), 1.5f);
}

void Shelf::Bar::mouseDown (const juce::MouseEvent& e)
{
    const auto t = thumb();
    const float at = along (e.position), from = along (t.getTopLeft()), to = along (t.getBottomRight());
    grab = at >= from && at <= to ? at - from : 0.5f * (to - from);
    mouseDrag (e);
}

void Shelf::Bar::mouseDrag (const juce::MouseEvent& e)
{
    const auto t = thumb();
    const float size = along (t.getBottomRight()) - along (t.getTopLeft()), room = along (getLocalBounds().toFloat().getBottomRight()) - size;
    if (room > 0.0f) shelf.goTo ((along (e.position) - grab) / room * shelf.reach, false);
}

} // namespace stg
