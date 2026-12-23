#include "Harness.h"
#include <ui/AmpView.h>
#include <ui/CabView.h>

using namespace stg;

// The five views as the pictures show them (docs/design/1A - 1G), every part glowing at 0.7.
namespace
{
    test::Shot pedals  ("1A_pedals",  [] (StGuitarProcessor& p) { test::showView (p, View::pedals); });
    test::Shot amp     ("1B_amp",     [] (StGuitarProcessor& p) { test::showView (p, View::amp); });
    test::Shot reaper  ("1H_amp_reaper", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, 1.0f); test::set (p, ids::cab (0), 1.0f); test::set (p, ids::cab (1), 1.0f); test::set (p, ids::reaperDrive, 6.5f); test::set (p, ids::reaperLow, 6.0f); test::set (p, ids::reaperMid, 3.8f); test::set (p, ids::reaperPresence, 5.8f); });
    test::Shot reaperC ("1I_cab_reaper", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 1.0f); test::set (p, ids::cab (0), 1.0f); test::set (p, ids::cab (1), 1.0f); });
    test::Shot chime   ("1J_amp_chime", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, 2.0f); test::set (p, ids::cab (0), 2.0f); test::set (p, ids::cab (1), 2.0f); test::set (p, ids::chimeNormal, 3.5f); test::set (p, ids::chimeBrilliant, 5.8f); });
    test::Shot chimeC  ("1K_cab_chime", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 2.0f); test::set (p, ids::cab (0), 2.0f); test::set (p, ids::cab (1), 2.0f); });
    test::Shot glass   ("1L_amp_glass", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, 3.0f); test::set (p, ids::cab (0), 3.0f); test::set (p, ids::cab (1), 3.0f); test::set (p, ids::glassBright, 1.0f); test::set (p, ids::glassDepth, 4.0f); });
    test::Shot glassC  ("1M_cab_glass", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 3.0f); test::set (p, ids::cab (0), 3.0f); test::set (p, ids::cab (1), 3.0f); });
    test::Shot twoCabs ("1O_cab_chime_glass", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 2.0f); test::set (p, ids::cab (0), 2.0f); test::set (p, ids::cab (1), 3.0f); });
    test::Shot fourCabs ("1P_cab_modern_reaper", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::cab (1), 1.0f); });
    test::Shot oneOfEach ("1T_cab_glass_reaper", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 1.0f); test::set (p, ids::cab (0), 3.0f); test::set (p, ids::cab (1), 1.0f); });
    test::Shot upright ("1U_amp_modern_chime", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::cab (1), 2.0f); });
    test::Shot storm   ("1V_amp_storm", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, 4.0f); test::set (p, ids::cab (0), 4.0f); test::set (p, ids::cab (1), 4.0f); });
    test::Shot stormC  ("1W_cab_storm", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 4.0f); test::set (p, ids::cab (0), 4.0f); test::set (p, ids::cab (1), 4.0f); });
    test::Shot stormS  ("1X_cab_storm_modern", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 4.0f); test::set (p, ids::cab (0), 4.0f); });
    test::Shot stormG  ("1Y_cab_glass_storm", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::ampModel, 4.0f); test::set (p, ids::cab (0), 3.0f); test::set (p, ids::cab (1), 4.0f); });
    // the docks open, the pointer on one of the pictures
    void pointAt (Dock& d, int item)
    {
        for (int i = 0; i < 40; ++i)
        {
            const auto at = d.getPictureBounds (item).getCentre();
            if (i == 0) d.mouseMove (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &d, &d, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, false));
            d.tick (1.0 / 60.0);
        }
    }
    test::Shot ampDock ("1Q_amp_dock", [] (StGuitarProcessor& p) { test::showView (p, View::amp); }, [] (StGuitarEditor& e) { e.driveFramesManually(); pointAt (dynamic_cast<AmpView&> (e.getViewComponent (View::amp)).getDock(), 1); });
    test::Shot cabDock ("1R_cab_dock", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::cab (1), 3.0f); }, [] (StGuitarEditor& e) { e.driveFramesManually(); pointAt (dynamic_cast<CabView&> (e.getViewComponent (View::cab)).getDock(), 2); });
    test::Shot unlinked ("1S_amp_not_linked", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, 1.0f); test::set (p, ids::cab (0), 2.0f); test::set (p, ids::cab (1), 2.0f); });
    test::Shot squeeze ("1N_pedals_squeeze", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); p.setBoard (boardFromText ("squeeze,drive")); test::set (p, ids::squeezeDry, 3.0f); });
    test::Shot ember   ("1Z_pedals_ember", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); p.setBoard (boardFromText ("soft,drive")); });
    test::Shot cab     ("1C_cab",     [] (StGuitarProcessor& p) { test::showView (p, View::cab); });
    test::Shot eq      ("1F_eq",      [] (StGuitarProcessor& p) { test::showView (p, View::eq); });
    test::Shot effects ("1G_effects", [] (StGuitarProcessor& p) { test::showView (p, View::effects); });
    // the bar's other states: gate off (grey), doubler on (red), bypassed (dimmed), 4x in the footer
    test::Shot states ("2A_bar_states", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::amp);
        test::set (p, ids::gateOn, 0.0f);
        test::set (p, ids::doublerOn, 1.0f);
        test::set (p, ids::inputGain, -6.5f);
        test::set (p, ids::outputGain, 4.0f);
        test::set (p, ids::oversampling, 2.0f);
        test::set (p, ids::bypass, 1.0f);
    });
    // sections turned off with a double-click in the notch: the amp (its icon faded, the view veiled), the effects too
    test::Shot ampOff ("5A_amp_section_off", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::amp);
        test::set (p, ids::ampPower, 0.0f);
        test::set (p, ids::rackOn, 0.0f);
    });
    // both mics off: no cab, the amp's sound goes straight on
    test::Shot micsOff ("5B_cab_both_mics_off", [] (StGuitarProcessor& p)
    {
        test::showView (p, View::cab);
        test::set (p, ids::mic (0, "on"), 0.0f);
        test::set (p, ids::mic (1, "on"), 0.0f);
    });
    // mid-fade from the amp to the cab
    test::Shot fade ("2B_crossfade", [] (StGuitarProcessor& p) { test::showView (p, View::amp); },
                     [] (StGuitarEditor& e) { e.driveFramesManually(); e.getViewState().setView (View::cab); e.stepFrame (0.05); });
}

