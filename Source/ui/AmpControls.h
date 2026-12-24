#pragma once
#include "ParameterControl.h"
#include "ViewBase.h"

namespace stg
{

/** A control whose looks are part of its view's line art (a knob on the amp, a switch, a slider on a mic panel): this is
    where it is hit and what the family's gestures do there. It paints nothing itself but the field a value is typed in;
    after every change it calls onChange, and the view rebuilds what shows the value.

    - knob:   drag up or right (Shift = fine), the wheel nudges, double-click types a value, Cmd-click (Ctrl on Windows) or
              Alt-click resets, right-click gives the parameter's menu.
    - slider: the same, dragged sideways.
    - toggle: a click turns it over (and the same resets and menu).
    - select: a click chooses `selectValue` (one of the amp's two inputs).
    - menu:   a click calls onMenu (the view shows its menu with st::showMenu); the wheel steps through the choices. */
class HotSpot : public ParameterControl
{
public:
    enum class Kind { knob, slider, toggle, select, menu };
    HotSpot (juce::RangedAudioParameter&, juce::UndoManager*, Kind, const juce::String& tooltip);

    /** Where the drawing shows a plain value along its scale (0..1), and back. Default: the parameter's own normalised value. */
    std::function<float (float plain)> toDisplay;
    std::function<float (float display)> fromDisplay;
    /** The value as the drawing shows it (0..1). */
    float displayed() const;
    float plainValue() const { return param.convertFrom0to1 (param.getValue()); }
    juce::String valueText() const { return param.getText (param.getValue(), 64); }

    std::function<void()> onChange, onMenu;
    /** menu: what is chosen now stands in for the parameter (a file). What the wheel does then (+1 = up the list, -1 = down),
        and what a screen reader reads. */
    std::function<void (int)> onStep;
    juce::String standIn;
    /** select: after a click has chosen its value; what is set here belongs to the same undo step. */
    std::function<void()> onChosen;
    /** select: what a click does instead of choosing `selectValue`. */
    std::function<void()> onSelect;
    /** Hovering and dragging, for the view's feedback. */
    std::function<void (bool)> onHover;
    float selectValue = 0.0f;
    /** Pixels of drag across the whole range. */
    float travel = 200.0f;
    /** Where the field for a typed value opens (local coordinates). */
    juce::Rectangle<int> entryArea;

    /** What is hit (local coordinates): a circle, a box, or (default) everything. */
    void setHitCircle (juce::Point<float> centre, float radius);
    void setHitBox (juce::Rectangle<float>);
    Kind getKind() const noexcept { return kind; }
    bool isDragging() const noexcept { return dragging; }

    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override {}
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { if (onHover) onHover (true); }
    void mouseExit (const juce::MouseEvent&) override { if (! dragging && onHover) onHover (false); }

private:
    const Kind kind;
    bool dragging = false;
    float position = 0.0f;
    juce::Point<float> last;
    enum class Hit { all, circle, box } hit = Hit::all;
    juce::Rectangle<float> hitArea;
    void valueChanged() override { if (onChange) onChange(); }
    float getTravel() const override { return displayed(); }
    void setTravel (float display) override;
    void choose();
    Spoken spokenAs() const override;
    void press() override;
    bool isChosen() const override;
    juce::String spokenValue() const override { return standIn.isNotEmpty() ? standIn : ParameterControl::spokenValue(); }
    bool canBeSet() const override { return standIn.isEmpty(); }
};

} // namespace stg
