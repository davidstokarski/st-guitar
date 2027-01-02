#include "Harness.h"
#include <ui/EqView.h>
#include <st_shell/testing/st_gestures.h>
#if JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

using namespace stg;
using test::check;

namespace
{
    /** The window on the EQ, its frames advanced by hand. */
    struct Window
    {
        std::unique_ptr<StGuitarProcessor> p;
        std::unique_ptr<StGuitarEditor> ed;

        explicit Window (const std::function<void (StGuitarProcessor&)>& setup = {}, float scale = 1.0f)
        {
            p = test::prepared();
            test::pictureEq (*p);
            test::showView (*p, View::eq);
            if (setup) setup (*p);
            p->applyPendingChanges();
            ed.reset (dynamic_cast<StGuitarEditor*> (p->createEditor()));
            ed->setSize (juce::roundToInt ((float) StGuitarEditor::designWidth * scale), juce::roundToInt ((float) StGuitarEditor::designHeight * scale));
            ed->driveFramesManually();
            ed->showViewNow (View::eq);
            view().shown (true);
            frames (3);
        }
        ~Window() { ed.reset(); }

        EqView& view() { return dynamic_cast<EqView&> (ed->getViewComponent (View::eq)); }
        EqPanel& panel() { return view().getPanel(); }
        void frames (int n) { for (int i = 0; i < n; ++i) ed->stepFrame (1.0 / 60.0); }
        void play (int n) { for (int i = 0; i < n; ++i) { test::runGuitar (*p, 2); ed->stepFrame (1.0 / 60.0); } }
        /** One frame painted as the screen would (2x). */
        void paint()
        {
            juce::Image image (juce::Image::ARGB, ed->getWidth() * 2, ed->getHeight() * 2, true);
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            ed->paintEntireComponent (g, false);
        }
        float band (int b, const char* suffix) { return test::get (*p, ids::band (b, suffix)); }
    };

   #if JUCE_MAC
    /** The system's menus are read instead of opened: the titles of their entries. */
    juce::StringArray menuTitles;
    template <typename R, typename... A> R send (id o, const char* s, A... a) { return reinterpret_cast<R (*) (id, SEL, A...)> (objc_msgSend) (o, sel_registerName (s), a...); }
    BOOL popUp (id menu, SEL, id, CGPoint, id)
    {
        for (long i = 0; i < send<long> (menu, "numberOfItems"); ++i)
            menuTitles.add (juce::String::fromUTF8 (send<const char*> (send<id> (send<id> (menu, "itemAtIndex:", i), "title"), "UTF8String")));
        return YES;
    }
    void catchMenus()
    {
        if (Method m = class_getInstanceMethod ((Class) objc_getClass ("NSMenu"), sel_registerName ("popUpMenuPositioningItem:atLocation:inView:")))
            method_setImplementation (m, reinterpret_cast<IMP> (&popUp));
    }
   #endif

    bool near (float a, float b, float tolerance) { return std::abs (a - b) <= tolerance; }

    void drag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, int mods = 0, int steps = 6)
    {
        c.mouseDown (st::testing::mouseEvent (c, from, 1, mods));
        for (int i = 1; i <= steps; ++i) c.mouseDrag (st::testing::mouseEvent (c, from + (to - from) * ((float) i / (float) steps), 1, mods));
        c.mouseUp (st::testing::mouseEvent (c, to, 1, mods));
    }

    void setBand (StGuitarProcessor& p, int b, const char* suffix, float v) { test::set (p, ids::band (b, suffix), v); }

    /** The text field opened last on a control (a finished one goes only when the message loop runs). */
    juce::TextEditor* newestField (juce::Component& c)
    {
        juce::TextEditor* found = nullptr;
        for (auto* child : c.getChildren())
            if (auto* ed = dynamic_cast<juce::TextEditor*> (child)) found = ed;
        return found;
    }

    /** As the picture draws it: cuts of 24 dB / octave, the chosen band 20 % deep. */
    void asPictured (StGuitarProcessor& p)
    {
        test::pictureEq (p);
        setBand (p, 0, "slope", 3.0f);
        setBand (p, 5, "slope", 3.0f);
        setBand (p, 3, "depth", 20.0f);
    }
}

//==============================================================================
static test::Suite sum ("eq view: the line is what the EQ does", []
{
    Window w ([] (StGuitarProcessor& p) { setBand (p, 4, "place", (float) (int) Placement::stereo); });
    auto& v = w.view();
    const auto s = w.p->readSettings();
    const double rate = w.p->getSampleRateOrDefault();
    float worst = 0.0f, at = 0.0f;
    for (float f = 25.0f; f < 19000.0f; f *= 1.05f)
    {
        float wanted = 0.0f;
        for (const auto& b : s.eq.bands) if (b.isActive()) wanted += Eq::bandDb (b, 0.0f, rate, f);
        if (const float e = std::abs (v.curveDb (f) - wanted); e > worst) { worst = e; at = f; }
    }
    check (worst < 0.05f, "the bright line is the sum of the bands, worst " + juce::String (worst, 3) + " dB at " + juce::String (at, 0) + " Hz");

    for (int b = 0; b < 6; ++b)
    {
        const auto band = w.p->readBand (b);
        check (near (v.bandCurveDb (b, band.freq), Eq::bandDb (band, 0.0f, rate, band.freq), 0.02f), "band " + juce::String (b + 1) + "'s own curve");
        const auto h = v.handle (b);
        const float lineY = v.yForDb (v.curveDb (band.freq));
        check (near (h.x, v.xForHz (band.freq), 0.5f), "handle " + juce::String (b + 1) + " at its frequency");
        // on the line, unless that runs under the panel or the floor
        check (near (h.y, lineY, 0.5f) || h.y < lineY, "handle " + juce::String (b + 1) + " on the line: " + juce::String (h.y) + " / " + juce::String (lineY));
    }

    // a band turned off leaves the line, and comes back
    setBand (*w.p, 1, "on", 0.0f);
    w.frames (40);
    check (std::abs (v.bandCurveDb (1, 155.0f)) < 0.01f && v.handle (1).y < v.displayArea().getBottom(), "a band off is not in the line, its handle stays");
    setBand (*w.p, 1, "on", 1.0f);
    w.frames (40);
    check (v.bandCurveDb (1, 155.0f) > 1.7f, "and comes back");

    // the range of the display
    const float y6 = v.yForDb (6.0f);
    v.setRange (6.0f);
    check (near (v.yForDb (6.0f), v.yForDb (0.0f) - (v.yForDb (0.0f) - y6) * 2.0f, 0.01f), "6 dB range: twice as tall");
    check ((float) (double) w.p->uiState.getProperty ("eqRange") == 6.0f, "kept in uiState");
    v.setRange (12.0f);
});

