#include "Harness.h"

using namespace stg;

// Values typed by hand, the wheel and the trackpad, and what a screen reader finds: the same for every control.
static test::Suite typedValues ("gestures: typed values are read the way people write them", []
{
    StGuitarProcessor p;
    auto typed = [&p] (const juce::String& id, float now, const juce::String& text, float wanted, float tolerance = 0.006f)
    {
        test::set (p, id, now);
        auto& prm = p.param (id);
        const float n = prm.getValueForText (text), got = prm.convertFrom0to1 (n);
        test::check (std::isfinite (n) && std::abs (got - wanted) <= tolerance * juce::jmax (1.0f, std::abs (wanted)),
                     id + " at " + test::text (p, id, now) + ": \"" + text + "\" gives " + juce::String (got) + ", wanted " + juce::String (wanted));
    };
    const auto freq = ids::band (0, "freq"), gain = ids::band (0, "gain"), q = ids::band (0, "q");
    const auto minus = juce::String::charToString (0x2212);

    // decimal commas, thousands
    typed (ids::ampGain, 7.0f, "1,5", 1.5f);
    typed (ids::ampGain, 7.0f, "1.5", 1.5f);
    typed (ids::ampGain, 7.0f, ",5", 0.5f);
    typed (ids::inputGain, 0.0f, "-3,5 dB", -3.5f);
    typed (ids::inputGain, 0.0f, minus + "3,5", -3.5f);
    typed (q, 1.0f, "0,75", 0.75f);
    typed (freq, 100.0f, "1.234,5", 1234.5f);
    typed (freq, 100.0f, "1,234.5", 1234.5f);
    typed (freq, 100.0f, "1,234", 1234.0f);
    typed (freq, 100.0f, "1.234", 1234.0f);                     // 1.234 Hz is not there
    typed (freq, 100.0f, "1 234,5 Hz", 1234.5f);
    typed (freq, 100.0f, "12'500", 12500.0f);
    typed (freq, 100.0f, "1,234 kHz", 1234.0f);
    typed (ids::delayTime, 380.0f, "1,234", 1234.0f);
    typed (q, 1.0f, "1,234", 1.234f);

    // units in any case, or none
    typed (freq, 100.0f, "2k", 2000.0f);
    typed (freq, 100.0f, "2 KHZ", 2000.0f);
    typed (freq, 100.0f, "2.35kHz", 2350.0f);
    typed (freq, 100.0f, "2,35 khz", 2350.0f);
    typed (freq, 100.0f, "2k5", 2500.0f);
    typed (freq, 100.0f, "440hz", 440.0f);
    typed (freq, 100.0f, "a4", 440.0f);
    typed (freq, 100.0f, "E2", 82.41f);
    typed (freq, 100.0f, "Bb2", 116.54f);
    typed (freq, 2350.0f, "3", 3000.0f);                        // in the unit that is shown
    typed (freq, 2350.0f, "200", 200.0f);
    typed (freq, 155.0f, "3", 3000.0f);
    typed (ids::delayTime, 380.0f, "350ms", 350.0f);
    typed (ids::delayTime, 380.0f, "350 MS", 350.0f);
    typed (ids::delayTime, 380.0f, "0.35 s", 350.0f);
    typed (ids::delayTime, 380.0f, "0,35 sec", 350.0f);
    typed (ids::delayTime, 380.0f, "1.5", 1.5f);
    typed (ids::delayTime, 1200.0f, "1.5", 1500.0f);
    typed (ids::delayTime, 1200.0f, "5", 2000.0f);
    typed (ids::delayTime, 1200.0f, "350", 350.0f);
    typed (ids::reverbDecay, 2.4f, "3,5", 3.5f);
    typed (ids::reverbDecay, 2.4f, "350 ms", 0.35f);
    typed (ids::reverbDecay, 2.4f, "350", 0.35f);
    typed (ids::reverbDecay, 2.4f, "15", 12.0f);
    typed (ids::squeezeAttack, 0.2f, "200 us", 0.2f);
    typed (ids::inputGain, 0.0f, "2x", 6.02f);
    typed (ids::inputGain, 0.0f, "50%", -6.02f);
    typed (ids::inputGain, 0.0f, "+4DB", 4.0f);
    typed (ids::gateThreshold, -62.0f, "50", -50.0f);           // it has no levels above 0 dB: the minus is understood
    typed (ids::mic (0, "room"), -6.0f, "OFF", limits::roomOffDb);
    typed (ids::mic (0, "room"), -6.0f, "-inf", limits::roomOffDb);
    typed (ids::mic (0, "room"), -6.0f, minus + juce::String::charToString (0x221e), limits::roomOffDb);
    typed (ids::inputGain, 0.0f, "-inf dB", -24.0f);
    typed (ids::mic (0, "dist"), 2.0f, "35 mm", 3.5f);
    typed (ids::mic (0, "dist"), 2.0f, "2 in", 5.1f, 0.02f);
    typed (ids::mic (0, "pan"), 0.0f, "L30", -30.0f);
    typed (ids::mic (0, "pan"), 0.0f, "30l", -30.0f);
    typed (ids::mic (0, "pan"), 0.0f, "-30", -30.0f);
    typed (ids::mic (0, "pan"), 0.0f, "right", 100.0f);
    typed (ids::mic (0, "pan"), 20.0f, "Centre", 0.0f);
    typed (ids::mic (0, "pos"), 0.2f, "cap edge", 0.22f);
    typed (ids::mic (0, "pos"), 0.2f, "60", 0.6f);
    typed (ids::mic (0, "pos"), 0.2f, "0,6", 0.6f);
    typed (ids::compRatio, 4.0f, "2,5:1", 2.5f);
    typed (ids::compRatio, 4.0f, "inf:1", 20.0f);
    typed (ids::delayFeedback, 38.0f, "42,5 %", 42.5f);
    typed (ids::transposeSemitones, 0.0f, minus + "5 st", -5.0f);
    typed (ids::transposeSemitones, 0.0f, "+7", 7.0f);
    typed (gain, 2.0f, "99", 24.0f);

    // choices: the name in any case, or the start of only one
    typed (ids::ampModel, 0.0f, "reaper", 1.0f);
    typed (ids::ampModel, 0.0f, "sto", 4.0f);
    typed (ids::delayNote, 0.0f, "1/8 D", (float) getNoteValueNames().indexOf ("1/8 dotted"));
    typed (ids::mic (0, "model"), 0.0f, "ribbon", (float) MicModel::ribbon121);

    // nothing to read: everything stays where it is, for every parameter
    juce::StringArray moved;
    for (auto* a : p.getParameters())
    {
        auto* r = dynamic_cast<juce::RangedAudioParameter*> (a);
        if (r == nullptr || dynamic_cast<juce::AudioParameterBool*> (a) != nullptr || r->paramID == ids::oversampling) continue;
        r->setValue (0.7f);
        const float before = r->getValue();
        for (auto* text : { "", "   ", "-", ".", "hello", "dB", "?!", "1,2.3,4" })
            if (std::abs (r->getValueForText (text) - before) > 1.0e-5f) moved.addIfNotAlreadyThere (r->paramID + " (\"" + text + "\")");
        r->setValue (r->getDefaultValue());
    }
    test::check (moved.isEmpty(), "moved by text that is no value: " + moved.joinIntoString (", "));
});

