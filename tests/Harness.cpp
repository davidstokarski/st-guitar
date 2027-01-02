#include "Harness.h"
#include <st_shell/testing/st_load.h>
#include "Guitar.h"
#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
 #include <filesystem>
 #include <unistd.h>
#endif
#if ! JUCE_WINDOWS
 #include <time.h>
#endif

namespace test
{
namespace
{
    struct S { juce::String name; std::function<void()> run; };
    struct J { juce::String name; std::function<void (StGuitarProcessor&)> setup; std::function<void (StGuitarEditor&)> afterOpen; float scale; int ticks; MakeView make; };
    std::vector<S>& suites() { static std::vector<S> v; return v; }
    std::vector<J>& shots()  { static std::vector<J> v; return v; }
    int passed = 0, failed = 0, skips = 0;
    TestGuitar guitar;                          // what runGuitar plays
    juce::File shotDir;
    juce::String shotFilter;
}

void check (bool ok, const juce::String& what)
{
    if (ok) { ++passed; return; }
    ++failed;
    std::cout << "  FAILED: " << what << std::endl;
}

void skip (const juce::String& what)
{
    ++skips;
    std::cout << "  SKIPPED: " << what << std::endl;
}

bool homeIsScratch()
{
   #if JUCE_MAC
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFileName().startsWith ("st-guitar-tests-");
   #else
    return juce::SystemStats::getEnvironmentVariable ("CI", {}).isNotEmpty();   // a throw-away machine
   #endif
}

Suite::Suite (const char* name, std::function<void()> run) { suites().push_back ({ name, std::move (run) }); }
Shot::Shot (const char* name, std::function<void (StGuitarProcessor&)> setup, std::function<void (StGuitarEditor&)> afterOpen, float scale, int ticks)
{
    shots().push_back ({ name, std::move (setup), std::move (afterOpen), scale, ticks, {} });
}
ViewShot::ViewShot (const char* name, std::function<void (StGuitarProcessor&)> setup, MakeView make, int ticks)
{
    shots().push_back ({ name, std::move (setup), {}, 1.0f, ticks, std::move (make) });
}

void pictureEq (StGuitarProcessor& p)
{
    for (int b = 0; b < 6; ++b)
        for (const char* suffix : { "freq", "gain", "q", "dyn_range" })
            if (auto& prm = p.param (stg::ids::band (b, suffix)); ! juce::exactlyEqual (prm.getValue(), prm.getDefaultValue())) prm.setValueNotifyingHost (prm.getDefaultValue());
    p.apvts.copyState();
    p.undoManager.clearUndoHistory();
}
void set (StGuitarProcessor& p, const juce::String& id, float v) { auto& prm = p.param (id); prm.setValueNotifyingHost (prm.convertTo0to1 (v)); }
float get (StGuitarProcessor& p, const juce::String& id) { auto& prm = p.param (id); return prm.convertFrom0to1 (prm.getValue()); }
juce::String text (StGuitarProcessor& p, const juce::String& id, float v) { auto& prm = p.param (id); return prm.getText (prm.convertTo0to1 (v), 64); }

void showView (StGuitarProcessor& p, stg::View v)
{
    p.uiState.setProperty ("view", (int) v, nullptr);
    p.getEngine().levelOverride.store (0.7f);
}

void loadFactoryPreset (StGuitarProcessor& p, const juce::String& name)
{
    const auto& all = p.presets.getPresets();
    for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].isFactory && all[(size_t) i].name == name) { p.presets.loadPreset (i); return; }
    check (false, "there is no preset called " + name);
}

std::unique_ptr<StGuitarProcessor> prepared (double sampleRate, int blockSize, int inputs)
{
    auto p = std::make_unique<StGuitarProcessor>();
    loadFactoryPreset (*p, "Heavy Rhythm");
    p->setPlayConfigDetails (inputs, 2, sampleRate, blockSize);
    p->prepareToPlay (sampleRate, blockSize);
    return p;
}

void runGuitar (StGuitarProcessor& p, int blocks, int blockSize)
{
    juce::AudioBuffer<float> b (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), blockSize);
    juce::MidiBuffer midi;
    for (int k = 0; k < blocks; ++k)
    {
        guitar.render (b, p.getSampleRateOrDefault());
        p.processBlock (b, midi);
    }
}

//==============================================================================
namespace
{
    struct Snapshots : juce::Timer
    {
        std::unique_ptr<StGuitarProcessor> p;
        std::unique_ptr<juce::Component> ed;
        size_t index = 0;
        int ticks = 0;
        bool opened = false;

