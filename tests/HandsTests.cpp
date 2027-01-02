#include "Harness.h"

using namespace stg;

// The window under the hands: what Esc and a click close, whose the keys are, what an edit leaves behind when its window goes,
// and what a screen reader finds beside the parameters' own controls.
namespace
{
    using Mods = juce::ModifierKeys;

    struct Window
    {
        std::unique_ptr<StGuitarProcessor> p;
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        StGuitarEditor* e = nullptr;

        explicit Window (View v, std::function<void (StGuitarProcessor&)> setup = {}) : p (test::prepared())
        {
            test::showView (*p, v);
            if (setup) setup (*p);
            open (v);
        }
        void open (View v)
        {
            ed.reset (p->createEditor());
            e = dynamic_cast<StGuitarEditor*> (ed.get());
            e->driveFramesManually();
            e->showViewNow (v);
            frames (30);
            p->apvts.copyState();
            p->undoManager.clearUndoHistory();
        }
        void frames (int n) { for (int i = 0; i < n; ++i) e->stepFrame (1.0 / 60.0); }
        /** What is waiting goes into the undo history, as it does by itself a moment later. */
        int undoSteps() { p->apvts.copyState(); return p->undoManager.getUndoDescriptions().size(); }
        void undo() { p->apvts.copyState(); p->undoManager.undo(); }
        void redo() { p->apvts.copyState(); p->undoManager.redo(); }
        float get (const juce::String& id) { return test::get (*p, id); }
        std::atomic<bool>& tuner() { return p->getEngine().tunerOpen; }

        PedalsView& pedals()   { return dynamic_cast<PedalsView&> (e->getViewComponent (View::pedals)); }
        EffectsView& effects() { return dynamic_cast<EffectsView&> (e->getViewComponent (View::effects)); }
        EqView& eq()           { return dynamic_cast<EqView&> (e->getViewComponent (View::eq)); }
        TunerView& tunerView() { return *find<TunerView> (e->getContent(), [] (auto&) { return true; }); }

        /** The first of a kind in the window that fits. */
        template <class Kind> Kind* find (juce::Component& in, const std::function<bool (Kind&)>& fits)
        {
            for (auto* c : in.getChildren())
            {
                if (auto* k = dynamic_cast<Kind*> (c); k != nullptr && fits (*k)) return k;
                if (auto* k = find<Kind> (*c, fits)) return k;
            }
            return nullptr;
        }
        juce::Button* button (const juce::String& words)
        {
            return find<juce::Button> (e->getContent(), [&] (juce::Button& b) { return b.isVisible() && (b.getTooltip().containsIgnoreCase (words) || b.getButtonText().containsIgnoreCase (words)); });
        }
        /** The spoken part of the tuner with this name. */
        juce::Component* voice (const juce::String& title)
        {
            for (auto* c : tunerView().getChildren()) if (c->getTitle() == title) return c;
            return nullptr;
        }

        // ---- on the desktop, where the keys go: off the screen, out of everybody's way
        void show()
        {
            ed->setTopLeftPosition (-4000, -4000);
            ed->addToDesktop (juce::ComponentPeer::windowIsTemporary);
            ed->setVisible (true);
        }
        /** Hands the keys to where a click on `c` does. */
        void focus (juce::Component& c) { c.grabKeyboardFocus(); }
        /** One key to the window; whether the plug-in took it. */
        bool key (int code, juce::juce_wchar character = 0) { return ed->getPeer()->handleKeyPress (juce::KeyPress (code, {}, character)); }
        bool escape() { return key (juce::KeyPress::escapeKey, 27); }
    };

