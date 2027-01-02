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
        c.mouseWheelMove (mouse (c, c.getLocalBounds().getCentre().toFloat()), test::wheelMove (0.0f, deltaY));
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
        const auto from = h.getLocalPoint (&cab, cab.micOnScreen (0)), to = h.getLocalPoint (&cab, cab.speakerOnScreen (0, 2, 0.55f, 40.0f));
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
    // a knob of each head under the pointer: its value in place of its name
    void touch (StGuitarEditor& e, const juce::String& knob)
    {
        auto& h = *dynamic_cast<AmpView&> (e.getViewComponent (View::amp)).getControl (knob);
        h.mouseEnter (mouse (h, h.getLocalBounds().getCentre().toFloat()));
        for (int i = 0; i < 40; ++i) e.stepFrame (1.0 / 60.0);
    }
    struct Touched
    {
        test::Shot shot;
        Touched (const char* name, AmpModel m, const juce::String& knob, const juce::String& other = {})
            : shot (name, [m] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, (float) (int) m); },
                    [knob, other] (StGuitarEditor& e) { touch (e, knob); if (other.isNotEmpty()) touch (e, other); }) {}
    };
    Touched tightValue ("4D_amp_value", AmpModel::tight, ids::ampResonance, ids::ampGain), reaperValue ("4E_reaper_value", AmpModel::reaper, ids::reaperPresence, ids::reaperDrive),
            chimeValue ("4F_chime_value", AmpModel::chime, ids::chimeBrilliant), glassValue ("4G_glass_value", AmpModel::glass, ids::glassReverb, ids::glassSpeed),
            stormValue ("4I_storm_value", AmpModel::brit, ids::britPresence);
    // a file dragged over the left side; one on the right that couldn't be read; the pointer on the footer's oversampling
    test::Shot dropped ("4J_cab_drop", [] (StGuitarProcessor& p) { test::showView (p, View::cab); }, [] (StGuitarEditor& e)
    {
        auto& cab = dynamic_cast<CabView&> (e.getViewComponent (View::cab));
        cab.fileDragEnter ({ "/Cabs/Modern 4x12 with a 57 near the cap edge and a ribbon 2 cm.wav" }, cab.getWidth() / 3, cab.getHeight() / 2);
        cab.getPanel (1).loadFile (juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Cab 12 take 3.wav"));
        auto& f = e.getFooter();
        f.mouseMove (mouse (f, f.getLocalBounds().getCentre().toFloat()));
        for (int i = 0; i < 40; ++i) e.stepFrame (1.0 / 60.0);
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
    const auto to = h.getLocalPoint (&cab, cab.speakerOnScreen (0, 2, 0.6f, 200.0f));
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
    test::check (cab.micOnScreen (0).getDistanceFrom (cab.speakerOnScreen (0, 2, 0.6f, 200.0f)) < 1.0f, "the mic is drawn where it was dropped");

    // past the rim it stays on the rim
    const auto start = cab.micOnScreen (0);
    const auto far = cab.speakerOnScreen (0, 2, 3.0f, 270.0f);
    auto& h2 = cab.getMicHandle (0);
    drag (h2, h2.getLocalPoint (&cab, start), h2.getLocalPoint (&cab, far));
    w.frames (1);
    test::check (test::get (*w.p, ids::mic (0, "pos")) > 0.99f, "dragged past the cone's edge: position 1");

    // Shift drags finely: 40 pixels move it 8
    const auto before = cab.micOnScreen (0);
    drag (h2, h2.getLocalPoint (&cab, before), h2.getLocalPoint (&cab, before + juce::Point<float> (40.0f, 0.0f)), juce::ModifierKeys::shiftModifier);
    w.frames (1);
    const float moved = cab.micOnScreen (0).getDistanceFrom (before);
    test::check (std::abs (moved - 40.0f * st::feel::fine) < 1.0f, "Shift: 40 px move the mic " + juce::String (moved, 2) + " px");

    // Cmd-click puts it back, the wheel moves it in and out
    click (h2, h2.getLocalBounds().getCentre().toFloat(), juce::ModifierKeys::commandModifier);
    w.frames (1);
    test::check (juce::roundToInt (test::get (*w.p, ids::mic (0, "speaker"))) == 0 && std::abs (test::get (*w.p, ids::mic (0, "pos")) - 0.22f) < 0.002f,
                 "Cmd-click: back on the upper left speaker at the cap's edge");
    wheel (h2, 0.2f);
    test::check (test::get (*w.p, ids::mic (0, "pos")) > 0.223f, "the wheel moves it out");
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
    test::check (panel.getControl (ids::cab (0)) == nullptr, "the cab is chosen in the dock, not here");
    test::check (level && pos && dist && pan && room && phase && power && model, "every control is there");
    if (! (level && pos && dist && pan && room && phase && power && model)) return;
    for (auto* c : { level, pos, dist, pan, room, phase, power, model })
        test::check (c->getTooltip().isNotEmpty() && ! c->getBounds().isEmpty(), c->getParameter().getName (32) + ": a tooltip and a place");

    // a knob: 480 px are its 36 dB, wherever it stands
    const auto centre = level->getLocalBounds().getCentre().toFloat();
    drag (*level, centre, centre - juce::Point<float> (0.0f, 64.0f));
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level")) - 4.8f) < 0.02f, "Level dragged up: " + test::text (*w.p, ids::mic (0, "level"), test::get (*w.p, ids::mic (0, "level"))));
    drag (*level, centre, centre - juce::Point<float> (0.0f, 40.0f), juce::ModifierKeys::shiftModifier);
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level")) - 5.4f) < 0.02f, "Shift drags finely");
    click (*level, centre, juce::ModifierKeys::commandModifier);
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level"))) < 0.01f, "Cmd-click resets");
    click (*level, centre, juce::ModifierKeys::altModifier);
    test::check (std::abs (test::get (*w.p, ids::mic (0, "level"))) < 0.01f, "Alt-click resets");
    wheel (*pan, 0.2f);
    test::check (test::get (*w.p, ids::mic (0, "pan")) > -60.0f, "the wheel nudges Pan");
    const float from = dist->getParameter().getValue();
    drag (*dist, centre, centre + juce::Point<float> (48.0f, 0.0f));
    test::check (std::abs (dist->getParameter().getValue() - from - 0.1f * st::feel::sideways) < 0.003f, "dragging right turns up too, a little");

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
    drag (*room, rc, rc + juce::Point<float> (540.0f, 0.0f));
    test::check (std::abs (test::get (*w.p, ids::mic (0, "room")) + 6.0f) < 0.05f, "to the right a tenth of a decibel per pixel (" + juce::String (test::get (*w.p, ids::mic (0, "room")), 1) + ")");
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
    for (auto [model, wanted] : { std::pair { AmpModel::reaper, 6 }, std::pair { AmpModel::chime, 6 }, std::pair { AmpModel::glass, 8 }, std::pair { AmpModel::brit, 6 }, std::pair { AmpModel::tight, 7 } })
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
                auto& prm = w.p->param (c.paramId);
                test::check (std::abs (prm.getValue() - prm.getDefaultValue()) < 0.0051f, c.caption + ": Cmd-click resets");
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
    test::set (*w.p, ids::ampModel, (float) (int) AmpModel::brit);
    w.frames (2);
    press (ids::britInput, 1.0f);
    test::check (juce::roundToInt (test::get (*w.p, ids::britInput)) == 1 && juce::roundToInt (test::get (*w.p, ids::ampInput)) == 0, "Storm's own Low input, Tight's as it was");
    test::check (amp.getControl (ids::britInput, 1.0f)->getTooltip().contains ("turn Master up"), "it is so much quieter that its tooltip says what to do");
    press (ids::britInput, 0.0f);
    test::check (juce::roundToInt (test::get (*w.p, ids::britInput)) == 0, "and its High input");
    test::check (amp.getDock().size() == (int) AmpModel::count, "the dock has the amps there are");
});

static test::Suite ampValues ("amp view: a touched knob shows its value in place of its name", []
{
    Window w (View::amp);
    auto& amp = w.amp();
    w.p->getEngine().levelOverride.store (0.0f);                // in silence, where the lines on the head stand still
    w.frames (180);
    auto picture = [&amp] { return amp.createComponentSnapshot (amp.getLocalBounds(), true, 2.0f); };
    auto unlike = [] (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> area, bool inside)
    {
        const juce::Image::BitmapData p (a, juce::Image::BitmapData::readOnly), q (b, juce::Image::BitmapData::readOnly);
        int n = 0;
        for (int y = 0; y < a.getHeight(); ++y)
            for (int x = 0; x < a.getWidth(); ++x)
                if ((area * 2).contains (x, y) == inside) n += p.getPixelColour (x, y) != q.getPixelColour (x, y) ? 1 : 0;
        return n;
    };
    for (auto [model, id] : { std::pair { AmpModel::tight, ids::ampResonance }, std::pair { AmpModel::reaper, ids::reaperPresence }, std::pair { AmpModel::chime, ids::chimeBrilliant },
                              std::pair { AmpModel::glass, ids::glassReverb }, std::pair { AmpModel::brit, ids::britPresence } })
    {
        const juce::String head = ampName (model);
        test::set (*w.p, ids::ampModel, (float) (int) model);
        w.frames (90);
        auto& h = *amp.getControl (id);
        const auto area = amp.getValueArea (h);
        const auto middle = h.getLocalBounds().getCentre().toFloat();
        const auto before = picture();
        h.mouseEnter (mouse (h, middle));
        w.frames (30);
        const auto touched = picture();
        test::check (amp.getValueShown (h) > 0.99f && unlike (before, touched, area, true) > 200, head + ": its value shows");
        test::check (unlike (before, touched, area, false) == 0, "and nothing else changes");
        h.mouseDown (mouse (h, middle, {}, middle));
        h.mouseDrag (mouse (h, middle + juce::Point<float> (0.0f, -30.0f), {}, middle, 1, true));
        w.frames (2);
        test::check (unlike (touched, picture(), area, true) > 50, "it follows a drag");
        h.mouseDrag (mouse (h, middle, {}, middle, 1, true));
        h.mouseUp (mouse (h, { -200.0f, -200.0f }, {}, middle, 1, true));
        w.frames (30);
        test::check (amp.getValueShown (h) > 0.99f, "the pointer is back on the knob after a drag: the value stays");
        h.mouseExit (mouse (h, { -200.0f, -200.0f }));
        w.frames (60);
        test::check (juce::exactlyEqual (amp.getValueShown (h), 0.0f) && unlike (before, picture(), amp.getLocalBounds(), true) == 0, "let go: its name again, as if nothing had been there");
        wheel (h, 0.1f);
        w.frames (8);
        test::check (amp.getValueShown (h) > 0.5f, "the wheel shows it too");
        h.finish();
        w.frames (60);
        test::check (juce::exactlyEqual (amp.getValueShown (h), 0.0f), "until it is over");
    }
});

static test::Suite files ("cab view: impulse responses dropped on a side, and the files beside them", []
{
    auto dir = juce::File::createTempFile ("stg-cab-files"), other = dir.getChildFile ("Other");
    other.createDirectory();
    auto write = [] (const juce::File& file, float level)
    {
        std::unique_ptr<juce::OutputStream> out (file.createOutputStream().release());
        juce::AudioBuffer<float> b (1, 400);
        for (int i = 0; i < 400; ++i) b.setSample (0, i, level * std::exp (-(float) i / 50.0f));
        auto writer = juce::WavAudioFormat().createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24));
        if (writer != nullptr) writer->writeFromAudioSampleBuffer (b, 0, 400);
        return file;
    };
    const auto two = write (dir.getChildFile ("Cab 2.wav"), 0.5f), ten = write (dir.getChildFile ("cab 10.wav"), 0.4f), twenty = write (dir.getChildFile ("Cab 20.wav"), 0.3f);
    const auto apart = write (other.getChildFile ("Apart.wav"), 0.2f), broken = dir.getChildFile ("Cab 11.wav");
    broken.replaceWithText ("broken");
    dir.getChildFile ("Read me.txt").replaceWithText ("text");
    write (dir.getChildFile (".Cab 1.wav"), 0.1f);

    Window w (View::cab);
    auto& cab = w.cab();
    auto name = [&w] (int side) { return w.p->getImpulseResponseName (side); };
    auto undo = [&w] { w.p->apvts.copyState(); w.p->undoManager.undo(); };
    const int left = cab.getWidth() / 4, right = cab.getWidth() * 3 / 4, y = cab.getHeight() / 2;

    // over a side: it lights up and says so, and only a sound file does that
    test::check (! cab.isInterestedInFileDrag ({ dir.getChildFile ("Read me.txt").getFullPathName() }) && cab.isInterestedInFileDrag ({ ten.getFullPathName() }), "sound files only");
    cab.fileDragEnter ({ ten.getFullPathName() }, left, y);
    w.frames (20);
    test::check (cab.getDropSide() == 0 && cab.getNoteShown (0) > 0.95f && cab.getNote (0) == "cab 10" && cab.getNoteShown (1) < 0.05f, "over the left side: it shows");
    cab.fileDragMove ({ ten.getFullPathName() }, right, y);
    w.frames (30);
    test::check (cab.getDropSide() == 1 && cab.getNoteShown (1) > 0.95f && cab.getNoteShown (0) < 0.05f, "the hand goes on to the right one");
    cab.fileDragExit ({});
    w.frames (30);
    test::check (cab.getDropSide() == -1 && cab.getNoteShown (1) < 0.05f && ! w.p->hasImpulseResponse (1), "and away: nothing has happened");

    auto plays = [&w] (int side) { return test::get (*w.p, ids::mic (side, "on")) > 0.5f; };
    test::set (*w.p, ids::mic (1, "on"), 0.0f);
    cab.filesDropped ({ dir.getChildFile ("Read me.txt").getFullPathName(), ten.getFullPathName() }, right, y);
    test::check (name (1) == "cab 10" && ! w.p->hasImpulseResponse (0), "dropped on the right: " + name (1));
    // the side was off: it goes on with the file, in one step
    test::check (plays (1), "and heard: the side is on");
    undo();
    test::check (! w.p->hasImpulseResponse (1) && ! plays (1), "undo: no file, and the side is off again");
    w.p->undoManager.redo();
    test::check (name (1) == "cab 10" && plays (1), "redo: both again");
    // (a panel lies on the view, a drop there comes to the same place)
    const auto onPanel = cab.getLocalPoint (&cab.getPanel (0), cab.getPanel (0).getLocalBounds().getCentre());
    cab.filesDropped ({ apart.getFullPathName() }, onPanel.x, onPanel.y);
    test::check (name (0) == "Apart" && name (1) == "cab 10", "dropped on the left panel");

    // the files beside it, in the order of their numbers, each a step of its own; the broken one is passed over
    auto& panel = cab.getPanel (1);
    test::check (panel.fileBeside (-1) == two && panel.fileBeside (1) == broken, "its neighbours: " + panel.fileBeside (-1).getFileName() + ", " + panel.fileBeside (1).getFileName());
    panel.stepFile (1);
    w.frames (30);
    test::check (name (1) == "Cab 20" && cab.getNoteShown (1) < 0.05f, "on to the next that can be read: " + name (1));
    test::check (panel.fileBeside (1) == juce::File(), "the last one");
    test::set (*w.p, ids::mic (1, "on"), 0.0f);
    panel.stepFile (-1);
    test::check (name (1) == "cab 10" && ! plays (1), "a step along the files leaves a side off that is off");
    test::set (*w.p, ids::mic (1, "on"), 1.0f);
    panel.stepFile (1);
    panel.stepFile (1);
    test::check (name (1) == "Cab 20", "stays");
    undo();
    test::check (name (1) == "cab 10" && panel.fileBeside (-1) == two, "undo: the file before, and its own neighbours");
    auto& menu = *panel.getControl (ids::mic (1, "model"));
    const float mic = menu.getParameter().getValue();
    wheel (menu, 0.1f);
    w.frames (1);
    test::check (name (1) == "Cab 2" && juce::exactlyEqual (menu.getParameter().getValue(), mic), "the wheel over its name goes up the list: " + name (1));
    test::check (cab.getPanel (0).fileBeside (1) == juce::File() && cab.getPanel (0).getFolder() == other, "the other side has its own folder");
    // one turn of the wheel through several files is one undo step, and the next turn another
    dynamic_cast<ParameterControl&> (menu).finish();
    wheel (menu, -0.1f);
    wheel (menu, -0.1f);
    test::check (name (1) == "Cab 20", "two notches down the list: " + name (1));
    undo();
    test::check (name (1) == "Cab 2", "one undo takes back both: " + name (1));
    dynamic_cast<ParameterControl&> (menu).finish();
    wheel (menu, -0.1f);
    dynamic_cast<ParameterControl&> (menu).finish();
    wheel (menu, 0.1f);
    test::check (name (1) == "Cab 2", "one turn down, one up: " + name (1));
    undo();
    test::check (name (1) == "cab 10", "each is a step: " + name (1));
    undo();

    // what a screen reader reads is the file
    const auto handler = menu.createAccessibilityHandler();
    test::check (handler->getValueInterface()->getCurrentValueAsString() == "Cab 2", "read out by its name");

    // a broken file says so for a while and changes nothing
    cab.filesDropped ({ broken.getFullPathName() }, right, y);
    w.frames (30);
    test::check (name (1) == "Cab 2" && cab.getNoteShown (1) > 0.95f && cab.getNote (1).contains ("can't be read"), cab.getNote (1));
    w.frames (8 * 60);
    test::check (cab.getNoteShown (1) < 0.05f, "and is gone after a while");

    // a new window starts where the last file came from, a session with its own folders
    Window fresh (View::cab);
    test::check (fresh.cab().getPanel (0).getFolder() == dir, "a new window looks where the last file came from");
    juce::MemoryBlock state;
    w.p->getStateInformation (state);
    Window again (View::cab, [&state] (StGuitarProcessor& p) { p.setStateInformation (state.getData(), (int) state.getSize()); });
    test::check (again.cab().getPanel (1).fileBeside (1) == ten && again.cab().getPanel (0).getFolder() == other, "a session knows its files' neighbours");
    dir.deleteRecursively();
    test::check (again.cab().getPanel (1).fileBeside (1) == juce::File(), "and does without when they are gone");

    // a long name keeps its beginning and its end
    const auto cut = MicPanel::shortened ("Modern 4x12 Speaker A Dynamic 57 Cap Edge 2 cm Take 12", [] (const juce::String& t) { return t.length() <= 24; });
    test::check (cut.length() <= 24 && cut.startsWith ("Modern 4x1") && cut.endsWith ("Take 12"), cut);
});

