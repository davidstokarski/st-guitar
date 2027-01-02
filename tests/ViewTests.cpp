#include "Harness.h"
#include "Guitar.h"

using namespace stg;

// The Pedals and Effects views and the tuner's panel (branch build/views): their controls, dragging, taking off and adding,
// the tuner, the time a frame takes, and pictures of their states.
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
        PedalsView& pedals() { return dynamic_cast<PedalsView&> (e->getViewComponent (View::pedals)); }
        EffectsView& effects() { return dynamic_cast<EffectsView&> (e->getViewComponent (View::effects)); }
        TunerView* tuner()
        {
            for (auto* c : e->getContent().getChildren())
                if (auto* t = dynamic_cast<TunerView*> (c)) return t;
            return nullptr;
        }
    };

    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier,
                            juce::Point<float> down = {}, bool dragged = false)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure,
                                 juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation,
                                 juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now,
                                 down.isOrigin() ? at : down, now, 1, dragged);
    }

    /** Presses, drags by `by` and lets go, as the mouse would. */
    void dragBy (juce::Component& c, juce::Point<float> by, juce::ModifierKeys extra = {})
    {
        const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | extra.getRawFlags());
        const auto at = c.getLocalBounds().getCentre().toFloat();
        c.mouseDown (mouse (c, at, mods));
        for (int i = 1; i <= 4; ++i) c.mouseDrag (mouse (c, at + by * ((float) i / 4.0f), mods, at, true));
        c.mouseUp (mouse (c, at + by, mods, at, true));
    }

    void click (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (mouse (c, at, mods));
        c.mouseUp (mouse (c, at, mods));
    }

    void wheel (juce::Component& c, float dy)
    {
        c.mouseWheelMove (mouse (c, c.getLocalBounds().getCentre().toFloat(), {}), test::wheelMove (0.0f, dy));
    }

    float norm (StGuitarProcessor& p, const juce::String& id) { return p.param (id).getValue(); }

    /** Checks the gestures of a knob: drag up raises it, Shift is finer, Alt-click resets, the wheel nudges. */
    void checkKnob (StGuitarProcessor& p, HardwareControl* k, const juce::String& what)
    {
        test::check (k != nullptr && k->isVisible() && ! k->getBounds().isEmpty(), what + ": there is a knob");
        if (k == nullptr) return;
        const auto id = k->getParameter().getParameterID();
        auto& prm = k->getParameter();
        const auto& range = prm.getNormalisableRange();
        const float pixels = k->played ? (float) k->getHeight() : st::feel::pixelsFor (prm), step = 0.002f + range.interval / (range.end - range.start);
        prm.setValueNotifyingHost (0.4f);
        const float v0 = norm (p, id);
        dragBy (*k, { 0.0f, -0.3f * pixels });
        const float v1 = norm (p, id);
        test::check (std::abs (v1 - v0 - 0.3f) < step, what + ": dragging up turns it up, as slowly as every control (" + juce::String (v0) + " -> " + juce::String (v1) + ")");
        dragBy (*k, { 0.0f, 0.5f * pixels }, juce::ModifierKeys::shiftModifier);
        test::check (std::abs (v1 - norm (p, id) - 0.5f * st::feel::fine) < step, what + ": Shift is fine (" + juce::String (v1) + " -> " + juce::String (norm (p, id)) + ")");
        click (*k, k->getLocalBounds().getCentre().toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier));
        test::check (std::abs (norm (p, id) - k->getParameter().getDefaultValue()) < 1.0e-4f, what + ": Alt-click resets");
        click (*k, k->getLocalBounds().getCentre().toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::commandModifier));
        test::check (std::abs (norm (p, id) - k->getParameter().getDefaultValue()) < 1.0e-4f, what + ": Cmd-click resets");
        const float before = norm (p, id);
        wheel (*k, 0.2f);
        test::check (norm (p, id) > before || before > 0.999f, what + ": the wheel nudges it");
        test::check (k->getTooltip().isNotEmpty(), what + ": has a tooltip");
    }

    void checkToggle (StGuitarProcessor& p, HardwareControl* t, const juce::String& what)
    {
        test::check (t != nullptr && t->isVisible(), what + ": there is a switch");
        if (t == nullptr) return;
        const auto id = t->getParameter().getParameterID();
        const bool before = norm (p, id) >= 0.5f;
        click (*t, t->getLocalBounds().getCentre().toFloat());
        test::check ((norm (p, id) >= 0.5f) != before, what + ": a click turns it over");
        click (*t, t->getLocalBounds().getCentre().toFloat());
        test::check ((norm (p, id) >= 0.5f) == before, what + ": and back");
        for (float dy : { 0.5f, 0.5f, -0.5f, -0.5f }) { wheel (*t, dy); test::check ((norm (p, id) >= 0.5f) == before, what + ": the wheel leaves it alone"); }
        test::check (t->getTooltip().isNotEmpty(), what + ": has a tooltip");
    }

    /** The items of a menu that can be chosen, and how many there are in all. */
    std::pair<juce::StringArray, int> items (const juce::PopupMenu& m)
    {
        juce::StringArray enabled;
        int all = 0;
        for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
        {
            ++all;
            if (it.getItem().isEnabled) enabled.add (it.getItem().text);
        }
        return { enabled, all };
    }

    /** A point of a hardware's art in a control's own coordinates. */
    juce::Point<float> artPoint (Hardware& h, HardwareControl& c, juce::Point<float> art)
    {
        return art.transformedBy (h.toLocal()) - c.getPosition().toFloat();
    }
}

namespace
{
    /** Every pedal and every unit of the rack, in the window's two views. */
    void forAllHardware (Window& w, const std::function<void (Hardware&, const juce::String&)>& look)
    {
        for (int i = 0; i < (int) PedalId::count; ++i) look (w.pedals().getPedal ((PedalId) i), pedalName ((PedalId) i));
        for (int i = 0; i < (int) RackId::count; ++i) look (w.effects().getUnit ((RackId) i), rackName ((RackId) i));
    }

    void everythingThere (StGuitarProcessor& p)
    {
        p.setBoard (boardFromText ("transpose,bend,thicken,squeeze,phaser,chug,growl,soft,drive"));
        p.setRack (rackFromText ("chorus,delay,reverb,comp"));
    }

    juce::TextEditor* fieldIn (juce::Component& c)
    {
        juce::TextEditor* found = nullptr;
        for (auto* child : c.getChildren()) if (auto* f = dynamic_cast<juce::TextEditor*> (child)) found = f;
        return found;
    }

    float widthOf (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }
}

static test::Suite valuesWhole ("views: the value of a touched knob, and the field it is typed in, are seen whole", []
{
    Window w (View::effects, everythingThere);
    w.e->showViewNow (View::pedals);
    w.frames (10);
    int values = 0, fields = 0;
    forAllHardware (w, [&] (Hardware& h, const juce::String& name)
    {
        for (auto& c : h.getControls())
        {
            if (c->getKind() != HardwareControl::Kind::knob) continue;
            const auto& prm = c->getParameter();
            const auto what = name + " " + prm.getParameterID();
            // the control is all that is painted of the value
            juce::StringArray cut;
            for (int i = 0; i <= 500; ++i)
            {
                const auto text = withMinus (prm.getText ((float) i / 500.0f, 32));
                const auto box = c->valueBox (text);
                if (box.isEmpty()) continue;
                ++values;
                if (! c->getBounds().toFloat().contains (box.transformedBy (h.toLocal()).reduced (0.6f))) cut.addIfNotAlreadyThere (text);
            }
            test::check (cut.isEmpty(), what + (cut.isEmpty() ? juce::String (": its value is whole") : ": cut off at " + juce::String (cut.size()) + " values, as " + cut[0]));
            // the field stands in the hardware, not in the control, which is often smaller
            const auto old = fieldIn (h);
            c->mouseDoubleClick (mouse (*c, c->getLocalBounds().getCentre().toFloat()));
            const auto* field = fieldIn (h);
            test::check (field != nullptr && field != old, what + ": a double-click opens a field");
            if (field == nullptr) continue;
            const float room = (float) (field->getWidth() - 2 * field->getLeftIndent() - field->getBorder().getLeftAndRight());
            test::check (h.getLocalBounds().contains (field->getBounds()), what + ": the field is whole, " + field->getBounds().toString());
            test::check (widthOf (field->getFont(), field->getText()) <= room, what + ": what is in it fits, " + field->getText());
            ++fields;
        }
    });
    test::check (values > 14000 && fields > 35, juce::String (values) + " values, " + juce::String (fields) + " fields");

    // the longest that is typed: the delay's note
    auto& p = *w.p;
    auto& delay = w.effects().getUnit (RackId::delay);
    test::set (p, ids::delaySync, 1.0f);
    test::set (p, ids::delayNote, (float) getNoteValueNames().indexOf ("1/8 dotted"));
    w.e->showViewNow (View::effects);
    w.frames (30);
    auto* note = delay.findControl (ids::delayNote);
    note->mouseDoubleClick (mouse (*note, note->getLocalBounds().getCentre().toFloat()));
    if (auto* field = fieldIn (delay))
    {
        test::check (field->getText() == "1/8 dotted" && widthOf (field->getFont(), field->getText()) < (float) (field->getWidth() - 8), "\"1/8 dotted\" has room");
        field->setText ("1/4", false);
    }
    // a click into the field is no end of it; one elsewhere takes what is in it, and so does another field
    const auto is = [&p] (const juce::String& id) { auto& prm = p.param (id); return prm.getText (prm.getValue(), 32); };
    note->finish();
    test::check (is (ids::delayNote) == "1/4", "it is taken: " + is (ids::delayNote));
    auto &feedback = *delay.findControl (ids::delayFeedback), &tone = *delay.findControl (ids::delayTone);
    feedback.mouseDoubleClick (mouse (feedback, feedback.getLocalBounds().getCentre().toFloat()));
    const auto type = [&delay] (const juce::String& text)
    {
        auto* field = fieldIn (delay);
        test::check (field != nullptr, "there is a field for " + text);
        if (field != nullptr) field->setText (text, false);
    };
    type ("64");
    tone.mouseDoubleClick (mouse (tone, tone.getLocalBounds().getCentre().toFloat()));
    test::check (std::abs (test::get (p, ids::delayFeedback) - 64.0f) < 0.1f, "opening another field takes the value: " + juce::String (test::get (p, ids::delayFeedback)));
    type ("3.5");
    const float was = test::get (p, ids::delayTone);
    click (feedback, feedback.getLocalBounds().getCentre().toFloat());
    test::check (std::abs (test::get (p, ids::delayTone) - was) > 0.01f, "so does a click on another knob");

    // a knob that goes takes the field over it with it
    test::runMessages (0.05);
    note->mouseDoubleClick (mouse (*note, note->getLocalBounds().getCentre().toFloat()));
    test::check (note->isTyping(), "the note is typed again");
    test::set (p, ids::delaySync, 0.0f);
    w.frames (30);
    test::runMessages (0.05);
    test::check (! note->isTyping() && fieldIn (delay) == nullptr, "without Sync neither the note nor its field is left");

    // what is chosen in the window is chosen by clicking: no field for it
    for (auto [unit, id] : { std::pair { RackId::delay, ids::delayType }, std::pair { RackId::reverb, ids::reverbType }, std::pair { RackId::chorus, ids::chorusMode } })
    {
        auto& h = w.effects().getUnit (unit);
        auto* c = h.findControl (id);
        const auto* old = fieldIn (h);
        const int count = h.getNumChildComponents();
        c->mouseDoubleClick (mouse (*c, artPoint (h, *c, w.effects().getUnit (unit).lampPoint (1))));
        test::check (fieldIn (h) == old && h.getNumChildComponents() == count, id + ": a double-click on a lamp opens no field");
    }
});

