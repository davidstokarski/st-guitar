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

void ParameterControl::beginDrag (const juce::MouseEvent& e, st::ValueDrag::Axis axis)
{
    beginEdit();
    drag.begin (*this, e, normValue, st::feel::pixelsFor (param), axis);
}

void ParameterControl::endDrag (const juce::MouseEvent& e)
{
    if (! drag.isActive()) return;
    endEdit();
    drag.end (e);
}

//==============================================================================
void ParameterControl::keepTurning()
{
    if (! turning)
    {
        beginTurn();
        turning = true;
        turned = turnedParameter().getValue();
    }
    unfinished().set (this);
    wheelTurn.begins (this);
    startTimer (st::WheelTurn::pauseMs);
}

void ParameterControl::wheelTurns (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float steps = st::feel::wheelSteps (e, w);
    if (juce::exactlyEqual (steps, 0.0f) || valueEntry.isOpen() || (gestureActive && ! turning)) return;
    keepTurning();
    auto& p = turnedParameter();
    if (std::abs (p.convertTo0to1 (p.convertFrom0to1 (turned)) - p.getValue()) > 1.0e-5f) turned = p.getValue();      // something else moved it meanwhile
    turnTo (turned = st::feel::wheelTarget (p, turned, steps));
}

void ParameterControl::wheelSteps (const juce::MouseEvent& e, const juce::MouseWheelDetails& w, int up)
{
    const float steps = st::feel::wheelSteps (e, w);
    if (juce::exactlyEqual (steps, 0.0f) || valueEntry.isOpen() || (gestureActive && ! turning)) return;
    keepTurning();
    const int by = wheelTurn.entries (this, steps);
    if (by == 0) return;
    const auto* list = dynamic_cast<juce::AudioParameterChoice*> (&param);
    const auto& range = param.getNormalisableRange();
    const float last = list != nullptr ? (float) (list->choices.size() - 1) : range.end;
    setNormalisedDuringEdit (param.convertTo0to1 (juce::jlimit (range.start, last, std::round (param.convertFrom0to1 (normValue)) + (float) (by * up))));
}

int ParameterControl::wheelClicks (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float steps = st::feel::wheelSteps (e, w);
    if (juce::exactlyEqual (steps, 0.0f)) return 0;
    if (! isTimerRunning()) ++turn;
    startTimer (st::WheelTurn::pauseMs);
    return wheelTurn.entries (this, steps);
}

void ParameterControl::wheelFlips (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const float steps = st::feel::wheelSteps (e, w);
    if (juce::exactlyEqual (steps, 0.0f) || (gestureActive && ! turning)) return;
    keepTurning();
    if (const int by = wheelTurn.entries (this, steps); by != 0) setNormalisedDuringEdit (by > 0 ? 1.0f : 0.0f);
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
            control.beginEdit();
            control.setTravel (juce::jlimit (0.0f, 1.0f, (float) v));
            control.endEdit();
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