    /** Until every message that waits now has been handled, and those that they send (on a busy machine a fixed time is too short). */
    void settle()
    {
        for (int round = 0; round < 3; ++round)
        {
            auto handled = std::make_shared<bool> (false);
            juce::MessageManager::callAsync ([handled] { *handled = true; });
            for (int i = 0; i < 2000 && ! *handled; ++i) test::runMessages (0.005);
        }
    }

    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, Mods mods = Mods::leftButtonModifier, juce::Point<float> down = {}, bool dragged = false)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, dragged ? down : at, now, 1, dragged);
    }
    juce::Point<float> middle (juce::Component& c) { return c.getLocalBounds().getCentre().toFloat(); }
    void press (juce::Component& c, juce::Point<float> at) { c.mouseDown (mouse (c, at)); }
    void release (juce::Component& c, juce::Point<float> at) { c.mouseUp (mouse (c, at)); }
    void click (juce::Component& c, juce::Point<float> at) { press (c, at); release (c, at); }
    void click (juce::Component& c) { click (c, middle (c)); }
    void pull (juce::Component& c, juce::Point<float> from, juce::Point<float> by) { c.mouseDrag (mouse (c, from + by, Mods::leftButtonModifier, from, true)); }
    void wheel (juce::Component& c, juce::Point<float> at, float up) { c.mouseWheelMove (mouse (c, at, {}), { 0.0f, up, false, false, false }); }

    /** Everything the host is told: values and gestures, of all parameters. */
    struct Host : private juce::AudioProcessorParameter::Listener
    {
        explicit Host (StGuitarProcessor& processor) : p (processor) { for (auto* a : p.getParameters()) a->addListener (this); }
        ~Host() override { for (auto* a : p.getParameters()) a->removeListener (this); }
        /** Edits begun and not ended, ended without a beginning, begun twice, or values outside of an edit; empty: all is well. */
        juce::String wrong() const
        {
            auto all = said;
            for (auto& [i, n] : open) if (n != 0) all.add (name (i) + (n > 0 ? " left open" : " ended too often"));
            return all.joinIntoString (", ");
        }
        int events = 0;

    private:
        juce::String name (int i) const { return dynamic_cast<juce::AudioProcessorParameterWithID*> (p.getParameters()[i])->paramID; }
        void parameterValueChanged (int i, float) override { ++events; if (open[i] < 1) said.add (name (i) + " set without a gesture"); }
        void parameterGestureChanged (int i, bool begins) override
        {
            ++events;
            open[i] += begins ? 1 : -1;
            if (open[i] > 1) said.add (name (i) + " begun twice");
            if (open[i] < 0) said.add (name (i) + " ended too often");
        }
        StGuitarProcessor& p;
        std::map<int, int> open;
        juce::StringArray said;
    };

    juce::PopupMenu::Item* item (juce::PopupMenu& menu, const juce::String& text)
    {
        for (juce::PopupMenu::MenuItemIterator i (menu, true); i.next();) if (i.getItem().text == text) return &i.getItem();
        return nullptr;
    }
}

//==============================================================================
static test::Suite deltaUndo ("hands: undo never brings Delta back", []
{
    enum End { byClick, byFader, byWindow };
    for (const auto end : { byClick, byFader, byWindow })
    {
        const juce::String how = end == byClick ? "a click on the view: " : end == byFader ? "the fader: " : "the window closed: ";
        Window w (View::amp);
        auto& panel = w.e->getGatePanel();
        panel.setOpen (true);
        w.frames (30);
        click (panel.getDelta());
        test::check (w.get (ids::gateListen) > 0.5f, how + "Delta is on");
        test::check (w.undoSteps() == 1 && w.p->undoManager.getUndoDescription() == "Delta on", how + "which is one undo step: " + w.p->undoManager.getUndoDescription());
        const float before = w.get (ids::gateThreshold);
        auto& knob = panel.getKnob (0);
        press (knob, middle (knob));
        pull (knob, middle (knob), { 0.0f, 25.0f });
        release (knob, middle (knob));
        const float after = w.get (ids::gateThreshold);
        test::check (w.undoSteps() == 2 && std::abs (after - before) > 1.0f, how + "the threshold is another");

        Host host (*w.p);
        if (end == byClick) w.e->clickedSomewhere (w.e->getViewComponent (View::amp));
        if (end == byFader) w.e->getBar().gate.onExpand();
        if (end == byWindow) w.ed.reset();
        test::check (w.get (ids::gateListen) < 0.5f && host.wrong().isEmpty(), how + "ends Delta, as an edit for the host" + (host.wrong().isEmpty() ? "" : ": " + host.wrong()));
        test::check (w.undoSteps() == 2, how + "and that is no undo step");
        w.undo();
        test::check (std::abs (w.get (ids::gateThreshold) - before) < 0.01f && w.get (ids::gateListen) < 0.5f, how + "undo: the threshold goes back, Delta stays off");
        w.redo();
        test::check (std::abs (w.get (ids::gateThreshold) - after) < 0.01f && w.get (ids::gateListen) < 0.5f, how + "redo: the threshold alone");
        w.undo();
        w.undo();
        w.redo();
        test::check (w.p->undoManager.canRedo() && w.get (ids::gateListen) < 0.5f, how + "redo of the click itself leaves it off behind the closed panel");
    }

    // by the bar's mark and by undo while it is on
    Window w (View::amp);
    w.e->getGatePanel().setOpen (true);
    const float asItWas = w.get (ids::outputGain);
    w.e->getBar().output.setTo (asItWas + 1.0f);
    click (w.e->getGatePanel().getDelta());
    w.undo();
    test::check (std::abs (w.get (ids::outputGain) - asItWas - 1.0f) < 0.01f && w.get (ids::gateListen) < 0.5f, "undo takes back the click alone");
    w.redo();
    test::check (w.get (ids::gateListen) > 0.5f, "in the open panel redo switches it on again");
    w.undo();
    w.undo();
    test::check (std::abs (w.get (ids::outputGain) - asItWas) < 0.01f, "and the next undo is the one before");
    test::set (*w.p, ids::gateListen, 1.0f);
    w.frames (30);
    click (w.e->getBar().delta);
    test::check (w.get (ids::gateListen) < 0.5f && w.p->undoManager.canRedo(), "its mark on the bar ends it, and there is still something to redo");

    // pressed and held: it lasts until released, as one edit for the host and no step
    auto& gate = w.e->getGatePanel();
    auto& delta = gate.getDelta();
    for (const float was : { 0.0f, 1.0f })
    {
        test::set (*w.p, ids::gateListen, was);
        w.undoSteps();
        w.p->undoManager.clearUndoHistory();
        Host host (*w.p);
        press (delta, middle (delta));
        juce::Thread::sleep (400);
        test::check (w.get (ids::gateListen) > 0.5f, "held: it is on");
        release (delta, middle (delta));
        test::check (w.get (ids::gateListen) < 0.5f && host.wrong().isEmpty() && w.undoSteps() == (was > 0.5f ? 1 : 0), "let go: off " + host.wrong());
    }
    w.p->undoManager.clearUndoHistory();
    press (delta, middle (delta));
    release (delta, { 10.0f, 200.0f });
    test::check (w.get (ids::gateListen) < 0.5f && w.undoSteps() == 0, "a press that is taken elsewhere changes nothing");
    press (delta, middle (delta));
    juce::Thread::sleep (400);
    release (delta, middle (delta));
    test::set (*w.p, ids::outputGain, -5.0f);
    test::check (w.undoSteps() == 1 && ! w.p->undoManager.getUndoDescription().contains ("Delta"), "what the host moves next is not called after it: \"" + w.p->undoManager.getUndoDescription() + "\"");
    w.p->undoManager.clearUndoHistory();
    Host host (*w.p);
    press (delta, middle (delta));
    gate.setOpen (false);
    test::check (w.get (ids::gateListen) < 0.5f && host.wrong().isEmpty() && w.undoSteps() == 0, "the panel closes while it is held: off, and no edit stays open " + host.wrong());
    release (delta, middle (delta));
    test::check (w.get (ids::gateListen) < 0.5f, "the release after that switches nothing");
    gate.setOpen (true);
    press (delta, middle (delta));
    w.ed.reset();
    test::check (w.get (ids::gateListen) < 0.5f && host.wrong().isEmpty() && w.undoSteps() == 0, "the window closes while it is held: the same " + host.wrong());
});

