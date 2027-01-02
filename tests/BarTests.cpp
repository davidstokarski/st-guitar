#include "Harness.h"
#include "Guitar.h"
#include <st_shell/testing/st_gestures.h>

using namespace stg;

// The bar and the panels under it: what a click, a double-click and a right-click do on its faders, the Doubler's panel and its
// two players, the input's menu, the clip light, "Set Input Level" and the marks for what changes what is heard.
namespace
{
    struct Window
    {
        std::unique_ptr<StGuitarProcessor> p;
        std::unique_ptr<juce::AudioProcessorEditor> ed;
        StGuitarEditor* e = nullptr;

        explicit Window (int inputs = 2) : p (test::prepared (48000.0, 512, inputs))
        {
            test::showView (*p, View::amp);
            ed.reset (p->createEditor());
            e = dynamic_cast<StGuitarEditor*> (ed.get());
            e->driveFramesManually();
            e->showViewNow (View::amp);
            frames (5);
        }
        Bar& bar() { return e->getBar(); }
        void frames (int n) { for (int i = 0; i < n; ++i) e->stepFrame (1.0 / 60.0); }
        /** A 110 Hz note that starts every `every` frames of the window and dies away, with this peak (dBFS), on one side or both. */
        void play (int n, float peakDb, int every = 20, bool left = true, bool right = true)
        {
            juce::AudioBuffer<float> b (2, 800);
            juce::MidiBuffer midi;
            const float peak = juce::Decibels::decibelsToGain (peakDb, -150.0f);
            for (int k = 0; k < n; ++k, ++played)
            {
                for (int i = 0; i < 800; ++i)
                {
                    const double t = (double) (played % every) / 60.0 + i / 48000.0;
                    const float x = peak * (float) (std::sin (juce::MathConstants<double>::twoPi * 110.0 * (t + 0.25 / 110.0)) * std::exp (-3.0 * t));
                    b.setSample (0, i, left ? x : 0.0f);
                    b.setSample (1, i, right ? x : 0.0f);
                }
                p->processBlock (b, midi);
                e->stepFrame (1.0 / 60.0);
            }
        }
        int played = 0;
    };

    using Mods = juce::ModifierKeys;

    juce::MouseEvent mouse (juce::Component& c, juce::Point<float> at, Mods mods = Mods::leftButtonModifier, juce::Point<float> down = {}, bool dragged = false, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure,
                                 juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation,
                                 juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now,
                                 down.isOrigin() ? at : down, now, clicks, dragged);
    }
    void click (juce::Component& c, juce::Point<float> at, Mods mods = Mods::leftButtonModifier)
    {
        c.mouseDown (mouse (c, at, mods));
        c.mouseUp (mouse (c, at, mods));
    }
    /** The second half of a double-click, as it comes from the window system. */
    void secondClick (juce::Component& c, juce::Point<float> at)
    {
        c.mouseDown (mouse (c, at, Mods::leftButtonModifier, {}, false, 2));
        c.mouseUp (mouse (c, at, Mods::leftButtonModifier, {}, false, 2));
        c.mouseDoubleClick (mouse (c, at, Mods::leftButtonModifier, {}, false, 2));
    }
    void dragBy (juce::Component& c, juce::Point<float> by)
    {
        const auto at = c.getLocalBounds().getCentre().toFloat();
        c.mouseDown (mouse (c, at));
        for (int i = 1; i <= 4; ++i) c.mouseDrag (mouse (c, at + by * ((float) i / 4.0f), Mods::leftButtonModifier, at, true));
        c.mouseUp (mouse (c, at + by, Mods::leftButtonModifier, at, true));
    }
    /** What the parameters did reaches the undo history (the state's timer does it otherwise). */
    void settle (StGuitarProcessor& p) { (void) p.apvts.copyState(); }
    bool typing (juce::Component& c)
    {
        for (auto* child : c.getChildren()) if (dynamic_cast<juce::TextEditor*> (child) != nullptr) return true;
        return false;
    }
    juce::Point<float> onBar (FillSlider& s) { return s.barArea().getCentre(); }
    juce::Point<float> onLabel (FillSlider& s) { return { 20.0f, s.barArea().getY() - 8.0f }; }

    /** The item of a menu (and of the menus in it) whose text begins like this. */
    std::unique_ptr<juce::PopupMenu::Item> item (const juce::PopupMenu& m, const juce::String& text)
    {
        for (juce::PopupMenu::MenuItemIterator it (m, true); it.next();)
            if (it.getItem().text.startsWith (text) && ! it.getItem().isSectionHeader) return std::make_unique<juce::PopupMenu::Item> (it.getItem());
        return nullptr;
    }
    bool pick (const juce::PopupMenu& m, const juce::String& text)
    {
        const auto i = item (m, text);
        if (i == nullptr || ! i->isEnabled || ! i->action) return false;
        i->action();
        return true;
    }
}

