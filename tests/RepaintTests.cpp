#include "Harness.h"
#include <st_shell/testing/st_pictures.h>

using namespace stg;

// What a pedal or a rack unit keeps on the screen while only parts of it are painted again (a knob, a window, a lamp), against
// all of it drawn anew: whatever changes, the parts always show one and the same state.
namespace
{
    /** Shows components as a window does: what asked to be painted again is painted, the rest stays as it was. */
    struct Shown : juce::Component
    {
        Shown()
        {
            setOpaque (true);
            setVisible (true);
            setCachedComponentImage (new Asked (*this));          // (the component owns it)
        }
        void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1b1b1f)); }

        /** Paints what was asked for; true when that was all of it. */
        bool update()
        {
            const auto area = std::exchange (changed, {});
            if (area.isEmpty()) return false;
            if (screen.isNull()) screen = juce::Image (juce::Image::ARGB, getWidth() * 2, getHeight() * 2, true, juce::SoftwareImageType());
            juce::Graphics g (screen);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            g.reduceClipRegion (area);
            paintEntireComponent (g, true);
            return area.containsRectangle (getLocalBounds());
        }

        /** The largest difference (0..255) between what is on the screen and all of it painted anew. */
        int unlikeAnew (const juce::String& what)
        {
            update();
            const auto kept = screen.createCopy();
            repaint();
            update();
            const juce::Image::BitmapData a (kept, juce::Image::BitmapData::readOnly), b (screen, juce::Image::BitmapData::readOnly);
            int most = 0;
            juce::Point<int> where;
            for (int y = 0; y < a.height; ++y)
                for (int x = 0; x < a.width; ++x)
                    for (int c = 0; c < 4; ++c)
                        if (const int d = std::abs ((int) a.getPixelPointer (x, y)[c] - (int) b.getPixelPointer (x, y)[c]); d > most) { most = d; where = { x, y }; }
            if (most > 1) st::testing::saveDifference (kept, screen, where, what);
            return most;
        }

    private:
        struct Asked : juce::CachedComponentImage
        {
            explicit Asked (Shown& s) : owner (s) {}
            void paint (juce::Graphics&) override {}
            bool invalidateAll() override { owner.changed.add (owner.getLocalBounds()); return true; }
            bool invalidate (const juce::Rectangle<int>& r) override { owner.changed.add (r.getIntersection (owner.getLocalBounds())); return true; }
            void releaseResources() override {}
            Shown& owner;
        };
        juce::RectangleList<int> changed;
        juce::Image screen;
    };

    constexpr double frame = 1.0 / 120.0;

    /** A piece of hardware on such a window, over a processor that plays. */
    struct Bench
    {
        StGuitarProcessor& p;
        Hardware& h;
        Shown window;

        Bench (StGuitarProcessor& proc, Hardware& hardware) : p (proc), h (hardware)
        {
            window.setSize (h.getWidth(), h.getHeight());
            window.addAndMakeVisible (h);
            window.update();
        }
        ~Bench() { window.removeChildComponent (&h); }

        /** A part of it asks to be painted, as a knob does that is turned. */
        void touch (int i) { h.repaint (h.getControls()[(size_t) i % h.getControls().size()]->getBounds()); }

        /** `between` runs after a frame and before it is painted: the sound goes on at any time. */
        void frames (int n, const std::function<void (int)>& before, const std::function<void (int)>& between = {})
        {
            for (int i = 0; i < n; ++i)
            {
                before (i);
                h.tick (frame);
                touch (i / 12);
                if (between) between (i);
                window.update();
            }
        }
        void same (const juce::String& after)
        {
            const int most = window.unlikeAnew (after);
            test::check (most <= 1, after + ": every part shows the same state (differs by up to " + juce::String (most) + " of 255)");
        }
    };

    void check (StGuitarProcessor& p, Hardware& h, const juce::String& switchId, const juce::String& name)
    {
        auto& level = p.getEngine().levelOverride;
        test::set (p, switchId, 1.0f);
        level.store (0.9f);
        Bench b (p, h);
        b.frames (60, [] (int) {});
        b.same (name + ", glowing");

        // the level falls more slowly than a whole unit is painted again for
        b.frames (200, [&] (int i) { level.store (0.9f - 0.0025f * (float) i); });
        b.same (name + ", while the level falls slowly and a knob is painted");
        test::check (std::abs (h.glow() - level.load()) < 0.0031f, name + ": it glows as the level says: " + juce::String (h.glow(), 4) + " / " + juce::String (level.load(), 4));

        // it changes between a frame and its painting
        b.frames (12, [&] (int) { level.store (0.4f); }, [&] (int i) { level.store (0.4f + 0.05f * (float) i); });
        b.same (name + ", when the level moves between a frame and its painting");

        // the switch eases, the last bit of it slowly
        level.store (0.8f);
        for (const float on : { 0.0f, 1.0f })
        {
            test::set (p, switchId, on);
            for (const int n : { 6, 30, 30, 120 })
            {
                b.frames (n, [] (int) {});
                b.same (name + (on > 0.5f ? ", easing on" : ", easing off"));
            }
        }
        test::check (juce::exactlyEqual (h.isOn(), 1.0f), name + ": what it shows ends exactly on");
    }
}