static test::Suite lettering ("views: the lettering on the pedals and in the rack stands free, and can be read", []
{
    Window w (View::effects, everythingThere);
    w.frames (10);
    constexpr float u = art::kMockupUnit;
    test::check (hw::captionSize * u >= 8.5f, "captions are about 9 px high: " + juce::String (hw::captionSize * u));
    forAllHardware (w, [&] (Hardware& h, const juce::String& name)
    {
        // what is drawn and what is written, each for itself, on what they lie on
        constexpr float scale = 2.0f;
        const auto picture = [&h] (const std::function<void (juce::Graphics&)>& draw)
        {
            juce::Image img (juce::Image::ARGB, juce::roundToInt (scale * (float) h.getWidth()), juce::roundToInt (scale * (float) h.getHeight()), true);
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (scale));
            draw (g);
            return img;
        };
        const auto drawn = picture ([&h] (juce::Graphics& g) { g.fillAll (style::hardwareFace()); h.body.paint (g, 0.0f); });
        const auto written = picture ([&h] (juce::Graphics& g) { h.ink.paint (g, 0.0f); });
        const juce::Image::BitmapData lines (drawn, juce::Image::BitmapData::readOnly), letters (written, juce::Image::BitmapData::readOnly);
        const auto bright = [&lines] (int x, int y) { return lines.getPixelColour (x, y).getBrightness(); };
        int crossed = 0, all = 0;
        juce::Point<int> where;
        for (int y = 3; y < drawn.getHeight() - 3; ++y)
            for (int x = 3; x < drawn.getWidth() - 3; ++x)
            {
                if (letters.getPixelColour (x, y).getAlpha() < 100) continue;
                ++all;
                // a line stands out from what is beside it
                float least = 1.0f;
                for (int d : { -3, 3 }) least = juce::jmin (least, bright (x + d, y), bright (x, y + d));
                if (bright (x, y) - least > 0.025f) { ++crossed; where = { x, y }; }
            }
        test::check (all > 500 && crossed <= 2, name + ": no line runs through its lettering (" + juce::String (crossed) + " of " + juce::String (all) + " pixels, at " + where.toString() + ")");

        // the captions of its knobs keep clear of each other
        for (auto& a : h.getControls())
        {
            if (a->getKind() != HardwareControl::Kind::knob || ! a->isVisible()) continue;
            const auto cap = a->valueBox ({}).reduced (4.0f, 5.0f);
            // each end of a caption belongs to its own knob
            for (const float x : { cap.getX() + 1.0f, cap.getRight() - 1.0f })
                if (const auto at = juce::Point<float> (x, cap.getCentreY()).transformedBy (h.toLocal()).roundToInt(); ! cap.isEmpty())
                    test::check (h.getComponentAt (at) == a.get(), name + ": a click on the caption of " + a->getParameter().getParameterID() + " is one on its knob");
            for (auto& b : h.getControls())
            {
                if (a == b || b->getKind() != HardwareControl::Kind::knob || ! b->isVisible() || a->getParameter().getParameterID() == b->getParameter().getParameterID()) continue;
                test::check (cap.isEmpty() || ! cap.expanded (2.0f).intersects (b->valueBox ({}).reduced (4.0f, 5.0f)), name + ": " + a->getParameter().getParameterID() + " and " + b->getParameter().getParameterID() + " stand apart");
            }
        }
    });
    // the names beside the lamps end inside their window
    for (auto [unit, names] : { std::pair { RackId::delay, &delayTypeNames }, std::pair { RackId::reverb, &reverbTypeNames }, std::pair { RackId::chorus, &chorusModeNames } })
    {
        auto& h = w.effects().getUnit (unit);
        const auto inner = h.window().reduced (3.0f);
        for (int i = 0; i < names->size(); ++i)
        {
            const auto at = h.lampPoint (i);
            const float left = at.x + 12.0f, right = left + hw::captionWidth ((*names)[i]);
            test::check (right <= inner.getRight() - 3.0f && at.y - 0.5f * hw::captionSize > inner.getY() && at.y + 0.5f * hw::captionSize < inner.getBottom(), (*names)[i] + " fits: " + juce::String (inner.getRight() - right) + " to the right");
            for (int k = 0; k < names->size(); ++k)
                if (k != i && std::abs (h.lampPoint (k).y - at.y) < 1.0f && h.lampPoint (k).x > at.x) test::check (right < h.lampPoint (k).x - 8.0f, (*names)[i] + " ends before the next lamp");
        }
    }
});

//==============================================================================
static test::Suite pedalControls ("views: the pedal's knobs and footswitch set its parameters", []
{
    Window w (View::pedals);
    auto& p = *w.p;
    auto& pedal = w.pedals().getPedal (PedalId::drive);
    test::check (pedal.isVisible() && pedal.getWidth() > 150 && pedal.getHeight() > 300, "the Drive stands on the board");
    checkKnob (p, pedal.findControl (ids::driveDrive), "Drive");
    checkKnob (p, pedal.findControl (ids::driveLevel), "Level");
    checkKnob (p, pedal.findControl (ids::driveTone), "Tone");
    checkToggle (p, pedal.findControl (ids::driveOn), "Footswitch");
    // the lamp follows the switch (eased)
    test::set (p, ids::driveOn, 0.0f);
    w.frames (40);
    test::check (pedal.isOn() < 0.01f && pedal.glow() < 0.01f, "off: the lamp is out and the pedal stops glowing");
    test::set (p, ids::driveOn, 1.0f);
    w.frames (2);
    test::check (pedal.isOn() > 0.05f && pedal.isOn() < 0.99f, "on: the lamp eases in");
    w.frames (40);
    test::check (pedal.isOn() > 0.99f && std::abs (pedal.glow() - 0.7f) < 0.01f, "and glows with the level");
    // a typed value goes through the parameter's text
    auto& level = p.param (ids::driveLevel);
    test::check (level.getValueForText ("5") > 0.45f && level.getValueForText ("5") < 0.55f, "a typed value is understood");
});

static test::Suite chorusControls ("views: the Chorus's knobs and lamps set their parameters", []
{
    Window w (View::effects, [] (StGuitarProcessor& p) { p.setRack (rackFromText ("chorus,delay")); });
    auto& p = *w.p;
    auto& chorus = w.effects().getUnit (RackId::chorus);
    for (auto* id : { &ids::chorusRate, &ids::chorusDepth, &ids::chorusTone, &ids::chorusWidth, &ids::chorusMix })
        checkKnob (p, chorus.findControl (*id), "Chorus " + *id);
    checkToggle (p, chorus.findControl (ids::chorusOn), "Chorus On");
    auto lamps = [&p] (RackUnit& unit, const juce::String& id, int count)
    {
        auto* c = unit.findControl (id);
        test::check (c != nullptr, id + ": its lamps are a control");
        if (c == nullptr) return;
        for (int i = count; --i >= 0;)
        {
            click (*c, artPoint (unit, *c, unit.lampPoint (i)));
            test::check (juce::roundToInt (test::get (p, id)) == i, id + ": clicking lamp " + juce::String (i) + " chooses it");
        }
    };
    lamps (chorus, ids::chorusMode, chorusModeNames.size());
    lamps (w.effects().getUnit (RackId::delay), ids::delayType, delayTypeNames.size());
});

static test::Suite rackControls ("views: the rack's knobs, lamps and switches set their parameters", []
{
    Window w (View::effects);
    auto& p = *w.p;
    auto& comp = w.effects().getUnit (RackId::comp);
    auto& delay = w.effects().getUnit (RackId::delay);
    auto& reverb = w.effects().getUnit (RackId::reverb);
    for (auto* id : { &ids::compThresh, &ids::compRatio, &ids::compAttack, &ids::compRelease, &ids::compMakeup, &ids::compMix })
        checkKnob (p, comp.findControl (*id), "Compressor " + *id);
    checkToggle (p, comp.findControl (ids::compOn), "Compressor On");
    for (auto* id : { &ids::delayFeedback, &ids::delayTone, &ids::delayMod, &ids::delayDuck, &ids::delayMix })
        checkKnob (p, delay.findControl (*id), "Delay " + *id);
    checkToggle (p, delay.findControl (ids::delayOn), "Delay On");
    checkToggle (p, delay.findControl (ids::delayPingPong), "Ping-pong");
    for (auto* id : { &ids::reverbPre, &ids::reverbSize, &ids::reverbDecay, &ids::reverbLow, &ids::reverbDamp, &ids::reverbMod, &ids::reverbDuck, &ids::reverbMix })
        checkKnob (p, reverb.findControl (*id), "Reverb " + *id);
    checkToggle (p, reverb.findControl (ids::reverbOn), "Reverb On");

    // Time: the note while Sync is on, the time while it is off; the window shows what it plays
    test::check (test::get (p, ids::delaySync) > 0.5f, "Sync is on by default");
    test::check (delay.readout().first == "375" && delay.readout().second.endsWith ("Synced"), "the window: 375 ms, 1/8 dotted at 120 BPM: "
                 + delay.readout().first + " / " + delay.readout().second);
    test::check (! delay.findControl (ids::delayTime)->isVisible(), "the time's knob waits while Sync is on");
    checkKnob (p, delay.findControl (ids::delayNote), "Delay Time (the note)");
    auto* sync = delay.findControl (ids::delaySync);
    checkToggle (p, sync, "Sync");
    if (sync != nullptr) click (*sync, sync->getLocalBounds().getCentre().toFloat());
    w.frames (40);                                      // the one knob eases over into the other
    test::check (test::get (p, ids::delaySync) < 0.5f, "Sync off");
    test::check (delay.findControl (ids::delayTime)->isVisible() && ! delay.findControl (ids::delayNote)->isVisible(), "Sync off: the knob sets the time");
    test::check (delay.readout().first == "380" && delay.readout().second == "Not synced", "the window: 380 ms, not synced: " + delay.readout().first);
    checkKnob (p, delay.findControl (ids::delayTime), "Delay Time (ms)");
    w.frames (2);
    test::check (delay.readout().first == juce::String (juce::roundToInt (p.readSettings().delay.seconds * 1000.0)), "the window follows the knob: " + delay.readout().first);

    // the types: click a lamp
    auto* type = reverb.findControl (ids::reverbType);
    test::check (type != nullptr, "the reverb's lamps are a control");
    if (type != nullptr)
    {
        for (int i : { 0, 5, 2, 4, 3, 1 })
        {
            click (*type, artPoint (reverb, *type, reverb.lampPoint (i)));
            test::check (juce::roundToInt (test::get (p, ids::reverbType)) == i, juce::String ("clicking ") + reverbTypeNames[i] + " chooses it");
        }
        wheel (*type, -0.2f);
        test::check (juce::roundToInt (test::get (p, ids::reverbType)) == 0, "the wheel steps through them");
    }

    // the needle of the gain reduction
    test::check (std::abs (RackUnit::needleAngle (0.0f) - 38.0f) < 1.0e-3f && std::abs (RackUnit::needleAngle (-5.0f)) < 1.0e-3f
                 && std::abs (RackUnit::needleAngle (-20.0f) + 38.0f) < 1.0e-3f && RackUnit::needleAngle (-60.0f) >= -48.0f, "the needle's scale: 0, -5, -20 dB");
    test::check (std::abs (comp.getNeedle() - 38.0f) < 0.5f, "no reduction: the needle rests at 0 dB");
});