//==============================================================================
static test::Suite gestures ("bar: Gate and Doubler answer the mouse alike", []
{
    Window w;
    struct Side { FillSlider& fader; BarPanel& panel; BarPanel& other; const juce::String id; };
    for (auto& s : { Side { w.bar().gate, w.e->getGatePanel(), w.e->getDoublerPanel(), ids::gateThreshold },
                     Side { w.bar().doubler, w.e->getDoublerPanel(), w.e->getGatePanel(), ids::doublerTime } })
    {
        auto& p = w.p->param (s.id);
        const float before = p.getValue();
        const int steps = w.p->undoManager.getNumActionsInCurrentTransaction();
        test::check (! s.panel.isVisible(), s.id + ": closed at first");
        click (s.fader, onBar (s.fader));
        test::check (! s.panel.isOpen(), s.id + ": a click could still be the first half of a double-click");
        w.frames (40);
        test::check (s.panel.isOpen() && s.panel.getPresence() > 0.99f, s.id + ": a click opens the panel");
        test::check (juce::exactlyEqual (p.getValue(), before) && w.p->undoManager.getNumActionsInCurrentTransaction() == steps, s.id + ": and changes nothing");
        click (s.fader, onBar (s.fader));
        w.frames (60);
        test::check (! s.panel.isOpen() && ! s.panel.isVisible(), s.id + ": another one closes it");

        click (s.fader, onLabel (s.fader));
        test::check (s.panel.isOpen(), s.id + ": a click on the label opens it at once");
        w.frames (5);
        const float fifth = 0.2f * st::feel::pixelsFor (p);
        dragBy (s.fader, { 0.5f * fifth, -0.5f * fifth });
        w.frames (20);
        test::check (std::abs (p.getValue() - before - 0.2f) < 0.005f && s.panel.isOpen(), s.id + ": a drag sets the value and leaves the panel as it is");
        click (s.fader, onBar (s.fader), Mods (Mods::leftButtonModifier | Mods::altModifier));
        w.frames (20);
        test::check (std::abs (p.getValue() - p.getDefaultValue()) < 1.0e-4f && s.panel.isOpen(), s.id + ": Alt-click resets it");

        // one at a time
        s.other.setOpen (true);
        click (s.fader, onLabel (s.fader));
        click (s.fader, onLabel (s.fader));
        w.frames (60);
        test::check (s.panel.isOpen() && ! s.other.isOpen(), s.id + ": opening it closes the other panel");
        w.e->clickedSomewhere (w.e->getViewComponent (View::amp));
        test::check (! s.panel.isOpen(), s.id + ": a click on the view closes it");
        w.frames (60);

        // a double-click types, quick or slow
        click (s.fader, onBar (s.fader));
        w.frames (5);
        secondClick (s.fader, onBar (s.fader));
        w.frames (30);
        test::check (typing (s.fader) && ! s.panel.isOpen(), s.id + ": a double-click types a value and opens nothing");
    }
    for (auto* f : { &w.bar().gate, &w.bar().doubler })
        for (const char* says : { "Drag", "a click opens", "double-click types", "right-click" })
            test::check (f->getTooltip().contains (says), f->getTooltip() + " says: " + says);
});

static test::Suite slowDouble ("bar: a slow double-click takes back what its first click opened", []
{
    Window w;
    auto& f = w.bar().doubler;
    click (f, onBar (f));
    w.frames (18);
    test::check (w.e->getDoublerPanel().isOpen(), "the first click was taken for one");
    secondClick (f, onBar (f));
    w.frames (30);
    test::check (typing (f) && ! w.e->getDoublerPanel().isOpen(), "the second types");
});