//==============================================================================
static test::Suite escapes ("hands: Esc closes the topmost thing in its own window, and is the host's when nothing is open", []
{
    Window a (View::pedals), b (View::pedals);
    a.show();
    b.show();
    auto openAll = [] (Window& w)
    {
        w.pedals().getAddPlace().onClick();
        w.tuner() = true;
        w.frames (30);
        w.p->getEngine().levelOverride.store (-1.0f);
        w.e->getBar().inputLevel.start();                   // its panel hangs beside the tuner
        w.frames (30);
    };
    auto isOpen = [] (Window& w) { return juce::String (w.e->getInputPanel().isOpen() ? "panel " : "") + (w.tuner() ? "tuner " : "") + (w.pedals().getPicker().isOpen() ? "pictures" : ""); };
    openAll (a);
    openAll (b);
    test::check (isOpen (a) == "panel tuner pictures" && isOpen (b) == isOpen (a), "everything is open in both: " + isOpen (a));
    a.focus (a.e->getBar().output);
    for (auto* left : { "tuner pictures", "pictures", "" })
    {
        const bool taken = a.escape();
        a.frames (3);
        b.frames (3);
        test::check (taken && isOpen (a) == left, "one Esc, one thing: left open: \"" + isOpen (a) + "\"");
        test::check (isOpen (b) == "panel tuner pictures", "the other window keeps all of it: " + isOpen (b));
    }
    test::check (a.e->getBar().inputLevel.getState() == InputLevel::State::off, "with its panel the listening has ended");
    test::check (! a.escape(), "nothing is open: Esc is the host's");

    // the gate's panel, with a value being typed on its fader: the field goes first
    a.e->getBar().gate.onExpand();
    a.frames (30);
    auto& fader = a.e->getBar().gate;
    fader.mouseDoubleClick (mouse (fader, fader.barArea().getCentre()));
    auto typing = [&fader] { for (auto* c : fader.getChildren()) if (dynamic_cast<juce::TextEditor*> (c) != nullptr && c->isVisible()) return true; return false; };
    test::check (typing(), "a value is being typed");
    const float before = a.get (ids::gateThreshold);
    a.escape();
    settle();
    test::check (! typing() && a.e->getGatePanel().isOpen() && juce::exactlyEqual (a.get (ids::gateThreshold), before), "Esc closes the field, and the panel stays");
    test::check (a.escape() && ! a.e->getGatePanel().isOpen(), "the next one closes the panel");

    // a pedal that is being dragged goes back, and so does a unit of the rack
    auto& pedals = a.pedals();
    const auto board = a.p->getBoard();
    pedals.lift (board.slots[0], 300.0f);
    pedals.dragTo (900.0f);
    test::check (a.escape() && ! pedals.isDragging() && a.p->getBoard() == board, "a dragged pedal goes back where it was");
    a.tuner() = true;
    a.frames (30);
    pedals.lift (board.slots[0], 300.0f);
    pedals.dragTo (900.0f);
    test::check (a.escape() && ! pedals.isDragging() && a.tuner(), "also under the open tuner, which stays");
    test::check (a.escape() && ! a.tuner(), "until the next Esc");
    a.e->showViewNow (View::effects);
    a.frames (5);
    const auto rack = a.p->getRack();
    a.effects().lift (rack.slots[0], 200.0f);
    a.effects().dragTo (500.0f);
    test::check (a.escape() && ! a.effects().isDragging() && a.p->getRack() == rack, "and a dragged effect");
    a.effects().getAddPlace().onClick();
    test::check (a.escape() && ! a.effects().getPicker().isOpen(), "the rack's pictures close");
    test::check (! a.escape(), "then there is nothing");

    // in the EQ: what lies over it, the pen, the chosen band
    Window q (View::eq);
    q.show();
    q.e->getViewState().setEqBand (2);
    q.e->getBar().doubler.onExpand();
    q.eq().setSketching (true);
    q.frames (30);
    q.focus (q.eq());
    test::check (juce::Component::getCurrentlyFocusedComponent() == &q.eq(), "the display has the keys");
    test::check (q.escape() && ! q.e->getDoublerPanel().isOpen() && q.eq().isSketching(), "the panel over the EQ goes first");
    test::check (q.escape() && ! q.eq().isSketching() && q.e->getViewState().eqBand() == 2, "then the pen");
    test::check (q.escape() && q.e->getViewState().eqBand() == -1, "then the band is let go of");
    q.frames (2);
    test::check (! q.escape(), "and then it is the host's");

    // the prompt for a preset's name lies over all of it, also when Tab has gone on to its buttons
    q.e->getViewState().setEqBand (2);
    q.frames (5);
    auto prompt = [&q] { return q.find<st::TextPrompt> (q.e->getContent(), [] (auto& c) { return c.isVisible(); }); };
    auto* save = q.button ("Save");
    test::check (save != nullptr, "the button that saves a preset");
    if (save == nullptr) return;
    for (int tabs : { 0, 1, 2 })
    {
        save->onClick();
        test::check (prompt() != nullptr, "the prompt is open");
        for (int i = 0; i < tabs; ++i) q.key (juce::KeyPress::tabKey, 9);
        const bool taken = q.escape();
        settle();
        test::check (taken && prompt() == nullptr && q.e->getViewState().eqBand() == 2, juce::String (tabs) + " times Tab, then Esc: only the prompt closes");
    }
});

