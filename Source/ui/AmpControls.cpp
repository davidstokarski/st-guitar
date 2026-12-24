#include "AmpControls.h"

namespace stg
{

HotSpot::HotSpot (juce::RangedAudioParameter& p, juce::UndoManager* um, Kind k, const juce::String& tooltip)
    : ParameterControl (p, um), kind (k)
{
    setTooltip (tooltip);
    setMouseCursor (k == Kind::knob || k == Kind::slider ? juce::MouseCursor::UpDownLeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
    setPaintingIsUnclipped (true);
}

float HotSpot::displayed() const
{
    return toDisplay ? juce::jlimit (0.0f, 1.0f, toDisplay (plainValue())) : param.getValue();
}

void HotSpot::setTravel (float display)
{
    display = juce::jlimit (0.0f, 1.0f, display);
    setNormalisedDuringEdit (fromDisplay ? param.convertTo0to1 (fromDisplay (display)) : display);
}

/** select: takes its value, or does what stands in for that. */
void HotSpot::choose()
{
    if (onSelect) { onSelect(); return; }
    setNormalisedAsGesture (param.convertTo0to1 (selectValue));
    if (onChosen) onChosen();
}

HotSpot::Spoken HotSpot::spokenAs() const
{
    switch (kind)
    {
        case Kind::toggle: return Spoken::toggle;
        case Kind::select: return Spoken::radio;
        case Kind::menu:   return Spoken::menu;
        case Kind::knob:
        case Kind::slider: break;
    }
    return Spoken::knob;
}

void HotSpot::press()
{
    if (kind == Kind::select) choose();
    else if (kind == Kind::menu) { if (onMenu) onMenu(); }
    else ParameterControl::press();
}

bool HotSpot::isChosen() const
{
    return kind == Kind::select ? std::abs (plainValue() - selectValue) < 0.5f : ParameterControl::isChosen();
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
            choose();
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
    setTravel (position);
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
    switch (kind)
    {
        case Kind::knob:
        case Kind::slider: wheelTurns (e, w, 0.02f, 0.002f, false); break;
        case Kind::menu:
            if (! onStep) wheelSteps (e, w, -1);                    // up the list
            else if (const int by = wheelClicks (e, w); by != 0) onStep (by);
            break;
        case Kind::toggle:
        case Kind::select:
            break;
    }
}

} // namespace stg
