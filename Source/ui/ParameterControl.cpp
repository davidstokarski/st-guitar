#include "ParameterControl.h"

namespace stg
{

/** The one control whose field is open or that the wheel is turning, watched for a click anywhere else. */
struct ParameterControl::Unfinished : public juce::MouseListener
{
    ParameterControl* control = nullptr;

    void set (ParameterControl* c)
    {
        if (c == control) return;
        finish();
        control = c;
        if (c != nullptr) juce::Desktop::getInstance().addGlobalMouseListener (this);
    }
    void finish()
    {
        if (auto* c = std::exchange (control, nullptr))
        {
            juce::Desktop::getInstance().removeGlobalMouseListener (this);
            c->finish();
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto* c = e.eventComponent; c != nullptr && c != control; c = c->getParentComponent())
            if (c == control->field.getComponent()) return;                 // into the field itself
        finish();
    }
};

ParameterControl::Unfinished& ParameterControl::unfinished()
{
    static Unfinished u;
    return u;
}

//==============================================================================
ParameterControl::ParameterControl (juce::RangedAudioParameter& p, juce::UndoManager* um) : st::ParameterControl (p, um)
{
    setTitle (p.getName (64));
}

ParameterControl::~ParameterControl()
{
    auto& u = unfinished();
    if (u.control == this)
    {
        juce::Desktop::getInstance().removeGlobalMouseListener (&u);
        u.control = nullptr;
    }
    endEdit();                              // the host must not be left with an edit nobody ends
}

void ParameterControl::finish()
{
    auto& u = unfinished();
    if (u.control == this) { u.finish(); return; }
    stopTimer();
    wheel.swipeEnded();
    if (std::exchange (turning, false)) endTurn();
    if (auto* open = std::exchange (field, nullptr).getComponent(); open != nullptr && open->onReturnKey != nullptr)
    {
        const auto take = open->onReturnKey;
        take();
    }
}

void ParameterControl::beginEdit()
{
    unfinished().finish();
    // the state takes over changed values only now and then: what came before belongs to the undo step before
    if (auto* editor = findParentComponentOfClass<juce::AudioProcessorEditor>())
        if (auto* shell = dynamic_cast<st::ProcessorBase*> (&editor->processor)) shell->apvts.copyState();
    st::ParameterControl::beginEdit();
}

void ParameterControl::setNormalisedAsGesture (float n)
{
    unfinished().finish();
    if (! std::isfinite (n)) return;
    const float to = param.convertTo0to1 (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n)));
    if (juce::approximatelyEqual (to, param.getValue())) return;        // no edit: the last undo step keeps its name
    beginEdit();
    setNormalisedDuringEdit (to);
    endEdit();
}

void ParameterControl::openValueEntry (juce::Rectangle<int> area)
{
    openField (valueEntry, area, param.getText (normValue, 32), [this] (const juce::String& text) { setNormalisedAsGesture (param.getValueForText (text)); });
}

juce::TextEditor* openField (juce::Component& owner, st::ValueEntry& field, juce::Rectangle<int> area, const juce::String& shown, std::function<void (const juce::String&)> apply)
{
    field.open (owner, area, shown, [shown, take = std::move (apply)] (const juce::String& text) { if (text != shown) take (text); });
    // (it is the newest child; by itself it writes a little below the middle)
    for (int i = owner.getNumChildComponents(); --i >= 0;)
        if (auto* editor = dynamic_cast<juce::TextEditor*> (owner.getChildComponent (i))) { editor->setIndents (editor->getLeftIndent(), 0); return editor; }
    return nullptr;
}

void ParameterControl::openField (st::ValueEntry& entry, juce::Rectangle<int> area, const juce::String& shown, std::function<void (const juce::String&)> apply)
{
    unfinished().set (this);
    auto& host = fieldHost();
    field = stg::openField (host, entry, host.getLocalArea (this, area), shown, std::move (apply));
    repaint();
}

//==============================================================================
float ParameterControl::ownStep() const
{
    if (dynamic_cast<const juce::AudioParameterChoice*> (&param) != nullptr) return 1.0f / (float) juce::jmax (1, param.getNumSteps() - 1);
    const auto& range = param.getNormalisableRange();
    return range.interval >= 1.0f ? range.interval / (range.end - range.start) : 0.0f;
}

void ParameterControl::keepTurning()
{
    if (! turning)
    {
        beginTurn();
        turning = true;
        turned = leftAt = getTravel();
    }
    unfinished().set (this);
    startTimer (Wheel::endsAfterMs);
}

void ParameterControl::wheelTurns (const juce::MouseEvent& e, const juce::MouseWheelDetails& w, float notch, float fineNotch, bool spins)
{
    const auto move = wheel.read (w, e.mods);
    if (! move || valueEntry.isOpen() || (gestureActive && ! turning)) return;
    keepTurning();
    const float own = ownStep();
    if (std::abs (getTravel() - leftAt) > 1.0e-4f) turned = getTravel();        // something else moved it meanwhile
    float by = move.glide;
    if (move.notch != 0)
        by = (float) move.notch * juce::jmax (own, move.fine ? fineNotch : notch) * (spins && own <= 0.0f ? juce::jmin (4.0f, 1.0f + 4.0f * move.size) : 1.0f);
    // small moves add up, also where the parameter's next value is further away than one of them
    turned = juce::jlimit (0.0f, 1.0f, turned + by);
    setTravel (turned);
    leftAt = getTravel();
}