//==============================================================================
static test::Suite whatCloses ("hands: a panel stays open for the header and the footer, and nothing hides the open tuner", []
{
    Window w (View::amp);
    auto& gate = w.e->getGatePanel();
    auto& doubler = w.e->getDoublerPanel();
    w.e->getBar().gate.onExpand();
    w.frames (30);
    juce::StringArray closed;
    int buttons = 0;
    std::function<void (juce::Component&)> each = [&] (juce::Component& c)
    {
        if (auto* b = dynamic_cast<juce::Button*> (&c); b != nullptr && c.isVisible() && w.e->getContent().getLocalPoint (&c, juce::Point<int>()).y < StGuitarEditor::headerHeight)
        {
            ++buttons;
            w.e->clickedSomewhere (c);
            if (! gate.isOpen()) closed.add (b->getTooltip());
            gate.setOpen (true);
        }
        for (auto* child : c.getChildren()) each (*child);
    };
    each (w.e->getContent());
    test::check (buttons >= 8 && closed.isEmpty(), juce::String (buttons) + " buttons of the header leave it open" + (closed.isEmpty() ? "" : ", but for " + closed.joinIntoString (", ")));
    w.e->clickedSomewhere (w.e->getFooter());
    for (auto* c : w.e->getFooter().getChildren()) w.e->clickedSomewhere (*c);
    test::check (gate.isOpen(), "so do Bypass and the oversampling");
    w.e->clickedSomewhere (w.e->getBar().notch);
    test::check (! gate.isOpen(), "the notch closes it");
    for (auto v : { View::pedals, View::amp, View::cab, View::eq, View::effects })
    {
        gate.setOpen (true);
        w.e->clickedSomewhere (w.e->getViewComponent (v));
        test::check (! gate.isOpen(), juce::String ("and so does a click on ") + viewName (v));
    }

    // the tuner and a panel: never one over the other
    w.tuner() = true;
    w.frames (30);
    for (auto* panel : { static_cast<BarPanel*> (&gate), static_cast<BarPanel*> (&doubler) })
    {
        w.tuner() = true;
        w.frames (30);
        test::check (! gate.isOpen() && ! doubler.isOpen(), "the tuner opens: the panels close");
        (panel == &gate ? w.e->getBar().gate : w.e->getBar().doubler).onExpand();
        w.frames (30);
        test::check (panel->isOpen() && ! w.tuner(), "a panel opens: the tuner closes, and mutes nothing any more");
    }
    w.tuner() = true;
    w.frames (30);
    test::check (! doubler.isOpen() && w.tuner(), "the tuner again: the panel makes room");

    // the multiview covers everything: what is heard through a panel, or not at all, ends
    w.e->getGatePanel().setOpen (true);
    click (gate.getDelta());
    w.e->openMultiView();
    test::check (! gate.isOpen() && w.get (ids::gateListen) < 0.5f && ! w.tuner(), "under the multiview neither Delta nor the tuner goes on");
    w.show();
    w.focus (w.e->getContent());
    test::check (w.escape() && w.find<st::MultiView> (w.e->getContent(), [] (auto&) { return true; }) == nullptr, "Esc closes the multiview, wherever the keys are");
});