static test::Suite pictures ("views: one that nobody looks at lets go of its pictures, and has them before it is seen again", []
{
    Window w (View::amp);
    auto& amp = w.amp();
    auto show = [&] { return w.e->createComponentSnapshot (w.e->getLocalBounds(), true, 2.0f); };
    (void) show();
    const auto bytes = [&amp] { return amp.getArt().imageBytes(); };
    const size_t had = bytes();
    w.e->getViewState().setView (View::effects);
    w.frames (10 * 60);
    test::check (had > 0 && bytes() == had, "10 s away: still there, " + juce::String ((double) had / 1048576.0, 1) + " MB");
    w.frames (12 * 60);
    test::check (bytes() == 0, "gone after 20 s");
    auto& notch = w.e->getBar().notch;
    const auto icon = juce::Point<float> (Notch::iconX ((int) View::amp) - Notch::originX, Notch::iconY - Notch::originY);
    notch.mouseMove (mouse (notch, icon));
    w.frames (2);
    test::check (bytes() == 0, "crossing its icon does nothing");
    w.frames (4);
    test::check (bytes() == had, "resting on it draws them");
    notch.mouseExit (mouse (notch, {}));
    w.frames (22 * 60);
    test::check (bytes() == 0, "not chosen: gone again");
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
    for (auto m : { AmpModel::reaper, AmpModel::chime, AmpModel::glass, AmpModel::brit, AmpModel::tight, AmpModel::chime })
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

    // the link button: off, the cab stays; on again, the amp's comes, as an undo step of its own
    auto& link = w.amp().getLink();
    auto press = [&]
    {
        click (link, link.getLocalBounds().getCentre().toFloat());
        w.frames (2);
        (void) p.apvts.copyState();
    };
    auto both = [&] (CabModel c) { return cab (0) == c && cab (1) == c; };
    ViewState view (p);
    test::check (view.cabLinked() && dynamic_cast<juce::TooltipClient&> (link).getTooltip().startsWith ("Linked"), "linked from the start");
    press();
    test::check (! view.cabLinked() && both (CabModel::chime2x12), "a click opens the link, the cab stays");
    pick (AmpModel::glass);
    test::check (both (CabModel::chime2x12) && p.readSettings().amp.model == AmpModel::glass, "not linked: another amp leaves the cab");
    pick (AmpModel::chime);
    test::check (! view.cabLinked(), "back on the cab's own amp: still not linked");
    pick (AmpModel::glass);
    press();
    test::check (view.cabLinked() && both (CabModel::glass2x12), "linked again: the amp's own cab comes");
    p.undoManager.undo();
    w.frames (2);
    test::check (both (CabModel::chime2x12) && p.readSettings().amp.model == AmpModel::glass, "which is one undo step");
    press();
    test::check (view.cabLinked() && both (CabModel::glass2x12), "and again");

    // a cab chosen by hand opens the link, so it stays
    test::set (p, ids::cab (1), (float) (int) CabModel::reaper4x12);
    w.frames (2);
    test::check (w.amp().getArt().isSplit() && ! view.cabLinked(), "another cab on one side: split, the link open");
    pick (AmpModel::chime);
    test::check (cab (0) == CabModel::glass2x12 && cab (1) == CabModel::reaper4x12, "a cab chosen by hand stays");
    press();
    pick (AmpModel::glass, juce::ModifierKeys::commandModifier);
    test::check (p.readSettings().amp.model == AmpModel::tight && both (CabModel::modern4x12), "Cmd-click: back to the first amp, with its cab");
    // automation and the host's own controls change the amp alone
    test::set (p, ids::ampModel, (float) (int) AmpModel::chime);
    w.frames (30);
    test::check (both (CabModel::modern4x12), "automating the amp leaves the cab alone");

    // it comes back with the session
    test::set (p, ids::ampModel, 0.0f);
    w.frames (2);
    press();
    juce::MemoryBlock state;
    p.getStateInformation (state);
    auto q = test::prepared();
    test::check (ViewState (*q).cabLinked(), "a new one is linked");
    q->setStateInformation (state.getData(), (int) state.getSize());
    test::check (! ViewState (*q).cabLinked(), "a session keeps the link as it was");
});