namespace
{
    struct Window
    {
        std::unique_ptr<StGuitarProcessor> p = test::prepared();
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        StGuitarEditor* e = nullptr;

        explicit Window (View v, std::function<void (StGuitarProcessor&)> setup = {})
        {
            test::showView (*p, v);
            if (setup) setup (*p);
            ed.reset (p->createEditor());
            e = dynamic_cast<StGuitarEditor*> (ed.get());
            e->driveFramesManually();
            e->showViewNow (v);
            frames (30);
        }
        void frames (int n) { for (int i = 0; i < n; ++i) e->stepFrame (1.0 / 60.0); }

        /** Every control bound to a parameter that is to be seen now. */
        std::vector<ParameterControl*> controls()
        {
            std::vector<ParameterControl*> found;
            std::function<void (juce::Component&)> look = [&] (juce::Component& c)
            {
                if (! c.isVisible()) return;
                if (auto* k = dynamic_cast<ParameterControl*> (&c)) found.push_back (k);
                for (auto* child : c.getChildren()) look (*child);
            };
            look (e->getContent());
            return found;
        }
        ParameterControl* control (const juce::String& id)
        {
            for (auto* c : controls()) if (c->getParameter().getParameterID() == id) return c;
            return nullptr;
        }
    };

    /** What the host and the undo history get to see of one parameter. */
    struct Watch : private juce::AudioProcessorParameter::Listener
    {
        Watch (StGuitarProcessor& proc, juce::RangedAudioParameter& prm) : p (proc), param (prm)
        {
            p.apvts.copyState();
            steps = p.undoManager.getUndoDescriptions().size();
            param.addListener (this);
        }
        ~Watch() override { param.removeListener (this); }
        int begun = 0, ended = 0, changes = 0;
        int undoSteps() { p.apvts.copyState(); return p.undoManager.getUndoDescriptions().size() - steps; }

