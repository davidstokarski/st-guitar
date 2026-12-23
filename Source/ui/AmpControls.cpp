#include "AmpControls.h"

namespace stg
{

HotSpot::HotSpot (juce::RangedAudioParameter& p, juce::UndoManager* um, Kind k, const juce::String& tooltip)
    : st::ParameterControl (p, um), kind (k)
{
    setTooltip (tooltip);
    setMouseCursor (k == Kind::knob || k == Kind::slider ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
    setPaintingIsUnclipped (true);
}

float HotSpot::displayed() const
{
    return toDisplay ? juce::jlimit (0.0f, 1.0f, toDisplay (plainValue())) : param.getValue();
}

void HotSpot::setDisplayed (float display, bool asGesture)
{
    display = juce::jlimit (0.0f, 1.0f, display);
    const float n = fromDisplay ? param.convertTo0to1 (fromDisplay (display)) : display;
    if (asGesture) setNormalisedAsGesture (n);
    else setNormalisedDuringEdit (n);
}

void HotSpot::setHitCircle (juce::Point<float> centre, float radius)
{
    hit = Hit::circle;
    hitArea = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);
}

void HotSpot::setHitBox (juce::Rectangle<float> r)
{
    hit = Hit::box;
    hitArea = r;
}

bool HotSpot::hitTest (int x, int y)
{
    bool clicks = true, childClicks = true;
    getInterceptsMouseClicks (clicks, childClicks);
    if (! clicks) return false;
    if (valueEntry.isOpen()) return true;
    const juce::Point<float> p ((float) x + 0.5f, (float) y + 0.5f);
    switch (hit)
    {
        case Hit::circle: return p.getDistanceFrom (hitArea.getCentre()) <= hitArea.getWidth() * 0.5f;
        case Hit::box:    return hitArea.contains (p);
        case Hit::all:    break;
    }
    return true;
}

void HotSpot::mouseDown (const juce::MouseEvent& e)
{
    dragging = false;
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); if (onChosen) onChosen(); return; }
    switch (kind)
    {
        case Kind::knob:
        case Kind::slider:
            dragging = true;
            position = displayed();
            last = e.position;
            beginEdit();
            break;
        case Kind::toggle:
            setNormalisedAsGesture (normValue > 0.5f ? 0.0f : 1.0f);
            break;
        case Kind::select:
            if (onSelect) { onSelect(); break; }
            setNormalisedAsGesture (param.convertTo0to1 (selectValue));
            if (onChosen) onChosen();
            break;
        case Kind::menu:
            if (onMenu) onMenu();
            break;
    }
}

void HotSpot::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const auto d = e.position - last;
    last = e.position;
    float move = kind == Kind::slider ? d.x / juce::jmax (40.0f, travel) - d.y / 400.0f
                                      : (d.x - d.y) / juce::jmax (40.0f, travel);
    if (e.mods.isShiftDown()) move /= 8.0f;
    position = juce::jlimit (0.0f, 1.0f, position + move);
    setDisplayed (position, false);
}

void HotSpot::mouseUp (const juce::MouseEvent& e)
{
    if (dragging) endEdit();
    dragging = false;
    if (onHover && ! isMouseOver (true) && ! contains (e.position)) onHover (false);
}

void HotSpot::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown()) return;
    if (kind == Kind::knob || kind == Kind::slider)
    {
        endEdit();
        dragging = false;
        openValueEntry (entryArea.isEmpty() ? getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth(), 72), 22) : entryArea);
    }
}

void HotSpot::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float delta = (std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (juce::approximatelyEqual (delta, 0.0f)) return;
    switch (kind)
    {
        case Kind::knob:
        case Kind::slider:
            setDisplayed (displayed() + (delta > 0 ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.002f : 0.02f), true);
            break;
        case Kind::menu:
        {
            const int n = param.getNumSteps();
            if (n < 2 || n > 1000) break;
            const int now = juce::roundToInt (normValue * (float) (n - 1));
            const int next = juce::jlimit (0, n - 1, now + (delta > 0 ? -1 : 1));
            if (next != now) setNormalisedAsGesture ((float) next / (float) (n - 1));
            break;
        }
        case Kind::toggle:
        case Kind::select:
            break;
    }
}

} // namespace stg