static test::Suite scale ("eq view: the scale keeps clear of the box with its range", []
{
    Window w;
    auto& v = w.view();
    for (float range : { 3.0f, 6.0f, 12.0f, 24.0f })
    {
        v.setRange (range);
        w.frames (20);
        // round the lower right corner of the box, where the uppermost number would come
        const auto box = v.rangeBoxArea();
        const auto picture = v.createComponentSnapshot (v.getLocalBounds(), true, 2.0f);
        const auto corner = juce::Rectangle<float>::leftTopRightBottom (box.getRight() + 1.5f, box.getY(), v.displayArea().getRight() - 7.0f, box.getBottom() + 3.0f);
        float most = 0.0f;
        for (int y = juce::roundToInt (2.0f * corner.getY()); y < juce::roundToInt (2.0f * corner.getBottom()); ++y)
            for (int x = juce::roundToInt (2.0f * corner.getX()); x < juce::roundToInt (2.0f * corner.getRight()); ++x) most = juce::jmax (most, picture.getPixelAt (x, y).getBrightness());
        check (most < 0.2f, juce::String (range) + " dB: nothing runs into the box (" + juce::String (most, 2) + ")");
    }
});

//==============================================================================
static test::Suite dynamics ("eq view: the dynamics as the engine does them", []
{
    // band 4 pulled down by the guitar's level: the line follows what the engine does
    Window w ([] (StGuitarProcessor& p)
    {
        setBand (p, 3, "dyn_on", 1.0f);
        setBand (p, 3, "dyn_range", -9.0f);
        setBand (p, 3, "dyn_auto", 0.0f);
        setBand (p, 3, "dyn_thresh", -60.0f);
    });
    auto& v = w.view();
    w.play (120);
    const auto band = w.p->readBand (3);
    const double rate = w.p->getSampleRateOrDefault();
    const float live = w.p->getEngine().eq.dynamicDb (3);
    check (live < -0.5f && live >= -9.01f, "the engine moves the band: " + juce::String (live, 2) + " dB");
    // the view eases towards it: compare with what it has eased to, then let it settle
    w.frames (30);
    const float now = w.p->getEngine().eq.dynamicDb (3);
    const float drawn = v.bandCurveDb (3, band.freq), still = Eq::bandDb (band, 0.0f, rate, band.freq);
    check (drawn < still - 0.4f, "the band is drawn where the dynamics take it: " + juce::String (drawn, 2) + " dB, still " + juce::String (still, 2));
    check (near (drawn, Eq::bandDb (band, now, rate, band.freq), 1.5f), "close to what the engine does now: " + juce::String (Eq::bandDb (band, now, rate, band.freq), 2));
    // the handle sits on the moving line, the range's end is marked below it
    // (on the line, or held above the band's panel when the line runs behind it)
    const float lineY = v.yForDb (v.curveDb (band.freq));
    check (near (v.handle (3).y, lineY, 0.5f) || (v.handle (3).y < lineY && v.handle (3).y < v.getPanel().bodyInView().getY()),
           "the handle rides the line: " + juce::String (v.handle (3).y, 1) + " / " + juce::String (lineY, 1));
    check (v.rangeMarker().y > v.handle (3).y, "the end of the range (the chosen band's) is below the handle");

    // silence: the band goes back
    juce::AudioBuffer<float> quiet (2, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 200; ++i)
    {
        quiet.clear();
        w.p->processBlock (quiet, midi);
        if (i % 4 == 0) w.frames (1);
    }
    w.frames (60);
    check (std::abs (v.bandCurveDb (3, band.freq) - still) < 0.3f, "in silence it comes back: " + juce::String (v.bandCurveDb (3, band.freq), 2));
});

