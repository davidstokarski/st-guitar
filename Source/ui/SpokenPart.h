#pragma once
#include <st_shell/st_shell.h>

namespace stg
{

/** What a screen reader gets of the parts that are drawn and are no parameter's control (those speak for themselves, see
    ParameterControl): what they are, what can be done with them, and their tooltip as the help. Each needs a title. */
class SpokenPart : public juce::AccessibilityHandler
{
public:
    /** Something to press. */
    static std::unique_ptr<juce::AccessibilityHandler> button (juce::Component& c, std::function<void()> press)
    {
        return std::make_unique<SpokenPart> (c, juce::AccessibilityRole::button, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, std::move (press)));
    }

    /** Something to press that is on or off. */
    static std::unique_ptr<juce::AccessibilityHandler> toggle (juce::Component& c, std::function<void()> press, std::function<bool()> isOn)
    {
        auto actions = juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, press).addAction (juce::AccessibilityActionType::toggle, press);
        auto h = std::make_unique<SpokenPart> (c, juce::AccessibilityRole::toggleButton, std::move (actions));
        h->on = std::move (isOn);
        return h;
    }

    /** One of several; up and down go through them. `count` and `now` may change; now = -1: none. */
    struct List
    {
        std::function<int()> count, now;
        std::function<void (int)> choose;
        std::function<juce::String (int)> name;
    };
    static std::unique_ptr<juce::AccessibilityHandler> list (juce::Component& c, List l, juce::AccessibilityActions actions = {})
    {
        return std::make_unique<SpokenPart> (c, juce::AccessibilityRole::slider, std::move (actions), Interfaces { std::make_unique<Value> (c, std::move (l)) });
    }

    /** Something to read, as it is now. */
    static std::unique_ptr<juce::AccessibilityHandler> reading (juce::Component& c, std::function<juce::String()> text)
    {
        return std::make_unique<SpokenPart> (c, juce::AccessibilityRole::staticText, juce::AccessibilityActions(), Interfaces { std::make_unique<Reading> (std::move (text)) });
    }

    SpokenPart (juce::Component& c, juce::AccessibilityRole role, juce::AccessibilityActions actions, Interfaces interfaces = {})
        : AccessibilityHandler (c, role, std::move (actions), std::move (interfaces)), component (c)
    {
    }

    juce::String getHelp() const override
    {
        auto* tips = dynamic_cast<juce::TooltipClient*> (&component);
        return tips != nullptr ? tips->getTooltip() : juce::String();
    }
    juce::AccessibleState getCurrentState() const override
    {
        const auto state = AccessibilityHandler::getCurrentState();
        return on == nullptr ? state : on() ? state.withCheckable().withChecked() : state.withCheckable();
    }

private:
    juce::Component& component;
    std::function<bool()> on;

    struct Reading : public juce::AccessibilityTextValueInterface
    {
        explicit Reading (std::function<juce::String()> t) : text (std::move (t)) {}
        const std::function<juce::String()> text;
        bool isReadOnly() const override { return true; }
        juce::String getCurrentValueAsString() const override { return text(); }
        void setValueAsString (const juce::String&) override {}
    };

    struct Value : public juce::AccessibilityValueInterface
    {
        Value (juce::Component& c, List l) : component (c), choices (std::move (l)) {}
        juce::Component& component;
        List choices;
        bool isReadOnly() const override { return false; }
        double getCurrentValue() const override { return (double) choices.now(); }
        juce::String getCurrentValueAsString() const override { return choices.now() < 0 ? juce::String ("None") : choices.name (choices.now()); }
        void setValue (double v) override
        {
            const int last = choices.count() - 1;
            if (last < 0) return;
            choices.choose (juce::jlimit (0, last, juce::roundToInt (v)));
            if (auto* h = component.getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }
        void setValueAsString (const juce::String& text) override
        {
            for (int i = 0; i < choices.count(); ++i) if (choices.name (i).equalsIgnoreCase (text)) { setValue (i); return; }
        }
        AccessibleValueRange getRange() const override { return { { 0.0, (double) juce::jmax (1, choices.count() - 1) }, 1.0 }; }
    };
};

} // namespace stg