        void timerCallback() override
        {
            auto& jobs = shots();
            while (ed == nullptr && index < jobs.size() && shotFilter.isNotEmpty() && ! jobs[index].name.contains (shotFilter)) ++index;
            if (index >= jobs.size()) { stopTimer(); juce::JUCEApplicationBase::quit(); return; }
            auto& j = jobs[index];
            if (ed == nullptr)
            {
                p = std::make_unique<StGuitarProcessor>();
                loadFactoryPreset (*p, "Heavy Rhythm");
                p->setPlayConfigDetails (2, 2, 48000.0, 512);
                p->prepareToPlay (48000.0, 512);
                if (j.setup) j.setup (*p);
                p->applyPendingChanges();
                runGuitar (*p, 200);
                if (j.make) ed = j.make (*p);
                else
                {
                    ed.reset (p->createEditor());
                    ed->setSize (juce::roundToInt ((float) StGuitarEditor::designWidth * j.scale), juce::roundToInt ((float) StGuitarEditor::designHeight * j.scale));
                }
                ticks = 0;
                opened = false;
            }
            runGuitar (*p, 2);
            if (! opened && ticks > 6) { if (j.afterOpen) j.afterOpen (dynamic_cast<StGuitarEditor&> (*ed)); opened = true; }
            if (++ticks > j.ticks)
            {
                auto file = shotDir.getChildFile (j.name + ".png");
                file.deleteFile();
                juce::FileOutputStream out (file);
                juce::PNGImageFormat().writeImageToStream (ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f), out);
                std::cout << "wrote " << file.getFullPathName() << std::endl;
                ed.reset();
                p.reset();
                ++index;
            }
        }
    };

    struct SnapshotApp : juce::JUCEApplicationBase
    {
        std::unique_ptr<Snapshots> s;
        const juce::String getApplicationName() override { return "StGuitarSnapshots"; }
        const juce::String getApplicationVersion() override { return "1"; }
        bool moreThanOneInstanceAllowed() override { return true; }
        void initialise (const juce::String&) override { shotDir.createDirectory(); s = std::make_unique<Snapshots>(); s->startTimerHz (60); }
        void shutdown() override { s.reset(); }
        void anotherInstanceStarted (const juce::String&) override {}
        void systemRequestedQuit() override { quit(); }
        void suspended() override {}
        void resumed() override {}
        void unhandledException (const std::exception*, const juce::String&, int) override {}
    };
    juce::JUCEApplicationBase* createApp() { return new SnapshotApp(); }

}

static int run (int argc, char** argv)
{
    const juce::StringArray args (argv + 1, argc - 1);
    auto value = [&args] (const char* key) { const int i = args.indexOf (key); return i >= 0 && i + 1 < args.size() ? args[i + 1] : juce::String(); };

    if (args.contains ("--list")) { for (auto& s : suites()) std::cout << s.name << "\n"; return 0; }
    if (args.contains ("--snapshot"))
    {
        shotDir = juce::File::getCurrentWorkingDirectory().getChildFile (value ("--snapshot"));
        shotFilter = value ("--shot");
        juce::JUCEApplicationBase::createInstance = &createApp;
        return st::runTestApp (argc, argv);
    }

    juce::ScopedJuceInitialiser_GUI gui;
    if (args.contains ("--load"))       // processor time while it plays, as a DAW's meter shows it (options: st_load.h)
    {
        StGuitarProcessor p;
        return st::runLoadTool (p, args);
    }
    const auto only = juce::StringArray::fromTokens (value ("--only"), ",", "");
    int ran = 0;
    for (auto& s : suites())
    {
        bool wanted = only.isEmpty();
        for (auto& o : only) wanted = wanted || s.name.containsIgnoreCase (o);
        if (! wanted) continue;
        ++ran;
        const int f0 = failed, p0 = passed;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        std::cout << s.name << std::endl;
        guitar = TestGuitar();
        s.run();
        std::cout << "  " << (failed == f0 ? "ok" : "FAILED") << " (" << (passed - p0) << " passed, " << (failed - f0) << " failed, "
                  << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) << " s)" << std::endl;
    }
    std::cout << (failed == 0 && ran > 0 ? "ALL PASSED" : "FAILED") << " (" << ran << " suites, " << passed << " checks, " << failed << " failures"
              << (skips > 0 ? ", " + juce::String (skips) + " SKIPPED" : juce::String()) << ")" << std::endl;
    return failed == 0 && ran > 0 ? 0 : 1;
}

juce::MemoryBlock changed (const juce::MemoryBlock& saved, const std::function<void (juce::XmlElement&)>& change)
{
    const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
    change (*xml);
    juce::MemoryBlock to;
    juce::AudioProcessor::copyXmlToBinary (*xml, to);
    return to;
}

void runMessages (double seconds)
{
   #if JUCE_MAC
    for (const double end = juce::Time::getMillisecondCounterHiRes() + 1000.0 * seconds; juce::Time::getMillisecondCounterHiRes() < end;)
        CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0.005, false);
   #else
    st::pumpMessages (seconds);
   #endif
}