//==============================================================================
static test::Suite handles ("eq view: dragging a handle", []
{
    Window w;
    auto& v = w.view();
    const int b = 3;
    const auto before = w.p->readBand (b);
    const auto h = v.handle (b);
    const float dx = v.xForHz (before.freq * 2.0f) - v.xForHz (before.freq), dy = v.yForDb (3.0f) - v.yForDb (0.0f);
    drag (v, h, h + juce::Point<float> (dx, dy));
    w.frames (2);
    check (near (w.band (b, "freq"), before.freq * 2.0f, before.freq * 0.02f), "an octave right doubles the frequency: " + juce::String (w.band (b, "freq")));
    check (near (w.band (b, "gain"), before.gain + 3.0f, 0.06f), "3 dB up adds 3 dB: " + juce::String (w.band (b, "gain")));
    check (v.getView() == View::eq && w.ed->getViewState().eqBand() == b, "the dragged band is the chosen one");

    w.p->undoManager.undo();
    w.frames (2);
    check (near (w.band (b, "freq"), before.freq, 1.0f) && near (w.band (b, "gain"), before.gain, 0.01f), "one undo step takes it back");

    // Shift: fine
    const auto h2 = v.handle (b);
    drag (v, h2, h2 + juce::Point<float> (0.0f, dy), juce::ModifierKeys::shiftModifier);
    check (near (w.band (b, "gain"), before.gain + 3.0f * st::feel::fine, 0.05f), "Shift moves it finely: " + juce::String (w.band (b, "gain")));
    w.p->undoManager.undo();

    // Alt: along one axis
    const auto h3 = v.handle (b);
    drag (v, h3, h3 + juce::Point<float> (dx, dy * 0.2f), juce::ModifierKeys::altModifier);
    check (near (w.band (b, "gain"), before.gain, 0.01f) && w.band (b, "freq") > before.freq * 1.5f, "Alt keeps to the axis it starts on");
    check (w.band (b, "on") > 0.5f, "a drag with Alt doesn't turn it off");
    w.p->undoManager.undo();
    w.frames (2);

    // Cmd-click: no gain
    st::testing::click (v, v.handle (b), juce::ModifierKeys::commandModifier);
    check (near (w.band (b, "gain"), 0.0f, 0.01f), "Cmd-click takes its gain away");
    w.p->undoManager.undo();
    w.frames (2);

    // Shift + Cmd-click: the gain turned over, one step; a cut has none
    constexpr int over = juce::ModifierKeys::shiftModifier | juce::ModifierKeys::commandModifier;
    const float g0 = w.band (b, "gain"), cutQ = w.band (0, "q");
    w.p->apvts.copyState();
    w.p->undoManager.clearUndoHistory();
    st::testing::click (v, v.handle (b), over);
    w.frames (2);
    check (std::abs (g0) > 0.5f && near (w.band (b, "gain"), -g0, 0.01f) && w.ed->getViewState().eqBand() == b, "Shift + Cmd-click turns its gain over: " + juce::String (w.band (b, "gain")));
    w.p->undoManager.undo();
    w.frames (2);
    check (near (w.band (b, "gain"), g0, 0.01f) && ! w.p->undoManager.canUndo(), "as one undo step");
    w.p->undoManager.clearUndoHistory();
    st::testing::click (v, v.handle (0), over);
    check (near (w.band (0, "q"), cutQ, 0.001f) && ! w.p->undoManager.canUndo(), "on a cut it changes nothing");
    w.frames (2);

    // Alt-click: off and on
    st::testing::click (v, v.handle (b), juce::ModifierKeys::altModifier);
    check (w.band (b, "on") < 0.5f, "Alt-click turns it off");
    w.frames (30);
    st::testing::click (v, v.handle (b), juce::ModifierKeys::altModifier);
    check (w.band (b, "on") > 0.5f, "and on again");

    // the wheel: Q
    const float q0 = w.band (b, "q");
    v.mouseWheelMove (st::testing::mouseEvent (v, v.handle (b)), test::wheelMove (0.0f, 0.1f));
    check (near (w.band (b, "q") / q0, std::pow (300.0f, st::feel::wheelStep), 0.005f), "a notch of the wheel widens or narrows it a little: Q " + juce::String (w.band (b, "q")));
    w.frames (40);

    // a cut: dragging up raises its corner
    const auto cut = w.p->readBand (0);
    const auto hc = v.handle (0);
    drag (v, hc, hc + juce::Point<float> (0.0f, dy));
    check (w.band (0, "q") > cut.q * 1.2f && near (w.band (0, "gain"), cut.gain, 0.01f), "a cut dragged up gets a resonance: Q " + juce::String (w.band (0, "q")));

    // the dynamic range: the small arrow
    w.frames (5);
    v.mouseMove (st::testing::mouseEvent (v, {}));
    w.ed->getViewState().setEqBand (3);
    w.frames (30);
    const auto m = v.rangeMarker();
    check (m.x > 0.0f && near (m.x, v.xForHz (w.band (3, "freq")), 1.0f), "the chosen band's range has its arrow");
    const float r0 = w.band (3, "dyn_range");
    drag (v, m, m + juce::Point<float> (0.0f, -dy));
    check (near (w.band (3, "dyn_range"), r0 - 3.0f, 0.1f), "dragging the arrow moves the range: " + juce::String (w.band (3, "dyn_range")));
    w.frames (5);
    st::testing::click (v, v.rangeMarker(), juce::ModifierKeys::commandModifier);
    check (near (w.band (3, "dyn_range"), 0.0f, 0.01f), "Cmd-click clears it");

    // a small range is taken as easily: its arrow stands clear of the handle, wherever that is
    v.setRange (24.0f);
    for (float gain : { 0.0f, 20.0f, -20.0f })
        for (float range : { -1.0f, 1.0f })
        {
            setBand (*w.p, 3, "gain", gain);
            setBand (*w.p, 3, "dyn_range", range);
            w.frames (30);
            const auto at = v.rangeMarker();
            const juce::String what = juce::String (range) + " dB of range at " + juce::String (gain) + " dB: ";
            check (at.getDistanceFrom (v.handle (3)) > 17.0f && v.displayArea().contains (at), what + "the arrow is " + juce::String (at.getDistanceFrom (v.handle (3)), 1) + " px from the handle");
            drag (v, at, at + juce::Point<float> (0.0f, v.yForDb (0.0f) - v.yForDb (2.0f)));
            check (near (w.band (3, "dyn_range"), range - 2.0f, 0.1f) && near (w.band (3, "gain"), gain, 0.01f), what + "it can be dragged: " + juce::String (w.band (3, "dyn_range")));
        }
    v.setRange (12.0f);

    // the arrow answers like a knob: the wheel turns the range and stays with it, a right-click opens its menu
    setBand (*w.p, 3, "gain", 0.0f);
    setBand (*w.p, 3, "dyn_range", -4.0f);
    w.frames (60);
    w.p->apvts.copyState();
    w.p->undoManager.clearUndoHistory();
    const auto arrow = v.rangeMarker();
    const float q = w.band (3, "q");
    for (int i = 0; i < 30; ++i)
    {
        v.mouseWheelMove (st::testing::mouseEvent (v, arrow), test::wheelMove (0.0f, -0.25f));
        v.mouseMove (st::testing::mouseEvent (v, arrow));
        w.frames (1);
    }
    check (near (w.band (3, "dyn_range"), -10.0f, 0.02f) && near (w.band (3, "q"), q, 0.0f), "30 notches over the arrow: 6 dB more range, and Q stays: " + juce::String (w.band (3, "dyn_range")));
    w.frames (45);
    w.p->apvts.copyState();
    check (w.p->undoManager.getUndoDescriptions().size() == 1, "one undo step");
   #if JUCE_MAC
    menuTitles.clear();
    catchMenus();
    const auto right = [&] (juce::Point<float> at)
    {
        auto e = st::testing::mouseEvent (v, at);
        return juce::MouseEvent (e.source, at, juce::ModifierKeys::rightButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &v, &v, e.eventTime, at, e.eventTime, 1, false);
    };
    v.mouseDown (right (v.rangeMarker()));
    v.mouseUp (right (v.rangeMarker()));
    test::runMessages (0.1);
    check (menuTitles.contains (w.p->param (ids::band (3, "dyn_range")).getName (64)) && menuTitles.contains ("Reset to default"), "a right-click on it: " + menuTitles.joinIntoString (", "));
   #endif
});

