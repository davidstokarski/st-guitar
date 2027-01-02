#pragma once
#include <st_shell/st_shell.h>

namespace stg
{

/** Opens a field to type in over `area` and returns it, its text in the middle; `apply` is called with another text than `shown` only. */
juce::TextEditor* openField (juce::Component& owner, st::ValueEntry&, juce::Rectangle<int> area, const juce::String& shown, std::function<void (const juce::String&)> apply);

/** The shell's control of a parameter, and what this plug-in's own drawn controls all share on top of it:

    - how it feels is the family's (st_shell's ui/Gestures.h): the speed of a drag, Shift, what a notch of the wheel is worth;
    - the wheel and the trackpad: a whole turn or swipe is one edit for the host and one undo step;
    - a typed value changes something only when it can be read and is another one, and a click elsewhere takes it;
    - the name, the value and the ways to change it for a screen reader.

    Its editing functions stand in for the shell's, which know nothing of a turn or a field that is still open: every edit
    finishes those first, so that each stays a step of its own. */
class ParameterControl : public st::ParameterControl, private juce::Timer
{
public:
    ParameterControl (juce::RangedAudioParameter&, juce::UndoManager* = nullptr);
    ~ParameterControl() override;

    /** Takes over what is still going on here: the turn of the wheel ends, the field a value is typed in is read and closes.
        A turn also ends by itself a moment after its last move. */
    void finish();
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    /** The wheel is turning it; its field for a typed value is open. */
    bool isTurning() const noexcept { return turning; }
    bool isTyping() const noexcept { return valueEntry.isOpen(); }
    /** Which turn of the wheel this is, for what is set by wheelClicks: all of one turn belongs to one undo step. */
    int getTurn() const noexcept { return turn; }

protected:
    void beginEdit();
    void setNormalisedAsGesture (float);
    /** Cmd-click, Alt-click and the menu's "Reset to default". */
    void resetToDefault() override { setNormalisedAsGesture (getResetValue != nullptr ? param.convertTo0to1 (getResetValue()) : param.getDefaultValue()); }
    void openValueEntry (juce::Rectangle<int> area);
    /** A field for something else than the parameter's value; `apply` is called with another text than `shown` only. */
    void openField (st::ValueEntry&, juce::Rectangle<int> area, const juce::String& shown, std::function<void (const juce::String&)> apply);
    /** What the field stands in: this control, or something round it that doesn't cut it off. */
    virtual juce::Component& fieldHost() { return *this; }

    // ---- a drag that turns the parameter as one edit; the pointer is hidden and comes back
    st::ValueDrag drag;
    void beginDrag (const juce::MouseEvent&, st::ValueDrag::Axis = st::ValueDrag::Axis::vertical);
    void moveDrag (const juce::MouseEvent& e) { if (drag.isActive()) setNormalisedDuringEdit (drag.move (e)); }
    void endDrag (const juce::MouseEvent&);

    // ---- the wheel: a control's mouseWheelMove calls the one that suits it
    /** A knob or a slider. */
    void wheelTurns (const juce::MouseEvent&, const juce::MouseWheelDetails&);
    /** A list: `up` is what up does, +1 for the next entry, -1 for the one before. */
    void wheelSteps (const juce::MouseEvent&, const juce::MouseWheelDetails&, int up = 1);
    /** Something else than the parameter, in steps: + up, - down, 0 for none. */
    int wheelClicks (const juce::MouseEvent&, const juce::MouseWheelDetails&);
    /** A switch: up is on, down is off. */
    void wheelFlips (const juce::MouseEvent&, const juce::MouseWheelDetails&);

    /** What a turn turns, and its edit, for a control with a second parameter. */
    virtual juce::RangedAudioParameter& turnedParameter() { return param; }
    virtual void beginTurn() { beginEdit(); }
    virtual void turnTo (float normalised) { setNormalisedDuringEdit (normalised); }
    virtual void endTurn() { endEdit(); }

    // ---- for a screen reader
    /** Where it stands along its travel as it is drawn (0..1), and moving it there within an edit: the parameter's own scale
        unless the drawing bends it. */
    virtual float getTravel() const { return normValue; }
    virtual void setTravel (float t) { setNormalisedDuringEdit (t); }
    enum class Spoken { knob, toggle, radio, menu };
    /** What it is: a switch when its parameter is one, else a knob. */
    virtual Spoken spokenAs() const;
    /** What a press opens besides: nothing, a menu, or a panel, which is closed or open now. */
    enum class Opens { nothing, menu, closedPanel, openPanel };
    virtual Opens opens() const { return Opens::nothing; }
    /** What pressing a switch, a radio button, a menu or something that opens does. */
    virtual void press() { setNormalisedAsGesture (normValue >= 0.5f ? 0.0f : 1.0f); }
    virtual bool isChosen() const { return normValue >= 0.5f; }
    /** What its value reads. */
    virtual juce::String spokenValue() const { return param.getCurrentValueAsText(); }
    virtual bool canBeSet() const { return true; }

private:
    class Handler;
    struct Unfinished;
    static Unfinished& unfinished();
    juce::Component::SafePointer<juce::TextEditor> field;       // the one that was opened last
    bool turning = false;
    int turn = 0;
    float turned = 0.0f;                        // where the turn has got to: small moves add up between the parameter's steps
    float ownStep() const;
    void keepTurning();
    void timerCallback() override { finish(); }
};

} // namespace stg