//==============================================================================
static test::Suite doublerPanel ("doubler panel: its switch and knobs set their parameters", []
{
    Window w;
    auto& p = *w.p;
    auto& panel = w.e->getDoublerPanel();
    panel.setOpen (true);
    w.frames (40);
    // no name on an amp's plate is cut by its lower edge, or left standing alone under it
    auto& amps = dynamic_cast<AmpView&> (w.e->getViewComponent (View::amp));
    const auto area = DoublerPanel::area();
    for (int amp = 0; amp < ampNames().size(); ++amp)
    {
        const auto head = ampNames()[amp];
        test::set (p, ids::ampModel, (float) amp);
        w.frames (90);
        int covered = 0;
        for (auto* a : p.getParameters())
            if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (a))
                if (auto* spot = amps.getControl (r->paramID))
                    if (const auto name = (amps.getValueArea (*spot) + amps.getPosition()).toFloat(); area.getX() < name.getCentreX() && name.getCentreX() < area.getRight())
                    {
                        test::check (name.getBottom() <= area.getBottom(), head + " " + r->paramID + ": covered whole, " + name.toString());
                        ++covered;
                    }
        test::check (covered > 1, head + ": " + juce::String (covered) + " names under it");
    }
    test::set (p, ids::ampModel, 0.0f);
    const auto on = [&] { return p.param (ids::doublerOn).getValue() >= 0.5f; };
    const bool before = on();
    click (panel.getPower(), { 15.0f, 19.0f });
    test::check (on() != before, "the switch");
    click (panel.getPower(), { 60.0f, 19.0f });
    test::check (on() == before, "its words are part of it");
    test::check (panel.getPower().getTooltip().isNotEmpty(), "it has a tooltip");
    for (float dy : { 0.5f, -0.5f })
    {
        const float was = test::get (p, ids::doublerOn);
        panel.getPower().mouseWheelMove (st::testing::mouseEvent (panel.getPower(), { 15.0f, 19.0f }), test::wheelMove (0.0f, dy));
        test::check (juce::exactlyEqual (test::get (p, ids::doublerOn), was), "the wheel leaves it alone");
    }
    const juce::String knobs[] { ids::doublerTime, ids::doublerLoose, ids::doublerWidth };
    for (int i = 0; i < 3; ++i)
    {
        auto& k = panel.getKnob (i);
        auto& param = p.param (knobs[i]);
        param.setValueNotifyingHost (0.4f);
        const float from = param.getValue();
        dragBy (k, { 0.0f, -48.0f });
        test::check (param.getValue() > from + 0.05f, knobs[i] + ": drag up raises it");
        click (k, k.getLocalBounds().getCentre().toFloat(), Mods (Mods::leftButtonModifier | Mods::altModifier));
        test::check (std::abs (param.getValue() - param.getDefaultValue()) < 1.0e-4f, knobs[i] + ": Alt-click resets it");
        test::check (k.getTooltip().isNotEmpty(), knobs[i] + ": has a tooltip");
        test::check (panel.getLocalBounds().reduced (26).contains (k.getBounds()), knobs[i] + ": lies in the panel");
    }
});

static test::Suite doublerTakes ("doubler panel: the two players follow the notes and the knobs", []
{
    Window w;
    auto& p = *w.p;
    auto& panel = w.e->getDoublerPanel();
    auto& takes = panel.getTakes();
    Doubler::Look look;
    look.notes = 7;
    takes.readLook = [&look] { return look; };
    test::set (p, ids::doublerOn, 1.0f);
    panel.setOpen (true);
    w.frames (80);
    test::check (takes.getNotes().empty() && takes.getLive() < 0.01f, "at rest the notes counted before are not shown");
    test::check (panel.getWordsTitle() == "Notes" && panel.getWords().endsWith ("ms apart"), "but how far apart they will be: " + panel.getWords());
    const auto close = takes.getDistances();
    test::set (p, ids::doublerLoose, 100.0f);
    test::check (takes.getDistances().getLength() > close.getLength() + 1.0f, "Loose spreads them");
    test::set (p, ids::doublerLoose, 50.0f);
    test::set (p, ids::doublerTime, 16.0f);
    w.frames (2);
    test::check (takes.getDistances().getStart() > close.getStart() && takes.getExample().back().distanceMs > 10.0f, "Time moves them apart");
    test::set (p, ids::doublerTime, 8.0f);

    // a note
    w.play (18, -12.0f);
    const auto start = (double) p.getEngine().gate.history.getWritten();
    w.play (2, -150.0f);
    w.played = 0;
    w.play (1, -12.0f);
    look = { 9.4f, 0, 8 };
    w.play (1, -12.0f);
    test::check (takes.getNotes().size() == 1, "a note of the Doubler is a note here");
    if (takes.getNotes().empty()) return;
    auto n = takes.getNotes().back();
    test::check (std::abs (n.distanceMs - 9.4f) < 0.01f && n.first == 0, "as far apart, and the same side first");
    test::check (n.onset > start && std::abs (n.onset - start - 8.3) < 3.0, "it sets off where the pick was: " + juce::String (n.onset - start, 1));
    w.play (10, -12.0f);
    test::check (panel.getWordsTitle() == "Last note" && panel.getWords() == "Right 9.4 ms later", "in words: " + panel.getWords());
    look = { 3.2f, 1, 9 };
    w.play (12, -12.0f);
    test::check (takes.getNotes().size() == 2 && panel.getWords() == "Left 3.2 ms later", "the next: " + panel.getWords());
    test::check (takes.getLive() > 0.5f, "alive while there is music");
    w.play (240, -150.0f);
    test::check (takes.getLive() < 0.01f && takes.getNotes().empty() && panel.getWordsTitle() == "Notes", "and at rest again when the last ring is gone");

    // Width, and off
    test::check (std::abs (takes.getSpread() - DoublerTakes::furthest) < 0.5f, "100 %: far apart");
    test::set (p, ids::doublerWidth, 0.0f);
    w.frames (80);
    const float side = takes.getSpread();
    test::check (side > DoublerTakes::playerRadius && side < 20.0f, "0 %: side by side in the middle");
    test::set (p, ids::doublerWidth, 50.0f);
    w.frames (80);
    test::check (takes.getSpread() > side + 40.0f, "50 %: between");
    test::set (p, ids::doublerOn, 0.0f);
    w.frames (80);
    test::check (takes.getSpread() < 0.01f, "off: one, in the middle");
});

