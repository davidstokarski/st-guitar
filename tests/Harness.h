#pragma once
#include <PluginProcessor.h>
#include <ui/Editor.h>
#include <st_shell/testing/st_test_app.h>
#include <iostream>

// Suites and snapshot jobs register themselves from any tests/*.cpp:
//   static test::Suite s ("engine: silence", [] { test::check (ok, "what"); });
//   static test::Shot  t ("1B_amp", [] (StGuitarProcessor& p) { test::showView (p, stg::View::amp); });
// StGuitarPluginTests                   runs every suite
//   --list                              prints suite names
//   --only <text>[,<text>...]           suites whose name contains a text
//   --snapshot <dir> [--shot <text>]    renders the editor states to PNG (2x)
namespace test
{
void check (bool ok, const juce::String& what);       // prints failures, counts both
/** True when presets and settings written by the tests cannot end up among the user's own (always on macOS). */
bool homeIsScratch();
struct Suite { Suite (const char* name, std::function<void()> run); };
struct Shot
{
    /** setup: before the window opens. afterOpen: a moment later, with the window. scale: of the window. */
    Shot (const char* name, std::function<void (StGuitarProcessor&)> setup, std::function<void (StGuitarEditor&)> afterOpen = {}, float scale = 1.0f, int ticks = 60);
};
/** A picture of something else than the window (already sized by `make`), over the same running music. */
using MakeView = std::function<std::unique_ptr<juce::Component> (StGuitarProcessor&)>;
struct ViewShot { ViewShot (const char* name, std::function<void (StGuitarProcessor&)> setup, MakeView make, int ticks = 60); };

/** Sets a parameter to a plain value, as a host would. */
void set (StGuitarProcessor&, const juce::String& id, float plainValue);
float get (StGuitarProcessor&, const juce::String& id);
/** The text a parameter shows for a plain value. */
juce::String text (StGuitarProcessor&, const juce::String& id, float plainValue);
/** The view the window opens with, and every part glowing at 0.7 (as the pictures). */
void showView (StGuitarProcessor&, stg::View);
/** Plays `blocks` blocks of the test guitar (tests/Guitar.h) through the plug-in (continues between calls). */
void runGuitar (StGuitarProcessor&, int blocks, int blockSize = 512);
/** A processor prepared to play (stereo or mono in, stereo out). */
std::unique_ptr<StGuitarProcessor> prepared (double sampleRate = 48000.0, int blockSize = 512, int inputs = 2);
/** Milliseconds of work of this thread, for timing drawing (clock time on Windows). */
double threadMs();
}
