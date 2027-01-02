#include "Harness.h"
#include <st_shell/testing/st_gestures.h>
#include <st_shell/testing/st_window.h>
#include <ui/CabView.h>
#include <ui/EqView.h>

using namespace stg;
using test::check;

// The wheel as the system sends it, through the window and with the mouse at rest: what it turns may move away from under the
// pointer, or something else may come there, and every notch still reaches what the first one did.
namespace
{
    using Mods = juce::ModifierKeys;

    struct Window
    {
        std::unique_ptr<StGuitarProcessor> p = test::prepared();
        st::testing::Window screen { StGuitarEditor::designWidth, StGuitarEditor::designHeight };
        StGuitarEditor* ed = nullptr;

        explicit Window (View v)
        {
            test::pictureEq (*p);
            test::showView (*p, v);
            p->applyPendingChanges();
            screen.addAndMakeVisible (ed = dynamic_cast<StGuitarEditor*> (p->createEditor()));
            ed->driveFramesManually();
            ed->showViewNow (v);
            frames (60);
        }
        void frame() { st::pumpMessages (0.001); ed->stepFrame (1.0 / 60.0); }
        void frames (int n) { for (int i = 0; i < n; ++i) frame(); }
        template <typename V> V& view (View v) { return dynamic_cast<V&> (ed->getViewComponent (v)); }
        float get (const juce::String& id) { return test::get (*p, id); }
        void turn (juce::Component& c, juce::Point<float> at, int notches, int mods = 0, float up = 0.25f) { st::testing::turnWheel (c, at, notches, [this] { frame(); }, mods, up); }
        /** The turn before is over. */
        void pause() { st::pumpMessages (0.0); juce::Thread::sleep (st::WheelTurn::pauseMs + 20); frames (60); }
    };
    bool near (float a, float b, float by) { return std::abs (a - b) <= by; }
}

static test::Suite everyControl ("wheel: every control keeps it while the mouse rests", []
{
    for (auto v : { View::pedals, View::amp, View::cab, View::eq, View::effects })
        for (int mods : { 0, (int) Mods::shiftModifier })
        {
            Window w (v);
            const int n = st::testing::checkWheel (*w.p, *w.ed, [&] { w.frame(); }, [&] (bool ok, const juce::String& what) { check (ok, juce::String (viewName (v)) + ", " + what); }, mods);
            check (n > 5, juce::String (viewName (v)) + ": " + juce::String (n) + " controls take it");
        }
});

static test::Suite bands ("wheel: a band of the EQ keeps it while the mouse rests", []
{
    Window w (View::eq);
    auto& v = w.view<EqView> (View::eq);
    w.ed->getViewState().setEqBand (1);
    auto set = [&] (int b, const char* s, float x) { test::set (*w.p, ids::band (b, s), x); };
    auto get = [&] (int b, const char* s) { return w.get (ids::band (b, s)); };
    set (1, "gain", 0.0f);
    for (auto [shape, mods, suffix, to] : { std::tuple<Shape, int, const char*, float> { Shape::bell, 0, "q", std::pow (300.0f, 0.3f) }, { Shape::bell, Mods::commandModifier, "gain", 12.0f },
                                            { Shape::bell, Mods::commandModifier | Mods::shiftModifier, "gain", 3.0f }, { Shape::bell, Mods::altModifier, "dyn_range", 12.0f },
                                            { Shape::lowCut, Mods::shiftModifier, "q", std::pow (300.0f, 0.075f) }, { Shape::lowCut, 0, "slope", (float) (slopeNames.size() - 1) } })
    {
        for (auto [s, x] : { std::pair ("shape", (float) shape), { "gain", 0.0f }, { "q", 1.0f }, { "slope", 1.0f }, { "dyn_range", 0.0f }, { "dyn_on", 0.0f } }) set (3, s, x);
        w.pause();
        const auto other = w.p->readBand (1);
        w.turn (v, v.handle (3), 60, mods);
        const auto now = w.p->readBand (1);
        check (near (get (3, suffix), to, 0.02f) && near (other.gain, now.gain, 0.0f) && near (other.q, now.q, 0.0f) && near (other.dynRange, now.dynRange, 0.0f),
               "60 notches, " + juce::String (suffix) + ": " + juce::String (get (3, suffix)) + " of " + juce::String (to) + ", and none for the chosen band");
    }
    set (3, "shape", (float) Shape::bell);
    w.pause();
    w.turn (v, v.handle (3), 30, Mods::commandModifier);
    const float gain = get (3, "gain");
    w.turn (v, v.handle (4), 1, Mods::commandModifier);
    check (near (gain, 6.0f, 0.02f) && near (get (3, "gain"), gain, 0.001f) && near (get (1, "gain"), 0.0f, 0.001f), "over another handle, at once: that one");
});