void ParameterControl::wheelSteps (const juce::MouseEvent& e, const juce::MouseWheelDetails& w, int up)
{
    const auto move = wheel.read (w, e.mods);
    if (! move || valueEntry.isOpen() || (gestureActive && ! turning)) return;
    keepTurning();
    const auto* list = dynamic_cast<juce::AudioParameterChoice*> (&param);
    const auto& range = param.getNormalisableRange();
    const float last = list != nullptr ? (float) (list->choices.size() - 1) : range.end;
    const float to = std::round (param.convertFrom0to1 (normValue)) + (float) (wheel.step (move) * up);
    setNormalisedDuringEdit (param.convertTo0to1 (juce::jlimit (range.start, last, to)));
}

int ParameterControl::wheelClicks (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto move = wheel.read (w, e.mods);
    if (! move) return 0;
    if (! isTimerRunning()) ++turn;
    startTimer (Wheel::endsAfterMs);
    return wheel.step (move);
}

void ParameterControl::wheelFlips (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto move = wheel.read (w, e.mods);
    if (! move || (gestureActive && ! turning)) return;
    keepTurning();
    if (const int s = wheel.step (move); s != 0) setNormalisedDuringEdit (s > 0 ? 1.0f : 0.0f);
}

//==============================================================================
ParameterControl::Spoken ParameterControl::spokenAs() const
{
    return dynamic_cast<const juce::AudioParameterBool*> (&param) != nullptr ? Spoken::toggle : Spoken::knob;
}

class ParameterControl::Handler : public juce::AccessibilityHandler
{
public:
    explicit Handler (ParameterControl& c)
        : AccessibilityHandler (c, roleOf (c.spokenAs()), actionsOf (c), { std::make_unique<Value> (c) }), control (c)
    {
    }

    juce::String getHelp() const override { return control.getTooltip(); }

    juce::AccessibleState getCurrentState() const override
    {
        auto state = AccessibilityHandler::getCurrentState();
        const auto as = control.spokenAs();
        if (as == Spoken::toggle || as == Spoken::radio) state = state.withCheckable();
        if ((as == Spoken::toggle || as == Spoken::radio) && control.isChosen()) state = state.withChecked();
        const auto panel = control.opens();
        if (panel == Opens::closedPanel) state = state.withExpandable().withCollapsed();
        if (panel == Opens::openPanel) state = state.withExpandable().withExpanded();
        return state;
    }

private:
    ParameterControl& control;

    static juce::AccessibilityRole roleOf (Spoken s)
    {
        switch (s)
        {
            case Spoken::toggle: return juce::AccessibilityRole::toggleButton;
            case Spoken::radio:  return juce::AccessibilityRole::radioButton;
            case Spoken::menu:   return juce::AccessibilityRole::comboBox;
            case Spoken::knob:   break;
        }
        return juce::AccessibilityRole::slider;
    }

    static juce::AccessibilityActions actionsOf (ParameterControl& c)
    {
        juce::AccessibilityActions a;
        if (const auto as = c.spokenAs(); as != Spoken::knob || c.opens() != Opens::nothing)
        {
            auto press = [&c]
            {
                if (! c.isEnabled()) return;
                c.press();
                if (auto* h = c.getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
            };
            a.addAction (juce::AccessibilityActionType::press, press);
            if (as == Spoken::toggle || as == Spoken::radio) a.addAction (juce::AccessibilityActionType::toggle, press);
        }
        return a.addAction (juce::AccessibilityActionType::showMenu, [&c] { c.showContextMenu ({}); });
    }

    /** Along the control's travel, so that a step sounds as far as it looks; read out as the control writes it. */
    struct Value : public juce::AccessibilityValueInterface
    {
        explicit Value (ParameterControl& c) : control (c) {}
        ParameterControl& control;
        bool isReadOnly() const override { return ! control.canBeSet() || ! control.isEnabled(); }
        double getCurrentValue() const override { return control.getTravel(); }
        juce::String getCurrentValueAsString() const override { return control.spokenValue(); }
        void setValue (double v) override
        {
            unfinished().finish();
            control.beginTurn();
            control.setTravel (juce::jlimit (0.0f, 1.0f, (float) v));
            control.endTurn();
            changed();
        }
        void setValueAsString (const juce::String& text) override { control.setNormalisedAsGesture (control.param.getValueForText (text)); changed(); }
        AccessibleValueRange getRange() const override { return { { 0.0, 1.0 }, juce::jmax (0.02f, control.ownStep()) }; }
        void changed()
        {
            if (auto* h = control.getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }
    };
};

std::unique_ptr<juce::AccessibilityHandler> ParameterControl::createAccessibilityHandler() { return std::make_unique<Handler> (*this); }

} // namespace stg