static test::Suite rackKinds ("views: what only some kinds of reverb and delay have comes and goes with the kind", []
{
    Window w (View::effects);
    auto& p = *w.p;
    auto& reverb = w.effects().getUnit (RackId::reverb);
    auto& delay = w.effects().getUnit (RackId::delay);
    auto* hold = reverb.findControl (ids::reverbHold);
    test::check (hold != nullptr, "there is a Hold button");
    if (hold == nullptr) return;
    const auto onHold = hold->getBounds().getCentre();
    const std::pair<const juce::String*, std::vector<ReverbType>> own[] { { &ids::reverbDiffusion, { ReverbType::cloud, ReverbType::shimmer } }, { &ids::reverbShimmer, { ReverbType::shimmer } }, { &ids::reverbDwell, { ReverbType::spring } } };
    juce::StringArray lows;
    for (const auto type : { ReverbType::cloud, ReverbType::hall, ReverbType::spring, ReverbType::room, ReverbType::shimmer, ReverbType::plate })
    {
        test::set (p, ids::reverbType, (float) type);
        w.frames (60);
        const auto name = reverbTypeNames[(int) type];
        for (const auto& [id, who] : own)
        {
            const bool there = std::find (who.begin(), who.end(), type) != who.end();
            test::check (reverb.findControl (*id)->isVisible() == there && std::abs (reverb.presenceOf (*id) - (there ? 1.0f : 0.0f)) < 0.01f, name + (there ? " has " : " has no ") + *id);
            if (there) checkKnob (p, reverb.findControl (*id), "Reverb " + *id);
        }
        // Decay is always there, once: small where Shimmer has its own knob under it
        auto* decay = reverb.findControl (ids::reverbDecay);
        test::check (decay->isVisible() && std::abs (reverb.presenceOf (ids::reverbDecay) - 1.0f) < 0.01f, name + " has Decay");
        test::check ((decay->getHeight() < delay.findControl (ids::delayMix)->getHeight() - 8) == (type == ReverbType::shimmer), name + ": the size of Decay");
        checkKnob (p, decay, name + " Decay");
        // and so is Mod: no kind leaves a hole in the row
        auto* mod = reverb.findControl (ids::reverbMod);
        const bool shares = type == ReverbType::cloud || type == ReverbType::shimmer || type == ReverbType::spring;
        test::check (mod->isVisible() && std::abs (reverb.presenceOf (ids::reverbMod) - 1.0f) < 0.01f, name + " has Mod");
        test::check ((mod->getHeight() < delay.findControl (ids::delayMix)->getHeight() - 8) == shares, name + ": the size of Mod");
        checkKnob (p, mod, name + " Mod");
        lows.addIfNotAlreadyThere (reverb.findControl (ids::reverbLow)->getTooltip());
        const bool holds = type == ReverbType::cloud || type == ReverbType::shimmer;
        test::check (hold->isVisible() && std::abs (reverb.presenceOf (ids::reverbHold) - (holds ? 1.0f : 0.3f)) < 0.01f, name + (holds ? ": Hold is there" : ": Hold rests"));
        test::check (reverb.getComponentAt (onHold) == (holds ? (juce::Component*) hold : &reverb), name + (holds ? ": Hold takes a click" : ": and takes no click"));
        test::check (reverb.tooltipAt (onHold.toFloat()).contains ("Cloud and Shimmer") == ! holds, name + ": a resting Hold says who has it");
        test::check (hold->isEnabled() == holds, name + (holds ? ": a screen reader can use Hold" : ": a screen reader hears that Hold can't be used"));
        if (holds)
        {
            // the lamp shows what is held, not where the parameter stands
            const auto press = [&] { click (*hold, hold->getLocalBounds().getCentre().toFloat()); test::runGuitar (p, 4); w.frames (40); };
            const auto isOn = [&] { return test::get (p, ids::reverbHold) >= 0.5f; };
            test::runGuitar (p, 40);
            press();
            test::check (isOn() && reverb.getHoldLamp() > 0.99f, name + " Hold: a click holds, and its lamp burns");
            press();
            test::check (! isOn() && reverb.getHoldLamp() < 0.01f, name + " Hold: another one lets go");
            press();
            p.reset();
            test::runGuitar (p, 40);
            w.frames (40);
            test::check (isOn() && reverb.getHoldLamp() < 0.01f, name + " Hold: the host has stopped: nothing is held, the lamp is out");
            press();
            test::check (isOn() && reverb.getHoldLamp() > 0.99f, name + " Hold: a click holds afresh");
            click (*hold, hold->getLocalBounds().getCentre().toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier));
            test::check (! isOn() && hold->getTooltip().isNotEmpty(), name + " Hold: Alt-click lets go, too");
            test::set (p, ids::reverbOn, 0.0f);
            press();
            test::check (! isOn(), name + " Hold: while the unit is off a click does nothing");
            test::set (p, ids::reverbOn, 1.0f);
            w.frames (40);
        }
        else
        {
            reverb.mouseDoubleClick (mouse (reverb, onHold.toFloat()));
            test::check (reverb.switchedOn(), name + ": a double-click on the resting Hold leaves the unit on");
        }
    }
    test::check (lows.size() == 2, "Low says what it does for the kind");

    // one goes while the other comes: nothing jumps
    test::set (p, ids::reverbType, (float) ReverbType::cloud);
    w.frames (60);
    test::set (p, ids::reverbType, (float) ReverbType::spring);
    float gone = 1.0f, come = 0.0f, step = 0.0f;
    for (int i = 0; i < 60; ++i)
    {
        w.frames (1);
        const float a = reverb.presenceOf (ids::reverbDiffusion), b = reverb.presenceOf (ids::reverbDwell);
        step = juce::jmax (step, std::abs (a - gone), std::abs (b - come));
        gone = a;
        come = b;
    }
    test::check (gone < 0.01f && come > 0.99f && step > 0.05f && step < 0.35f, "from Cloud to Spring the knob eases over (largest step " + juce::String (step) + ")");

    // Mod does something else in every kind of delay, and says so
    juce::StringArray said;
    for (int i = 0; i < delayTypeNames.size(); ++i)
    {
        test::set (p, ids::delayType, (float) i);
        w.frames (2);
        said.addIfNotAlreadyThere (delay.findControl (ids::delayMod)->getTooltip());
    }
    test::check (said.size() == delayTypeNames.size() && ! said.contains (""), "Mod's tooltip follows the kind of delay");

    // the lamps beside Duck follow the engine: they come up with the guitar and go down when it stops
    test::set (p, ids::delayOn, 1.0f);
    test::set (p, ids::reverbOn, 1.0f);
    test::set (p, ids::delayDuck, 100.0f);
    test::set (p, ids::reverbDuck, 100.0f);
    TestGuitar guitar;
    juce::AudioBuffer<float> b (2, 800);
    juce::MidiBuffer midi;
    const auto play = [&] (double seconds, bool strums)
    {
        for (int i = 0; i < juce::roundToInt (60.0 * seconds); ++i)
        {
            if (strums) guitar.render (b, 48000.0); else b.clear();
            p.processBlock (b, midi);
            w.frames (1);
        }
    };
    const auto lampsAre = [&] (bool up) { return up ? juce::jmin (delay.getDuckLamp(), reverb.getDuckLamp()) > 0.5f : juce::jmax (delay.getDuckLamp(), reverb.getDuckLamp()) < 0.03f; };
    const auto lamps = [&] { return juce::String (delay.getDuckLamp(), 2) + " and " + juce::String (reverb.getDuckLamp(), 2); };
    play (3.0, false);
    test::check (lampsAre (false), "the lamps beside Duck are out before anybody plays: " + lamps());
    for (int again = 0; again < 2; ++again)
    {
        play (1.5, true);
        test::check (lampsAre (true), "they come up with the guitar: " + lamps());
        play (3.0, false);
        test::check (lampsAre (false), "and go down when it stops: " + lamps());
    }
    play (1.5, true);
    w.frames (60);
    test::check (lampsAre (false), "the host stops: they rest: " + lamps());
    play (1.5, true);
    test::set (p, ids::delayOn, 0.0f);
    play (0.5, true);
    test::check (delay.getDuckLamp() < 0.01f && reverb.getDuckLamp() > 0.5f, "off: Duck's lamp is out, the other unit's isn't: " + lamps());
    test::set (p, ids::delayOn, 1.0f);
    play (1.5, true);
    test::check (lampsAre (true), "on again: " + lamps());
    test::set (p, ids::rackOn, 0.0f);
    play (0.5, true);
    test::check (lampsAre (false), "the whole rack off: " + lamps());
    test::set (p, ids::rackOn, 1.0f);

    // every control says what it does
    for (int i = 0; i < (int) RackId::count; ++i)
        for (auto& c : w.effects().getUnit ((RackId) i).getControls())
            test::check (c->getTooltip().length() > 8, c->getParameter().getParameterID() + ": has a tooltip");
});