//==============================================================================
static test::Suite keysOfTheHost ("hands: after a click the keys are the host's", []
{
    const std::pair<int, const char*> keys[] { { juce::KeyPress::returnKey, "Return" }, { juce::KeyPress::spaceKey, "Space" }, { juce::KeyPress::backspaceKey, "Backspace" },
                                               { juce::KeyPress::leftKey, "Left" }, { juce::KeyPress::downKey, "Down" }, { juce::KeyPress::pageDownKey, "Page down" },
                                               { 'R', "R" } };
    auto taken = [&keys] (Window& w)
    {
        juce::StringArray all;
        for (auto& [code, name] : keys) if (w.key (code, code == juce::KeyPress::spaceKey ? ' ' : code == 'R' ? 'r' : 0)) all.add (name);
        return all.joinIntoString (", ");
    };
    for (auto v : { View::pedals, View::amp, View::cab, View::eq, View::effects })
    {
        const juce::String at = juce::String (viewName (v)) + ": ";
        Window w (v);
        w.show();
        w.e->getViewState().setEqBand (2);
        w.frames (5);
        const int bands = eqbands::count (*w.p), slot = w.p->ab.getActive();
        const auto preset = w.p->presets.getCurrentName();
        if (v == View::eq) w.focus (w.eq());
        w.focus (w.e->getBar().output);
        test::check (juce::Component::getCurrentlyFocusedComponent() == &w.e->getContent(), at + "a click on a fader leaves the keys to the window itself");
        auto took = taken (w);
        test::check (took.isEmpty(), at + "and the plug-in takes none: " + took);
        auto* next = w.button ("Next preset");
        test::check (next != nullptr, at + "the button for the next preset");
        if (next != nullptr) w.focus (*next);
        took = taken (w);
        test::check (took.isEmpty(), at + "nor after a click on that: " + took);
        test::check (w.p->ab.getActive() == slot && w.p->presets.getCurrentName() == preset && eqbands::count (*w.p) == bands, at + "the slot, the preset and the bands are what they were");
    }
    {
        Window w (View::pedals);
        w.show();
        w.pedals().getAddPlace().onClick();
        w.frames (20);
        w.focus (w.pedals().getPicker().getScroller());
        const auto took = taken (w);
        test::check (took.isEmpty(), "the pictures of the pedals take none: " + took);
    }

    {
        // Return takes a typed value, and the next one is the host's again
        Window w (View::amp);
        w.show();
        auto& fader = w.e->getBar().output;
        fader.mouseDoubleClick (mouse (fader, fader.barArea().getCentre()));
        auto* field = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent());
        test::check (field != nullptr, "a field on the fader takes the keys");
        if (field == nullptr) return;
        field->setText ("3", false);
        const int slot = w.p->ab.getActive();
        const bool first = w.key (juce::KeyPress::returnKey, 13);
        settle();
        test::check (first && std::abs (w.get (ids::outputGain) - 3.0f) < 0.01f, "Return takes what is typed");
        test::check (! w.key (juce::KeyPress::returnKey, 13) && w.p->ab.getActive() == slot, "and the next one is the host's");
    }

    // the EQ takes Delete for the band that is chosen in it, until something else is clicked; a field is read then
    Window w (View::eq);
    w.show();
    w.e->getViewState().setEqBand (2);
    w.frames (5);
    const int bands = eqbands::count (*w.p);
    w.focus (w.eq());
    w.eq().typeValue (2, 0);
    test::check (juce::Component::getCurrentlyFocusedComponent() == w.eq().getEntry(), "a field takes the keys");
    w.eq().getEntry()->setText ("777", false);
    auto* copy = w.button ("Copy");
    test::check (copy != nullptr, "the button that copies A to B");
    if (copy == nullptr) return;
    w.focus (*copy);
    settle();
    test::check (w.eq().getEntry() == nullptr && std::abs (w.get (ids::band (2, "freq")) - 777.0f) < 0.5f, "a click on a button of the header takes what is typed: " + juce::String (w.get (ids::band (2, "freq"))));
    w.key (juce::KeyPress::backspaceKey);
    test::check (eqbands::count (*w.p) == bands, "and Backspace deletes no band then");
    w.focus (w.eq());
    {
        w.frames (5);
        Host host (*w.p);
        const auto at = w.eq().handle (2);
        press (w.eq(), at);
        pull (w.eq(), at, { 10.0f, 10.0f });
        w.key (juce::KeyPress::backspaceKey);
        pull (w.eq(), at, { 20.0f, 20.0f });
        release (w.eq(), at);
        test::check (eqbands::count (*w.p) == bands && host.wrong().isEmpty(), "nor while its handle is being dragged" + (host.wrong().isEmpty() ? "" : ": " + host.wrong()));
    }
    test::check (w.key (juce::KeyPress::backspaceKey) && eqbands::count (*w.p) == bands - 1, "in the display it does");

    // Tab goes round the window without giving the display the keys
    w.e->getViewState().setEqBand (3);
    w.frames (5);
    w.focus (w.e->getBar().output);
    for (int i = 0; i < 3; ++i)
    {
        w.key (juce::KeyPress::tabKey, 9);
        w.key (juce::KeyPress::backspaceKey);
        test::check (eqbands::count (*w.p) == bands - 1, "Tab, then Backspace: no band is deleted");
    }
});