static test::Suite doublerIdle ("doubler panel: at rest it draws the same picture, in motion another one", []
{
    Window w;
    auto& panel = w.e->getDoublerPanel();
    auto& takes = panel.getTakes();
    Doubler::Look look;
    takes.readLook = [&look] { return look; };
    test::set (*w.p, ids::doublerOn, 1.0f);
    panel.setOpen (true);
    w.frames (120);
    const auto shot = [&] { return takes.createComponentSnapshot (takes.getLocalBounds(), true, 2.0f); };
    const auto differs = [] (const juce::Image& a, const juce::Image& b)
    {
        const juce::Image::BitmapData x (a, juce::Image::BitmapData::readOnly), y (b, juce::Image::BitmapData::readOnly);
        int n = 0;
        for (int j = 0; j < x.height; ++j) for (int i = 0; i < x.width; ++i) if (x.getPixelColour (i, j) != y.getPixelColour (i, j)) ++n;
        return n;
    };
    const auto still = shot();
    w.frames (10);
    test::check (differs (still, shot()) == 0, "at rest nothing moves");
    // the same above and below the players, and the same left and right but for who is late
    int uneven = 0;
    for (int y = 0; y < still.getHeight() / 4; ++y) for (int x = 0; x < still.getWidth(); x += 3) if (still.getPixelAt (x, y) != still.getPixelAt (x, still.getHeight() - 1 - y)) ++uneven;
    test::check (uneven == 0, "the same above and below");
    test::set (*w.p, ids::doublerTime, 20.0f);
    w.frames (2);
    test::check (differs (still, shot()) > 1000, "Time shows");
    w.play (4, -12.0f);
    ++look.notes;
    look.distanceMs = 12.0f;
    w.play (20, -12.0f);
    const auto a = shot();
    w.play (2, -12.0f);
    test::check (differs (a, shot()) > 5000, "the rings run while there is music");
});