/** A notch and a band pass have no gain: up and down is Q, at the family's speed however much the display shows. */
static test::Suite dragQ ("eq view: dragging Q", []
{
    Window w;
    auto& v = w.view();
    for (auto shape : { Shape::notch, Shape::bandPass })
        for (float range : { 3.0f, 12.0f, 24.0f })
        {
            v.setRange (range);
            setBand (*w.p, 3, "shape", (float) shape);
            setBand (*w.p, 3, "q", 1.0f);
            w.frames (60);
            const auto h = v.handle (3);
            const juce::String what = shapeNames[(int) shape] + " at " + juce::String (range) + " dB: ";
            drag (v, h, h.translated (0.0f, -st::feel::pixelsPerOctave));
            check (near (w.band (3, "q"), 2.0f, 0.02f), what + "up by " + juce::String (st::feel::pixelsPerOctave) + " px doubles Q: " + juce::String (w.band (3, "q")));
            drag (v, h, h.translated (0.0f, st::feel::pixelsPerOctave), juce::ModifierKeys::shiftModifier);
            check (near (w.band (3, "q"), 2.0f * std::exp2 (-st::feel::fine), 0.02f), what + "Shift is fine: " + juce::String (w.band (3, "q")));
        }
});

//==============================================================================
static test::Suite bands ("eq view: adding, choosing and removing bands", []
{
    Window w;
    auto& v = w.view();
    auto& state = w.ed->getViewState();
    check (state.eqBand() == 3, "band 4 chosen at first, as pictured");
    check (eqbands::count (*w.p) == 6, "six bands at first");

    // a click beside everything lets go of the band
    const juce::Point<float> empty (v.xForHz (1000.0f), v.yForDb (9.0f));
    st::testing::click (v, empty);
    w.frames (30);
    check (state.eqBand() == -1, "a click beside the bands lets go of the chosen one");
    check (! w.panel().isVisible(), "and the panel goes");

    // double-click: a band where it is
    const float line = v.curveDb (1000.0f);
    st::testing::doubleClick (v, empty);
    w.frames (30);
    check (eqbands::count (*w.p) == 7 && state.eqBand() == 6, "double-click adds a band and chooses it");
    check (near (w.band (6, "freq"), 1000.0f, 15.0f) && near (w.band (6, "gain"), 9.0f - line, 0.1f),
           "where it was clicked: " + juce::String (w.band (6, "freq")) + " Hz, " + juce::String (w.band (6, "gain")) + " dB");
    check (w.panel().isVisible() && w.panel().getBand() == 6, "with its panel");

    // a drag from empty space pulls a band out
    const juce::Point<float> low (v.xForHz (300.0f), v.yForDb (-9.0f));
    drag (v, low, low + juce::Point<float> (v.xForHz (400.0f) - v.xForHz (300.0f), 0.0f));
    w.frames (5);
    check (eqbands::count (*w.p) == 8 && state.eqBand() == 7, "a drag from empty space makes a band");
    check (near (w.band (7, "freq"), 400.0f, 10.0f), "and moves it: " + juce::String (w.band (7, "freq")));

    // all eight in use
    st::testing::doubleClick (v, juce::Point<float> (v.xForHz (3000.0f), v.yForDb (-9.0f)));
    check (eqbands::count (*w.p) == 8, "no ninth band");
    state.setEqBand (7);
    w.frames (2);

    // Delete removes the chosen one
    v.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
    w.frames (30);
    check (eqbands::count (*w.p) == 7 && ! eqbands::isUsed (*w.p, 7) && state.eqBand() == -1, "Delete removes the chosen band");
    // a slot that holds a band from the start is free after removing too
    state.setEqBand (1);
    w.frames (2);
    v.keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey));
    w.frames (30);
    check (! eqbands::isUsed (*w.p, 1) && eqbands::count (*w.p) == 6, "Backspace too, also a band of the first six");
    w.p->undoManager.undo();
    w.frames (30);
    check (eqbands::isUsed (*w.p, 1) && near (w.band (1, "freq"), 155.0f, 1.0f), "undo brings it back as it was");

    // clicking a handle chooses its band; Escape lets go
    st::testing::click (v, v.handle (0));
    w.frames (5);
    check (state.eqBand() == 0, "a click on a handle chooses its band");
    w.ed->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    check (state.eqBand() == -1, "Escape lets go of it");

    // the typed values of a handle: double-click, Tab to the next
    st::testing::doubleClick (v, v.handle (2));
    auto* field = v.getEntry();
    check (field != nullptr && state.eqBand() == 2, "double-click on a handle types its values");
    if (field != nullptr)
    {
        field->setText ("500 Hz", false);
        field->onReturnKey();
        check (near (w.band (2, "freq"), 500.0f, 0.5f), "the typed frequency is set: " + juce::String (w.band (2, "freq")));
    }

    // the range box, the analyser icon
    const auto mode = v.getAnalyser();
    st::testing::click (v, v.analyserArea().getCentre());
    check (v.getAnalyser() == EqView::Analyser::off && mode == EqView::Analyser::post, "a click on the analyser's icon turns it off");
    st::testing::click (v, v.analyserArea().getCentre());
    check (v.getAnalyser() == EqView::Analyser::post, "and on again");
    st::testing::click (v, v.rangeBoxArea().getCentre(), juce::ModifierKeys::altModifier);
    check (juce::exactlyEqual (v.getRange(), 12.0f), "Alt-click on the range: 12 dB");
});