    private:
        void parameterValueChanged (int, float) override { ++changes; }
        void parameterGestureChanged (int, bool start) override { ++(start ? begun : ended); }
        StGuitarProcessor& p;
        juce::RangedAudioParameter& param;
        int steps = 0;
    };

    juce::MouseEvent mouse (juce::Component& c, juce::ModifierKeys mods = {})
    {
        const auto now = juce::Time::getCurrentTime();
        const auto at = c.getLocalBounds().getCentre().toFloat();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, 1, false);
    }

    constexpr float point = 0.5f / 256.0f;          // what a trackpad sends for each point the fingers move
    constexpr float notch = 0.5f;

    void event (juce::Component& c, float dx, float dy, bool smooth, bool inertial = false, juce::ModifierKeys mods = {})
    {
        c.mouseWheelMove (mouse (c, mods), test::wheelMove (dx, dy, smooth, inertial));
    }
    /** A swipe over `points` in `events` moves, up for more, and what follows when the fingers have left. */
    void swipe (juce::Component& c, float points, int events = 20, juce::ModifierKeys mods = {})
    {
        for (int i = 0; i < events; ++i) event (c, 0.0f, point * points / (float) events, true, false, mods);
        for (int i = 0; i < 40; ++i) event (c, 0.0f, point * points / (float) events * std::exp (-(float) i / 12.0f), true, true, mods);
    }

    enum class What { knob, list, flip };
    What whatIs (ParameterControl& c)
    {
        auto& p = c.getParameter();
        if (dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr) return What::flip;
        if (auto* h = dynamic_cast<HardwareControl*> (&c); h != nullptr && h->getKind() == HardwareControl::Kind::knob) return What::knob;    // a knob over notes
        return dynamic_cast<juce::AudioParameterChoice*> (&p) != nullptr ? What::list : What::knob;
    }
}