void waitForCab (StGuitarProcessor& p)
{
    juce::AudioBuffer<float> b (juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), p.getBlockSize());
    juce::MidiBuffer midi;
    b.clear();
    p.processBlock (b, midi);
    p.getEngine().cab.waitForDesigns (5000);            // (no check: some suites call this on threads of their own)
}

juce::MouseWheelDetails wheelMove (float dx, float dy, bool smooth, bool inertial, bool reversed)
{
   #if JUCE_WINDOWS
    const auto sent = [smooth] (float d) { return smooth ? 4.0f * d : juce::exactlyEqual (d, 0.0f) ? 0.0f : std::copysign (juce::jmax (60.0f / 256.0f, std::abs (d)), d); };
   #else
    const auto sent = [] (float d) { return d; };
   #endif
    return { sent (dx), sent (dy), reversed, smooth, inertial };
}

double threadMs()
{
   #if JUCE_WINDOWS
    return juce::Time::getMillisecondCounterHiRes();
   #else
    timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
    return 1000.0 * (double) t.tv_sec + 1.0e-6 * (double) t.tv_nsec;
   #endif
}

double leastMs (const std::function<void()>& work, int runs)
{
    double least = 1.0e9;
    for (int k = 0; k < runs; ++k)
    {
        const double t0 = threadMs();
        work();
        least = juce::jmin (least, threadMs() - t0);
    }
    return least;
}

void frameTime (const juce::String& what, double limitMs, int count, const std::function<double (int)>& frame)
{
    std::vector<double> least ((size_t) count, 1.0e9), sorted;
    double median = 1.0e9, first = 0.0;
    int rounds = 0;
    for (; rounds < 5 && ! within (median, limitMs); ++rounds)
    {
        for (int i = 0; i < count; ++i) least[(size_t) i] = juce::jmin (least[(size_t) i], frame (i));
        sorted = least;
        std::sort (sorted.begin(), sorted.end());
        median = sorted[sorted.size() / 2];
        if (rounds == 0) first = median;
    }
    std::cout << "    " << what << ": " << juce::String (median, 2) << " ms a frame (" << juce::String (sorted.front(), 2) << " to " << juce::String (sorted.back(), 2)
              << (rounds > 1 ? "; " + juce::String (first, 2) + " at first, " + juce::String (rounds) + " rounds" : juce::String()) << "), limit "
              << juce::String (limitMs * st::paintTimeSlack(), 0) << std::endl;
    check (within (median, limitMs), what + ": " + juce::String (median, 2) + " ms a frame, at most " + juce::String (limitMs, 0) + " on a computer with a screen");
}

namespace
{
    /** Stands in for the screen: what is asked to be drawn again since the last time. */
    struct Asked : juce::CachedComponentImage
    {
        juce::RectangleList<int>& area;
        juce::Rectangle<int> all;
        Asked (juce::RectangleList<int>& a, juce::Rectangle<int> r) : area (a), all (r) {}
        void paint (juce::Graphics&) override {}
        bool invalidateAll() override { area.add (all); return true; }
        bool invalidate (const juce::Rectangle<int>& r) override { area.add (r.getIntersection (all)); return true; }
        void releaseResources() override {}
    };
}

std::pair<int, float> watch (StGuitarEditor& ed, juce::Image& screen, int frames, const std::function<void (int)>& before)
{
    auto& content = ed.getContent();
    juce::RectangleList<int> area;
    int drew = 0;
    double part = 0.0;
    for (int i = 0; i < frames; ++i)
    {
        before (i);
        content.setCachedComponentImage (new Asked (area, content.getLocalBounds()));
        area.clear();
        ed.stepFrame (1.0 / 60.0);
        content.setCachedComponentImage (nullptr);
        if (area.isEmpty()) continue;
        ++drew;
        for (auto& r : area) part += (double) (r.getWidth() * r.getHeight()) / (double) (ed.getWidth() * ed.getHeight());
        juce::Graphics g (screen);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        g.reduceClipRegion (area);
        ed.paintEntireComponent (g, false);
    }
    return { drew, (float) (part / juce::jmax (1, drew)) };
}
}

int main (int argc, char** argv)
{
   #if JUCE_MAC
    // Presets and shared settings live in the home folder, and the system does not go by HOME: without this the tests would
    // read (and write) the user's own. Must come before anything asks for the folder.
    const auto home = std::filesystem::temp_directory_path() / ("st-guitar-tests-" + std::to_string (getpid()));
    std::filesystem::create_directories (home / "Library");
    setenv ("CFFIXED_USER_HOME", home.c_str(), 1);
    const int result = test::run (argc, argv);
    std::error_code ignored;
    std::filesystem::remove_all (home, ignored);
    return result;
   #else
    return test::run (argc, argv);
   #endif

}
