#include "Harness.h"
#include <ui/AmpView.h>
#include <ui/CabView.h>
#include <ui/MicPanel.h>

using namespace stg;

// The amp and cab views (pictures 1B - 1E): their snapshots, their controls, the art's cache, the time of a frame.
namespace
{
    /** A test impulse response: a decaying noise, as a file would give. */
    void loadTestImpulseResponse (StGuitarProcessor& p, int side)
    {
        std::vector<float> ir (2400);
        juce::Random r (7);
        for (size_t i = 0; i < ir.size(); ++i) ir[i] = (r.nextFloat() * 2.0f - 1.0f) * std::exp (-(float) i / 300.0f);
        ir[0] = 1.0f;
        p.setImpulseResponse (side, "Room 4x12.wav", 48000.0, ir);
    }

    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = {}, juce::Point<float> down = {},
                            int clicks = 1, bool dragged = false)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods.withFlags (juce::ModifierKeys::leftButtonModifier),
                                 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, clicks, dragged);
    }

    void click (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = {})
    {
        c.mouseDown (mouse (c, at, mods, at));
        c.mouseUp (mouse (c, at, mods, at));
    }

    void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods = {})
    {
        c.mouseDown (mouse (c, from, mods, from));
        for (int i = 1; i <= 8; ++i)
            c.mouseDrag (mouse (c, from + (to - from) * ((float) i / 8.0f), mods, from, 1, true));
        c.mouseUp (mouse (c, to, mods, from, 1, true));
    }

    void wheel (juce::Component& c, float deltaY)
    {
        juce::MouseWheelDetails w { 0.0f, deltaY, false, false, false };
        c.mouseWheelMove (mouse (c, c.getLocalBounds().getCentre().toFloat()), w);
    }

    struct Window
    {
        std::unique_ptr<StGuitarProcessor> p = test::prepared();
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        StGuitarEditor* e = nullptr;

        explicit Window (View v, std::function<void (StGuitarProcessor&)> setup = {})
        {
            test::showView (*p, v);
            if (setup) setup (*p);
            p->applyPendingChanges();
            ed.reset (p->createEditor());
            e = dynamic_cast<StGuitarEditor*> (ed.get());
            e->driveFramesManually();
            frames (60);
        }
        void frames (int n) { for (int i = 0; i < n; ++i) e->stepFrame (1.0 / 60.0); }
        CabView& cab() { return dynamic_cast<CabView&> (e->getViewComponent (View::cab)); }
        AmpView& amp() { return dynamic_cast<AmpView&> (e->getViewComponent (View::amp)); }
    };

    // 1D: the right side plays an impulse response (the cab split, that half and its panel grey); 1E: the right mic off
    test::Shot twoSides ("1D_cab_two_sides", [] (StGuitarProcessor& p) { test::showView (p, View::cab); loadTestImpulseResponse (p, 1); });
    test::Shot micOff ("1E_cab_mic_off", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::mic (1, "on"), 0.0f); });
    // dragging the left mic over the lower left speaker (its rim lit), the right mic under the mouse
    test::Shot dragging ("4A_cab_dragging_mic", [] (StGuitarProcessor& p) { test::showView (p, View::cab); }, [] (StGuitarEditor& e)
    {
        auto& cab = dynamic_cast<CabView&> (e.getViewComponent (View::cab));
        auto& h = cab.getMicHandle (0);
        const auto from = h.getLocalPoint (&cab, cab.micOnScreen (0)), to = h.getLocalPoint (&cab, cab.speakerOnScreen (2, 0.55f, 40.0f));
        h.mouseDown (mouse (h, from, {}, from));
        h.mouseDrag (mouse (h, to, {}, from, 1, true));
        auto& r = cab.getMicHandle (1);
        r.mouseEnter (mouse (r, r.getLocalBounds().getCentre().toFloat()));
    });
    // the amp on standby (lamps out), the guitar in the Low input, Bright and Crunch on, other values
    test::Shot standby ("4B_amp_standby_low", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::amp);
        test::set (p, ids::ampStandby, 1.0f);
        test::set (p, ids::ampInput, 1.0f);
        test::set (p, ids::ampBright, 1.0f);
        test::set (p, ids::ampCrunch, 1.0f);
        test::set (p, ids::ampGain, 10.0f);
        test::set (p, ids::ampMaster, 0.0f);
    });
    // Reaper on standby: its stone dark, its lever down, the knobs at their ends
    test::Shot reaperStandby ("4H_reaper_standby", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::amp);
        test::set (p, ids::ampModel, 1.0f);
        for (int side : { 0, 1 }) test::set (p, ids::cab (side), 1.0f);
        test::set (p, ids::ampStandby, 1.0f);
        test::set (p, ids::reaperDrive, 10.0f);
        test::set (p, ids::reaperVolume, 0.0f);
    });
    // the right side's room send on and phase off, the left mic in the middle of the cap: the panels' other states
    test::Shot panelStates ("4C_cab_panel_states", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::cab);
        test::set (p, ids::mic (1, "room"), -18.0f);
        test::set (p, ids::mic (1, "phase"), 0.0f);
        test::set (p, ids::mic (0, "pos"), 0.0f);
        test::set (p, ids::mic (0, "level"), 9.0f);
        test::set (p, ids::mic (0, "pan"), 0.0f);
        test::set (p, ids::mic (1, "model"), (float) MicModel::large87);
        test::set (p, ids::mic (0, "model"), (float) MicModel::dynamic421);
    });
}