static test::Suite partsOfHardware ("views: a part of a pedal or a unit painted alone leaves no seam", []
{
    auto p = test::prepared();
    for (int i = 0; i < (int) PedalId::count; ++i)
    {
        PedalUnit pedal (*p, (PedalId) i);
        check (*p, pedal, pedalSwitch ((PedalId) i), pedalName ((PedalId) i));
    }
    for (int i = 0; i < (int) RackId::count; ++i)
    {
        RackUnit unit (*p, (RackId) i);
        check (*p, unit, rackSwitch ((RackId) i), rackName ((RackId) i));
    }
});

// The needle, the waves, the lamps: what the engine moves while it plays, also between a frame and its painting.
static test::Suite partsThatPlay ("views: what the sound moves in a unit is painted whole", []
{
    auto playing = [] (StGuitarProcessor& p, Hardware& h, const juce::String& name)
    {
        p.getEngine().levelOverride.store (0.6f);
        Bench b (p, h);
        for (int round = 0; round < 6; ++round)
        {
            b.frames (23, [&] (int) { test::runGuitar (p, 1); }, [&] (int) { test::runGuitar (p, 1); });
            b.same (name + ", playing");
        }
    };
    {
        auto p = test::prepared();
        p->setRack (rackFromText ("chorus,delay,reverb,comp"));
        for (auto* id : { "cho_on", "dly_on", "rev_on", "cmp_on" }) test::set (*p, id, 1.0f);
        for (auto* id : { &ids::delayDuck, &ids::reverbDuck }) p->param (*id).setValueNotifyingHost (1.0f);
        test::set (*p, ids::compThresh, -40.0f);
        for (int i = 0; i < (int) RackId::count; ++i)
        {
            RackUnit unit (*p, (RackId) i);
            playing (*p, unit, rackName ((RackId) i));
        }
    }
    for (int i = 0; i < (int) PedalId::count; ++i)
    {
        auto p = test::prepared();
        test::set (*p, pedalSwitch ((PedalId) i), 1.0f);
        PedalUnit pedal (*p, (PedalId) i);
        playing (*p, pedal, pedalName ((PedalId) i));
    }
});

// The lamps in a unit are painted alone when they ease: their light has to be inside of what is asked for.
static test::Suite partsOfLamps ("views: the lamp in Hold is painted with all of its light", []
{
    auto p = test::prepared();
    p->setRack (rackFromText ("reverb"));
    test::set (*p, rackSwitch (RackId::reverb), 1.0f);
    test::set (*p, ids::reverbType, (float) (int) ReverbType::cloud);
    p->getEngine().levelOverride.store (0.6f);
    RackUnit unit (*p, RackId::reverb);
    Bench b (*p, unit);
    b.frames (120, [&] (int) { test::runGuitar (*p, 1); });
    b.same ("Hold, dark");
    for (const bool held : { true, false })
    {
        test::set (*p, ids::reverbHold, held ? 1.0f : 0.0f);
        for (int i = 0; i < 200; ++i)
        {
            test::runGuitar (*p, 1);
            unit.tick (frame);
            b.window.update();
        }
        test::check (held ? unit.getHoldLamp() > 0.99f : unit.getHoldLamp() < 0.01f, held ? "Hold burns" : "Hold is out again");
        b.same (held ? "Hold, lit" : "Hold, let go");
    }
});
