#include "Harness.h"
#include "Guitar.h"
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
    test::Shot opening ("1_opening", [] (StGuitarProcessor& p) { test::loadFactoryPreset (p, "Just the Amp"); });
    test::Shot openEq  ("1_opening_eq", [] (StGuitarProcessor& p) { test::loadFactoryPreset (p, "Just the Amp"); test::showView (p, View::eq); });
    test::Shot openFx  ("1_opening_effects", [] (StGuitarProcessor& p) { test::loadFactoryPreset (p, "Just the Amp"); test::showView (p, View::effects); });
    test::Shot eq      ("1F_eq",      [] (StGuitarProcessor& p) { test::pictureEq (p); test::showView (p, View::eq); });
    /** Every unit of the rack on and at its defaults, as drawn (the preset a new instance starts on plays without the delay). */
    void rackAtWork (StGuitarProcessor& p)
    {
        for (auto* prm : p.getParameters())
            if (auto* q = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
                for (auto* unit : { "cmp_", "dly_", "rev_", "cho_" })
                    if (q->paramID.startsWith (unit)) q->setValueNotifyingHost (q->getDefaultValue());
    }
    test::Shot effects ("1G_effects", [] (StGuitarProcessor& p) { test::showView (p, View::effects); rackAtWork (p); });
    // the kinds of delay and reverb, each with what only it has
    void rackWith (StGuitarProcessor& p, ChorusMode c, DelayType d, ReverbType r)
    {
        test::showView (p, View::effects);
        rackAtWork (p);
        p.setRack (rackFromText ("chorus,delay,reverb"));
        test::set (p, ids::chorusMode, (float) c);
        test::set (p, ids::delayType, (float) d);
        test::set (p, ids::reverbType, (float) r);
    }
    test::Shot springs ("3V_effects_spring", [] (StGuitarProcessor& p)
    {
        rackWith (p, ChorusMode::ensemble, DelayType::reverse, ReverbType::spring);
        test::set (p, ids::delaySync, 0.0f);
    });
    test::Shot ducking ("3W_effects_shimmer_ducking", [] (StGuitarProcessor& p)
    {
        rackWith (p, ChorusMode::classic, DelayType::smear, ReverbType::shimmer);
        test::set (p, ids::delayDuck, 70.0f);
        test::set (p, ids::reverbDuck, 70.0f);
    }, [] (StGuitarEditor& e) { test::set (e.getViewState().processor(), ids::reverbHold, 1.0f); });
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
    /** Plays a riff for so many frames of the window. */
    void playRiff (StGuitarEditor& e, int frames, float level)
    {
        e.driveFramesManually();
        auto& p = e.getViewState().processor();
        juce::AudioBuffer<float> b (2, 800);
        juce::MidiBuffer midi;
        const double sr = p.getSampleRateOrDefault();
        double t = 0.0, phase = 0.0, since = 9.0;
        for (int k = 0; k < frames; ++k)
        {
            for (int i = 0; i < b.getNumSamples(); ++i, t += 1.0 / sr)
            {
                const double beat = std::fmod (t, 2.4);
                since += 1.0 / sr;
                for (double hit : { 0.0, 0.3, 0.6, 0.75, 0.9, 1.2, 1.8 }) if (std::abs (beat - hit) < 0.5 / sr) since = 0.0;
                phase += 82.4 / sr;
                double x = 0.0;
                for (int h = 1; h < 12; ++h) x += std::sin (juce::MathConstants<double>::twoPi * phase * h) * std::exp (-since / (beat < 1.2 ? 0.06 : 0.28) * (1.0 + 0.12 * h)) / h;
                b.setSample (0, i, level * (float) x);
                b.setSample (1, i, level * (float) x);
            }
            p.processBlock (b, midi);
            e.stepFrame (1.0 / 60.0);
        }
    }
    /** Strums the test guitar for so many frames of the window; at level 0 it rests. One side: only the left input plays. */
    void strum (StGuitarEditor& e, int frames, float level = 1.0f, bool oneSide = false)
    {
        e.driveFramesManually();
        auto& p = e.getViewState().processor();
        TestGuitar guitar;
        juce::AudioBuffer<float> b (2, 800);
        juce::MidiBuffer midi;
        for (int k = 0; k < frames; ++k)
        {
            guitar.render (b, p.getSampleRateOrDefault());
            b.applyGain (level);
            if (oneSide) b.clear (1, 0, b.getNumSamples());
            p.processBlock (b, midi);
            e.stepFrame (1.0 / 60.0);
        }
    }
    // the Doubler's panel over the guitar
    void doubled (StGuitarEditor& e, int frames, float level = 1.0f)
    {
        e.getDoublerPanel().setOpen (true);
        strum (e, frames, level);
    }
    test::Shot doublerOn   ("4D_doubler_panel", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::doublerOn, 1.0f); }, [] (StGuitarEditor& e) { doubled (e, 160); });
    // over the names on each of the other amps
    std::function<void (StGuitarProcessor&)> doublerOver (int model)
    {
        return [model] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::ampModel, (float) model); test::set (p, ids::doublerOn, 1.0f); };
    }
    void doubledBriefly (StGuitarEditor& e) { doubled (e, 160); }
    test::Shot doublerReaper ("4D_doubler_over_reaper", doublerOver (1), doubledBriefly);
    test::Shot doublerChime  ("4D_doubler_over_chime", doublerOver (2), doubledBriefly);
    test::Shot doublerGlass  ("4D_doubler_over_glass", doublerOver (3), doubledBriefly);
    test::Shot doublerStorm  ("4D_doubler_over_storm", doublerOver (4), doubledBriefly);
    test::Shot doublerNear ("4E_doubler_loose_narrow", [] (StGuitarProcessor& p) { test::showView (p, View::effects); test::set (p, ids::doublerOn, 1.0f); test::set (p, ids::doublerTime, 18.0f); test::set (p, ids::doublerLoose, 90.0f); test::set (p, ids::doublerWidth, 35.0f); }, [] (StGuitarEditor& e) { doubled (e, 168); });
    test::Shot doublerRest ("4F_doubler_at_rest", [] (StGuitarProcessor& p) { test::showView (p, View::cab); test::set (p, ids::doublerOn, 1.0f); }, [] (StGuitarEditor& e) { doubled (e, 200, 0.0f); });
    test::Shot doublerOff  ("4G_doubler_off", [] (StGuitarProcessor& p) { test::showView (p, View::amp); }, [] (StGuitarEditor& e) { doubled (e, 160); });
    // the bar: "Set Input Level" while it listens and once it is done; what is lit when something is wrong with the level or the
    // guitar is not what is heard
    test::Shot inputListens ("4K_input_level", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::inputChannel, 1.0f); },
                             [] (StGuitarEditor& e) { e.getBar().inputLevel.start(); playRiff (e, 160, 0.06f); });
    test::Shot inputFound   ("4L_input_level_found", [] (StGuitarProcessor& p) { test::showView (p, View::pedals); },
                             [] (StGuitarEditor& e) { e.getBar().inputLevel.start(); playRiff (e, 300, 0.06f); });
    // the tuner before the first note
    test::Shot tunerWaits   ("3U_tuner_waiting", [] (StGuitarProcessor& p) { test::showView (p, View::effects); p.getEngine().tunerOpen.store (true); },
                             [] (StGuitarEditor& e) { playRiff (e, 300, 0.0f); });
    test::Shot marks        ("4M_bar_marks", [] (StGuitarProcessor& p) { test::showView (p, View::amp); test::set (p, ids::gateListen, 1.0f); test::set (p, ids::inputGain, 9.0f); p.getEngine().tunerOpen.store (true); },
                             [] (StGuitarEditor& e) { playRiff (e, 80, 0.4f); });
    // the guitar in one input: Auto says which, and the label names it
    test::Shot oneSided     ("4N_input_left_now", [] (StGuitarProcessor& p) { test::showView (p, View::amp); }, [] (StGuitarEditor& e) { strum (e, 240, 1.0f, true); });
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