//==============================================================================
static test::Suite dragMic ("cab view: dragging a mic sets its speaker and position", []
{
    Window w (View::cab);
    auto& cab = w.cab();
    auto& h = cab.getMicHandle (0);
    test::check (cab.getArt().getMic (0).speaker == 0, "the left mic starts on the upper left speaker");

    // over the lower left speaker, a little more than half way out
    const auto from = h.getLocalPoint (&cab, cab.micOnScreen (0));
    const auto to = h.getLocalPoint (&cab, cab.speakerOnScreen (2, 0.6f, 200.0f));
    h.mouseDown (mouse (h, from, {}, from));
    h.mouseDrag (mouse (h, from + (to - from) * 0.5f, {}, from, 1, true));
    h.mouseDrag (mouse (h, to, {}, from, 1, true));
    w.frames (1);
    test::check (cab.getArt().getMic (0).hot, "the dragged mic is lit");
    h.mouseUp (mouse (h, to, {}, from, 1, true));
    w.frames (2);
    test::check (juce::roundToInt (test::get (*w.p, ids::mic (0, "speaker"))) == 2, "speaker: " + juce::String (test::get (*w.p, ids::mic (0, "speaker"))));
    test::check (std::abs (test::get (*w.p, ids::mic (0, "pos")) - 0.6f) < 0.02f, "position: " + juce::String (test::get (*w.p, ids::mic (0, "pos"))));
    test::check (std::abs (cab.micAngle (0) - 200.0f) < 1.0f || std::abs (cab.micAngle (0) + 160.0f) < 1.0f, "the angle round the speaker is kept");
    test::check (cab.micOnScreen (0).getDistanceFrom (cab.speakerOnScreen (2, 0.6f, 200.0f)) < 1.0f, "the mic is drawn where it was dropped");

    // past the rim it stays on the rim
    const auto start = cab.micOnScreen (0);
    const auto far = cab.speakerOnScreen (2, 3.0f, 270.0f);
    auto& h2 = cab.getMicHandle (0);
    drag (h2, h2.getLocalPoint (&cab, start), h2.getLocalPoint (&cab, far));
    w.frames (1);
    test::check (test::get (*w.p, ids::mic (0, "pos")) > 0.99f, "dragged past the cone's edge: position 1");

    // Shift drags finely: 40 pixels move it 5
    const auto before = cab.micOnScreen (0);
    drag (h2, h2.getLocalPoint (&cab, before), h2.getLocalPoint (&cab, before + juce::Point<float> (40.0f, 0.0f)), juce::ModifierKeys::shiftModifier);
    w.frames (1);
    const float moved = cab.micOnScreen (0).getDistanceFrom (before);
    test::check (moved > 3.5f && moved < 6.5f, "Shift: 40 px move the mic " + juce::String (moved, 2) + " px");

    // Cmd-click puts it back, the wheel moves it in and out
    click (h2, h2.getLocalBounds().getCentre().toFloat(), juce::ModifierKeys::commandModifier);
    w.frames (1);
    test::check (juce::roundToInt (test::get (*w.p, ids::mic (0, "speaker"))) == 0 && std::abs (test::get (*w.p, ids::mic (0, "pos")) - 0.22f) < 0.002f,
                 "Cmd-click: back on the upper left speaker at the cap's edge");
    wheel (h2, 0.2f);
    test::check (test::get (*w.p, ids::mic (0, "pos")) > 0.23f, "the wheel moves it out");
    test::check (dynamic_cast<juce::TooltipClient&> (h2).getTooltip().isNotEmpty(), "the mic has a tooltip");

    // the right mic: hover lights it; with an impulse response it can't be dragged (the mic isn't used)
    auto& r = cab.getMicHandle (1);
    r.mouseEnter (mouse (r, r.getLocalBounds().getCentre().toFloat()));
    w.frames (1);
    test::check (cab.getArt().getMic (1).hot, "the mic under the mouse is lit");
    r.mouseExit (mouse (r, {}));
    loadTestImpulseResponse (*w.p, 1);
    w.frames (30);
    bool self = true, children = true;
    r.getInterceptsMouseClicks (self, children);
    test::check (! self, "with an impulse response the right mic can't be dragged");
    test::check (cab.getMicAlpha (1) < 0.5f, "and it is faded");
    test::check (cab.getArt().isSplit(), "the cab is split: the right side plays the impulse response");
    w.p->clearImpulseResponse (1);
    w.frames (30);
    test::check (! cab.getArt().isSplit(), "one cab again");
});