//==============================================================================
static test::Suite panelControls ("eq view: the band's panel", []
{
    Window w;
    auto& v = w.view();
    auto& panel = w.panel();
    auto& state = w.ed->getViewState();
    auto report = [] (bool ok, const juce::String& what) { check (ok, what); };
    check (panel.isVisible() && panel.getBand() == 3 && panel.q != nullptr, "the chosen band has its panel");
    if (panel.q == nullptr) return;

    check (panel.getBounds().toFloat().getCentreX() > 0.0f && near (panel.getMiddle(), v.xForHz (2350.0f) / art::kMockupUnit, 0.5f), "at the band");
    for (auto* k : { panel.q.get(), panel.gain.get(), panel.depth.get() })
        st::testing::checkGesturesAt (*k, k->centre(), k->getParameter(), report);
    st::testing::checkGesturesAt (*panel.arc, panel.arc->getLocalBounds().toFloat().getCentre().translated (0.0f, 10.0f), panel.arc->getParameter(), report);

    // drag up: more
    auto& gain = *panel.gain;
    const float g0 = w.band (3, "gain");
    drag (gain, gain.centre(), gain.centre() + juce::Point<float> (0.0f, -40.0f));
    check (w.band (3, "gain") > g0 + 1.0f, "dragging the gain up raises it: " + juce::String (w.band (3, "gain")));
    w.p->apvts.copyState();                      // as the state's timer would, before anyone can press undo
    w.p->undoManager.undo();
    check (near (w.band (3, "gain"), g0, 0.01f), "a drag is one undo step: " + juce::String (w.band (3, "gain")));
    // the frequency like a tape: dragged right, lower
    auto& arc = *panel.arc;
    const float f0 = w.band (3, "freq");
    const auto c = arc.getLocalBounds().toFloat().getCentre();
    drag (arc, c, c + juce::Point<float> (EqArc::perOctave * art::kMockupUnit, 0.0f));
    check (near (w.band (3, "freq"), f0 * 0.5f, f0 * 0.02f), "the frequency scale dragged an octave right halves it: " + juce::String (w.band (3, "freq")));
    w.p->apvts.copyState();
    w.p->undoManager.undo();
    check (near (w.band (3, "freq"), f0, f0 * 0.001f), "and is one undo step");

    // the gain's ring: the dynamic range
    setBand (*w.p, 3, "dyn_range", -6.0f);
    w.frames (2);
    const auto ring = gain.ringPoint();
    check (gain.onRing (ring) && ! gain.onRing (gain.centre()), "the scale round the gain is the range");
    st::testing::click (gain, ring, juce::ModifierKeys::commandModifier);
    check (near (w.band (3, "dyn_range"), 0.0f, 0.01f), "Cmd-click on the ring clears the range");
    drag (gain, ring, ring + juce::Point<float> (0.0f, 25.0f));
    check (w.band (3, "dyn_range") < -2.0f && w.band (3, "dyn_on") > 0.5f, "dragging the ring down gives a range below: " + juce::String (w.band (3, "dyn_range")));
    // one undo step, with the switch it turns on, and without what changed right before it
    setBand (*w.p, 3, "dyn_range", 0.0f);
    setBand (*w.p, 3, "dyn_on", 0.0f);
    w.frames (2);
    w.p->beginUndoStep ("Depth");
    setBand (*w.p, 3, "depth", 40.0f);
    const float depth = w.band (3, "depth");
    drag (gain, ring, ring + juce::Point<float> (0.0f, 25.0f));
    w.p->apvts.copyState();
    w.p->undoManager.undo();
    check (near (w.band (3, "dyn_range"), 0.0f, 0.01f) && w.band (3, "dyn_on") < 0.5f, "undo takes the range and its switch back");
    check (near (w.band (3, "depth"), depth, 0.01f), "but nothing before them: " + juce::String (w.band (3, "depth")));
    // the wheel does the same, over the ring and with Alt over the handle
    test::runMessages (0.02);
    for (bool onRing : { true, false })
    {
        setBand (*w.p, 3, "dyn_range", 0.0f);
        setBand (*w.p, 3, "dyn_on", 0.0f);
        w.frames (45);
        w.p->apvts.copyState();
        w.p->undoManager.clearUndoHistory();
        auto& c = onRing ? (juce::Component&) gain : w.view();
        for (int i = 0; i < 5; ++i) c.mouseWheelMove (st::testing::mouseEvent (c, onRing ? ring : w.view().handle (3), 1, onRing ? 0 : juce::ModifierKeys::altModifier), test::wheelMove (0.0f, -0.25f));
        gain.finish();
        w.frames (45);
        check (near (w.band (3, "dyn_range"), -1.0f, 0.01f) && w.band (3, "dyn_on") > 0.5f, juce::String (onRing ? "the wheel over the ring" : "Alt and the wheel") + " switches dynamics on, too: " + juce::String (w.band (3, "dyn_range")));
        w.p->apvts.copyState();
        check (w.p->undoManager.getUndoDescriptions().size() == 1 && w.p->undoManager.undo() && near (w.band (3, "dyn_range"), 0.0f, 0.01f) && w.band (3, "dyn_on") < 0.5f, "and one undo takes both back");
    }
    st::testing::doubleClick (gain, ring);
    if (auto* field = newestField (gain); field != nullptr)
    {
        field->setText ("-4", false);
        field->onReturnKey();
    }
    check (near (w.band (3, "dyn_range"), -4.0f, 0.01f), "double-click on the ring types it: " + juce::String (w.band (3, "dyn_range")));
    check (near (w.band (3, "gain"), g0, 0.01f), "the gain stays as it was");

    // shape by the wheel; a cut shows its slope instead of a gain
    auto& shape = *panel.shape;
    shape.mouseWheelMove (st::testing::mouseEvent (shape, shape.getLocalBounds().toFloat().getCentre()), test::wheelMove (0.0f, -0.5f));
    check (juce::roundToInt (w.band (3, "shape")) == 1, "the wheel steps the shape: " + shapeNames[juce::roundToInt (w.band (3, "shape"))]);
    setBand (*w.p, 3, "shape", (float) (int) Shape::highCut);
    w.frames (3);
    check (panel.gain != nullptr && panel.gain->getKind() == EqKnob::Kind::slope, "a cut: Slope in the gain's place");
    setBand (*w.p, 3, "shape", (float) (int) Shape::bell);
    w.frames (3);
    check (panel.gain->getKind() == EqKnob::Kind::gain, "a bell: Gain again");

    // the switches
    st::testing::click (*panel.power, panel.power->getLocalBounds().toFloat().getCentre());
    check (w.band (3, "on") < 0.5f, "power turns the band off");
    st::testing::click (*panel.power, panel.power->getLocalBounds().toFloat().getCentre());
    check (w.band (3, "on") > 0.5f, "and on");
    const bool dyn = w.p->readBand (3).isDynamic();
    st::testing::click (*panel.dynamics, panel.dynamics->getLocalBounds().toFloat().getCentre());
    check (w.p->readBand (3).isDynamic() != dyn, "the dynamics switch");
    if (w.p->readBand (3).isDynamic()) st::testing::click (*panel.dynamics, panel.dynamics->getLocalBounds().toFloat().getCentre());
    setBand (*w.p, 3, "dyn_range", 0.0f);
    st::testing::click (*panel.dynamics, panel.dynamics->getLocalBounds().toFloat().getCentre());
    check (near (w.band (3, "dyn_range"), eqbands::newRangeDb, 0.01f) && near (eqbands::newRangeDb, -1.0f, 0.0f), "dynamics that are new to a band begin with 1 dB: " + juce::String (w.band (3, "dyn_range")));
    st::testing::click (*panel.listen, panel.listen->getLocalBounds().toFloat().getCentre());
    check (w.p->getEngine().eq.soloBand.load() == 3, "listen: the band alone");
    st::testing::click (*panel.next, panel.next->getLocalBounds().toFloat().getCentre());
    w.frames (3);
    check (state.eqBand() == 4 && w.p->getEngine().eq.soloBand.load() == -1, "the arrow goes to the next band up, listening stops: " + juce::String (state.eqBand()));
    st::testing::click (*panel.previous, panel.previous->getLocalBounds().toFloat().getCentre());
    w.frames (3);
    check (state.eqBand() == 3, "and back");
    st::testing::click (*panel.close, panel.close->getLocalBounds().toFloat().getCentre());
    w.frames (60);
    check (state.eqBand() == -1 && ! panel.isVisible(), "close lets go of the band; the panel fades");

    // every control says what it does
    state.setEqBand (3);
    w.frames (30);
    for (auto* control : std::initializer_list<juce::SettableTooltipClient*> { panel.q.get(), panel.gain.get(), panel.depth.get(), panel.arc.get(), panel.shape.get(), panel.placement.get(),
                                                                        panel.power.get(), panel.dynamics.get(), panel.listen.get(), panel.previous.get(), panel.next.get(), panel.split.get(), panel.close.get() })
        check (control->getTooltip().isNotEmpty(), "a tooltip: " + control->getTooltip());

    // stays inside the display, at both ends
    for (int b : { 0, 5 })
    {
        state.setEqBand (b);
        w.frames (90);
        const auto body = panel.bodyInView(), display = v.displayArea();
        check (display.reduced (4.0f).contains (body), "band " + juce::String (b + 1) + ": the panel stays inside the display");
        check (! body.contains (v.handle (b)), "and its handle stays above it");
        check (! body.intersects (v.penArea()) && ! body.intersects (v.analyserArea()), "and the buttons at the display's left stay free");
    }

    // the light behind a lit switch fades out inside the button; what is clicked is the icon
    for (auto* button : { panel.power.get(), panel.dynamics.get() })
    {
        const auto picture = [button] { return button->createComponentSnapshot (button->getLocalBounds(), false, 2.0f); };
        button->isLit = [] { return true; };
        button->tick (0.0);
        const auto lit = picture();
        int edge = 0;
        for (int i = 0; i < lit.getWidth(); ++i)
            for (int at : { 0, lit.getHeight() - 1 }) edge = juce::jmax (edge, (int) lit.getPixelAt (i, at).getAlpha(), (int) lit.getPixelAt (at, i).getAlpha());
        check (lit.getPixelAt (lit.getWidth() / 2 + 14, lit.getHeight() / 2).getAlpha() > 20 && edge <= 3, "its light is round and soft: " + juce::String (edge) + " at the edge");
        const auto middle = button->getLocalBounds().getCentre();
        check (button->hitTest (middle.x, middle.y) && button->hitTest (middle.x + 9, middle.y) && ! button->hitTest (middle.x + 14, middle.y), "and only the icon's place takes a click");
    }

    // the names in the menu keep off its arrow
    for (int i = 0; i < shapeNames.size(); ++i)
    {
        setBand (*w.p, 5, "shape", (float) i);
        w.frames (3);
        const auto menu = panel.shape->createComponentSnapshot (panel.shape->getLocalBounds(), false, 4.0f);
        const float unit = 4.0f * art::kMockupUnit;
        float most = 0.0f;
        for (int y = juce::roundToInt (18.0f * unit); y < juce::roundToInt (32.0f * unit); ++y)
            for (int x = juce::roundToInt (109.5f * unit); x < juce::roundToInt (112.0f * unit); ++x) most = juce::jmax (most, menu.getPixelAt (x, y).getBrightness());
        check (most < 0.35f, shapeNames[i] + " ends before the arrow (" + juce::String (most, 2) + ")");
    }
});