static test::Suite trackpad ("gestures: a swipe turns every control as slowly as the family's, as one edit", []
{
    int knobs = 0, lists = 0, switches = 0;
    for (View v : { View::pedals, View::amp, View::cab, View::eq, View::effects })
    {
        Window w (v, [v] (StGuitarProcessor& p) { if (v == View::eq) p.uiState.setProperty ("eqBand", 3, nullptr); });
        if (v == View::eq) { w.e->getViewState().setEqBand (3); w.frames (30); }
        for (auto* c : w.controls())
        {
            auto& prm = c->getParameter();
            const juce::String name = juce::String (viewName (v)) + ", " + prm.paramID;
            const auto what = whatIs (*c);
            const auto rounded = [&prm] (float n) { return prm.convertTo0to1 (prm.convertFrom0to1 (n)); };
            prm.setValueNotifyingHost (what == What::knob ? 0.4f : 0.0f);
            const float before = prm.getValue();
            Watch seen (*w.p, prm);
            if (what == What::knob)
            {
                ++knobs;
                const auto& range = prm.getNormalisableRange();
                const float step = 0.0005f + range.interval / (range.end - range.start);
                swipe (*c, 48.0f);
                const float three = prm.getValue() - before, wanted = rounded (st::feel::wheelTarget (prm, before, 3.0f)) - before;
                test::check (three > 0.0f && std::abs (three - wanted) < step, name + ": 48 points are three notches, " + juce::String (three, 4) + " of " + juce::String (wanted, 4));
                // what comes after the fingers have left moves nothing; another swipe right after is still the same turn
                swipe (*c, 43.0f, 5);
                c->finish();
                test::check (seen.begun == 1 && seen.ended == 1, name + ": one edit for the host, not " + juce::String (seen.begun) + "/" + juce::String (seen.ended));
                test::check (seen.undoSteps() == 1, name + ": one undo step, not " + juce::String (seen.undoSteps()));
                const float now = prm.getValue();
                swipe (*c, 48.0f, 20, juce::ModifierKeys::shiftModifier);
                c->finish();
                test::check (std::abs (prm.getValue() - rounded (st::feel::wheelTarget (prm, now, 3.0f * st::feel::wheelFine))) < step, name + ": Shift is fine");
                const float all = 17.0f * (st::feel::isDecibels (prm) ? (range.end - range.start) / st::feel::wheelDb : 1.0f / st::feel::wheelStep);
                swipe (*c, -all, 100);
                const float low = prm.getValue();
                swipe (*c, all, 100);
                test::check (low < 0.001f && prm.getValue() > 0.999f, name + ": from one end to the other (" + juce::String (low) + ", " + juce::String (prm.getValue()) + ")");
                c->finish();
            }
            else if (what == What::flip)
            {
                ++switches;
                for (float way : { 48.0f, -48.0f, 48.0f }) swipe (*c, way);
                event (*c, 0.0f, 0.25f, false);
                c->finish();
                test::check (seen.changes == 0 && seen.begun == 0, name + ": the wheel never flips a switch");
            }
            else
            {
                ++lists;
                swipe (*c, 20.0f);
                c->finish();
                test::check (seen.changes <= 1 && seen.begun <= 1 && seen.begun == seen.ended, name + ": one step for the length of a notch, not " + juce::String (seen.changes));
                Watch touched (*w.p, prm);
                for (int i = 0; i < 30; ++i) event (*c, 0.0f, (i % 2 == 0 ? 1.0f : -1.0f) * point * 4.0f, true);
                c->finish();
                test::check (touched.changes == 0, name + ": trembling fingers change nothing");
            }
        }
    }
    test::check (knobs > 45 && lists > 5 && switches > 15, "all of them: " + juce::String (knobs) + " knobs, " + juce::String (lists) + " lists, " + juce::String (switches) + " switches");
});

static test::Suite notches ("gestures: a notch of a wheel is a small step", []
{
    Window w (View::amp);
    auto& gain = *w.control (ids::ampGain);
    auto& prm = gain.getParameter();
    prm.setValueNotifyingHost (0.4f);
    Watch seen (*w.p, prm);
    event (gain, 0.0f, notch, false);
    test::check (std::abs (prm.getValue() - 0.405f) < 0.0005f, "a notch is half a percent of the travel: " + juce::String (prm.getValue()));
    for (int i = 0; i < 4; ++i) event (gain, 0.0f, notch, false);
    test::check (std::abs (prm.getValue() - 0.425f) < 0.0005f, "five of them five");
    event (gain, 0.0f, -notch, false);
    test::check (seen.begun == 1 && seen.ended == 0, "all in one edit that is still going on");
    // it ends by itself a moment after the last one
    juce::Thread::sleep (st::WheelTurn::pauseMs + 120);           // (a busy machine lets the turn begin its wait late)
    juce::Timer::callPendingTimersSynchronously();
    test::check (seen.ended == 1 && seen.undoSteps() == 1, "and is over a moment later: " + juce::String (seen.ended) + ", " + juce::String (seen.undoSteps()) + " undo steps");
    test::check (w.p->undoManager.getUndoDescription().startsWith ("Amp Gain"), "the step has the knob's name: " + w.p->undoManager.getUndoDescription());
    // with Shift the system sends the turn sideways, up still positive
    float before = prm.getValue();
    event (gain, notch, 0.0f, false, false, juce::ModifierKeys::shiftModifier);
    test::check (std::abs (prm.getValue() - before - 0.005f * st::feel::wheelFine) < 0.0006f, "Shift: a quarter of it, the same way");
    gain.finish();
    // reversed by the system: the fingers' own direction counts
    before = prm.getValue();
    gain.mouseWheelMove (mouse (gain), { 0.0f, -0.5f, true, false, false });
    test::check (prm.getValue() > before, "a reversed wheel turns it the way the fingers go");

    // another edit ends the turn first, and each stays a step of its own
    Window g (View::amp);
    auto& a = *g.control (ids::ampLow);
    auto& b = *g.control (ids::ampMid);
    Watch both (*g.p, a.getParameter());
    const float low = test::get (*g.p, ids::ampLow), mid = test::get (*g.p, ids::ampMid);
    event (a, 0.0f, notch, false);
    event (b, 0.0f, notch, false);
    test::check (both.ended == 1, "turning another knob ends the first one's turn");
    b.finish();
    test::check (both.undoSteps() == 2, "two undo steps: " + juce::String (both.undoSteps()));
    g.p->undoManager.undo();
    test::check (std::abs (test::get (*g.p, ids::ampMid) - mid) < 0.01f && test::get (*g.p, ids::ampLow) > low + 0.02f, "undo takes back the second alone");
    // the window closes in the middle of a turn: the host hears its end
    event (*g.control (ids::ampLow), 0.0f, notch, false);
    g.ed.reset();
    test::check (both.begun == both.ended, "closing the window ends the turn");

    // lists: one step for each notch; a switch never answers
    Window fx (View::effects);
    auto& type = *fx.control (ids::reverbType);
    type.getParameter().setValueNotifyingHost (0.0f);
    event (type, 0.0f, notch, false);
    event (type, 0.0f, notch, false);
    test::check (juce::roundToInt (test::get (*fx.p, ids::reverbType)) == 2, "two notches, two entries on");
    const float was = test::get (*fx.p, ids::delaySync);
    for (float way : { -notch, notch })
    {
        event (*fx.control (ids::delaySync), 0.0f, way, false);
        test::check (juce::exactlyEqual (test::get (*fx.p, ids::delaySync), was), "a switch stays");
    }
});