static test::Suite panelControls ("mic panel: its controls set their parameters", []
{
    Window w (View::cab);
    auto& panel = w.cab().getPanel (0);
    auto* level = panel.getControl (ids::mic (0, "level"));
    auto* pos = panel.getControl (ids::mic (0, "pos"));
    auto* dist = panel.getControl (ids::mic (0, "dist"));
    auto* pan = panel.getControl (ids::mic (0, "pan"));
    auto* room = panel.getControl (ids::mic (0, "room"));
    auto* phase = panel.getControl (ids::mic (0, "phase"));
    auto* power = panel.getControl (ids::mic (0, "on"));
    auto* model = panel.getControl (ids::mic (0, "model"));
    auto* cabMenu = panel.getControl (ids::cab (0));
    test::check (level && pos && dist && pan && room && phase && power && model && cabMenu, "every control is there");
    if (! (level && pos && dist && pan && room && phase && power && model && cabMenu)) return;
    for (auto* c : { level, pos, dist, pan, room, phase, power, model, cabMenu })
        test::check (c->getTooltip().isNotEmpty() && ! c->getBounds().isEmpty(), c->getParameter().getName (32) + ": a tooltip and a place");

    // a knob: drag up 40 px (a fifth of its travel); Level's middle is 0 dB, so 0 -> +4.8 dB
    const auto centre = level->getLocalBounds().getCentre().toFloat();
    drag (*level, centre, centre - juce::Point<float> (0.0f, 40.0f));
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level")) - 4.8f) < 0.1f, "Level dragged up: " + test::text (*w.p, ids::mic (0, "level"), test::get (*w.p, ids::mic (0, "level"))));
    drag (*level, centre, centre - juce::Point<float> (0.0f, 40.0f), juce::ModifierKeys::shiftModifier);
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level")) - 5.4f) < 0.1f, "Shift drags finely");
    click (*level, centre, juce::ModifierKeys::commandModifier);
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level"))) < 0.01f, "Cmd-click resets");
    click (*level, centre, juce::ModifierKeys::altModifier);
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level"))) < 0.01f, "Alt-click resets");
    wheel (*pan, 0.2f);
    test::check (test::get (*w.p, ids::mic (0, "pan")) > -60.0f, "the wheel nudges Pan");
    drag (*dist, centre, centre + juce::Point<float> (40.0f, 0.0f));
    test::check (test::get (*w.p, ids::mic (0, "dist")) > 7.0f, "dragging right turns up too");

    // double-click types a value
    dist->mouseDoubleClick (mouse (*dist, centre, {}, centre, 2));
    juce::TextEditor* field = nullptr;
    for (auto* c : dist->getChildren()) if (auto* t = dynamic_cast<juce::TextEditor*> (c)) field = t;
    test::check (field != nullptr, "double-click opens a field");
    if (field != nullptr)
    {
        field->setText ("12");
        if (field->onReturnKey) field->onReturnKey();
        test::check (std::abs (test::get (*w.p, ids::mic (0, "dist")) - 12.0f) < 0.05f, "typed 12: " + test::text (*w.p, ids::mic (0, "dist"), test::get (*w.p, ids::mic (0, "dist"))));
    }

    // the room send: all the way left reads Off
    const auto rc = room->getLocalBounds().getCentre().toFloat();
    drag (*room, rc, rc - juce::Point<float> (1000.0f, 0.0f));
    test::check (test::text (*w.p, ids::mic (0, "room"), test::get (*w.p, ids::mic (0, "room"))) == "Off", "Room send at the left: Off");
    drag (*room, rc, rc + juce::Point<float> ((float) room->getWidth() * 0.6125f, 0.0f));
    test::check (std::abs (test::get (*w.p, ids::mic (0, "room")) + 6.0f) < 0.6f, "61 % filled: about -6 dB (" + juce::String (test::get (*w.p, ids::mic (0, "room")), 1) + ")");
    test::check (std::abs (MicPanel::fillToRoom (MicPanel::roomToFill (-12.0f)) + 12.0f) < 0.01f && MicPanel::roomToFill (-60.0f) == 0.0f, "the slider's taper goes both ways");

    // phase and power are clicked
    click (*phase, phase->getLocalBounds().getCentre().toFloat());
    test::check (test::get (*w.p, ids::mic (0, "phase")) > 0.5f, "Phase: on");
    click (*phase, phase->getLocalBounds().getCentre().toFloat());
    test::check (test::get (*w.p, ids::mic (0, "phase")) < 0.5f, "Phase: off again");
    click (*power, power->getLocalBounds().getCentre().toFloat());
    test::check (test::get (*w.p, ids::mic (0, "on")) < 0.5f, "the power button turns the side off");
    click (*power, power->getLocalBounds().getCentre().toFloat());
    test::check (test::get (*w.p, ids::mic (0, "on")) > 0.5f, "and on");
    // the menus step through their choices with the wheel
    wheel (*model, -0.2f);
    test::check (juce::roundToInt (test::get (*w.p, ids::mic (0, "model"))) == (int) MicModel::ribbon121, "the wheel on the mic's menu: the next mic");
    w.frames (2);
    test::check (w.cab().getArt().getMic (0).model == MicModel::ribbon121, "the mic on the cab changes with it");
});