static test::Suite arch ("wheel: the panel of the EQ stays under the pointer that turns or drags its frequency", []
{
    Window w (View::eq);
    auto& panel = w.view<EqView> (View::eq).getPanel();
    const auto hz = ids::band (3, "freq"), q = ids::band (3, "q");
    w.ed->getViewState().setEqBand (3);
    test::set (*w.p, hz, 400.0f);
    w.frames (90);
    const auto middle = panel.arc->getLocalBounds().toFloat().getCentre().translated (0.0f, 10.0f);
    const auto place = w.ed->getLocalPoint (panel.arc.get(), middle);
    const float was = w.get (q), at = panel.getMiddle();
    w.turn (*panel.arc, middle, 60);
    check (near (w.get (hz), 400.0f * std::pow (1000.0f, 0.3f), 15.0f) && near (w.get (q), was, 0.0f), "60 notches over the frequency: " + juce::String (w.get (hz)) + " Hz, and Q stays");
    check (near (panel.getMiddle(), at, 0.1f), "the panel stays: " + juce::String (panel.getMiddle() - at));

    // dragged by what the system sends: a tape under the pointer
    test::set (*w.p, hz, 400.0f);
    w.pause();
    auto send = [&] (juce::Point<float> p, int mods) { w.screen.getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, p, Mods (mods), 0.0f, 0.0f, juce::Time::currentTimeMillis()); w.frame(); };
    send (place, 0);
    send (place, Mods::leftButtonModifier);
    for (int i = 1; i <= 20; ++i) send (place.translated (EqArc::perOctave * art::kMockupUnit * (float) i / 20.0f, 0.0f), Mods::leftButtonModifier);
    check (near (w.get (hz), 200.0f, 4.0f), "dragged an octave along: " + juce::String (w.get (hz)) + " Hz");
    send (place, 0);
    send ({ 5.0f, 5.0f }, 0);
    w.frames (90);
    check (std::abs (panel.getMiddle() - at) > 5.0f, "and then it goes to its band");
});

static test::Suite mics ("wheel: a mic on the cab keeps it while the mouse rests", []
{
    Window w (View::cab);
    auto& cab = w.view<CabView> (View::cab);
    for (int side = 0; side < 2; ++side)
        for (int mods : { 0, (int) Mods::shiftModifier })
        {
            const auto pos = ids::mic (side, "pos");
            const float other = w.get (ids::mic (1 - side, "pos")), by = 60.0f * st::feel::wheelStep * (mods != 0 ? st::feel::wheelFine : 1.0f);
            test::set (*w.p, pos, 0.2f);
            w.pause();
            w.p->apvts.copyState();
            w.p->undoManager.clearUndoHistory();
            auto& h = cab.getMicHandle (side);
            const auto at = h.getLocalPoint (&cab, cab.micOnScreen (side));
            const auto place = cab.getLocalPoint (&h, at);
            w.turn (h, at, 60, mods);
            check (near (w.get (pos), 0.2f + by, 0.003f) && near (w.get (ids::mic (1 - side, "pos")), other, 0.0f), "60 notches: " + juce::String (w.get (pos)) + " of " + juce::String (0.2f + by));
            check (mods != 0 || cab.getComponentAt (place) == &h, "the place still belongs to it");
            w.turn (cab, place.translated (0.0f, 12.0f), 1);
            w.pause();
            w.p->apvts.copyState();
            check (w.p->undoManager.getUndoDescriptions().size() == 1, "one step: " + w.p->undoManager.getUndoDescriptions().joinIntoString (", "));
            if (mods == 0) check (cab.getComponentAt (place) != &h, "and after a moment the place is free again");
        }
    // from one mic to the other
    auto& left = cab.getMicHandle (0);
    auto& right = cab.getMicHandle (1);
    const auto l = ids::mic (0, "pos"), r = ids::mic (1, "pos");
    for (auto& id : { l, r }) test::set (*w.p, id, 0.2f);
    w.pause();
    w.turn (left, left.getLocalPoint (&cab, cab.micOnScreen (0)), 50);
    w.turn (right, right.getLocalPoint (&cab, cab.micOnScreen (1)), 1);
    check (near (w.get (l), 0.45f, 0.003f) && near (w.get (r), 0.205f, 0.001f), "over the other mic, at once: that one: " + juce::String (w.get (l)) + ", " + juce::String (w.get (r)));
});

static test::Suite gateLine ("wheel: the gate's line keeps it while the mouse rests", []
{
    Window w (View::amp);
    w.ed->getGatePanel().setOpen (true);
    w.frames (60);
    auto& levels = w.ed->getGatePanel().getLevels();
    for (int mods : { 0, (int) Mods::shiftModifier })          // (with Shift its smallest step, 0.1 dB)
    {
        test::set (*w.p, ids::gateThreshold, -62.0f);
        w.pause();
        const auto line = levels.handleBounds().getCentre();
        w.turn (levels, line, 60, mods);
        check (near (w.get (ids::gateThreshold), mods != 0 ? -56.0f : -50.0f, 0.05f), "60 notches: " + juce::String (w.get (ids::gateThreshold)));
        w.turn (levels, line.translated (0.0f, 60.0f), 3, mods);
        check (near (w.get (ids::gateThreshold), mods != 0 ? -56.0f : -50.0f, 0.05f), "beside it nothing turns");
    }
});