static test::Suite doublerReal ("doubler panel: a strummed guitar through the Doubler, a ring for each strum", []
{
    Window w;
    auto& p = *w.p;
    auto& engine = p.getEngine();
    auto& panel = w.e->getDoublerPanel();
    auto& takes = panel.getTakes();
    test::set (p, ids::doublerOn, 1.0f);
    panel.setOpen (true);
    w.frames (10);
    // the guitar is in the left input alone: Auto takes it to both sides
    TestGuitar guitar;
    juce::AudioBuffer<float> b (2, 800);
    juce::MidiBuffer midi;
    w.play (20, -150.0f);
    const auto from = engine.gate.history.getWritten();
    const double seconds = 6.0, frameRate = engine.gate.history.getFrameRate();
    std::vector<DoublerTakes::Note> rings;
    std::vector<double> marks;
    int wrong = 0, words = 0, count = 0;
    for (int k = 0; k < juce::roundToInt (seconds * 60.0); ++k)
    {
        guitar.render (b, 48000.0);
        b.clear (1, 0, 800);
        p.processBlock (b, midi);
        w.e->stepFrame (1.0 / 60.0);
        const auto& notes = takes.getNotes();
        if (notes.empty() || (! rings.empty() && juce::exactlyEqual (notes.back().onset, rings.back().onset))) continue;
        rings.push_back (notes.back());
        const auto look = engine.doubler.getLook();
        const auto& n = rings.back();
        if (! juce::exactlyEqual (n.distanceMs, look.distanceMs) || n.first != look.first) ++wrong;
        marks.push_back ((n.onset - (double) from) / frameRate);
        if (panel.getWordsTitle() != "Last note") continue;
        ++count;
        if (panel.getWords() == juce::String (n.first == 0 ? "Right " : "Left ") + juce::String (n.distanceMs, 1) + " ms later") ++words;
    }
    test::check (wrong == 0, "each ring is as the Doubler plays the note: " + juce::String (wrong) + " are not");
    test::check (count > 10 && words >= count - 1, "and the words say the same: " + juce::String (words) + " of " + juce::String (count));
    int hit = 0, off = 0;
    // a pick is known to about a frame of the window: the strum takes 60 ms from string to string
    const int strums = juce::roundToInt (seconds / 0.3);
    std::vector<int> ofStrum ((size_t) strums + 1);
    for (double t : marks)
    {
        const int s = juce::jlimit (0, strums, (int) std::floor ((t + 0.02) / 0.3));
        if (t - s * 0.3 < 0.07) ++ofStrum[(size_t) s]; else ++off;
    }
    for (int s = 0; s < strums; ++s) hit += ofStrum[(size_t) s] >= 1 ? 1 : 0;
    test::check (hit >= strums - 2 && off == 0 && (int) marks.size() <= strums + 3,
                 juce::String (hit) + " of " + juce::String (strums) + " strums have their ring; " + juce::String (off) + " rings without one, " + juce::String ((int) marks.size()) + " in all");
    const auto range = takes.getDistances();
    int far = 0;
    for (auto& n : rings) if (n.distanceMs < range.getStart() - 0.05f || n.distanceMs > range.getEnd() + 0.05f) ++far;
    test::check (far == 0, "none outside of what the panel says at rest");
    test::check (std::any_of (rings.begin(), rings.end(), [] (auto& n) { return n.first == 0; }) && std::any_of (rings.begin(), rings.end(), [] (auto& n) { return n.first == 1; }), "now the left, now the right one is late");
    test::check (takes.getLive() > 0.95f, "alive");

    // Auto says which side it takes, in the menu and by the fader
    test::check (engine.getInputPlaying() == InputChannel::left, "the engine plays the left input");
    test::check (item (w.bar().inputMenu(), "Auto")->text == "Auto (left now)" && w.bar().input.getNote() == "Left", "Auto (left now)");
});

//==============================================================================
static test::Suite inputMenu ("bar: the input's menu chooses the channel", []
{
    Window w;
    auto& p = *w.p;
    auto& bar = w.bar();
    const auto channel = [&] { return juce::roundToInt (test::get (p, ids::inputChannel)); };
    for (int i = 0; i < inputChannelNames.size(); ++i)
    {
        test::check (pick (bar.inputMenu(), inputChannelNames[i]), inputChannelNames[i] + ": is there");
        test::check (channel() == i, inputChannelNames[i] + ": sets it");
        for (int j = 0; j < inputChannelNames.size(); ++j)
        {
            const auto it = item (bar.inputMenu(), inputChannelNames[j]);
            test::check (it != nullptr && it->isTicked == (i == j), inputChannelNames[j] + ": ticked only when it is the one");
        }
    }
    settle (p);
    pick (bar.inputMenu(), "Left");
    settle (p);
    w.frames (2);
    test::check (bar.input.getNote() == "Left", "one side: it stands by the fader");
    p.undoManager.undo();
    test::check (channel() == (int) InputChannel::stereo, "one undo step");
    pick (bar.inputMenu(), "Auto");
    w.play (30, -12.0f);
    const auto now = p.getEngine().getInputPlaying();
    const juce::String says = now == InputChannel::left ? "left" : now == InputChannel::right ? "right" : "both";
    test::check (item (bar.inputMenu(), "Auto")->text == "Auto (" + says + " now)", "Auto says what it uses: " + item (bar.inputMenu(), "Auto")->text);
    test::check (bar.input.getNote() == (now == InputChannel::stereo ? "" : says == "left" ? "Left" : "Right"), "and so does the fader");

    // a left click and a right-click on the meter, and one on the label, all open it
    int opened = 0;
    bar.inMeter.onMenu = [&] { ++opened; };
    const auto on = bar.inMeter.barArea (0).getCentre();
    click (bar.inMeter, on);
    bar.inMeter.mouseDown (mouse (bar.inMeter, on, Mods::rightButtonModifier));
    test::check (opened == 2, "the meter opens the menu with either button");
    bar.input.onExpand = [&] { ++opened; };
    click (bar.input, onLabel (bar.input));
    test::check (opened == 3, "and so does the fader's label");
    click (bar.input, onBar (bar.input));
    w.frames (30);
    test::check (opened == 3, "but not its bar");
    juce::PopupMenu m;
    bar.input.extendContextMenu (m);
    test::check (item (m, "Right") != nullptr && item (m, "Set Input Level") != nullptr, "a right-click on the fader has it, too");

    Window mono (1);
    const auto it = item (mono.bar().inputMenu(), "Auto");
    test::check (it != nullptr && ! it->isEnabled && it->text.contains ("mono"), "a mono input: nothing to choose, and it says why");
    test::check (mono.bar().input.getNote().isEmpty(), "and no word by the fader");
});