//==============================================================================
/** The wheel moves a handle away from under the mouse, which JUCE reports once more after every event. */
static test::Suite resting ("eq view: the wheel stays with the band it began on while the mouse rests", []
{
    Window w;
    auto& v = w.view();
    using Mods = juce::ModifierKeys;
    for (int b : { 1, 3 }) setBand (*w.p, b, "gain", 0.0f);
    w.ed->getViewState().setEqBand (1);
    w.frames (20);
    w.p->apvts.copyState();
    w.p->undoManager.clearUndoHistory();
    const auto at = v.handle (3);
    auto turn = [&] (juce::Point<float> place)
    {
        v.mouseWheelMove (st::testing::mouseEvent (v, place, 1, Mods::commandModifier), test::wheelMove (0.0f, 0.25f));
        v.mouseMove (st::testing::mouseEvent (v, place));
        w.frames (1);
    };
    for (int i = 0; i < 60; ++i) turn (at.translated ((float) (i % 3) - 1.0f, 0.0f));         // a hand is never quite still
    check (near (w.band (3, "gain"), 12.0f, 0.02f) && near (w.band (1, "gain"), 0.0f, 0.001f),
           "60 notches over a handle: 12 dB, and none for the chosen band: " + juce::String (w.band (3, "gain")) + ", " + juce::String (w.band (1, "gain")));
    turn (at.translated (30.0f, 0.0f));
    check (near (w.band (3, "gain"), 12.0f, 0.02f) && near (w.band (1, "gain"), 0.2f, 0.02f), "beside it, at once: the chosen one: " + juce::String (w.band (1, "gain")));
    w.frames (45);
    w.p->apvts.copyState();
    check (w.p->undoManager.getUndoDescriptions().size() == 2, "a step for each: " + w.p->undoManager.getUndoDescriptions().joinIntoString (", "));
});