static test::Suite sideOff ("cab view: a side that is off fades and does not glow", []
{
    Window w (View::cab);
    auto& cab = w.cab();
    test::set (*w.p, ids::mic (1, "on"), 0.0f);
    w.frames (60);
    auto& right = cab.getPanel (1);
    test::check (std::abs (right.getAlpha() - 0.42f) < 0.01f, "the right panel fades to 0.42: " + juce::String (right.getAlpha(), 3));
    test::check (right.getColour() == style::textDim(), "nothing in it has the cab's colour");
    test::check (std::abs (cab.getMicAlpha (1) - 0.3f) < 0.01f, "its mic on the cab fades");
    test::check (std::abs (cab.getPanel (0).getAlpha() - 1.0f) < 0.001f && cab.getMicAlpha (0) > 0.99f, "the left side doesn't");
    test::check (cab.getPanel (0).getColour() == style::cabColour (CabModel::modern4x12), "the left panel is in its cab's colour");
    test::set (*w.p, ids::mic (1, "on"), 1.0f);
    w.frames (60);
    test::check (right.getAlpha() > 0.999f && right.getColour() == style::cabColour (CabModel::modern4x12), "on again: whole and coloured");
    // with an impulse response the side is grey
    loadTestImpulseResponse (*w.p, 1);
    w.frames (10);
    test::check (right.getColour() == style::grey(), "an impulse response: grey");
});