static test::Suite clipLight ("bar: the clip light stays until it is clicked", []
{
    Window w;
    auto& bar = w.bar();
    test::set (*w.p, ids::gateOn, 0.0f);
    w.play (40, -1.0f);
    test::check (! bar.inMeter.hasClipped(), "dark below 0 dBFS: " + juce::String (bar.inMeter.getHighest(), 2));
    test::check (std::abs (bar.inMeter.getHighest() + 1.0f) < 0.2f, "the highest peak");
    test::set (*w.p, ids::inputGain, 2.0f);
    w.play (40, -1.0f);
    test::check (bar.inMeter.hasClipped(), "the input gain counts");
    test::set (*w.p, ids::inputGain, 0.0f);
    w.play (200, -30.0f);
    test::check (bar.inMeter.hasClipped() && bar.inMeter.getTooltip().contains ("Too loud"), "it stays on");
    int opened = 0;
    bar.inMeter.onMenu = [&] { ++opened; };
    click (bar.inMeter, bar.inMeter.barArea (0).getCentre());
    test::check (bar.inMeter.hasClipped() && opened == 1, "a click on the bars is not one on the light");
    click (bar.inMeter, bar.inMeter.clipLight().getCentre());
    test::check (! bar.inMeter.hasClipped() && opened == 1, "a click on it puts it out");
    w.play (30, -30.0f);
    test::check (! bar.inMeter.hasClipped(), "and it stays out");
    bar.outMeter.update (1.5f, -20.0f, 0.016);
    test::check (bar.outMeter.hasClipped(), "the output has one, too");
    click (bar.outMeter, bar.outMeter.barArea (1).getCentre());
    test::check (! bar.outMeter.hasClipped(), "there a click anywhere will do");
    test::check (bar.inMeter.getLocalBounds().toFloat().contains (bar.inMeter.clipLight()) && bar.getLocalBounds().contains (bar.inMeter.getBounds()), "it is all to be seen");
});

static test::Suite heldBack ("bar: the output's clip light shows when the app's ceiling acts", []
{
    for (bool app : { false, true })
    {
        if (app) juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Standalone);
        Window w;
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        auto& light = w.bar().outMeter;
        for (const auto& id : { ids::gateOn, ids::pedalsOn, ids::ampPower, ids::cabOn, ids::eqOn, ids::rackOn }) test::set (*w.p, id, 0.0f);
        w.play (40, -3.0f);
        test::check (! light.hasClipped(), "dark while nothing goes over");
        test::set (*w.p, ids::outputGain, 6.0f);
        w.play (40, -3.0f);
        test::check (light.hasClipped() && std::abs (light.getHighest() - 3.0f) < 0.3f, juce::String (app ? "app" : "plug-in") + ": on, and it knows the peak: " + juce::String (light.getHighest(), 1));
        test::check (light.getTooltip().contains ("turns such peaks down") == app, "it says that the app turns it down: " + light.getTooltip());
        w.play (200, -30.0f);
        test::check (light.hasClipped(), "it stays on");
        click (light, light.clipLight().getCentre());
        w.play (30, -30.0f);
        test::check (! light.hasClipped() && ! light.getTooltip().contains ("Too loud"), "a click puts it out");
        // what is not heard is not too loud
        w.p->getEngine().tunerOpen = true;
        w.play (10, -100.0f);
        light.clear();
        w.play (40, -3.0f);
        test::check (! light.hasClipped(), "dark while the tuner mutes");
        w.p->getEngine().tunerOpen = false;
    }
});