//==============================================================================
static test::Suite heldAtTheEnd ("hands: a window that closes during a drag leaves no edit open", []
{
    for (int side : { 0, 1 })
    {
        Window w (View::cab);
        Host host (*w.p);
        auto& handle = dynamic_cast<CabView&> (w.e->getViewComponent (View::cab)).getMicHandle (side);
        press (handle, middle (handle));
        pull (handle, middle (handle), { 12.0f, 8.0f });
        test::check (host.events > 0, "a mic is being dragged");
        w.ed.reset();
        test::check (host.wrong().isEmpty(), (side == 0 ? "the left mic: " : "the right mic: ") + host.wrong());
    }
    Window w (View::eq);
    w.e->getViewState().setEqBand (3);
    w.frames (5);
    Host host (*w.p);
    auto& gain = *w.eq().getPanel().gain;
    press (gain, gain.ringPoint());
    pull (gain, gain.ringPoint(), { 0.0f, -10.0f });
    test::check (host.events > 0, "the EQ's range is being dragged");
    w.ed.reset();
    test::check (host.wrong().isEmpty(), "the EQ's range: " + host.wrong());
});

static test::Suite ring ("hands: the EQ's range on its ring is one edit, and a click there none", []
{
    Window w (View::eq);
    const auto on = ids::band (3, "dyn_on"), range = ids::band (3, "dyn_range");
    test::set (*w.p, range, -6.0f);
    test::set (*w.p, on, 0.0f);
    w.e->getViewState().setEqBand (3);
    w.frames (5);
    auto& gain = *w.eq().getPanel().gain;
    const auto at = gain.ringPoint();
    test::check (gain.onRing (at), "the ring");
    (void) w.undoSteps();
    w.p->undoManager.clearUndoHistory();
    {
        Host host (*w.p);
        click (gain, at);
        test::check (host.events == 0 && w.get (on) < 0.5f && w.undoSteps() == 0, "a click changes nothing: " + juce::String (host.events) + " events for the host");
        press (gain, at);
        pull (gain, at, {});                    // (JUCE says so when something else on the window moves)
        pull (gain, at, { 1.0f, -2.0f });
        release (gain, at);
        test::check (host.events == 0 && w.get (on) < 0.5f, "nor does one in an unsteady hand: " + juce::String (host.events) + " events");
        press (gain, at);
        pull (gain, at, { 0.0f, -20.0f });
        pull (gain, at, { 0.0f, -40.0f });
        release (gain, at);
        test::check (host.wrong().isEmpty() && w.get (on) > 0.5f && std::abs (w.get (range) + 6.0f) > 1.0f, "a drag moves it and turns the dynamics on" + (host.wrong().isEmpty() ? "" : ": " + host.wrong()));
        test::check (w.undoSteps() == 1, "in one undo step: " + w.p->undoManager.getUndoDescriptions().joinIntoString (", "));
        w.undo();
        test::check (w.get (on) < 0.5f && std::abs (w.get (range) + 6.0f) < 0.01f, "that takes back both");
    }
    // pressed while the wheel's turn is still going on, and turned while it is held
    Host host (*w.p);
    wheel (gain, at, 0.5f);
    press (gain, at);
    pull (gain, at, { 0.0f, -20.0f });
    wheel (gain, at, 0.5f);
    release (gain, at);
    gain.finish();
    test::check (host.events > 0 && host.wrong().isEmpty(), "after a turn of the wheel: " + host.wrong());
});