static test::Suite ampControls ("amp view: every control on the head works", []
{
    Window w (View::amp);
    auto& amp = w.amp();
    const auto& art = amp.getArt();
    for (auto [model, wanted] : { std::pair { AmpModel::reaper, 6 }, std::pair { AmpModel::chime, 6 }, std::pair { AmpModel::glass, 8 }, std::pair { AmpModel::tight, 7 } })
    {
        test::set (*w.p, ids::ampModel, (float) (int) model);
        w.frames (2);
        test::check (art.colour() == style::ampColour (model), juce::String (ampName (model)) + ": the head in its colour");
        int knobs = 0;
        for (auto& c : art.controls())
        {
            if (c.paramId.isEmpty()) continue;
            auto* h = amp.getControl (c.paramId, c.kind == art::AmpArt::Control::Kind::jack ? c.value : -1.0f);
            test::check (h != nullptr && h->getTooltip().isNotEmpty(), c.caption + ": a control with a tooltip");
            if (h == nullptr) continue;
            // where the drawing has it
            const auto at = c.centre.transformedBy (amp.stackToView());
            test::check (h->getBounds().toFloat().contains (at) && h->hitTest (juce::roundToInt (at.x) - h->getX(), juce::roundToInt (at.y) - h->getY()),
                         c.caption + ": hit where it is drawn");
            if (c.kind == art::AmpArt::Control::Kind::knob)
            {
                ++knobs;
                const float before = test::get (*w.p, c.paramId);
                const auto local = at - h->getPosition().toFloat();
                drag (*h, local, local - juce::Point<float> (0.0f, 20.0f));
                test::check (test::get (*w.p, c.paramId) > before || before > 9.99f, c.caption + ": dragged up turns up");
                click (*h, local, juce::ModifierKeys::commandModifier);
                test::check (std::abs (test::get (*w.p, c.paramId) - before) < 0.051f, c.caption + ": Cmd-click resets");
            }
        }
        test::check (knobs == wanted, juce::String (ampName (model)) + ": " + juce::String (knobs) + " knobs");
    }
    test::check (amp.getControl (ids::ampGain) != nullptr && amp.getControl (ids::reaperDrive) == nullptr, "only the head that is there can be touched");

    auto press = [&] (const juce::String& id, float value = -1.0f)
    {
        auto* h = amp.getControl (id, value);
        if (h != nullptr) click (*h, h->getLocalBounds().getCentre().toFloat());
        w.frames (2);
    };
    press (ids::ampInput, 1.0f);
    test::check (juce::roundToInt (test::get (*w.p, ids::ampInput)) == 1, "the Low input");
    press (ids::ampInput, 0.0f);
    test::check (juce::roundToInt (test::get (*w.p, ids::ampInput)) == 0, "the High input");
    press (ids::ampBright);
    test::check (test::get (*w.p, ids::ampBright) > 0.5f, "Bright on");
    press (ids::ampCrunch);
    test::check (test::get (*w.p, ids::ampCrunch) > 0.5f, "Crunch on");
    press (ids::ampStandby);
    test::check (test::get (*w.p, ids::ampStandby) > 0.5f, "Standby");
    press (ids::ampStandby);
    press (ids::ampPower);
    test::check (test::get (*w.p, ids::ampPower) < 0.5f, "Power off");
    press (ids::ampPower);
    test::set (*w.p, ids::ampModel, (float) (int) AmpModel::glass);
    w.frames (2);
    press (ids::glassBright);
    test::check (test::get (*w.p, ids::glassBright) > 0.5f && test::get (*w.p, ids::ampBright) > 0.5f, "Glass's own Bright on");
    press (ids::glassBright);
    test::check (test::get (*w.p, ids::glassBright) < 0.5f && test::get (*w.p, ids::ampBright) > 0.5f, "and off, Tight's as it was");
    test::check (amp.getNumAmps() == (int) AmpModel::count, "the row shows the amps there are");
    amp.scrollRow (1);
    w.frames (60);
    test::check (std::abs (amp.getRowOffset()) < 0.001f, "nothing to scroll while they all fit");
});