//==============================================================================
static test::Suite rackDrag ("views: dragging a unit by its ears reorders the rack", []
{
    Window w (View::effects);
    auto& p = *w.p;
    auto& fx = w.effects();
    test::check (toText (p.getRack()) == "comp,delay,reverb", "starts as the pictures");

    // the mouse: press the reverb's left ear, drag it up two places, let go
    auto& reverb = fx.getUnit (RackId::reverb);
    const auto ear = juce::Point<float> (RackUnit::ear * 0.5f, RackUnit::height * 0.5f).transformedBy (reverb.toLocal());
    test::check (reverb.isOnEar (ear) && ! reverb.isOnEar (juce::Point<float> (500.0f, 80.0f).transformedBy (reverb.toLocal())), "its ears are where they are drawn");
    const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    reverb.mouseDown (mouse (reverb, ear, mods));
    const float up = 2.0f * EffectsView::pitch * art::kMockupUnit;
    for (int i = 1; i <= 8; ++i)
    {
        reverb.mouseDrag (mouse (reverb, ear.translated (0.0f, -up * (float) i / 8.0f), mods, ear, true));
        w.frames (1);
    }
    test::check (fx.isDragging() && toText (fx.getShownOrder()) == "reverb,comp,delay", "while dragging the others make room: " + toText (fx.getShownOrder()));
    test::check (toText (p.getRack()) == "comp,delay,reverb", "nothing changes before it is let go");
    reverb.mouseUp (mouse (reverb, ear.translated (0.0f, -up), mods, ear, true));
    test::check (! fx.isDragging() && toText (p.getRack()) == "reverb,comp,delay", "let go: the rack plays in the new order: " + toText (p.getRack()));
    w.frames (60);
    const float top0 = (float) fx.getUnit (RackId::reverb).getY(), top1 = (float) fx.getUnit (RackId::comp).getY(), top2 = (float) fx.getUnit (RackId::delay).getY();
    test::check (top0 < top1 && top1 < top2, "and the units glide into their places");
    test::check (std::abs ((top1 - top0) - EffectsView::pitch * art::kMockupUnit) < 1.5f, "a unit's pitch apart");

    // dragging the middle of a unit doesn't move it
    auto& comp = fx.getUnit (RackId::comp);
    const auto middle = juce::Point<float> (700.0f, 40.0f).transformedBy (comp.toLocal());
    comp.mouseDown (mouse (comp, middle, mods));
    comp.mouseDrag (mouse (comp, middle.translated (0.0f, 120.0f), mods, middle, true));
    comp.mouseUp (mouse (comp, middle.translated (0.0f, 120.0f), mods, middle, true));
    test::check (toText (p.getRack()) == "reverb,comp,delay" && ! fx.isDragging(), "only the ears move a unit");

    // undo puts it back; the view follows
    p.undoManager.undo();
    w.frames (60);
    test::check (toText (p.getRack()) == "comp,delay,reverb" && toText (fx.getShownOrder()) == "comp,delay,reverb", "undo puts the order back");

    // a lifted unit casts a shadow, which goes when it is let go
    auto findShadow = [&fx]() -> LiftShadow*
    {
        for (auto* c : fx.getShelf().getChildren()) if (auto* sh = dynamic_cast<LiftShadow*> (c)) return sh;
        return nullptr;
    };
    {
        auto* sh = findShadow();
        const float y0 = (float) fx.getUnit (RackId::delay).getBounds().getCentreY();
        fx.lift (RackId::delay, y0);
        w.frames (30);
        const auto& kids = fx.getShelf().getChildren();
        test::check (sh != nullptr && sh->isVisible() && sh->isFor (&fx.getUnit (RackId::delay))
                     && kids.indexOf (sh) == kids.indexOf (&fx.getUnit (RackId::delay)) - 1, "a lifted unit casts a shadow, just behind it");
        fx.cancelDrag();
        w.frames (60);
        test::check (sh != nullptr && ! sh->isVisible(), "and it goes when the unit is let go");
    }

    // the view's own calls, down by one place
    const float y = (float) fx.getUnit (RackId::comp).getBounds().getCentreY();
    fx.lift (RackId::comp, y);
    fx.dragTo (y + EffectsView::pitch * art::kMockupUnit);
    fx.drop();
    test::check (toText (p.getRack()) == "delay,comp,reverb", "down one place: " + toText (p.getRack()));
    fx.lift (RackId::delay, 300.0f);
    fx.dragTo (600.0f);
    fx.cancelDrag();
    test::check (toText (p.getRack()) == "delay,comp,reverb" && ! fx.isDragging(), "a cancelled drag changes nothing");
});

static test::Suite pedalDrag ("views: dragging a pedal along the board", []
{
    Window w (View::pedals);
    auto& p = *w.p;
    auto& board = w.pedals();
    auto& drive = board.getPedal (PedalId::drive);
    const int x0 = drive.getX();
    // one pedal: it can be lifted and moved, and lands where it was (there is nothing to swap with)
    const auto at = juce::Point<float> (drive.getArtWidth() * 0.5f, 300.0f).transformedBy (drive.toLocal());
    const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    drive.mouseDown (mouse (drive, at, mods));
    for (int i = 1; i <= 6; ++i) { drive.mouseDrag (mouse (drive, at.translated (20.0f * (float) i, 0.0f), mods, at, true)); w.frames (1); }
    test::check (board.isDragging() && drive.getX() > x0 + 80, "a lifted pedal follows the pointer");
    drive.mouseUp (mouse (drive, at.translated (120.0f, 0.0f), mods, at, true));
    w.frames (90);
    test::check (! board.isDragging() && std::abs (drive.getX() - x0) <= 1 && toText (p.getBoard()) == "drive", "and glides back to its place on the board");
    // the knobs don't move the pedal
    dragBy (*drive.findControl (ids::driveDrive), { 60.0f, 0.0f });
    test::check (! board.isDragging() && drive.getX() == x0, "turning a knob sideways doesn't move the pedal");
    // the order in the state is what the board shows
    test::check (toText (board.getShownOrder()) == toText (p.getBoard()), "the board shows the state's order");
});

static test::Suite takeOffAndAdd ("views: taking off and adding pedals and units", []
{
    {
        Window w (View::effects);
        auto& p = *w.p;
        auto& fx = w.effects();
        test::check (fx.missing() == std::vector<RackId> { RackId::chorus }, "the first rack has all but the Chorus");
        test::check (items (fx.menuFor (RackId::delay)).first.contains ("Take out of the rack"), "a unit's menu offers to take it out");
        fx.takeOut (RackId::delay);
        test::check (toText (p.getRack()) == "comp,reverb", "taken out: " + toText (p.getRack()));
        w.frames (60);
        test::check (! fx.getUnit (RackId::delay).isVisible(), "it fades away");
        test::check (std::abs ((float) fx.getAddPlace().getY() - ((float) fx.getUnit (RackId::reverb).getBottom() - 20.0f)) < 40.0f, "the place to add moves up under the last unit");
        test::check (fx.missing() == std::vector<RackId> { RackId::delay, RackId::chorus }, "the place offers what is missing");
        fx.add (RackId::delay);
        w.frames (60);
        test::check (toText (p.getRack()) == "comp,reverb,delay" && fx.getUnit (RackId::delay).isVisible() && fx.getUnit (RackId::delay).getAlpha() > 0.99f, "added at the bottom");
        p.undoManager.undo();
        test::check (toText (p.getRack()) == "comp,reverb", "adding is one undo step");
        fx.add (RackId::chorus);
        fx.add (RackId::delay);
        w.frames (60);
        test::check (toText (p.getRack()) == "comp,reverb,chorus,delay" && fx.missing().empty(), "all of them: nothing left to add");
    }
    {
        Window w (View::pedals);
        auto& p = *w.p;
        auto& board = w.pedals();
        const float placeX0 = (float) board.getAddPlace().getX();
        board.takeOff (PedalId::drive);
        test::check (p.getBoard().size == 0, "the Drive is taken off the board");
        w.frames (60);
        test::check (! board.getPedal (PedalId::drive).isVisible(), "it fades away");
        test::check ((float) board.getAddPlace().getX() < placeX0 - 50.0f, "the place to add moves into the middle");
        test::check (items (board.menuFor (PedalId::drive)).first.contains ("Take off the board"), "a pedal's menu offers to take it off");
        const auto offered = board.missing();
        test::check (offered.size() == (size_t) PedalId::count && offered.front() == PedalId::transpose && offered.back() == PedalId::drive,
                     "the place offers every pedal, first in the signal first");
        board.add (PedalId::drive);
        w.frames (60);
        test::check (toText (p.getBoard()) == "drive" && board.getPedal (PedalId::drive).isVisible(), "back on the board");

        // each goes to the end of the chain
        for (auto id : { PedalId::growl, PedalId::transpose, PedalId::chug, PedalId::squeeze, PedalId::soft, PedalId::bend, PedalId::thicken, PedalId::phaser }) board.add (id);
        w.frames (90);
        test::check (toText (p.getBoard()) == "drive,growl,transpose,chug,squeeze,soft,bend,thicken,phaser", "each at the end: " + toText (p.getBoard()));
        test::check (! board.getAddPlace().isVisible() && board.missing().empty(), "nothing left to add: no place for it");
        p.undoManager.undo();
        w.frames (60);
        test::check (toText (p.getBoard()) == "drive,growl,transpose,chug,squeeze,soft,bend,thicken" && board.getAddPlace().isVisible(), "adding is one undo step");
    }
});

//==============================================================================
namespace
{
    /** A pedal's body where it shows (the view's coordinates). */
    juce::Rectangle<float> bodyOf (PedalUnit& p)
    {
        return juce::Rectangle<float> (0.0f, 0.0f, p.getArtWidth(), PedalUnit::height).transformedBy (p.toLocal()).translated ((float) p.getX(), (float) p.getY());
    }
    void doubleClick (Hardware& h, juce::Point<float> art)
    {
        const auto at = art.transformedBy (h.toLocal());
        test::check (h.getComponentAt (at) == &h, "it is beside its controls");
        for (int i = 0; i < 2; ++i) click (h, at);
        h.mouseDoubleClick (mouse (h, at));
    }
    juce::MouseWheelDetails swipe (float dx, float dy, bool smooth = true)
    {
        juce::MouseWheelDetails d {};
        d.deltaX = dx;
        d.deltaY = dy;
        d.isSmooth = smooth;
        return d;
    }
}

static test::Suite doubleClicks ("views: a double-click turns a pedal or a unit on and off", []
{
    {
        Window w (View::pedals, [] (StGuitarProcessor& p) { p.setBoard (boardFromText ("transpose,bend,thicken,squeeze,phaser,chug,growl,soft,drive")); });
        auto& p = *w.p;
        for (int i = 0; i < (int) PedalId::count; ++i)
        {
            const auto id = (PedalId) i;
            const auto on = pedalSwitch (id);
            const bool was = norm (p, on) >= 0.5f;
            auto& pedal = w.pedals().getPedal (id);
            const juce::Point<float> at (pedal.getArtWidth() * 0.5f, id == PedalId::bend ? 452.0f : 318.0f);
            doubleClick (pedal, at);
            test::check ((norm (p, on) >= 0.5f) != was, juce::String (pedalName (id)) + ": a double-click turns it over");
            doubleClick (pedal, at);
            test::check ((norm (p, on) >= 0.5f) == was, juce::String (pedalName (id)) + ": and back");
        }
        test::check (! w.pedals().isDragging() && toText (p.getBoard()) == "transpose,bend,thicken,squeeze,phaser,chug,growl,soft,drive", "and moves nothing");
    }
    {
        Window w (View::effects, [] (StGuitarProcessor& p) { p.setRack (rackFromText ("chorus,comp,delay,reverb")); });
        auto& p = *w.p;
        for (int i = 0; i < (int) RackId::count; ++i)
        {
            const auto id = (RackId) i;
            const auto on = rackSwitch (id);
            const bool was = norm (p, on) >= 0.5f;
            auto& unit = w.effects().getUnit (id);
            for (const auto at : { juce::Point<float> (RackUnit::ear * 0.5f, 60.0f), juce::Point<float> (560.0f, 16.0f) })
            {
                doubleClick (unit, at);
                test::check ((norm (p, on) >= 0.5f) != was, juce::String (rackName (id)) + ": a double-click turns it over");
                doubleClick (unit, at);
                test::check ((norm (p, on) >= 0.5f) == was, juce::String (rackName (id)) + ": and back");
            }
        }
    }
});