namespace
{
    juce::MouseEvent hover (juce::Component& c, juce::Point<float> at)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, at, now, 1, false);
    }
}

namespace
{
    /** A pointer that finds what it is on the way a real one does: through the window, by everyone's hitTest, again on every frame. */
    struct Pointer
    {
        Window& w;
        juce::Point<float> at;
        juce::Component::SafePointer<juce::Component> on {};
        void route (bool moved)
        {
            auto* now = w.e->getComponentAt (at);
            const bool changed = now != on.getComponent();
            if (changed)
            {
                if (on != nullptr) on->mouseExit (hover (*on, on->getLocalPoint (w.e, at)));
                on = now;
                if (on != nullptr) on->mouseEnter (hover (*on, on->getLocalPoint (w.e, at)));
            }
            if (on != nullptr && (moved || changed)) on->mouseMove (hover (*on, on->getLocalPoint (w.e, at)));
        }
        void frames (int n) { for (int i = 0; i < n; ++i) { w.frames (1); route (false); } }
        void to (juce::Point<float> p) { at = p; route (true); }
        /** There in small steps, a frame each; returns the least `watch` said on the way. */
        float glide (juce::Point<float> p, int steps, const std::function<float()>& watch)
        {
            const auto from = at;
            float least = 1.0e9f;
            for (int i = 1; i <= steps; ++i)
            {
                to (from + (p - from) * ((float) i / (float) steps));
                w.frames (1);
                least = juce::jmin (least, watch());
            }
            return least;
        }
        void press() { if (on != nullptr) on->mouseDown (mouse (*on, on->getLocalPoint (w.e, at))); }
    };
}