//==============================================================================
static test::Suite inputLevel ("bar: Set Input Level brings the peaks to -9 dBFS", []
{
    for (float peak : { -27.0f, -3.0f })
    {
        Window w;
        auto& p = *w.p;
        auto& bar = w.bar();
        test::set (p, ids::inputGain, 5.0f);                    // it must see through the gain that is there
        settle (p);
        const juce::String at = juce::String (peak, 0) + " dBFS: ";
        test::check (pick (bar.inputMenu(), "Set Input Level"), at + "the menu starts it");
        w.frames (2);
        auto& panel = w.e->getInputPanel();
        test::check (panel.isOpen() && panel.getHeadline().startsWith ("Play"), at + "it says what to do");
        w.play (120, peak);
        test::check (bar.inputLevel.getState() == InputLevel::State::listening && std::abs (test::get (p, ids::inputGain) - 5.0f) < 0.01f, at + "nothing changes while it listens");
        test::check (item (bar.inputMenu(), "Stop") != nullptr, at + "the menu can stop it");
        test::check (panel.getStop().getButtonText() == "Stop" && panel.getStop().getTooltip().contains ("stays as it is"), at + "and so can its button: " + panel.getStop().getTooltip());
        w.play (150, peak);
        test::check (bar.inputLevel.getState() == InputLevel::State::found, at + "it has heard enough");
        test::check (std::abs (test::get (p, ids::inputGain) - (-9.0f - peak)) < 0.6f, at + "the gain is " + juce::String (test::get (p, ids::inputGain), 1));
        test::check (panel.getStop().getButtonText() == "OK" && ! panel.getStop().getTooltip().contains ("stays"), at + "the button only closes it now: " + panel.getStop().getTooltip());
        bar.inMeter.clear();
        w.play (60, peak);
        test::check (std::abs (bar.inMeter.getHighest() + 9.0f) < 1.0f, at + "the peaks now: " + juce::String (bar.inMeter.getHighest(), 1));
        w.frames (120);
        test::check (bar.inputLevel.getState() == InputLevel::State::off && ! panel.isOpen(), at + "then it goes away");
        settle (p);
        p.undoManager.undo();
        test::check (std::abs (test::get (p, ids::inputGain) - 5.0f) < 0.01f, at + "one undo step");
    }
});

static test::Suite inputLevelEnds ("bar: Set Input Level can be stopped, and silence changes nothing", []
{
    Window w;
    auto& p = *w.p;
    auto& level = w.bar().inputLevel;
    auto& panel = w.e->getInputPanel();
    const auto untouched = [&] { return std::abs (test::get (p, ids::inputGain)) < 0.001f; };
    const auto start = [&] { level.start(); w.play (60, -20.0f); test::check (panel.isOpen(), "it listens"); };
    start();
    panel.getStop().onClick();
    w.frames (2);
    test::check (level.getState() == InputLevel::State::off && ! panel.isOpen() && untouched(), "Stop");
    start();
    w.e->clickedSomewhere (w.e->getViewComponent (View::amp));
    test::check (level.getState() == InputLevel::State::off && untouched(), "a click on the view");
    start();
    pick (w.bar().inputMenu(), "Stop");
    w.frames (2);
    test::check (! panel.isOpen() && untouched(), "the menu");
    start();
    click (w.bar().gate, onLabel (w.bar().gate));
    w.frames (40);
    test::check (w.e->getGatePanel().isOpen() && level.getState() == InputLevel::State::off && untouched(), "opening the gate's panel");
    level.start();
    w.frames (2);
    test::check (! w.e->getGatePanel().isOpen() && panel.isOpen(), "and the other way round");
    w.frames (15 * 60 + 60);
    test::check (level.getState() == InputLevel::State::silent && panel.getHeadline().startsWith ("Nothing") && untouched(), "silence: it says so");
    w.frames (6 * 60);
    test::check (! panel.isOpen() && untouched(), "and goes away");
});