//==============================================================================
static test::Suite drawing ("eq view: what is drawn again", []
{
    Window w;
    auto& v = w.view();
    w.play (30);
    w.paint();
    const int d0 = v.bandDrawings();
    check (d0 == 6, "each band drawn once: " + juce::String (d0));
    for (int i = 0; i < 20; ++i) { w.play (1); w.paint(); }
    check (v.bandDrawings() == d0, "playing draws no band again: " + juce::String (v.bandDrawings() - d0));
    check (v.analyserLine().size() > 50, "the analyser shows the music: " + juce::String ((int) v.analyserLine().size()) + " points");
    float most = 0.0f;
    for (auto& pt : v.analyserLine()) most = juce::jmax (most, pt.y);
    std::cout << "  analyser: highest " << most << " units" << std::endl;
    setBand (*w.p, 1, "gain", 4.0f);
    w.frames (1);
    w.paint();
    check (v.bandDrawings() == d0 + 1, "a band changed: only it is drawn again: " + juce::String (v.bandDrawings() - d0));
    w.ed->getViewState().setEqBand (2);
    w.frames (1);
    w.paint();
    check (v.bandDrawings() == d0 + 3, "another band chosen: it and the one before: " + juce::String (v.bandDrawings() - d0));
});

//==============================================================================
static test::Suite turning ("eq view: the wheel on a band is one step, and turns what the keys say", []
{
    Window w;
    auto& v = w.view();
    auto& undo = w.p->undoManager;
    w.ed->getViewState().setEqBand (1);
    w.frames (20);
    int begun = 0, ended = 0;
    struct Gestures : juce::AudioProcessorParameter::Listener
    {
        int &begun, &ended;
        Gestures (int& b, int& e) : begun (b), ended (e) {}
        void parameterValueChanged (int, float) override {}
        void parameterGestureChanged (int, bool starting) override { ++(starting ? begun : ended); }
    } gestures (begun, ended);
    // a swipe of `points` (16 are a notch), then the momentum that comes after it
    auto swipe = [&] (float points, int mods)
    {
        auto turn = [&] (float d, bool inertial) { v.mouseWheelMove (st::testing::mouseEvent (v, v.handle (1), 1, mods), test::wheelMove (0.0f, d / 512.0f, true, inertial)); };
        for (int i = 0; i < 16; ++i) { turn (points / 16.0f, false); w.frames (1); }
        for (int i = 0; i < 10; ++i) { turn (points / 8.0f, true); w.frames (1); }
        w.frames (45);                                          // (the turn is over after 0.6 s)
    };
    for (auto& [suffix, mods, points, change] : { std::tuple<const char*, int, float, float> { "gain", juce::ModifierKeys::commandModifier, 240.0f, 3.0f },
                                                  { "dyn_range", juce::ModifierKeys::altModifier, -480.0f, -6.0f } })
    {
        auto& p = w.p->param (ids::band (1, suffix));
        const float was = w.band (1, suffix), q = w.band (1, "q");
        begun = ended = 0;
        p.addListener (&gestures);
        undo.clearUndoHistory();
        swipe (points, mods);
        p.removeListener (&gestures);
        check (near (w.band (1, suffix), was + change, 0.05f), juce::String (suffix) + " follows the fingers: " + juce::String (w.band (1, suffix) - was, 2) + " dB");
        check (begun == 1 && ended == 1, "as one gesture: " + juce::String (begun) + " begun, " + juce::String (ended) + " ended");
        check (undo.undo() && near (w.band (1, suffix), was, 0.01f) && ! undo.canUndo(), "and one step to undo");
        check (juce::exactlyEqual (w.band (1, "q"), q), "Q stays");
    }
    const float q = w.band (1, "q");
    swipe (16.0f / (st::feel::wheelStep * std::log2 (300.0f)), 0);             // an octave of the 8.2
    check (near (w.band (1, "q") / q, 2.0f, 0.05f), "without a key it is Q, in octaves: " + juce::String (w.band (1, "q") / q, 2) + " times");
    w.ed->getViewState().setEqBand (0);
    const float slope = w.band (0, "slope");
    w.frames (20);
    v.mouseMove (st::testing::mouseEvent (v, {}));
    for (int i = 0; i < 20; ++i) v.mouseWheelMove (st::testing::mouseEvent (v, v.handle (0)), test::wheelMove (0.0f, 1.0f / 512.0f, true));
    check (near (w.band (0, "slope"), slope + 1.0f, 0.01f), "a cut takes one step of its slope for 16 points of a swipe: " + juce::String (w.band (0, "slope") - slope));
    w.frames (20);

    // values typed at a handle are read like everywhere else
    auto type = [&] (int field, const char* text)
    {
        v.typeValue (1, field);
        if (auto* f = newestField (v); f != nullptr) { f->setText (text, false); f->onReturnKey(); }
    };
    type (0, "1,5k");
    check (near (w.band (1, "freq"), 1500.0f, 1.0f), "\"1,5k\": " + juce::String (w.band (1, "freq")) + " Hz");
    type (1, "-3,5");
    check (near (w.band (1, "gain"), -3.5f, 0.01f), "\"-3,5\": " + juce::String (w.band (1, "gain")) + " dB");
    type (2, "Q 2,5");
    check (near (w.band (1, "q"), 2.5f, 0.01f), "\"Q 2,5\": " + juce::String (w.band (1, "q")));
    const float hz = w.band (1, "freq");
    undo.clearUndoHistory();
    for (auto* nothing : { "", "abc", "-" }) type (0, nothing);
    check (juce::exactlyEqual (w.band (1, "freq"), hz) && ! undo.canUndo(), "nothing to read leaves it as it was");
});

//==============================================================================
namespace
{
    /** How many of 1000 pixels of the EQ differ from the window drawn as a whole by more than `by` (of 255). */
    float unlikeWhole (Window& w, const juce::Image& screen, int by)
    {
        juce::Image whole (juce::Image::ARGB, screen.getWidth(), screen.getHeight(), true);
        {
            juce::Graphics g (whole);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            w.ed->paintEntireComponent (g, false);
        }
        const juce::Image::BitmapData a (screen, juce::Image::BitmapData::readOnly), b (whole, juce::Image::BitmapData::readOnly);
        const auto area = w.ed->getLocalArea (&w.view(), w.view().getLocalBounds()) * 2;
        int unlike = 0;
        for (int y = area.getY(); y < area.getBottom(); ++y)
            for (int x = area.getX(); x < area.getRight(); ++x)
            {
                const auto p = a.getPixelColour (x, y), q = b.getPixelColour (x, y);
                unlike += juce::jmax (std::abs (p.getRed() - q.getRed()), std::abs (p.getGreen() - q.getGreen()), std::abs (p.getBlue() - q.getBlue())) > by ? 1 : 0;
            }
        return 1000.0f * (float) unlike / (float) (area.getWidth() * area.getHeight());
    }
}