static test::Suite boardScrolls ("views: the board keeps its size and spacing, and scrolls side to side", []
{
    Window w (View::pedals);
    auto& p = *w.p;
    auto& board = w.pedals();
    auto& shelf = board.getShelf();
    constexpr float u = art::kMockupUnit;
    // where nothing fades
    const juce::Range<float> onBoard (PedalsView::inset * u - 1.0f, (PedalsView::boardW - PedalsView::inset) * u + 1.0f);
    test::check (std::abs (PedalsView::boardW * u - (float) board.getWidth()) < 1.0f, "the board is as wide as the window");
    test::check (shelf.getReach() <= 0.0f, "one pedal fits: nothing to scroll");
    auto spaced = [&] (const juce::String& what)
    {
        const auto& o = board.getShownOrder();
        for (int i = 1; i < o.size; ++i)
        {
            const float gap = bodyOf (board.getPedal (o.slots[(size_t) i])).getX() - bodyOf (board.getPedal (o.slots[(size_t) i - 1])).getRight();
            test::check (std::abs (gap - PedalsView::gap * u) < 1.6f, what + ": the same space between the pedals (" + juce::String (gap) + ")");
        }
    };
    for (auto id : { PedalId::growl, PedalId::squeeze, PedalId::soft, PedalId::bend, PedalId::chug, PedalId::transpose, PedalId::thicken })
    {
        board.add (id);
        w.frames (90);
        spaced (juce::String (p.getBoard().size) + " pedals");
        const auto body = bodyOf (board.getPedal (id));
        test::check (onBoard.contains ({ body.getX(), body.getRight() }), "the one just added shows");
        if (board.getAddPlace().isVisible())
            test::check ((float) board.getAddPlace().getRight() <= onBoard.getEnd() + 1.0f, "and so does the place after it");
    }
    test::check (shelf.getReach() > 100.0f && std::abs (shelf.getPosition() - shelf.getReach()) < 0.5f, "all of them are longer than the board: it is at the end");
    auto& first = board.getPedal (PedalId::drive);
    test::check (bodyOf (first).getX() < onBoard.getStart(), "the first one has gone off the left end");

    // the wheel and the trackpad
    const float end = shelf.getPosition();
    shelf.mouseWheelMove (mouse (shelf, { 500.0f, 300.0f }, {}), swipe (0.1f, 0.0f));
    w.frames (1);
    test::check (shelf.getPosition() < end - 10.0f, "a swipe to the side moves it");
    for (int i = 0; i < 40; ++i) shelf.mouseWheelMove (mouse (shelf, { 500.0f, 300.0f }, {}), swipe (0.0f, 0.2f, false));
    w.frames (90);
    test::check (shelf.getPosition() <= 0.0f && onBoard.contains ({ bodyOf (first).getX(), bodyOf (first).getRight() }), "the wheel does too, back to the first");
    spaced ("scrolled");

    // over a knob: along the board scrolls, up and down turns the knob, unless a scroll is still going on
    auto* knob = first.findControl (ids::driveDrive);
    const float value = norm (p, ids::driveDrive);
    w.frames (60);
    knob->mouseWheelMove (mouse (*knob, { 10.0f, 10.0f }, {}), swipe (-0.2f, 0.02f));
    w.frames (1);
    const float moved = shelf.getPosition();
    test::check (moved > 10.0f && juce::exactlyEqual (norm (p, ids::driveDrive), value), "a swipe to the side over a knob scrolls and leaves the knob");
    knob->mouseWheelMove (mouse (*knob, { 10.0f, 10.0f }, {}), swipe (0.0f, -0.05f));
    test::check (juce::exactlyEqual (norm (p, ids::driveDrive), value), "a scroll going on over a knob leaves it, too");
    w.frames (60);
    knob->mouseWheelMove (mouse (*knob, { 10.0f, 10.0f }, {}), swipe (0.0f, 0.05f));
    test::check (norm (p, ids::driveDrive) > value, "up and down turns the knob");

    // a pedal held at the end takes the row along
    shelf.goTo (0.0f, false);
    w.frames (2);
    const float x = bodyOf (first).getCentreX();
    board.lift (PedalId::drive, x);
    board.dragTo ((float) board.getWidth() - 40.0f);
    w.frames (150);
    test::check (std::abs (shelf.getPosition() - shelf.getReach()) < 1.0f, "held at the right end, the row scrolls on");
    board.drop();
    w.frames (90);
    test::check (p.getBoard().slots[(size_t) p.getBoard().size - 1] == PedalId::drive, "and it can be put last: " + toText (p.getBoard()));

    // fewer pedals: back to where everything fits
    p.setBoard (boardFromText ("drive"));
    w.frames (120);
    test::check (shelf.getReach() <= 0.0f && shelf.getPosition() <= 0.0f && std::abs (bodyOf (first).getX() - (PedalsView::rowCentre - 280.0f) * u) < 1.5f, "one pedal again: as at first");
});

static test::Suite shelfDown ("views: the rack keeps its size and scrolls up and down", []
{
    // the effects there are fit in the rack
    {
        Window w (View::effects);
        test::check (w.effects().getShelf().getReach() <= 0.0f, "three units and the place fit");
        // the hint under it stays where it is when there is more
        const auto hint = [&w]
        {
            const auto at = juce::Point<float> (800.0f, EffectsView::hintY) * art::kMockupUnit - juce::Point<float> (0.0f, (float) ViewBase::top);
            return w.effects().createComponentSnapshot (juce::Rectangle<float> (440.0f, 20.0f).withCentre (at.translated (0.0f, -3.0f)).toNearestInt(), true, 1.0f);
        };
        const auto three = hint();
        w.p->setRack (rackFromText ("chorus,delay,reverb,comp"));
        w.frames (60);
        test::check (w.effects().getShelf().getReach() > 0.0f, "four don't");
        const auto four = hint();
        auto* sync = w.effects().getUnit (RackId::delay).findControl (ids::delaySync);
        const float from = w.effects().getShelf().getPosition(), was = norm (*w.p, ids::delaySync);
        wheel (*sync, -0.25f);
        w.frames (60);
        test::check (w.effects().getShelf().getPosition() > from + 1.0f && juce::exactlyEqual (norm (*w.p, ids::delaySync), was), "the wheel over a switch scrolls the rack, as beside it");
        w.effects().getShelf().goTo (from, false);
        w.frames (2);
        int written = 0, kept = 0;
        for (int y = 0; y < three.getHeight(); ++y)
            for (int x = 0; x < three.getWidth(); ++x)
            {
                if (three.getPixelAt (x, y).getAlpha() < 100) continue;             // (the view alone: only the hint is drawn there)
                ++written;
                kept += four.getPixelAt (x, y).getBrightness() > 0.2f ? 1 : 0;
            }
        test::check (written > 300 && kept > written * 9 / 10, "the hint is there with four, too: " + juce::String (kept) + " of its " + juce::String (written) + " pixels");
    }
    // a longer row of them, on the same kind of shelf
    Shelf shelf ({ Shelf::Axis::down, { 100, 500 }, { 100, 900 }, { 910, 100, 12, 400 } }, [] (juce::Graphics& g) { g.fillAll (juce::Colours::red); });
    juce::Component unit;
    shelf.setBounds (0, 0, 1000, 600);
    shelf.setVisible (true);
    shelf.addAndMakeVisible (unit);
    shelf.setReach (300.0f);
    unit.setBounds (100, 20, 800, 100);
    test::check (shelf.getComponentAt (400, 60) == nullptr && shelf.getComponentAt (400, 110) == &unit, "what is above the rack takes no clicks");
    shelf.scrollBy (swipe (0.0f, -0.5f));
    test::check (shelf.tick (0.02) && std::abs (shelf.getPosition() - 112.0f) < 0.5f, "the wheel moves it down");
    for (const float way : { -0.5f, 0.5f })
    {
        for (int i = 0; i < 5; ++i) shelf.scrollBy (swipe (0.0f, way));
        for (int i = 0; i < 90; ++i) shelf.tick (1.0 / 60.0);
        test::check (std::abs (shelf.getPosition() - (way < 0.0f ? 300.0f : 0.0f)) < 0.5f, "as far as it goes, and never past its end: " + juce::String (shelf.getPosition()));
    }
    shelf.reveal (700.0f, 790.0f);
    for (int i = 0; i < 90; ++i) shelf.tick (1.0 / 60.0);
    test::check (shelf.getPosition() > 290.0f && shelf.getPosition() <= 300.0f, "it goes to what is asked for");
    juce::Image img (juce::Image::ARGB, 1000, 600, true, juce::SoftwareImageType());
    shelf.goTo (150.0f, false);
    shelf.tick (0.02);
    {
        juce::Graphics g (img);
        shelf.paintEntireComponent (g, true);
    }
    test::check (img.getPixelAt (500, 50).getAlpha() == 255 && img.getPixelAt (500, 300).getAlpha() == 0 && img.getPixelAt (500, 550).getAlpha() == 255
                 && img.getPixelAt (500, 117).getAlpha() > 60 && img.getPixelAt (500, 117).getAlpha() < 200, "what goes beyond it fades into what is behind");
    shelf.setReach (0.0f);
    for (int i = 0; i < 90; ++i) shelf.tick (1.0 / 60.0);
    test::check (shelf.getPosition() <= 0.0f && shelf.getComponentAt (400, 60) == &unit, "fewer units: back to the top");
});