static test::Suite matching ("amp view: picking an amp brings its cab", []
{
    Window w (View::amp);
    auto& p = *w.p;
    auto cab = [&p] (int side) { return p.readMic (side).cab; };
    auto pick = [&w] (AmpModel m, juce::ModifierKeys mods = {})
    {
        w.p->undoManager.beginNewTransaction();
        auto& s = w.amp().getAmpSpot (m);
        click (s, s.getLocalBounds().getCentre().toFloat(), mods);
        w.frames (2);
        (void) w.p->apvts.copyState();                              // what the parameters did reaches the undo history
    };
    for (auto m : { AmpModel::reaper, AmpModel::chime, AmpModel::glass, AmpModel::tight, AmpModel::chime })
    {
        pick (m);
        test::check (p.readSettings().amp.model == m && cab (0) == matchingCab (m) && cab (1) == matchingCab (m), juce::String (ampName (m)) + " comes with the " + cabName (matchingCab (m)));
        test::check (! w.amp().getArt().isSplit(), "one cab under it");
    }
    p.undoManager.undo();
    w.frames (2);
    test::check (p.readSettings().amp.model == AmpModel::tight && cab (0) == CabModel::modern4x12 && cab (1) == CabModel::modern4x12, "the amp and its cab are one undo step");
    p.undoManager.redo();
    w.frames (2);
    test::check (p.readSettings().amp.model == AmpModel::chime && cab (0) == CabModel::chime2x12 && cab (1) == CabModel::chime2x12, "and one to do again");

    // a cab chosen by hand stays, on its side
    test::set (p, ids::cab (1), (float) (int) CabModel::reaper4x12);
    w.frames (2);
    test::check (w.amp().getArt().isSplit(), "two cabs: split");
    pick (AmpModel::glass);
    test::check (cab (0) == CabModel::glass2x12 && cab (1) == CabModel::reaper4x12, "a cab chosen by hand stays, the other side's comes along");
    pick (AmpModel::glass);
    test::check (cab (0) == CabModel::glass2x12 && cab (1) == CabModel::reaper4x12, "the amp that is there again: nothing moves");
    pick (AmpModel::glass, juce::ModifierKeys::commandModifier);
    test::check (p.readSettings().amp.model == AmpModel::tight && cab (0) == CabModel::modern4x12 && cab (1) == CabModel::reaper4x12, "Cmd-click: back to the first amp, with its cab");
    // automation and the host's own controls change the amp alone
    test::set (p, ids::ampModel, (float) (int) AmpModel::chime);
    w.frames (30);
    test::check (cab (0) == CabModel::modern4x12, "automating the amp leaves the cab alone");
});