//==============================================================================
static test::Suite exactValues ("hands: a value that is only looked at in its field stays exactly as it is", []
{
    Window w (View::eq);
    const std::pair<const char*, float> values[] { { "freq", 2345.6f }, { "gain", 4.27f }, { "q", 1.777f }, { "dyn_range", -5.43f } };
    for (auto& [suffix, v] : values) test::set (*w.p, ids::band (3, suffix), v);
    test::set (*w.p, ids::band (3, "dyn_on"), 1.0f);
    w.e->getViewState().setEqBand (3);
    w.frames (5);
    (void) w.undoSteps();
    w.p->undoManager.clearUndoHistory();
    for (int field = 0; field < 4; ++field)
    {
        const auto id = ids::band (3, values[field].first);
        const float before = w.get (id);
        w.eq().typeValue (3, field);
        auto* entry = w.eq().getEntry();
        if (entry == nullptr) { test::check (false, id + ": a field"); continue; }
        const auto shown = entry->getText();
        // the wheel does not turn what is being typed
        wheel (w.eq(), w.eq().handle (3), 0.5f);
        entry->onReturnKey();
        test::check (juce::exactlyEqual (w.get (id), before), id + ": " + shown + ", then Return: " + juce::String (w.get (id), 4) + ", it was " + juce::String (before, 4));
    }
    test::check (w.undoSteps() == 0, "and there is nothing to undo: " + w.p->undoManager.getUndoDescriptions().joinIntoString (", "));
    w.eq().typeValue (3, 0);
    w.eq().getEntry()->setText ("500", false);
    w.eq().getEntry()->onReturnKey();
    test::check (std::abs (w.get (ids::band (3, "freq")) - 500.0f) < 0.5f && w.undoSteps() == 1, "another one is taken");
});

//==============================================================================
static test::Suite sessionLoaded ("hands: a session that is loaded into an open window brings its displays' settings", []
{
    juce::MemoryBlock session;
    {
        auto p = test::prepared();
        test::showView (*p, View::eq);
        p->uiState.setProperty ("eqRange", 6.0, nullptr);
        p->uiState.setProperty ("eqAnalyser", 2, nullptr);
        p->uiState.setProperty ("gateSeconds", 9.0, nullptr);           // made to fit: 8
        p->getStateInformation (session);
    }
    Window w (View::eq);
    w.e->getGatePanel().setOpen (true);
    w.frames (5);
    test::check (juce::exactlyEqual (w.eq().getRange(), 12.0f) && w.eq().getAnalyser() == EqView::Analyser::post && juce::exactlyEqual (w.e->getGatePanel().getSeconds(), 4.0f), "as a new window has them");
    w.p->setStateInformation (session.getData(), (int) session.getSize());
    w.frames (5);
    test::check (juce::exactlyEqual (w.eq().getRange(), 6.0f) && w.eq().getAnalyser() == EqView::Analyser::pre, "the EQ's range and analyser: " + juce::String (w.eq().getRange()) + " dB, " + juce::String ((int) w.eq().getAnalyser()));
    test::check (juce::exactlyEqual (w.e->getGatePanel().getSeconds(), 8.0f), "the time the gate shows: " + juce::String (w.e->getGatePanel().getSeconds()) + " s");
});