//==============================================================================
static test::Suite addPicker ("views: the places to add open pictures of what can be added", []
{
    // a window that is painted, so that the pictures are taken
    auto paint = [] (Window& w, int frames)
    {
        juce::Image img (juce::Image::ARGB, 2 * StGuitarEditor::designWidth, 2 * StGuitarEditor::designHeight, true);
        w.frames (1);
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        w.e->paintEntireComponent (g, true);
        w.frames (frames);
    };
    auto middle = [] (juce::Component& c) { return c.getLocalBounds().getCentre().toFloat(); };
    {
        Window w (View::pedals);
        auto& p = *w.p;
        auto& board = w.pedals();
        auto& picker = board.getPicker();
        test::check (! picker.isVisible(), "closed at first");
        click (board.getAddPlace(), middle (board.getAddPlace()));
        paint (w, 40);
        test::check (picker.isOpen() && picker.isVisible() && picker.getNumChoices() == (int) PedalId::count - 1, "a click on the place shows every pedal that isn't on the board");
        bool all = true, rows = true;
        for (int i = 0; i < picker.getNumChoices(); ++i)
        {
            all = all && picker.hasPicture (i);
            rows = rows && picker.getChoice (i).getY() == picker.getChoice (i - i % 2).getY() && (i < 2 || picker.getChoice (i).getY() > picker.getChoice (i - 2).getY());
        }
        test::check (all, "each as a picture");
        test::check (rows, "two in a row");
        const auto room = board.getLocalBounds().withTop (ViewBase::freeTop - ViewBase::top);
        test::check (room.contains (picker.getPanelBounds()), "inside the window, clear of the bar: " + picker.getPanelBounds().toString());
        // they scroll
        auto& scroller = picker.getScroller();
        test::check (scroller.getViewedComponent()->getHeight() > scroller.getHeight() + 50, "there are more than fit");
        wheel (scroller, -2.0f);
        paint (w, 2);
        test::check (scroller.getViewPositionY() > 0, "the wheel scrolls them");
        // undo or a preset behind it
        board.add (PedalId::growl);
        paint (w, 20);
        test::check (picker.isOpen() && picker.getNumChoices() == (int) PedalId::count - 2, "what comes onto the board some other way goes from the pictures");
        // a click beside the panel, then one on a picture
        picker.mouseDown (mouse (picker, { 5.0f, 300.0f }));
        paint (w, 40);
        test::check (! picker.isVisible() && toText (p.getBoard()) == "drive,growl", "a click beside it closes it and adds nothing");
        click (board.getAddPlace(), middle (board.getAddPlace()));
        paint (w, 20);
        test::check (scroller.getViewPositionY() == 0, "it opens at its top");
        const auto first = board.missing().front();
        auto& choice = picker.getChoice (0);
        test::check (choice.getTitle() == pedalName (first), "screen readers get the name");
        click (choice, middle (choice));
        paint (w, 40);
        test::check (p.getBoard().contains (first) && ! picker.isVisible(), "a click on a picture adds the pedal and closes it");
        test::check (board.getPedal (first).isVisible() && board.getPedal (first).isOn() > (test::get (p, pedalSwitch (first)) > 0.5f ? 0.99f : -0.01f), "it stands on the board");
        // another view
        click (board.getAddPlace(), middle (board.getAddPlace()));
        paint (w, 20);
        w.e->showViewNow (View::amp);
        w.e->showViewNow (View::pedals);
        test::check (! picker.isOpen() && ! picker.isVisible(), "going to another view closes it");
    }
    {
        Window w (View::effects);
        auto& p = *w.p;
        auto& fx = w.effects();
        auto& picker = fx.getPicker();
        p.setRack (rackFromText ("comp,delay,reverb,chorus"));
        paint (w, 60);
        click (fx.getAddPlace(), middle (fx.getAddPlace()));
        paint (w, 20);
        test::check (picker.isOpen() && picker.getNumChoices() == 0, "everything in the rack: it says so");
        const auto place = fx.getLocalArea (&fx.getAddPlace(), fx.getAddPlace().getLocalBounds());
        test::check (std::abs (picker.getPanelBounds().getCentreY() - place.getCentreY()) <= 1, "over the place, clear of what is above and below it: " + picker.getPanelBounds().toString());
        picker.close();
        for (int size = 0; size < 3; ++size)
        {
            p.setRack (rackFromText (size == 0 ? "" : size == 1 ? "reverb" : "comp,delay"));
            paint (w, 60);
            click (fx.getAddPlace(), middle (fx.getAddPlace()));
            paint (w, 40);
            test::check (picker.getNumChoices() == (int) RackId::count - size && fx.getLocalBounds().withTop (ViewBase::freeTop - ViewBase::top).contains (picker.getPanelBounds()),
                         juce::String (picker.getNumChoices()) + " units, inside the window: " + picker.getPanelBounds().toString());
            for (int i = 1; i < picker.getNumChoices(); ++i)
                test::check (picker.getChoice (i).getY() >= picker.getChoice (i - 1).getBottom(), "one in a row");
            picker.close();
        }
        click (fx.getAddPlace(), middle (fx.getAddPlace()));
        paint (w, 20);
        test::check (picker.getNumChoices() == 2, "the two that are missing");
        click (picker.getChoice (0), middle (picker.getChoice (0)));
        paint (w, 40);
        test::check (toText (p.getRack()) == "comp,delay,reverb" && ! picker.isVisible(), "a click adds the unit: " + toText (p.getRack()));
    }
});

static test::Suite addPickerTime ("views: opening the pictures of the pedals, frame time", []
{
    Window w (View::pedals);
    juce::Image img (juce::Image::ARGB, 2 * StGuitarEditor::designWidth, 2 * StGuitarEditor::designHeight, true);
    auto frame = [&]
    {
        const double t0 = test::threadMs();
        w.frames (1);
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        w.e->paintEntireComponent (g, true);
        return test::threadMs() - t0;
    };
    for (int i = 0; i < 3; ++i) frame();
    w.pedals().getPicker().open ({}, {});
    w.pedals().getPicker().dismiss();
    w.pedals().getAddPlace().onClick();
    double worst = 0.0;
    for (int i = 0; i < 12; ++i) worst = juce::jmax (worst, frame());
    for (int i = 0; i < 40; ++i) frame();
    std::cout << "    worst frame while it takes its pictures: " << juce::String (worst, 1) << " ms" << std::endl;
    test::check (test::within (worst, 120.0), "no long stop while it opens: " + juce::String (worst, 0) + " ms");
    test::frameTime ("once open", 16.0, 12, [&] (int) { return frame(); });
});

//==============================================================================
static test::Suite gatePanel ("views: a click on the gate's fader opens all of the gate", []
{
    Window w (View::amp);
    auto& p = *w.p;
    auto& panel = w.e->getGatePanel();
    auto& fader = w.e->getBar().gate;
    const auto on = fader.barArea().getCentre();
    test::check (! panel.isVisible(), "closed at first");
    const float before = norm (p, ids::gateThreshold);
    click (fader, on);
    w.frames (30);
    test::check (panel.isOpen() && panel.isVisible() && panel.getPresence() > 0.99f, "a click opens it");
    test::check (juce::exactlyEqual (norm (p, ids::gateThreshold), before), "and leaves the threshold alone");
    dragBy (fader, { 48.0f, 0.0f });
    w.frames (2);
    test::check (panel.isOpen() && norm (p, ids::gateThreshold) > before + 0.05f, "dragging the fader moves the threshold, the panel stays");

    // the threshold's line is the same parameter: drag it, Alt-click resets it, the wheel nudges it
    auto& levels = panel.getLevels();
    w.frames (30);
    const auto at = levels.handleBounds().getCentre();
    const float db = test::get (p, ids::gateThreshold);
    const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier);
    levels.mouseDown (mouse (levels, at, mods));
    levels.mouseDrag (mouse (levels, at.translated (0.0f, -10.0f), mods, at, true));
    levels.mouseUp (mouse (levels, at.translated (0.0f, -10.0f), mods, at, true));
    w.frames (30);
    test::check (test::get (p, ids::gateThreshold) > db + 4.0f && std::abs (levels.handleBounds().getCentreY() - (at.y - 10.0f)) < 1.5f, "the line follows the pointer");
    click (levels, levels.handleBounds().getCentre(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier));
    w.frames (60);
    test::check (std::abs (test::get (p, ids::gateThreshold) + 62.0f) < 0.05f, "Alt-click resets it");
    {
        // the line leaves a resting mouse behind, and the wheel goes on with it; elsewhere there is nothing to turn
        const auto line = levels.handleBounds().getCentre();
        auto notch = [&] (juce::Point<float> place) { levels.mouseWheelMove (mouse (levels, place, {}), test::wheelMove (0.0f, 0.25f)); w.frames (1); };
        for (int i = 0; i < 100; ++i) notch (line);
        for (int i = 0; i < 3; ++i) notch (line.translated (0.0f, 60.0f));
        test::check (std::abs (test::get (p, ids::gateThreshold) + 42.0f) < 0.05f, "100 notches of the wheel: 20 dB, beside the line none: " + juce::String (test::get (p, ids::gateThreshold)));
        levels.finish();
        test::set (p, ids::gateThreshold, -62.0f);
        w.frames (60);
    }
    click (levels, { 60.0f, 20.0f });
    test::check (std::abs (test::get (p, ids::gateThreshold) + 62.0f) < 0.05f, "a click beside the line does nothing");

    // the knobs
    const juce::String knobs[] = { ids::gateThreshold, ids::gateStrength, ids::gateRelease };
    for (int i = 0; i < 3; ++i)
    {
        auto& k = panel.getKnob (i);
        test::set (p, knobs[i], i == 1 ? 50.0f : i == 0 ? -60.0f : 20.0f);
        const float from = norm (p, knobs[i]);
        const float tenth = 0.1f * st::feel::pixelsFor (p.param (knobs[i]));
        dragBy (k, { 0.0f, -tenth });
        test::check (std::abs (norm (p, knobs[i]) - from - 0.1f) < 0.003f, knobs[i] + ": drag up raises it");
        dragBy (k, { 0.0f, -tenth }, juce::ModifierKeys (juce::ModifierKeys::shiftModifier));
        test::check (std::abs (norm (p, knobs[i]) - from - 0.1f - 0.1f * st::feel::fine) < 0.003f, knobs[i] + ": Shift is fine");
        click (k, k.getLocalBounds().getCentre().toFloat(), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier));
        test::check (std::abs (norm (p, knobs[i]) - p.param (knobs[i]).getDefaultValue()) < 1.0e-4f, knobs[i] + ": Alt-click resets it");
        wheel (k, 0.2f);
        test::check (i == 1 || norm (p, knobs[i]) > p.param (knobs[i]).getDefaultValue(), knobs[i] + ": the wheel nudges it");
    }

    // the light and the words follow the playing
    for (int i = 0; i < 40; ++i) { test::runGuitar (p, 2); w.frames (1); }
    test::check (panel.getReadout().playing && panel.getReadout().light > 0.9f, "the guitar lights it");
    juce::AudioBuffer<float> quiet (2, 512);
    juce::MidiBuffer midi;
    juce::Random r (3);
    for (int i = 0; i < 90; ++i)
    {
        for (int c = 0; c < 2; ++c) for (int k = 0; k < 512; ++k) quiet.setSample (c, k, (r.nextFloat() - 0.5f) * 1.0e-4f);
        p.processBlock (quiet, midi);
        w.frames (1);
    }
    test::check (! panel.getReadout().playing && panel.getReadout().reductionDb < -20.0f, "noise doesn't: " + panel.getReadout().number);

    // Delta only while the panel is open; the display's time comes back with the session
    click (panel.getDelta(), { 20.0f, 10.0f });
    test::check (norm (p, ids::gateListen) > 0.5f, "Delta");
    panel.setSeconds (8.0f);
    test::check (std::abs ((float) (double) p.uiState.getProperty ("gateSeconds") - 8.0f) < 0.01f, "the time is kept in the session");
    click (fader, on);
    w.frames (45);                              // a click on the bar waits a moment for a second one
    test::check (! panel.isVisible() && norm (p, ids::gateListen) < 0.5f, "another click closes it, and Delta ends with it");

    // a click on what lies behind it closes it, too; its own controls and the bar don't
    const auto press = [&] (juce::Component& c) { w.e->clickedSomewhere (c); w.frames (30); };
    click (fader, on);
    w.frames (30);
    press (panel.getKnob (1));
    press (fader);
    press (w.e->getBar().gateOn);
    test::check (panel.isOpen(), "a click in it or on the bar keeps it open");
    press (w.e->getViewComponent (View::amp));
    test::check (! panel.isOpen() && ! panel.isVisible(), "a click on the view behind it closes it");
});