static test::Suite docks ("dock: opens under the pointer, stays while it is there, and picks", []
{
    for (auto v : { View::amp, View::cab })
    {
        Window w (v);
        auto& d = v == View::amp ? w.amp().getDock() : w.cab().getDock();
        const juce::String n = juce::String (viewName (v)) + ": ";
        auto inEditor = [&] (juce::Point<float> p) { return w.e->getLocalPoint (&d, p); };
        auto open = [&] { return d.getOpen(); };
        const auto rest = d.getStrip();
        const auto away = inEditor (rest.getCentre()) - juce::Point<float> (0.0f, 260.0f);
        w.e->setVisible (true);
        Pointer mouse { w, away };
        mouse.to (inEditor (rest.getCentre()));
        test::check (mouse.on == &d, n + "the pointer finds the dock, not something in it");
        mouse.to (away);
        test::check (d.getOpen() == 0.0f && rest.getHeight() < 36.0f && d.size() == (v == View::amp ? (int) AmpModel::count : (int) CabModel::count), n + "a slim strip at rest");
        test::check (! d.hitTest (4, d.getHeight() - 10) && ! d.hitTest (d.getWidth() / 2, 4), n + "what lies beside it and over it stays clickable");
        // it opens, and stays as long as the pointer is on it: resting on a picture, between two, sweeping over all of them
        mouse.to (inEditor (d.getPictureBounds (1).getCentre()));
        mouse.frames (40);
        test::check (d.getOpen() > 0.99f && d.getStrip().getHeight() > 2.0f * rest.getHeight() && d.getStrip().getWidth() > 1.5f * rest.getWidth(), n + "with the pointer on it, it opens");
        test::check (d.getLocalBounds().toFloat().expanded (0.5f).contains (d.getStrip()) && d.getStrip().contains (rest), n + "to all sides of where it was");
        for (int i = 0; i < d.size(); ++i)
        {
            mouse.to (inEditor (d.getPictureBounds (i).getCentre()));
            mouse.frames (150);
            test::check (d.getOpen() > 0.99f && mouse.on == &d, n + d.getItem (i).name + ": still open after resting on it");
        }
        std::vector<juce::Rectangle<float>> places;
        for (int i = 0; i < d.size(); ++i) places.push_back (d.getPictureBounds (i));
        const auto wide = d.getStrip();
        bool still = true;
        auto watch = [&]
        {
            for (int i = 0; i < d.size(); ++i) still = still && d.getPictureBounds (i) == places[(size_t) i];
            return d.getOpen();
        };
        float least = 1.0f;
        for (float y : { 4.0f, 0.5f * wide.getHeight(), wide.getHeight() - 3.0f })
        {
            least = juce::jmin (least, mouse.glide (inEditor ({ wide.getX() + 3.0f, wide.getY() + y }), 40, watch));
            least = juce::jmin (least, mouse.glide (inEditor ({ wide.getRight() - 3.0f, wide.getY() + y }), 60, watch));
        }
        test::check (least > 0.99f, n + "sweeping over all of it, it stays open (" + juce::String (least, 2) + ")");
        test::check (still, n + "and the pictures keep their size and place");
        // a click picks what is under the pointer
        for (int i : { 2, 3, 1, 0 })
        {
            mouse.to (inEditor (d.getPictureBounds (i).getCentre()));
            mouse.press();
            mouse.frames (30);
            const bool ok = v == View::amp ? (int) w.p->readSettings().amp.model == i : (int) w.p->readMic (0).cab == i && (int) w.p->readMic (1).cab == i;
            test::check (ok && d.getItem (i).chosen && d.getItem (i).mark.isEmpty() && ! d.getItem ((i + 1) % 4).chosen, n + d.getItem (i).name + " picked, and only that is lit");
            test::check (d.getOpen() > 0.99f, n + "a click leaves it open");
        }
        // leaving: it waits, a return in time keeps it, then it closes
        mouse.to (away);
        mouse.frames (30);
        test::check (d.getOpen() > 0.99f, n + "still open half a second after the pointer has gone");
        mouse.to (inEditor (d.getPictureBounds (2).getCentre()));
        mouse.frames (60);
        test::check (d.getOpen() > 0.99f, n + "back in time: as if nothing had been");
        mouse.to (away);
        mouse.frames (100);
        test::check (open() == 0.0f && d.getStrip() == rest, n + "gone for good: closed after a moment");
        // just outside the open strip still counts as on it
        mouse.to (inEditor (d.getPictureBounds (0).getCentre()));
        mouse.frames (40);
        mouse.to (inEditor (d.getStrip().getTopLeft() + juce::Point<float> (40.0f, -6.0f)));
        mouse.frames (120);
        test::check (d.getOpen() > 0.99f, n + "a little over its edge: still open");
        mouse.to (away);
        mouse.frames (100);
        // crossing it quickly leaves it closed; a quick click is for the picture it was aimed at, though that moves while it opens
        mouse.to (inEditor (d.getPictureBounds (3).getCentre()));
        mouse.frames (2);
        mouse.to (away);
        mouse.frames (10);
        test::check (d.getOpen() == 0.0f, n + "crossing it quickly doesn't open it");
        mouse.to (inEditor (d.getPictureBounds (3).getCentre()));
        mouse.frames (14);
        test::check (d.getOpen() > 0.3f && d.getOpen() < 1.0f, n + "opening");
        mouse.press();
        mouse.frames (2);
        test::check (d.getItem (3).chosen, n + "a click while it opens picks what the pointer came in on");
        // another view: closed when this one comes back
        mouse.frames (40);
        w.e->getViewState().setView (View::eq);
        mouse.to (away);
        mouse.frames (60);
        test::check (d.getOpen() == 0.0f, n + "closed with its view");
    }
});