static test::Suite lateMenus ("hands: a menu of the EQ that outlives its window touches nothing of it", []
{
    Window w (View::eq);
    w.e->getViewState().setEqBand (3);
    w.frames (5);
    auto band = eqbands::bandMenu (*w.p, 3, {});
    auto display = w.eq().displayMenu ({ 300.0f, 200.0f });
    auto* split = item (band, "Split into Mid and Side");
    auto* all = item (display, "Delete All Bands");
    auto* on = item (display, "EQ On");
    test::check (split != nullptr && all != nullptr && on != nullptr, "the entries");
    if (split == nullptr || all == nullptr || on == nullptr) return;
    const int before = eqbands::count (*w.p);
    w.ed.reset();
    split->action();
    test::check (eqbands::count (*w.p) == before + 1, "a band is split all the same: that is the plug-in's");
    const bool was = w.get (ids::eqOn) > 0.5f;
    all->action();
    on->action();
    test::check (eqbands::count (*w.p) == before + 1 && (w.get (ids::eqOn) > 0.5f) == was, "what is the display's does nothing without it");
});

//==============================================================================
static test::Suite spokenParts ("hands: a screen reader finds what opens and closes things, and the tuner's note", []
{
    using Action = juce::AccessibilityActionType;
    auto does = [] (juce::Component& c, const juce::String& what)
    {
        auto h = c.createAccessibilityHandler();
        test::check (h != nullptr && h->getTitle().isNotEmpty() && h->getHelp().isNotEmpty() && h->getActions().contains (Action::press), what + ": \"" + h->getTitle() + "\", to be pressed");
        h->getActions().invoke (Action::press);
    };
    Window w (View::pedals);
    auto& bar = w.e->getBar();
    for (auto* fader : { &bar.gate, &bar.doubler })
    {
        BarPanel& panel = fader == &bar.gate ? static_cast<BarPanel&> (w.e->getGatePanel()) : w.e->getDoublerPanel();
        auto state = [fader] { return fader->createAccessibilityHandler()->getCurrentState(); };
        test::check (state().isExpandable() && state().isCollapsed() && ! state().isExpanded(), "a fader with a panel says that it is closed");
        does (*fader, fader == &bar.gate ? "Gate" : "Doubler");
        w.frames (2);
        test::check (panel.isOpen() && state().isExpanded() && ! state().isCollapsed(), "a press opens it, and it says so");
        does (*fader, "again");
        w.frames (2);
        test::check (! panel.isOpen() && state().isCollapsed(), "and closes it");
    }
    test::check (! bar.output.createAccessibilityHandler()->getActions().contains (Action::press) && ! bar.output.createAccessibilityHandler()->getCurrentState().isExpandable(), "the Output has nothing to open");
    int opened = 0;
    bar.input.onExpand = bar.inMeter.onMenu = [&opened] { ++opened; };
    does (bar.input, "Input");
    does (bar.inMeter, "the input's meter");
    test::check (opened == 2, "both open the input's menu");
    bar.outMeter.update (1.0f, 1.0f, 0.016);
    does (bar.outMeter, "the output's meter");
    test::check (! bar.outMeter.hasClipped(), "a press puts its light out");

    does (w.pedals().getAddPlace(), "the place for a pedal");
    test::check (w.pedals().getPicker().isOpen(), "opens the pictures");
    w.e->showViewNow (View::effects);
    does (w.effects().getAddPlace(), "the place for an effect");
    test::check (w.effects().getPicker().isOpen(), "opens those of the rack");

    test::set (*w.p, ids::gateListen, 1.0f);
    w.tuner() = true;
    w.frames (30);
    does (bar.delta, "Delta");
    does (bar.muted, "Muted");
    test::check (w.get (ids::gateListen) < 0.5f && ! w.tuner(), "the marks end what they stand for");

    w.tuner() = true;
    auto* note = w.voice ("Note");
    test::check (note != nullptr, "the tuner's note");
    if (note == nullptr) return;
    const auto reads = note->createAccessibilityHandler();
    test::check (reads->getValueInterface() != nullptr && reads->getValueInterface()->isReadOnly(), "is to be read");
    w.frames (5);
    test::check (reads->getValueInterface()->getCurrentValueAsString() == "No note", "in silence: " + reads->getValueInterface()->getCurrentValueAsString());
    w.tunerView().hold (TunerView::hertz (40, -12.0f));
    w.frames (30);
    test::check (reads->getValueInterface()->getCurrentValueAsString() == "E2, 12 cents flat", reads->getValueInterface()->getCurrentValueAsString());
    w.tunerView().hold (TunerView::hertz (45, 0.5f));
    w.frames (60);
    test::check (reads->getValueInterface()->getCurrentValueAsString() == "A2, in tune", reads->getValueInterface()->getCurrentValueAsString());
    if (auto* close = w.voice ("Close")) does (*close, "the tuner's Close");
    test::check (! w.tuner(), "closes it");
});