//==============================================================================
static test::Suite tuner ("views: the tuner opens, reads and closes", []
{
    Window w (View::amp);
    auto& p = *w.p;
    test::check (w.tuner() != nullptr, "the window has the tuner's panel");
    if (w.tuner() == nullptr) return;
    auto& t = *w.tuner();
    test::check (! t.isVisible(), "closed at first");
    p.getEngine().tunerOpen.store (true);
    w.frames (2);
    test::check (t.isVisible() && t.getPresence() > 0.05f && t.getPresence() < 0.95f, "it eases in");
    w.frames (40);
    test::check (t.getPresence() > 0.99f, "and is open");
    test::check (t.noteText().isEmpty(), "nothing rings: no note");
    t.hold (TunerView::hertz (40, -12.0f));
    w.frames (20);
    test::check (t.noteText() == "E2" && std::abs (t.getCents() + 12.0f) < 0.5f && ! t.isInTune(), "E2, 12 cents flat: " + t.noteText());
    const double flat = t.getStrobe();
    w.frames (20);
    test::check (t.getStrobe() < flat - 0.2, "the strobe runs to the left while it is flat");
    t.hold (TunerView::hertz (40, 1.0f));
    w.frames (40);
    test::check (t.isInTune(), "within 2 cents it is in tune");
    {
        // the light behind the note: seen beside the letter, and soft at its rim, above and below
        w.frames (40);
        const auto lit = t.createComponentSnapshot (t.getLocalBounds(), true, 2.0f);
        const float u = art::kMockupUnit, left = (float) t.getX(), above = (float) t.getY();
        const auto x = juce::roundToInt (2.0f * ((800.0f - 62.0f) * u - left));
        const auto row = [&] (float y) { return juce::roundToInt (2.0f * (y * u - above)); };
        int most = 0, step = 0;
        for (int y = row (366.0f); y < row (535.0f); ++y)
        {
            most = juce::jmax (most, (int) lit.getPixelAt (x, y).getGreen());
            step = juce::jmax (step, std::abs ((int) lit.getPixelAt (x, y).getGreen() - (int) lit.getPixelAt (x, y - 2).getGreen()));
        }
        test::check (most > 24 && step <= 2, "in tune a soft light stands behind the note: " + juce::String (most) + " at its brightest, no edge (" + juce::String (step) + ")");
    }
    t.hold (TunerView::hertz (45, 20.0f));
    w.frames (2);
    test::check (t.noteText() == "A2" && std::abs (t.getCents() - 20.0f) < 0.5f, "a new note comes in at its place");
    test::check (TunerView::noteName (61) == "C#" && TunerView::noteOctave (61) == 4, "note names");
    const auto at = [&] (juce::Rectangle<float> area) { return area.getCentre().transformedBy (juce::AffineTransform::scale (art::kMockupUnit)) - t.getPosition().toFloat(); };
    if (test::homeIsScratch())
    {
        t.setReference (440);
        t.setMutes (true);
        click (t, at (TunerView::higherArea()));
        click (t, at (TunerView::higherArea()));
        test::check (t.getReference() == 442, "+ raises the reference pitch");
        t.hold (442.0f);
        w.frames (60);
        test::check (t.noteText() == "A4" && std::abs (t.getCents()) < 0.2f && t.isInTune(), "442 Hz is an A4 then: " + t.noteText() + " " + juce::String (t.getCents()));
        click (t, at (TunerView::muteArea()));
        test::check (! t.mutes() && ! p.getEngine().tunerMutes.load(), "Mute turns off");
        click (t, at (TunerView::muteArea()));
        t.setReference (440);
        test::check (t.mutes() && p.getEngine().tunerMutes.load() && t.getReference() == 440, "and on again");

        // turned, typed and reset like any other control
        const auto pitch = at (TunerView::lowerArea().getUnion (TunerView::higherArea())), mute = at (TunerView::muteArea());
        const auto turn = [&] (juce::Point<float> where, float dy, bool smooth, bool reversed = false, bool runsOut = false)
        {
            t.mouseWheelMove (mouse (t, where, {}), test::wheelMove (0.0f, dy, smooth, runsOut, reversed));
        };
        const auto alt = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
        turn (pitch, 0.03f, false);
        test::check (t.getReference() == 441, "a notch of the wheel, however small, is 1 Hz");
        turn (pitch, -0.9f, false);
        turn (pitch, -0.9f, false);
        test::check (t.getReference() == 439, "and down");
        for (int i = 0; i < 17; ++i) turn (pitch, 0.01f, true);
        test::check (t.getReference() == 444, "a swipe of 85 points is 5 Hz: " + juce::String (t.getReference()));
        for (int i = 0; i < 26; ++i) turn (pitch, 0.01f, true, false, true);
        test::check (t.getReference() == 444, "what runs on when the fingers have left moves nothing: " + juce::String (t.getReference()));
        t.mouseWheelMove (mouse (t, pitch, juce::ModifierKeys::shiftModifier), { 0.5f, 0.0f, false, false, false });
        test::check (t.getReference() == 445, "Shift and a notch, which the system sends sideways: " + juce::String (t.getReference()));
        click (t, pitch, alt);
        test::check (t.getReference() == 440, "Alt-click resets it");
        click (t, at (TunerView::closeArea()), juce::ModifierKeys::rightButtonModifier);           // (on the others it opens a menu)
        test::check (p.getEngine().tunerOpen.load(), "a right-click is no click");
        turn (mute, -0.2f, false);
        test::check (t.mutes(), "the wheel leaves Mute alone");
        click (t, mute);
        click (t, mute, alt);
        test::check (t.mutes(), "Alt-click resets that, too");
        const auto field = [&t]() -> juce::TextEditor* { for (auto* c : t.getChildren()) if (auto* f = dynamic_cast<juce::TextEditor*> (c)) return f; return nullptr; };
        for (const auto& [text, hz] : { std::pair<const char*, int> { "432", 432 }, { "443,4 Hz", 443 }, { "415", 430 }, { "abc", 430 }, { "", 430 } })
        {
            t.mouseDoubleClick (mouse (t, pitch));
            test::check (t.isTyping() && field() != nullptr, "a double-click types it");
            if (field() == nullptr) break;
            field()->setText (text, false);
            const auto take = field()->onReturnKey;
            take();
            for (int i = 0; i < 40 && t.isTyping(); ++i) test::runMessages (0.02);         // (the field goes with the next message)
            test::check (t.getReference() == hz && ! t.isTyping(), juce::String ("typed: ") + text + " gives " + juce::String (t.getReference()));
        }
        t.setReference (440);
        for (auto* c : t.getChildren())
        {
            const auto h = c->createAccessibilityHandler();
            test::check (c->getTitle().isNotEmpty() && h != nullptr && h->getHelp().isNotEmpty(), c->getTitle() + ": a screen reader finds it");
        }
    }
    else test::skip ("the tuner's pitch and Mute, which are kept for every window");
    const auto local = at (TunerView::closeArea());
    test::check (t.hitTest (juce::roundToInt (local.x), juce::roundToInt (local.y)) && ! t.hitTest (2, 2), "it takes clicks only on its panel");
    click (t, local);
    test::check (! p.getEngine().tunerOpen.load(), "its × closes it");
    w.frames (60);
    test::check (! t.isVisible(), "and it eases out");
});

//==============================================================================
static test::Suite restingViews ("views: in silence nothing is drawn again", []
{
    auto resting = [] (const char* what, View v, std::function<void (StGuitarProcessor&)> setup, std::function<void (StGuitarEditor&)> open)
    {
        Window w (v, [&] (StGuitarProcessor& p) { setup (p); p.getEngine().levelOverride.store (-1.0f); });
        open (*w.e);
        juce::Image screen (juce::Image::ARGB, w.e->getWidth() * 2, w.e->getHeight() * 2, true);
        const int playing = test::watch (*w.e, screen, 30, [&] (int) { test::runGuitar (*w.p, 2); }).first;
        juce::AudioBuffer<float> nothing (2, 1024);
        juce::MidiBuffer midi;
        const auto silence = [&] (int) { nothing.clear(); w.p->processBlock (nothing, midi); };
        for (int i = 0; i < 330; ++i) { silence (i); w.e->stepFrame (1.0 / 60.0); }           // the level is down, the display has scrolled empty
        test::watch (*w.e, screen, 1, silence);
        const int still = test::watch (*w.e, screen, 40, silence).first;
        std::cout << "    " << what << ": " << playing << " of 30 frames draw while it plays, " << still << " of 40 in silence" << std::endl;
        test::check (playing > 20 && still == 0, juce::String (what) + ": " + juce::String (still) + " of 40 frames draw in silence");
    };
    resting ("Amp with the gate's panel open", View::amp, [] (StGuitarProcessor&) {}, [] (StGuitarEditor& e) { e.getGatePanel().setOpen (true); });
    resting ("Effects, all four, with the Doubler's panel open", View::effects, [] (StGuitarProcessor& p)
    {
        p.setRack (rackFromText ("chorus,delay,reverb,comp"));
        for (auto* id : { "cho_on", "dly_on", "rev_on", "cmp_on", "dbl_on" }) test::set (p, id, 1.0f);
        test::set (p, ids::reverbDecay, 0.5f);
        test::set (p, ids::delayFeedback, 0.0f);
    }, [] (StGuitarEditor& e) { e.getDoublerPanel().setOpen (true); });
});

//==============================================================================
static test::Suite frameTime ("views: a frame of the window takes under 10 ms at 2x while the level moves", []
{
    auto measure = [] (View v, std::function<void (StGuitarProcessor&)> setup, const juce::String& what, bool gateOpen = false)
    {
        Window w (v, setup);
        if (gateOpen) w.e->getGatePanel().setOpen (true);
        if (setup || gateOpen) w.frames (60);
        juce::Image img (juce::Image::ARGB, 2 * StGuitarEditor::designWidth, 2 * StGuitarEditor::designHeight, true);
        int count = 0;
        auto frame = [&]
        {
            // as while playing: the level moves every frame, so every unit glows anew
            w.p->getEngine().levelOverride.store (0.5f + 0.04f * (float) (count++ % 6));
            w.e->stepFrame (1.0 / 60.0);
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            w.e->paintEntireComponent (g, true);
        };
        frame();                                       // the first frame renders the drawings once
        test::frameTime (what + ", whole window at 2x", 10.0, 12, [&] (int) { return test::leastMs (frame, 1); });
    };
    measure (View::pedals, {}, "Pedals");
    measure (View::effects, [] (StGuitarProcessor& p) { test::set (p, ids::delayOn, 1.0f); }, "Effects");
    measure (View::effects, [] (StGuitarProcessor& p) { p.getEngine().tunerOpen.store (true); test::set (p, ids::delayOn, 1.0f); }, "Effects with the tuner open");
    measure (View::pedals, [] (StGuitarProcessor& p) { p.setBoard (boardFromText ("transpose,bend,thicken,squeeze,phaser,chug,growl,soft,drive")); }, "Pedals, all of them");
    measure (View::effects, [] (StGuitarProcessor& p) { p.setRack (rackFromText ("chorus,delay,reverb,comp")); test::set (p, ids::delayOn, 1.0f); }, "Effects, all four");
    measure (View::amp, {}, "Amp with the gate's panel open", true);
});