static test::Suite otherCabs ("cab view: mics stand only where a cab has a speaker", []
{
    Window w (View::cab);
    auto& p = *w.p;
    auto& cab = w.cab();
    auto& h = cab.getMicHandle (0);
    auto speaker = [&p] { return juce::roundToInt (test::get (p, ids::mic (0, "speaker"))); };
    auto dragTo = [&] (int s, float pos)
    {
        // slowly, as a hand does: the handle moves along under the pointer
        const auto from = cab.micOnScreen (0), to = cab.speakerOnScreen (s, pos, 200.0f);
        const auto down = h.getLocalPoint (&cab, from);
        h.mouseDown (mouse (h, down, {}, down));
        constexpr int steps = 100;
        for (int i = 1; i <= steps; ++i) h.mouseDrag (mouse (h, h.getLocalPoint (&cab, from + (to - from) * ((float) i / (float) steps)), {}, down, 1, true));
        h.mouseUp (mouse (h, h.getLocalPoint (&cab, to), {}, down, 1, true));
        w.frames (2);
    };
    for (auto c : { CabModel::chime2x12, CabModel::glass2x12, CabModel::reaper4x12 })
    {
        const int builds = cab.getArt().bigBuilds();
        for (int side : { 0, 1 }) test::set (p, ids::cab (side), (float) (int) c);
        w.frames (2);
        test::check (! cab.getArt().isSplit() && cab.getArt().bigBuilds() > builds, juce::String (cabName (c)) + ": drawn");
        test::check (cab.getPanel (0).getColour() == style::cabColour (c) && cab.getPanel (1).getColour() == style::cabColour (c), "the panels take its colour");
        for (int s = 0; s < limits::numSpeakers; ++s)
        {
            dragTo (s, 0.3f);
            test::check (cabHasSpeaker (c, speaker()), juce::String (cabName (c)) + ", dragged to place " + juce::String (s) + ": on speaker " + juce::String (speaker()));
            if (cabHasSpeaker (c, s)) test::check (speaker() == s && std::abs (test::get (p, ids::mic (0, "pos")) - 0.3f) < 0.03f, "right where it was dropped: " + juce::String (speaker()) + " " + juce::String (test::get (p, ids::mic (0, "pos"))) + " for " + juce::String (s));
        }
    }
    // set to a place without a speaker (a session, another cab): drawn at the speaker in its column
    for (int side : { 0, 1 }) test::set (p, ids::cab (side), (float) (int) CabModel::chime2x12);
    test::set (p, ids::mic (0, "speaker"), 2.0f);
    w.frames (2);
    const auto at = cab.micOnScreen (0), there = cab.speakerOnScreen (0, test::get (p, ids::mic (0, "pos")), cab.micAngle (0));
    test::check (at.getDistanceFrom (there) < 1.0f, "an empty place: the mic is at the speaker above it");
    // two cabs: split, each half its own
    test::set (p, ids::cab (1), (float) (int) CabModel::glass2x12);
    w.frames (2);
    test::check (cab.getArt().isSplit() && cab.getPanel (0).getColour() == style::cabColour (CabModel::chime2x12) && cab.getPanel (1).getColour() == style::cabColour (CabModel::glass2x12), "two cabs: split, each side in its colour");
    const int builds = cab.getArt().bigBuilds();
    w.frames (60);
    test::check (cab.getArt().bigBuilds() == builds, "built once");
});