static test::Suite takenBack ("gestures: undo right after a click takes back the click, and nothing else", []
{
    // The state takes over what the parameters do only now and then, seldom after a rest: nobody has to wait for that.
    Window w (View::amp);
    auto& p = *w.p;
    auto& view = w.e->getViewState();
    const auto left = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    const auto choose = [&p] (const juce::String& id, float value)      // as a menu does it
    {
        auto& prm = p.param (id);
        p.beginUndoStep (prm.getName (64));
        prm.beginChangeGesture();
        prm.setValueNotifyingHost (prm.convertTo0to1 (value));
        prm.endChangeGesture();
    };
    struct Act { const char* name; juce::String id; std::function<void()> act; };
    const Act acts[] {
        { "a switch", ids::ampBright, [&] { auto& c = *w.control (ids::ampBright); c.mouseDown (mouse (c, left)); c.mouseUp (mouse (c, left)); } },
        { "a knob put back", ids::ampLow, [&] { auto& c = *w.control (ids::ampLow); c.mouseDown (mouse (c, left.withFlags (juce::ModifierKeys::altModifier))); c.mouseUp (mouse (c, left)); } },
        { "a turn of the wheel", ids::ampMid, [&] { auto& c = *w.control (ids::ampMid); event (c, 0.0f, notch, false); c.finish(); } },
        { "a section's switch", ids::pedalsOn, [&] { view.toggleSection (View::pedals); } },
        { "a choice in a menu", ids::mic (0, "model"), [&] { choose (ids::mic (0, "model"), (float) MicModel::ribbon121); } },
        { "a cab for both sides", ids::cab (1), [&] { dynamic_cast<CabView&> (w.e->getViewComponent (View::cab)).chooseCab (CabModel::chime2x12, true, true); } } };
    test::set (p, ids::ampLow, 9.0f);
    float gain = 3.0f;
    for (auto& a : acts)
    {
        choose (ids::ampGain, gain += 0.5f);
        p.apvts.copyState();                        // a rest
        const float before = p.param (a.id).getValue();
        a.act();
        const bool changed = std::abs (p.param (a.id).getValue() - before) > 1.0e-4f;
        p.undoManager.undo();
        test::check (changed && std::abs (p.param (a.id).getValue() - before) < 1.0e-4f, juce::String (a.name) + ": it is taken back");
        test::check (std::abs (test::get (p, ids::ampGain) - gain) < 0.05f, juce::String (a.name) + ": the gain set before it stays: " + juce::String (test::get (p, ids::ampGain)));
        test::check (p.undoManager.canRedo(), juce::String (a.name) + ": and it can be done again");
    }
});

