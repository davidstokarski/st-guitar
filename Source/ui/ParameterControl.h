#pragma once
#include "Wheel.h"

namespace stg
{

/** Opens a field to type in over `area` and returns it, its text in the middle; `apply` is called with another text than `shown` only. */
juce::TextEditor* openField (juce::Component& owner, st::ValueEntry&, juce::Rectangle<int> area, const juce::String& shown, std::function<void (const juce::String&)> apply);

/** The shell's control of a parameter, and what this plug-in's own drawn controls all share on top of it:

    - the wheel and the trackpad (Wheel.h): a whole turn or swipe is one edit for the host and one undo step;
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
    void resetToDefault() { setNormalisedAsGesture (param.getDefaultValue()); }
    void openValueEntry (juce::Rectangle<int> area);
    /** A field for something else than the parameter's value; `apply` is called with another text than `shown` only. */
    void openField (st::ValueEntry&, juce::Rectangle<int> area, const juce::String& shown, std::function<void (const juce::String&)> apply);
    /** What the field stands in: this control, or something round it that doesn't cut it off. */
    virtual juce::Component& fieldHost() { return *this; }

    // ---- the wheel: a control's mouseWheelMove calls the one that suits it
    /** A knob or a slider. How far a notch goes (of the whole travel), and with Shift; `spins`: further when it is turned fast.
        A parameter with steps of its own goes at least one of them. */
    void wheelTurns (const juce::MouseEvent&, const juce::MouseWheelDetails&, float notch = 0.02f, float fineNotch = 0.002f, bool spins = true);
    /** A list: `up` is what up does, +1 for the next entry, -1 for the one before. */
    void wheelSteps (const juce::MouseEvent&, const juce::MouseWheelDetails&, int up = 1);
    /** Something else than the parameter, in steps: +1 for each one up, -1 down, 0 for none. */
    int wheelClicks (const juce::MouseEvent&, const juce::MouseWheelDetails&);
    /** A switch: up is on, down is off. */
    void wheelFlips (const juce::MouseEvent&, const juce::MouseWheelDetails&);

    /** Where it stands along its travel as it is drawn (0..1) and moving it there within an edit, for the wheel and for a
        screen reader: the parameter's own scale unless the drawing bends it. */
    virtual float getTravel() const { return normValue; }
    virtual void setTravel (float t) { setNormalisedDuringEdit (t); }
    /** The edit of a turn, for a control with a second parameter. */
    virtual void beginTurn() { beginEdit(); }
    virtual void endTurn() { endEdit(); }

    // ---- for a screen reader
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
    Wheel wheel;
    bool turning = false;
    int turn = 0;
    float turned = 0.0f, leftAt = 0.0f;         // where the turn has got to, and what the parameter made of that
    float ownStep() const;
    void keepTurning();
    void timerCallback() override { finish(); }
};

} // namespace stg