static test::Suite cached ("amp and cab art: built once, not per frame", []
{
    Window w (View::cab);
    auto& cab = w.cab();
    const int big = cab.getArt().bigBuilds(), panels = cab.getPanel (0).getBuilds() + cab.getPanel (1).getBuilds();
    for (int i = 0; i < 120; ++i)
    {
        w.p->getEngine().levelOverride.store (0.4f + 0.3f * std::sin ((float) i * 0.2f));
        w.e->stepFrame (1.0 / 60.0);
        if (i % 10 == 0) (void) w.e->createComponentSnapshot (w.e->getLocalBounds(), true, 1.0f);
    }
    test::check (cab.getArt().bigBuilds() == big, "the cab's big drawings: " + juce::String (cab.getArt().bigBuilds() - big) + " builds in 120 frames");
    test::check (cab.getPanel (0).getBuilds() + cab.getPanel (1).getBuilds() == panels, "the panels: no builds in 120 frames");
    // a knob's value rebuilds only that knob's piece
    const int before = cab.getPanel (0).getBuilds();
    test::set (*w.p, ids::mic (0, "pan"), 20.0f);
    w.frames (2);
    test::check (cab.getPanel (0).getBuilds() - before == 1, "Pan turned: one piece of the panel rebuilt (" + juce::String (cab.getPanel (0).getBuilds() - before) + ")");
    test::check (cab.getArt().bigBuilds() == big, "a mic's value doesn't rebuild the stack");

    Window a (View::amp);
    const int ampBig = a.amp().getArt().bigBuilds();
    test::set (*a.p, ids::ampGain, 3.0f);
    test::set (*a.p, ids::ampMaster, 8.0f);
    a.frames (30);
    test::check (a.amp().getArt().bigBuilds() == ampBig, "turning knobs on the head rebuilds only their pointers");
    test::set (*a.p, ids::ampModel, 1.0f);
    a.frames (30);
    const int reaperBig = a.amp().getArt().bigBuilds();
    test::set (*a.p, ids::reaperDrive, 8.0f);
    test::set (*a.p, ids::reaperVolume, 3.0f);
    a.frames (30);
    test::check (a.amp().getArt().bigBuilds() == reaperBig, "the same on the Reaper head");
    test::check (a.amp().getArt().imageBytes() < (size_t) 64 * 1024 * 1024, "images: " + juce::String ((double) a.amp().getArt().imageBytes() / 1048576.0, 1) + " MB");
});

static test::Suite frameTime ("amp and cab views: a frame of the window at 2x under 10 ms", []
{
    for (auto [v, model] : { std::pair { View::eq, AmpModel::tight }, std::pair { View::amp, AmpModel::tight }, std::pair { View::amp, AmpModel::reaper }, std::pair { View::cab, AmpModel::tight }, std::pair { View::cab, AmpModel::reaper },
                              std::pair { View::amp, AmpModel::chime }, std::pair { View::amp, AmpModel::glass }, std::pair { View::cab, AmpModel::glass } })
    {
        Window w (v);
        test::set (*w.p, ids::ampModel, (float) (int) model);
        test::set (*w.p, ids::cab (0), (float) (int) matchingCab (model));
        test::set (*w.p, ids::cab (1), (float) (int) (model == AmpModel::chime ? CabModel::reaper4x12 : matchingCab (model)));   // (a split one, too)
        w.frames (30);
        (void) w.e->createComponentSnapshot (w.e->getLocalBounds(), true, 2.0f);       // the first paint renders the art
        std::vector<double> times;
        constexpr int n = 40;
        for (int i = 0; i < n; ++i)
        {
            w.p->getEngine().levelOverride.store (0.4f + 0.3f * std::sin ((float) i * 0.4f));
            w.e->stepFrame (1.0 / 60.0);
            const double t0 = test::threadMs();
            (void) w.e->createComponentSnapshot (w.e->getLocalBounds(), true, 2.0f);
            times.push_back (test::threadMs() - t0);
        }
        std::sort (times.begin(), times.end());
        const double median = times[times.size() / 2], best = times.front(), worst = times.back();
        std::cout << "    " << viewName (v) << " view, " << ampName (model) << ", whole window at 2x: median " << juce::String (median, 2) << " ms a frame (best "
                  << juce::String (best, 2) << ", worst " << juce::String (worst, 2) << ")" << std::endl;
        // the median: other work on the machine (builds, other tests) only ever adds time
        test::check (median < 10.0, juce::String (viewName (v)) + ": " + juce::String (median, 2) + " ms a frame");
    }
});