static test::Suite editor ("editor: opens, switches views, closes", []
{
    auto p = test::prepared();
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto& e = dynamic_cast<StGuitarEditor&> (*ed);
    e.driveFramesManually();
    test::check (e.getViewState().view() == View::amp, "opens on the amp");
    for (int i = 0; i < kNumViews; ++i)
    {
        e.getViewState().setView ((View) i);
        for (int k = 0; k < 60; ++k) e.stepFrame (1.0 / 60.0);
        int shown = 0;
        for (int j = 0; j < kNumViews; ++j) shown += e.getViewComponent ((View) j).isVisible() ? 1 : 0;
        test::check (shown == 1 && e.getViewComponent ((View) i).isVisible(), juce::String ("only ") + viewName ((View) i) + " is shown");
    }
    test::check ((int) p->uiState.getProperty ("view") == (int) View::effects, "the view is kept in uiState");
    test::check (e.getFooter().latencyText().endsWith ("ms latency"), "footer: " + e.getFooter().latencyText());
    // clicking an icon of the notch chooses its view
    auto& notch = e.getBar().notch;
    const juce::Point<float> eqIcon (Notch::iconX ((int) View::eq) - Notch::originX, Notch::iconY - Notch::originY);
    test::check (notch.iconAt (eqIcon) == (int) View::eq, "the EQ's icon is where it is drawn");
    test::check (notch.hitTest (juce::roundToInt (eqIcon.x), juce::roundToInt (eqIcon.y)) && ! notch.hitTest (2, 60), "the notch takes clicks only on itself");
});

static test::Suite sectionsInNotch ("editor: a double-click in the notch turns a section off and on", []
{
    auto p = test::prepared();
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    auto& e = dynamic_cast<StGuitarEditor&> (*ed);
    e.driveFramesManually();
    auto& notch = e.getBar().notch;
    auto click = [&notch] (View v, int clicks)
    {
        const juce::Point<float> at (Notch::iconX ((int) v) - Notch::originX, Notch::iconY - Notch::originY);
        const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent m (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier,
                                  juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
                                  juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
                                  juce::MouseInputSource::defaultTiltY, &notch, &notch, now, at, now, clicks, false);
        notch.mouseDown (m);
        if (clicks == 2) notch.mouseDoubleClick (m);
        notch.mouseUp (m);
    };
    auto frames = [&e] (int n) { for (int k = 0; k < n; ++k) e.stepFrame (1.0 / 60.0); };

    const std::pair<View, juce::String> sections[] { { View::pedals, ids::pedalsOn }, { View::amp, ids::ampPower }, { View::cab, ids::cabOn },
                                                     { View::eq, ids::eqOn }, { View::effects, ids::rackOn } };
    for (auto& [v, id] : sections)
    {
        click (v, 1);
        frames (40);
        test::check (e.getViewState().view() == v && test::get (*p, id) > 0.5f && e.getVeilAmount() < 0.01f,
                     juce::String (viewName (v)) + ": a click shows it and leaves it on");
        click (v, 2);
        frames (40);
        test::check (test::get (*p, id) < 0.5f && ! e.getViewState().sectionOn (v), juce::String (viewName (v)) + ": a double-click turns its section off");
        test::check (e.getVeilAmount() > 0.99f, juce::String (viewName (v)) + ": and its view is veiled");
        click (v, 2);
        frames (40);
        test::check (test::get (*p, id) > 0.5f && e.getVeilAmount() < 0.01f, juce::String (viewName (v)) + ": a double-click turns it on again");
    }
    // the veil follows the view: another view's section off doesn't veil this one
    test::set (*p, ids::rackOn, 0.0f);
    click (View::amp, 1);
    frames (40);
    test::check (e.getVeilAmount() < 0.01f, "the amp is not veiled while only the effects are off");
    click (View::effects, 1);
    frames (40);
    test::check (e.getVeilAmount() > 0.99f, "the effects are");
    test::set (*p, ids::rackOn, 1.0f);
});