static test::Suite atRest ("eq view: it draws what moved, and nothing at rest", []
{
    Window w ([] (StGuitarProcessor& p) { setBand (p, 3, "depth", 40.0f); setBand (p, 3, "dyn_range", -9.0f); });
    w.p->getEngine().levelOverride.store (-1.0f);
    juce::Image screen (juce::Image::ARGB, w.ed->getWidth() * 2, w.ed->getHeight() * 2, true);
    {
        juce::Graphics g (screen);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        w.ed->paintEntireComponent (g, false);
    }
    auto silence = [&] (int)
    {
        juce::AudioBuffer<float> nothing (2, 512);
        juce::MidiBuffer midi;
        nothing.clear();
        w.p->processBlock (nothing, midi);
    };
    const auto [played, part] = test::watch (*w.ed, screen, 90, [&] (int) { test::runGuitar (*w.p, 2); });
    const float playing = unlikeWhole (w, screen, 40);
    std::cout << "  playing: " << played << " of 90 frames draw, " << juce::String (100.0f * part, 1) << " % of the window each; " << juce::String (playing, 2) << " of 1000 pixels are not where they would be" << std::endl;
    check (played > 80 && part < 0.4f, "playing draws the columns that move: " + juce::String (100.0f * part, 1) + " % of the window");
    check (playing < 3.0f, "and leaves nothing old behind: " + juce::String (playing, 2) + " of 1000 pixels");
    // a band dragged, and its panel after it
    auto& v = w.view();
    const auto from = v.handle (3);
    v.mouseDown (st::testing::mouseEvent (v, from));
    test::watch (*w.ed, screen, 20, [&] (int i) { v.mouseDrag (st::testing::mouseEvent (v, from + juce::Point<float> (6.0f * (float) i, -2.0f * (float) i))); });
    v.mouseUp (st::testing::mouseEvent (v, from + juce::Point<float> (114.0f, -38.0f)));
    test::watch (*w.ed, screen, 450, silence);
    const int resting = test::watch (*w.ed, screen, 60, silence).first;
    check (resting == 0, "in silence nothing is drawn: " + juce::String (resting) + " of 60 frames");
    check (w.view().analyserLine().empty(), "the analyser's lines have gone");
    check (juce::exactlyEqual (unlikeWhole (w, screen, 3), 0.0f), "and the picture is the whole one: " + juce::String (unlikeWhole (w, screen, 3), 3) + " of 1000 pixels");
});

//==============================================================================
static test::Suite frameTime ("eq view: frame time", []
{
    auto measure = [] (const char* what, const std::function<void (StGuitarProcessor&)>& setup, bool dragging)
    {
        Window w (setup, 2.0f);
        w.play (120);
        auto& v = w.view();
        juce::Image frame (juce::Image::ARGB, w.ed->getWidth(), w.ed->getHeight(), true);
        const auto h = v.handle (3);
        if (dragging) v.mouseDown (st::testing::mouseEvent (v, h));
        test::frameTime (juce::String (what) + ", whole window at 2x", 10.0, 90, [&] (int i)
        {
            test::runGuitar (*w.p, 2);
            if (dragging) v.mouseDrag (st::testing::mouseEvent (v, h + juce::Point<float> (40.0f * std::sin ((float) i * 0.1f), 30.0f * std::cos ((float) i * 0.13f))));
            juce::Graphics g (frame);
            const auto t0 = test::threadMs();
            w.ed->stepFrame (1.0 / 60.0);
            w.ed->paintEntireComponent (g, false);
            return test::threadMs() - t0;
        });
        if (dragging) v.mouseUp (st::testing::mouseEvent (v, h));
    };
    measure ("EQ with the analyser running", {}, false);
    measure ("EQ, a band dragged", {}, true);
    measure ("EQ, every analyser line", [] (StGuitarProcessor& p) { p.uiState.setProperty ("eqAnalyser", 3, nullptr); }, false);
});

//==============================================================================
namespace
{
    EqView& eqOf (StGuitarEditor& e) { return dynamic_cast<EqView&> (e.getViewComponent (View::eq)); }

    test::Shot band2 ("1F_eq_band2", [] (StGuitarProcessor& p) { test::showView (p, View::eq); p.uiState.setProperty ("eqBand", 2, nullptr); });
    test::Shot edge ("1F_eq_edge", [] (StGuitarProcessor& p) { test::showView (p, View::eq); p.uiState.setProperty ("eqBand", 5, nullptr); });
    test::Shot none ("1F_eq_none", [] (StGuitarProcessor& p) { test::showView (p, View::eq); p.uiState.setProperty ("eqBand", -1, nullptr); });
    test::Shot pictured ("1F_eq_as_pictured", [] (StGuitarProcessor& p) { test::showView (p, View::eq); asPictured (p); });
    test::Shot dragged ("1F_eq_drag", [] (StGuitarProcessor& p) { test::showView (p, View::eq); asPictured (p); }, [] (StGuitarEditor& e)
    {
        auto& v = eqOf (e);
        const auto h = v.handle (3);
        v.mouseDown (st::testing::mouseEvent (v, h));
        for (int i = 1; i <= 8; ++i) v.mouseDrag (st::testing::mouseEvent (v, h + juce::Point<float> (-14.0f * (float) i, 4.0f * (float) i)));
    });
    test::Shot range6 ("1F_eq_range6_cut", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::eq);
        p.uiState.setProperty ("eqRange", 6.0, nullptr);
        p.uiState.setProperty ("eqBand", 0, nullptr);
        setBand (p, 0, "q", 2.0f);
        setBand (p, 4, "place", (float) (int) Placement::side);
        p.uiState.setProperty ("eqAnalyser", 3, nullptr);
    });
    void smallRange (StGuitarProcessor& p)
    {
        test::showView (p, View::eq);
        asPictured (p);
        p.uiState.setProperty ("eqRange", 24.0, nullptr);
        setBand (p, 3, "dyn_range", eqbands::newRangeDb);
    }
    test::Shot small ("1F_eq_range_1dB", smallRange);
    test::Shot small75 ("1F_eq_range_1dB_75", smallRange, {}, 0.75f);
}
