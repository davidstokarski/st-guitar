#include "Harness.h"

using namespace stg;

// The five views as the pictures show them (docs/design/1A - 1G), every part glowing at 0.7.
namespace
{
    test::Shot pedals  ("1A_pedals",  [] (StGuitarProcessor& p) { test::showView (p, View::pedals); });
    test::Shot amp     ("1B_amp",     [] (StGuitarProcessor& p) { test::showView (p, View::amp); });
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