static test::Suite inputLevelLogic ("bar: what counts as playing", []
{
    const auto feed = [] (InputLevel& l, float db, double seconds, float gain = 0.0f) { for (double t = 0.0; t < seconds; t += 0.01) l.add (db, gain, 0.01); };
    float found = 100.0f;
    InputLevel l;
    l.onFound = [&found] (float g) { found = g; };
    l.start();
    feed (l, -52.0f, 6.0);
    test::check (l.getProgress() <= 0.0f, "hum is not playing");
    feed (l, -18.0f, 1.0);
    test::check (l.getProgress() > 0.1f, "a guitar is");
    feed (l, -1.0f, 0.15);
    feed (l, -18.0f, 6.0);
    test::check (std::abs (found - 9.0f) < 0.5f, "one knock doesn't count: " + juce::String (found, 1));
    test::check (l.getAdvice().isEmpty(), "nothing to say about it");
    l.start();
    feed (l, -42.0f, 0.2);
    feed (l, -52.0f, 2.0);
    feed (l, -38.0f, 6.0);
    test::check (std::abs (found - 24.0f) < 0.01f && l.getAdvice().contains ("interface up"), "too quiet for the fader: it says what helps");
    l.start();
    feed (l, 6.0f, 6.0, 6.0f);
    test::check (std::abs (found + 9.0f) < 0.1f && l.getAdvice().contains ("clips"), "full scale before the gain is the interface's clipping");
    l.start();
    feed (l, -20.0f, 1.5);
    feed (l, -100.0f, 14.0);
    test::check (l.getState() == InputLevel::State::listening, "it is patient");
    feed (l, -100.0f, 2.0);
    test::check (l.getState() == InputLevel::State::found && std::abs (found - 11.0f) < 0.1f, "a little playing is better than none");
    // the gain moved while it listens
    l.start();
    feed (l, -20.0f, 1.0, 0.0f);
    feed (l, -10.0f, 6.0, 10.0f);
    test::check (std::abs (found - 11.0f) < 0.1f, "moving the fader meanwhile doesn't fool it: " + juce::String (found, 1));
});

//==============================================================================
static test::Suite marks ("bar: Delta and the muting tuner show on the bar, a click ends them", []
{
    Window w;
    auto& p = *w.p;
    auto& bar = w.bar();
    test::check (! bar.delta.isVisible() && ! bar.muted.isVisible(), "nothing at first");
    test::set (p, ids::gateListen, 1.0f);
    w.frames (30);
    test::check (bar.delta.isVisible() && ! bar.muted.isVisible(), "Delta");
    click (bar.delta, { 10.0f, 7.0f });
    test::check (test::get (p, ids::gateListen) < 0.5f, "a click ends it");
    w.frames (60);
    test::check (! bar.delta.isVisible(), "and it goes");
    auto& engine = p.getEngine();
    const bool mutes = engine.tunerMutes.load();
    engine.tunerOpen.store (true);
    engine.tunerMutes.store (true);
    w.frames (30);
    test::check (bar.muted.isVisible(), "the tuner mutes");
    engine.tunerMutes.store (false);
    w.frames (60);
    test::check (! bar.muted.isVisible(), "not when it doesn't");
    engine.tunerMutes.store (true);
    w.frames (30);
    click (bar.muted, { 10.0f, 7.0f });
    test::check (! engine.tunerOpen.load(), "a click closes it");
    engine.tunerMutes.store (mutes);
    for (auto* m : { &bar.delta, &bar.muted }) test::check (m->getTooltip().contains ("Click"), "the tooltip says so");
    test::check (! bar.delta.getBounds().intersects (bar.gateOn.getBounds().reduced (3)) && bar.delta.getX() > bar.gate.getX() + 40, "it covers neither the label nor the switch");

    // Delta heard through the open panel ends with the window
    w.e->getGatePanel().setOpen (true);
    test::set (p, ids::gateListen, 1.0f);
    w.ed.reset();
    test::check (test::get (p, ids::gateListen) < 0.5f, "closing the window ends Delta");
});

//==============================================================================
static test::Suite frameTime ("bar: a frame with the Doubler's panel open takes under 10 ms at 2x", []
{
    Window w;
    auto& panel = w.e->getDoublerPanel();
    Doubler::Look look;
    panel.getTakes().readLook = [&look] { return look; };
    test::set (*w.p, ids::doublerOn, 1.0f);
    panel.setOpen (true);
    w.frames (30);
    auto& content = w.e->getContent();
    juce::Image image (juce::Image::ARGB, content.getWidth() * 2, content.getHeight() * 2, true);
    const auto time = [&] (const char* what, juce::Component& c, double limit)
    {
        test::frameTime (what, limit, 24, [&] (int i)
        {
            if (i % 6 == 0) { ++look.notes; look.first = i % 12 == 0 ? 0 : 1; look.distanceMs = 6.0f + (float) (i % 7); }
            w.play (1, -12.0f, 12);
            const double t0 = test::threadMs();
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            c.paintEntireComponent (g, false);
            return test::threadMs() - t0;
        });
    };
    w.play (20, -12.0f, 12);
    time ("the whole window at 2x", content, 10.0);
    time ("the panel alone", panel, 3.0);
});