//==============================================================================
// Pictures (StGuitarPluginTests --snapshot <dir>): the states of these views besides 1A and 1G
namespace
{
    // every view while nothing plays: each device in the low tint of its own colour
    void atRest (StGuitarProcessor& p, View v) { test::showView (p, v); p.getEngine().levelOverride.store (0.0f); }
    test::Shot restPedals ("6A_rest_pedals", [] (StGuitarProcessor& p) { atRest (p, View::pedals); });
    test::Shot restAmp ("6B_rest_amp", [] (StGuitarProcessor& p) { atRest (p, View::amp); });
    test::Shot restCab ("6C_rest_cab", [] (StGuitarProcessor& p) { atRest (p, View::cab); });
    test::Shot restEq ("6D_rest_eq", [] (StGuitarProcessor& p) { atRest (p, View::eq); });
    test::Shot restEffects ("6E_rest_effects", [] (StGuitarProcessor& p) { atRest (p, View::effects); });
    test::Shot driveOff ("3A_pedals_drive_off", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); test::set (p, ids::driveOn, 0.0f); });
    test::Shot offBoard ("3B_pedals_board_empty", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); p.setBoard ({}); });
    void everyPedal (StGuitarProcessor& p)
    {
        test::showView (p, View::pedals);
        p.setBoard (boardFromText ("transpose,bend,thicken,squeeze,phaser,chug,growl,soft,drive"));
        test::set (p, ids::transposeSemitones, -5.0f);
    }
    test::Shot sixPedals ("3K_pedals_all", everyPedal);
    test::Shot scrolled ("3R_pedals_all_scrolled", everyPedal, [] (StGuitarEditor& e)
    {
        dynamic_cast<PedalsView&> (e.getViewComponent (View::pedals)).getShelf().goTo (190.0f, false);
    });
    test::Shot swirl ("3T_pedals_swirl", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); p.setBoard (boardFromText ("squeeze,phaser,soft")); test::set (p, ids::phaserFeedback, 1.0f); });
    test::Shot allUnits ("3U_effects_four", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::effects);
        p.setRack (rackFromText ("chorus,delay,reverb,comp"));
        test::set (p, ids::delayOn, 1.0f);
        test::set (p, ids::delayType, (float) DelayType::tape);
        test::set (p, ids::reverbType, (float) ReverbType::cloud);
        test::set (p, ids::chorusMode, (float) ChorusMode::wide);
        test::set (p, ids::reverbHold, 1.0f);
    });
    test::Shot threePedals ("3L_pedals_three", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); p.setBoard (boardFromText ("transpose,growl,drive")); });
    test::Shot toeDown ("3M_pedals_toe_down", [] (StGuitarProcessor& p) { everyPedal (p); test::set (p, ids::bendPosition, 100.0f); test::set (p, ids::chugOn, 0.0f); });
    // the pictures of what can be added, the pointer on one of them
    void openPicker (StGuitarEditor& e, AddPlace& place, AddPicker& picker, int hovered)
    {
        place.onClick();
        auto* safe = &picker;
        e.stepFrame (1.0 / 60.0);
        e.createComponentSnapshot (e.getLocalBounds(), true, 2.0f);         // the pictures are taken for the pixels last painted
        juce::Timer::callAfterDelay (300, [safe, hovered] { if (hovered < safe->getNumChoices()) { auto& c = safe->getChoice (hovered); c.mouseEnter (mouse (c, {})); } });
    }
    test::Shot pickPedals ("3N_pedals_add", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); }, [] (StGuitarEditor& e)
    {
        auto& v = dynamic_cast<PedalsView&> (e.getViewComponent (View::pedals));
        openPicker (e, v.getAddPlace(), v.getPicker(), 1);
    });
    test::Shot pickLast ("3S_pedals_add_last", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); }, [] (StGuitarEditor& e)
    {
        auto& v = dynamic_cast<PedalsView&> (e.getViewComponent (View::pedals));
        openPicker (e, v.getAddPlace(), v.getPicker(), 6);
        v.getPicker().getScroller().setViewPosition (0, 10000);
    });
    test::Shot pickUnits ("3O_effects_add", [] (StGuitarProcessor& p) { test::showView (p, View::effects); p.setRack (rackFromText ("")); }, [] (StGuitarEditor& e)
    {
        auto& v = dynamic_cast<EffectsView&> (e.getViewComponent (View::effects));
        openPicker (e, v.getAddPlace(), v.getPicker(), 1);
    });
    test::Shot pickUnit ("3P_effects_add_last", [] (StGuitarProcessor& p) { test::showView (p, View::effects); p.setRack (rackFromText ("comp,reverb")); }, [] (StGuitarEditor& e)
    {
        auto& v = dynamic_cast<EffectsView&> (e.getViewComponent (View::effects));
        openPicker (e, v.getAddPlace(), v.getPicker(), 5);
    });
    test::Shot pickNone ("3Q_effects_nothing_to_add", [] (StGuitarProcessor& p) { test::showView (p, View::effects); p.setRack (rackFromText ("chorus,delay,reverb,comp")); }, [] (StGuitarEditor& e)
    {
        auto& fx = dynamic_cast<EffectsView&> (e.getViewComponent (View::effects));
        fx.getShelf().goTo (10000.0f, false);
        for (int i = 0; i < 3; ++i) e.stepFrame (1.0 / 60.0);
        fx.getAddPlace().onClick();
    });
    test::Shot gate ("4A_gate_panel", [] (StGuitarProcessor& p) { test::showView (p, View::amp); }, [] (StGuitarEditor& e)
    {
        e.driveFramesManually();
        e.getGatePanel().setOpen (true);
        auto& p = e.getViewState().processor();
        p.getEngine().levelOverride.store (-1.0f);
        juce::AudioBuffer<float> b (2, 800);
        juce::MidiBuffer midi;
        juce::Random r (9);
        const double sr = p.getSampleRateOrDefault();
        double t = 0.0, phase = 0.0, since = 9.0;
        for (int k = 0; k < 330; ++k)
        {
            for (int i = 0; i < b.getNumSamples(); ++i, t += 1.0 / sr)
            {
                // palm mutes, a rest, a chord that rings; hum and hiss all the time
                const double beat = std::fmod (t, 2.4);
                since += 1.0 / sr;
                for (double hit : { 0.0, 0.15, 0.3, 0.6, 0.75, 1.2 }) if (std::abs (beat - hit) < 0.5 / sr) since = 0.0;
                const double decay = beat < 1.2 ? 0.045 : 0.28;
                phase += 82.4 / sr;
                double x = 0.0;
                for (int h = 1; h < 12; ++h) x += std::sin (juce::MathConstants<double>::twoPi * phase * h) * std::exp (-since / decay * (1.0 + 0.12 * h)) / h;
                x = 0.22 * x + 0.00016 * std::sin (juce::MathConstants<double>::twoPi * 50.0 * t) + 0.00011 * (r.nextFloat() * 2.0 - 1.0);
                b.setSample (0, i, (float) x);
                b.setSample (1, i, (float) x);
            }
            p.processBlock (b, midi);
            e.stepFrame (1.0 / 60.0);
        }
    });
    test::Shot reordered ("3C_effects_reordered", [] (StGuitarProcessor& p) { test::showView (p, View::effects); p.setRack (rackFromText ("reverb,comp,delay")); test::set (p, ids::delayOn, 1.0f); });
    test::Shot takenOut ("3D_effects_delay_taken_out", [] (StGuitarProcessor& p) { test::showView (p, View::effects); p.setRack (rackFromText ("comp,reverb")); });
    test::Shot unitsOff ("3E_effects_off_free_time", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::effects);
        test::set (p, ids::compOn, 0.0f);
        test::set (p, ids::delaySync, 0.0f);
        test::set (p, ids::reverbType, 2.0f);
    });
    TunerView* findTuner (StGuitarEditor& e)
    {
        for (auto* c : e.getContent().getChildren()) if (auto* t = dynamic_cast<TunerView*> (c)) return t;
        return nullptr;
    }
    test::Shot tunerOpen ("3F_tuner_open", [] (StGuitarProcessor& p) { test::showView (p, View::amp); p.getEngine().tunerOpen.store (true); },
                          [] (StGuitarEditor& e) { if (auto* t = findTuner (e)) t->hold (TunerView::hertz (40, -12.0f)); });
    test::Shot tunerSharp ("3T_tuner_sharp", [] (StGuitarProcessor& p) { test::showView (p, View::amp); p.getEngine().tunerOpen.store (true); },
                           [] (StGuitarEditor& e) { if (auto* t = findTuner (e)) t->hold (TunerView::hertz (54, 27.0f)); });
    test::Shot dragging ("3H_effects_dragging_reverb_up", [] (StGuitarProcessor& p) { test::showView (p, View::effects); }, [] (StGuitarEditor& e)
    {
        auto& fx = dynamic_cast<EffectsView&> (e.getViewComponent (View::effects));
        const float y = (float) fx.getUnit (RackId::reverb).getBounds().getCentreY();
        fx.lift (RackId::reverb, y);
        fx.dragTo (y - 1.4f * EffectsView::pitch * art::kMockupUnit);
    });
    test::Shot turning ("3I_pedal_knob_turning", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); }, [] (StGuitarEditor& e)
    {
        auto& board = dynamic_cast<PedalsView&> (e.getViewComponent (View::pedals));
        if (auto* k = board.getPedal (PedalId::drive).findControl (ids::driveDrive))
        {
            const auto at = k->getLocalBounds().getCentre().toFloat();
            k->mouseDown (mouse (*k, at));
            k->mouseDrag (mouse (*k, at.translated (0.0f, -20.0f), juce::ModifierKeys::leftButtonModifier, at, true));
        }
    });
    test::Shot typing ("3J_rack_value_entry", [] (StGuitarProcessor& p) { test::showView (p, View::effects); }, [] (StGuitarEditor& e)
    {
        auto& fx = dynamic_cast<EffectsView&> (e.getViewComponent (View::effects));
        if (auto* k = fx.getUnit (RackId::delay).findControl (ids::delayFeedback))
            k->mouseDoubleClick (mouse (*k, k->getLocalBounds().getCentre().toFloat()));
    });
    test::Shot reference ("3X_tuner_reference_typed", [] (StGuitarProcessor& p) { test::showView (p, View::eq); p.getEngine().tunerOpen.store (true); }, [] (StGuitarEditor& e)
    {
        if (auto* t = findTuner (e))
            t->mouseDoubleClick (mouse (*t, TunerView::lowerArea().getUnion (TunerView::higherArea()).getCentre().transformedBy (juce::AffineTransform::scale (art::kMockupUnit)) - t->getPosition().toFloat()));
    });
    test::Shot tunerInTune ("3G_tuner_in_tune", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); p.getEngine().tunerOpen.store (true); },
                            [] (StGuitarEditor& e) { if (auto* t = findTuner (e)) t->hold (TunerView::hertz (45, 0.4f)); });
}