static test::Suite typing ("gestures: a field takes what can be read, and leaves the rest as it was", []
{
    Window w (View::amp);
    auto& gain = *w.control (ids::ampGain);
    auto& prm = gain.getParameter();
    auto field = [&gain]() -> juce::TextEditor*
    {
        for (auto* c : gain.getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (c)) return t;
        return nullptr;
    };
    auto type = [&] (const juce::String& text)
    {
        gain.mouseDoubleClick (mouse (gain, juce::ModifierKeys::leftButtonModifier));
        auto* t = field();
        test::check (t != nullptr, "a double-click opens a field");
        if (t == nullptr) return;
        t->setText (text, false);
        t->onReturnKey();
    };
    test::set (*w.p, ids::ampGain, 3.46f);
    Watch seen (*w.p, prm);
    for (auto* text : { "", "loud", "3.5" })         // "3.5" is what it shows already
    {
        type (text);
        test::check (std::abs (test::get (*w.p, ids::ampGain) - 3.46f) < 0.001f, "\"" + juce::String (text) + "\" leaves the exact value");
    }
    test::check (seen.begun == 0 && seen.undoSteps() == 0, "and is no edit for the host or the undo history");
    type ("4,2");
    test::check (std::abs (test::get (*w.p, ids::ampGain) - 4.2f) < 0.001f && seen.begun == 1 && seen.undoSteps() == 1, "\"4,2\" is one");

    // a click elsewhere takes what is in the field, before what is clicked there begins
    gain.mouseDoubleClick (mouse (gain, juce::ModifierKeys::leftButtonModifier));
    field()->setText ("6.6", false);
    auto& low = *w.control (ids::ampLow);
    low.mouseDown (mouse (low, juce::ModifierKeys::leftButtonModifier));
    test::check (std::abs (test::get (*w.p, ids::ampGain) - 6.6f) < 0.001f, "a click on another knob takes the typed value");
    low.mouseUp (mouse (low, juce::ModifierKeys::leftButtonModifier));
});