static test::Suite cabDock ("cab view: the dock's cabs, for both sides or one", []
{
    Window w (View::cab);
    auto& p = *w.p;
    auto& cab = w.cab();
    auto& d = cab.getDock();
    auto playing = [&p] (int side) { return p.readMic (side).cab; };
    auto pick = [&] (CabModel c, juce::ModifierKeys mods = {})
    {
        auto& s = d.getSpot ((int) c);
        click (s, s.getLocalBounds().getCentre().toFloat(), mods);
        w.frames (2);
        (void) p.apvts.copyState();
    };
    pick (CabModel::glass2x12);
    test::check (playing (0) == CabModel::glass2x12 && playing (1) == CabModel::glass2x12 && ! cab.getArt().isSplit(), "a click: on both sides");
    p.undoManager.undo();
    test::check (playing (0) == CabModel::modern4x12 && playing (1) == CabModel::modern4x12, "one undo step");
    cab.chooseCab (CabModel::chime2x12, false, true);
    w.frames (2);
    test::check (playing (0) == CabModel::modern4x12 && playing (1) == CabModel::chime2x12 && cab.getArt().isSplit(), "right side only: the cab is split");
    test::check (d.getItem (0).mark == "L" && d.getItem (2).mark == "R" && d.getItem (0).chosen && d.getItem (2).chosen && ! d.getItem (3).chosen, "L and R mark which is where");
    juce::PopupMenu m;
    d.getSpot (2).extendContextMenu (m);
    test::check (m.getNumItems() >= 3, "the right-click menu has the sides");
    // the left side has the clicked cab already: still a step of its own
    (void) p.apvts.copyState();
    pick (CabModel::modern4x12);
    test::check (playing (1) == CabModel::modern4x12, "both the same again");
    p.undoManager.undo();
    test::check (playing (0) == CabModel::modern4x12 && playing (1) == CabModel::chime2x12, "and only that is undone");
    // impulse responses from files: one stays where the other side has a cab; asked for alone the cab replaces it
    loadTestImpulseResponse (p, 1);
    w.frames (2);
    test::check (d.getItem (0).mark == "L" && ! d.getItem (2).chosen, "a side with a file has no cab in the dock");
    pick (CabModel::reaper4x12);
    test::check (p.hasImpulseResponse (1) && playing (0) == CabModel::reaper4x12, "a click leaves the other side's file");
    cab.chooseCab (CabModel::glass2x12, false, true);
    w.frames (2);
    test::check (! p.hasImpulseResponse (1) && playing (1) == CabModel::glass2x12 && playing (0) == CabModel::reaper4x12, "right side only: the cab takes the file's place");
    (void) p.apvts.copyState();
    p.undoManager.undo();
    w.frames (2);
    test::check (p.hasImpulseResponse (1), "in one undo step");
    loadTestImpulseResponse (p, 0);
    pick (CabModel::chime2x12);
    test::check (! p.hasImpulseResponse (0) && ! p.hasImpulseResponse (1) && playing (0) == CabModel::chime2x12 && playing (1) == CabModel::chime2x12, "files on both sides: a click brings the cab");
    pick (CabModel::chime2x12, juce::ModifierKeys::commandModifier);
    test::check (playing (0) == CabModel::modern4x12 && playing (1) == CabModel::modern4x12, "Cmd-click: the first cab, on both");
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
        const auto from = cab.micOnScreen (0), to = cab.speakerOnScreen (0, s, pos, 200.0f);
        const auto down = h.getLocalPoint (&cab, from);
        h.mouseDown (mouse (h, down, {}, down));
        constexpr int steps = 100;
        for (int i = 1; i <= steps; ++i) h.mouseDrag (mouse (h, h.getLocalPoint (&cab, from + (to - from) * ((float) i / (float) steps)), {}, down, 1, true));
        h.mouseUp (mouse (h, h.getLocalPoint (&cab, to), {}, down, 1, true));
        w.frames (2);
    };
    for (auto c : { CabModel::chime2x12, CabModel::glass2x12, CabModel::brit4x12, CabModel::reaper4x12 })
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
    const auto at = cab.micOnScreen (0), there = cab.speakerOnScreen (0, 0, test::get (p, ids::mic (0, "pos")), cab.micAngle (0));
    test::check (at.getDistanceFrom (there) < 1.0f, "the column's other place: the mic is at its speaker");
    // two cabs: split, each half its own
    test::set (p, ids::cab (1), (float) (int) CabModel::glass2x12);
    w.frames (2);
    test::check (cab.getArt().isSplit() && cab.getPanel (0).getColour() == style::cabColour (CabModel::chime2x12) && cab.getPanel (1).getColour() == style::cabColour (CabModel::glass2x12), "two cabs: split, each side in its colour");
    const int builds = cab.getArt().bigBuilds();
    w.frames (60);
    test::check (cab.getArt().bigBuilds() == builds, "built once");
});

