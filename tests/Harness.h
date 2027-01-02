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
/** For what this machine can't test: says so, and the last line counts it. */
void skip (const juce::String& what);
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
/** The EQ as its picture draws it, all six bands at work and one of them dynamic: the parameters' own defaults (a new session's bells are flat). */
void pictureEq (StGuitarProcessor&);
float get (StGuitarProcessor&, const juce::String& id);
/** The text a parameter shows for a plain value. */
juce::String text (StGuitarProcessor&, const juce::String& id, float plainValue);
/** The view the window opens with, and every part glowing at 0.7 (as the pictures). */
void showView (StGuitarProcessor&, stg::View);
/** Plays `blocks` blocks of the test guitar (tests/Guitar.h) through the plug-in (continues between calls, and starts anew with each
    suite: what one plays doesn't depend on those that ran before it). */
void runGuitar (StGuitarProcessor&, int blocks, int blockSize = 512);
/** One of the factory presets, by its name. */
void loadFactoryPreset (StGuitarProcessor&, const juce::String& name);
/** A processor prepared to play (stereo or mono in, stereo out). */
std::unique_ptr<StGuitarProcessor> prepared (double sampleRate = 48000.0, int blockSize = 512, int inputs = 2);
/** Plays a moment of silence and waits for the cab: it asks for what it needs with the first block. Without this a slow machine starts to
    listen while the cab before still plays. */
void waitForCab (StGuitarProcessor&);
/** Runs the message loop, so that timers and what is put off for later get their turn. */
void runMessages (double seconds);
/** A saved session with something changed in it. */
juce::MemoryBlock changed (const juce::MemoryBlock& saved, const std::function<void (juce::XmlElement&)>& change);
/** What this system sends for a turn that a Mac would send like this: a mouse's notch is never smaller than 0.23 on Windows, and a
    trackpad's moves add up to four times as much there (ui/Wheel.h). */
juce::MouseWheelDetails wheelMove (float dx, float dy, bool smooth = false, bool inertial = false, bool reversed = false);
/** Milliseconds of work of this thread, for timing drawing (clock time on Windows). */
double threadMs();
/** The least it took this thread in several runs, in ms: other work on the machine only ever adds to it. */
double leastMs (const std::function<void()>& work, int runs = 3);
/** Whether so many ms are within a limit that holds on a computer with a screen: GitHub's machines get the shell's slack. */
inline bool within (double ms, double limitMs) { return ms < limitMs * st::paintTimeSlack(); }
/** Times a frame: `frame (i)` does the i-th of `count` and returns its ms. A busy machine only ever adds time, so while the
    median is over the limit the same frames are done again, up to five times, and each counts with its least. */
void frameTime (const juce::String& what, double limitMs, int count, const std::function<double (int)>& frame);
/** Runs the window as a screen does: each frame draws what was asked for into `screen` (2x), over what was there. Returns the
    frames that drew something, and the part of the window they drew on average. */
std::pair<int, float> watch (StGuitarEditor&, juce::Image& screen, int frames, const std::function<void (int)>& before);
}