static test::Suite spoken ("gestures: a screen reader gets a name, a value and the ways to change it", []
{
    // up and down as the system does them: a step of the control's own range
    auto step = [] (juce::AccessibilityHandler& h, double by)
    {
        auto& v = *h.getValueInterface();
        v.setValue (juce::jlimit (v.getRange().getMinimumValue(), v.getRange().getMaximumValue(), v.getCurrentValue() + by * v.getRange().getInterval()));
    };
    int knobs = 0, switches = 0, lists = 0;
    for (auto view : { View::pedals, View::amp, View::cab, View::eq, View::effects })
    {
        Window w (view);
        if (view == View::pedals) w.e->getGatePanel().setOpen (true);
        std::map<juce::String, juce::String> named;
        for (auto* c : w.controls())
        {
            auto& p = c->getParameter();
            const auto id = p.getParameterID();
            const auto h = c->createAccessibilityHandler();
            auto* value = h->getValueInterface();
            test::check (h->getTitle().isNotEmpty() && value != nullptr && value->getCurrentValueAsString().isNotEmpty() && h->getHelp().isNotEmpty(), id + ": \"" + h->getTitle() + "\", \"" + (value != nullptr ? value->getCurrentValueAsString() : juce::String()) + "\"");
            if (! c->isEnabled())
            {
                // it rests: there to be read, not to be used
                const float was = p.getValue();
                h->getActions().invoke (juce::AccessibilityActionType::press);
                test::check (value != nullptr && value->isReadOnly() && juce::exactlyEqual (p.getValue(), was), id + ": rests, and a press does nothing");
                continue;
            }
            if (value == nullptr || value->isReadOnly()) continue;
            test::check (h->getActions().contains (juce::AccessibilityActionType::showMenu), id + ": its menu");
            const auto role = h->getRole();
            if (role == juce::AccessibilityRole::slider)
            {
                const float from = p.getValue();
                const double up = value->getCurrentValue() < 0.5 ? 1.0 : -1.0;
                Watch seen (*w.p, p);
                step (*h, up);
                const float to = p.getValue();
                test::check (up * (to - from) > 0.0 && seen.begun == 1 && seen.ended == 1 && seen.undoSteps() == 1, id + ": a step, one edit");
                step (*h, -up);
                test::check (std::abs (p.getValue() - from) < 0.03f, id + ": and back");
                ++knobs;
            }
            else if (role == juce::AccessibilityRole::toggleButton)
            {
                const bool was = h->getCurrentState().isChecked();
                h->getActions().invoke (juce::AccessibilityActionType::press);
                test::check (h->getCurrentState().isCheckable() && h->getCurrentState().isChecked() != was && (p.getValue() >= 0.5f) != was, id + ": pressing turns it over");
                h->getActions().invoke (juce::AccessibilityActionType::press);
                test::check (h->getCurrentState().isChecked() == was, id + ": and back");
                ++switches;
            }
            else
            {
                test::check ((role == juce::AccessibilityRole::radioButton || role == juce::AccessibilityRole::comboBox) && h->getActions().contains (juce::AccessibilityActionType::press), id + ": can be pressed");
                if (role == juce::AccessibilityRole::radioButton) test::check (named.emplace (h->getTitle(), id).second, id + ": a name of its own, " + h->getTitle());
                ++lists;
            }
        }
    }
    test::check (knobs > 60 && switches > 15 && lists > 10, juce::String (knobs) + " knobs, " + juce::String (switches) + " switches, " + juce::String (lists) + " lists and choices");

    // what is no parameter's control
    Window w (View::amp);
    const auto views = w.e->getBar().notch.createAccessibilityHandler();
    test::check (views->getTitle() == "View" && views->getValueInterface()->getCurrentValueAsString() == "Amp", "the notch: " + views->getValueInterface()->getCurrentValueAsString());
    step (*views, 1.0);
    test::check (w.e->getViewState().view() == View::cab && views->getValueInterface()->getCurrentValueAsString() == "Cab", "up: the next view");
    test::set (*w.p, ids::eqOn, 0.0f);
    step (*views, 1.0);
    test::check (views->getValueInterface()->getCurrentValueAsString() == "EQ, off", "one that is off says so");
    test::set (*w.p, ids::eqOn, 1.0f);
    w.frames (30);

    juce::Component* bands = nullptr;
    auto& eq = w.e->getViewComponent (View::eq);
    for (auto* c : eq.getChildren()) if (c->getTitle() == "EQ bands") bands = c;
    test::check (bands != nullptr, "the EQ's bands");
    if (bands == nullptr) return;
    const auto list = bands->createAccessibilityHandler();
    w.e->getViewState().setEqBand (eqbands::inOrder (*w.p)[0]);
    const auto first = list->getValueInterface()->getCurrentValueAsString();
    step (*list, 1.0);
    const int before = eqbands::count (*w.p);
    test::check (w.e->getViewState().eqBand() == eqbands::inOrder (*w.p)[1] && list->getValueInterface()->getCurrentValueAsString() != first, first + "; then " + list->getValueInterface()->getCurrentValueAsString());
    list->getActions().invoke (juce::AccessibilityActionType::press);
    test::check (eqbands::count (*w.p) == before + 1, "pressing adds one: " + list->getValueInterface()->getCurrentValueAsString());
});

static test::Suite footer ("gestures: the oversampling is found in the footer and in the settings", []
{
    Window w (View::amp);
    auto& f = w.e->getFooter();
    test::check (f.getTooltip().isEmpty(), "nothing under the pointer, no tooltip");
    const auto now = juce::Time::getCurrentTime();
    const auto at = f.getLocalBounds().getCentre().toFloat();
    f.mouseMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &f, &f, now, at, now, 1, false));
    test::check (f.getTooltip().contains ("Click"), "over it: " + f.getTooltip());
    for (float way : { notch, -notch }) event (f, 0.0f, way, false);
    test::check (test::get (*w.p, ids::oversampling) < 0.5f, "the wheel leaves what changes the latency alone");
    auto entries = [] (const juce::PopupMenu& m)
    {
        juce::StringArray names;
        for (juce::PopupMenu::MenuItemIterator i (m); i.next();) if (! i.getItem().isSectionHeader) names.add (i.getItem().text + (i.getItem().isTicked ? "*" : ""));
        return names;
    };
    auto menu = f.oversamplingMenu();
    test::check (entries (menu).size() == oversamplingNames.size() && entries (menu).joinIntoString (" ").contains ("*"), entries (menu).joinIntoString (", "));
    for (juce::PopupMenu::MenuItemIterator i (menu); i.next();) if (i.getItem().text == oversamplingNames[2]) i.getItem().action();
    test::check (juce::roundToInt (test::get (*w.p, ids::oversampling)) == 2 && f.latencyText().startsWith (oversamplingNames[2]), "chosen: " + f.latencyText());
});