static test::Suite lowCabs ("cab view: a 2x12 has its speakers side by side and is about half as tall", []
{
    Window w (View::cab);
    auto& p = *w.p;
    auto& cab = w.cab();
    auto put = [&] (CabModel l, CabModel r)
    {
        test::set (p, ids::cab (0), (float) (int) l);
        test::set (p, ids::cab (1), (float) (int) r);
        w.frames (2);
    };
    // how far the foot of what is clicked is from where the head stands
    auto headOff = [&] { return (float) (cab.getHead().getBottom() + cab.getY()) - cab.getArt().geometry().hb * art::kMockupUnit; };
    put (CabModel::modern4x12, CabModel::modern4x12);
    const auto tall = cab.getArt().cabGeometry (0);
    const auto headTall = cab.getHead().getBounds();
    const float off = headOff();
    for (auto c : { CabModel::chime2x12, CabModel::glass2x12 })
    {
        const juce::String name (cabName (c));
        put (c, c);
        const auto low = cab.getArt().cabGeometry (0);
        const auto& s = low.speakers;
        test::check (juce::approximatelyEqual (s[0].y, s[1].y) && s[0] == s[2] && s[1] == s[3] && s[1].x - s[0].x > 2.0f * low.rim(), name + ": two speakers next to each other");
        test::check (juce::approximatelyEqual (low.cw, tall.cw) && juce::approximatelyEqual (low.speakerRadius, tall.speakerRadius) && juce::approximatelyEqual (low.floor, tall.floor), "as wide, the same speakers, on the same floor");
        test::check (low.ch > 0.5f * tall.ch && low.ch < 0.6f * tall.ch, "about half as tall: " + juce::String (low.ch / tall.ch, 2));
        for (auto q : s) test::check (juce::Rectangle<float> (low.gx, low.gyc, low.gw, low.ghh).contains (juce::Rectangle<float> (2.0f * low.rim(), 2.0f * low.rim()).withCentre (q)), "inside the grille");
        test::check (cab.getHead().getY() > headTall.getY() + 100 && std::abs (headOff() - off) < 1.5f, "the head stands on it, and is clicked there");
        for (int side : { 0, 1 })
        {
            const auto at = cab.getMicHandle (side).getBounds().toFloat();
            test::check (at.expanded (2.0f).contains (cab.micOnScreen (side)), "the mic can be taken where it is drawn");
        }
    }
    // next to a 4x12 it stands on its side, whichever side that is: as tall, both speakers on its half, a mic on either
    for (auto c : { CabModel::chime2x12, CabModel::glass2x12 })
        for (int side : { 0, 1 })
        {
            const juce::String name = juce::String (cabName (c)) + (side == 0 ? " on the left: " : " on the right: ");
            put (side == 0 ? c : CabModel::reaper4x12, side == 0 ? CabModel::reaper4x12 : c);
            const auto& a = cab.getArt();
            const auto up = a.cabGeometry (side), other = a.cabGeometry (1 - side);
            test::check (a.isSplit() && up.isUpright() && ! other.isUpright() && juce::approximatelyEqual (up.ch, other.ch) && juce::approximatelyEqual (up.floor, other.floor), name + "on its side, as tall as the 4x12");
            test::check (cab.getHead().getBounds() == headTall, "the head stands where it does on a 4x12");
            const float way = side == 0 ? -1.0f : 1.0f;
            test::check (juce::approximatelyEqual (up.speakers[0].x, up.speakers[3].x) && up.speakers[3].y - up.speakers[0].y > 2.0f * up.rim()
                         && way * (up.speakers[0].x - up.cx) > up.rim() + 5.0f, "its speakers one over the other, clear of the middle");
            test::check (std::abs ((side == 0 ? up.cx0 : up.cx0 + up.cw) - (side == 0 ? other.cx0 : other.cx0 + other.cw)) < 0.01f, "its outside where the 4x12's would be");
            auto& h = cab.getMicHandle (side);
            for (int place = 0; place < limits::numSpeakers; ++place)
            {
                if (! cabHasSpeaker (c, place)) continue;
                const auto from = cab.micOnScreen (side), to = cab.speakerOnScreen (side, place, 0.3f, 200.0f), down = h.getLocalPoint (&cab, from);
                h.mouseDown (mouse (h, down, {}, down));
                for (int i = 1; i <= 100; ++i) h.mouseDrag (mouse (h, h.getLocalPoint (&cab, from + (to - from) * ((float) i / 100.0f)), {}, down, 1, true));
                h.mouseUp (mouse (h, h.getLocalPoint (&cab, to), {}, down, 1, true));
                w.frames (2);
                test::check (juce::roundToInt (test::get (p, ids::mic (side, "speaker"))) == place && cab.micOnScreen (side).getDistanceFrom (to) < 1.0f, "a mic dragged to its place " + juce::String (place));
            }
        }
    // the Amp view's head doesn't move with the cab
    Window v (View::amp);
    auto& amp = v.amp();
    const float stands = amp.getArt().geometry().hb, top = amp.getArt().cabGeometry (0).cy0;
    const int builds = amp.getArt().bigBuilds();
    for (int side : { 0, 1 }) test::set (*v.p, ids::cab (side), (float) (int) CabModel::glass2x12);
    v.frames (2);
    const auto& low = amp.getArt().cabGeometry (0);
    test::check (amp.getArt().bigBuilds() == builds + 1 && std::abs (amp.getArt().geometry().hb - stands) < 0.01f && std::abs (low.cy0 - top) < 0.01f
                 && juce::approximatelyEqual (low.speakers[0].y, low.speakers[1].y), "the Amp view: only the cab is drawn again, its top where it was");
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

static test::Suite moving ("amp and cab views: the lines on the heads move a little while the amp plays, and rest in silence", []
{
    for (int m = 0; m < (int) AmpModel::count; ++m)
    {
        const juce::String name (ampName ((AmpModel) m));
        Window w (View::amp, [m] (StGuitarProcessor& p) { test::set (p, ids::ampModel, (float) m); });
        const auto& art = w.amp().getArt();
        const auto where = art.flowArea();
        auto look = [&] { return w.amp().createComponentSnapshot (where, true, 2.0f); };
        auto unlike = [] (const juce::Image& a, const juce::Image& b)
        {
            int n = 0;
            for (int y = 0; y < a.getHeight(); ++y)
                for (int x = 0; x < a.getWidth(); ++x) n += std::abs (a.getPixelAt (x, y).getBrightness() - b.getPixelAt (x, y).getBrightness()) > 0.04f ? 1 : 0;
            return 100.0f * (float) n / (float) (a.getWidth() * a.getHeight());
        };
        const int big = art.bigBuilds();
        const auto before = look();
        w.frames (3);
        const auto soon = look();
        w.frames (120);
        const auto later = look();
        const float little = unlike (before, soon), more = unlike (before, later);
        test::check (more > 1.0f && little < 0.35f * more, name + ": the lines have moved after 2 s (" + juce::String (more, 1) + " % of the front), hardly within 50 ms (" + juce::String (little, 2) + " %)");
        test::check (art.bigBuilds() == big, name + ": nothing was built again for it");

        juce::Image screen (juce::Image::ARGB, w.e->getWidth() * 2, w.e->getHeight() * 2, true);
        const auto [drew, part] = test::watch (*w.e, screen, 60, [] (int) {});
        test::check (drew >= 25 && drew <= 35 && part < 0.3f, name + ": at a steady level " + juce::String (drew) + " of 60 frames draw, " + juce::String (100.0f * part, 0) + " % of the window each");
        // the glow changes on every frame, the movement on every second one: between them the picture is shown as it is
        int bends = 0;
        for (int i = 0; i < 60; ++i)
        {
            const double at = art.getDrift().getTime();
            w.p->getEngine().levelOverride.store (0.4f + 0.3f * std::sin ((float) i * 0.4f));
            w.frames (1);
            bends += juce::exactlyEqual (art.getDrift().getTime(), at) ? 0 : 1;
        }
        test::check (bends >= 25 && bends <= 35, name + ": while the level changes on all of 60 frames, the lines move on " + juce::String (bends));
        w.p->getEngine().levelOverride.store (0.0f);
        const double t = art.getDrift().getTime();
        w.frames (4 * 60);
        const double glided = art.getDrift().getTime() - t;
        const auto still = look();
        test::check (glided > 0.1 && glided < 2.0, name + ": in silence they glide to a stop (" + juce::String (glided, 2) + " s)");
        test::check (test::watch (*w.e, screen, 60, [] (int) {}).first == 0 && juce::exactlyEqual (unlike (still, look()), 0.0f), name + ": and then nothing is drawn");
    }
    // the head on the Cab view moves, too
    Window w (View::cab);
    const double t = w.cab().getArt().getDrift().getTime();
    w.frames (60);
    test::check (w.cab().getArt().getDrift().getTime() - t > 0.9, "on the Cab view as well");
});

static test::Suite frameTime ("amp and cab views: a frame of the window at 2x under 10 ms", []
{
    for (const auto& shown : { std::pair { View::eq, AmpModel::tight }, std::pair { View::amp, AmpModel::tight }, std::pair { View::amp, AmpModel::reaper }, std::pair { View::cab, AmpModel::tight }, std::pair { View::cab, AmpModel::reaper },
                              std::pair { View::amp, AmpModel::chime }, std::pair { View::amp, AmpModel::glass }, std::pair { View::cab, AmpModel::glass },
                              std::pair { View::amp, AmpModel::brit }, std::pair { View::cab, AmpModel::brit } })
    {
        const auto v = shown.first;                     // (not auto [v, model]: clang 15, which builds for Linux, takes no such name into a lambda)
        const auto model = shown.second;
        Window w (v);
        test::set (*w.p, ids::ampModel, (float) (int) model);
        test::set (*w.p, ids::cab (0), (float) (int) matchingCab (model));
        test::set (*w.p, ids::cab (1), (float) (int) (model == AmpModel::chime ? CabModel::reaper4x12 : matchingCab (model)));   // (a split one, too)
        w.frames (30);
        (void) w.e->createComponentSnapshot (w.e->getLocalBounds(), true, 2.0f);       // the first paint renders the art
        juce::Image picture (juce::Image::ARGB, 2 * w.e->getWidth(), 2 * w.e->getHeight(), true);
        constexpr int n = 40;
        test::frameTime (juce::String (viewName (v)) + " view, " + ampName (model) + ", whole window at 2x", 10.0, n, [&] (int i)
        {
            w.p->getEngine().levelOverride.store (0.4f + 0.3f * std::sin ((float) i * 0.4f));
            if (v == View::amp || v == View::cab)                         // the pointer sweeps along the dock
            {
                auto& d = v == View::amp ? w.amp().getDock() : w.cab().getDock();
                d.mouseMove (hover (d, d.getStrip().getRelativePoint (0.05f + 0.9f * (float) i / (float) n, 0.6f)));
            }
            w.e->stepFrame (1.0 / 60.0);
            const double t0 = test::threadMs();
            juce::Graphics g (picture);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            w.e->paintEntireComponent (g, true);
            return test::threadMs() - t0;
        });
    }
});

