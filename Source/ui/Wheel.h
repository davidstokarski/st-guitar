#pragma once
#include <st_shell/st_shell.h>

namespace stg
{

/** What a mouse's wheel or a trackpad asks of a control, understood the same way everywhere.

    A mouse's wheel comes in notches. A trackpad sends a stream of small moves that follow the fingers, up or to the right for
    more: 512 points of them, a long swipe, are a control's whole travel. When the fingers have left it, more moves come, dying
    away; they are for pages that scroll, and move nothing here. With Shift both are fine.

    Each control keeps one of these: it remembers the swipe that is going on. */
class Wheel
{
public:
    /** A turn is over when nothing has come for so long. */
    static constexpr int endsAfterMs = 250;

    struct Move
    {
        int notch = 0;              // the wheel: up +1, down -1
        float size = 0.0f;          // how hard it was turned
        float glide = 0.0f;         // the trackpad: part of the whole travel
        bool fine = false;
        explicit operator bool() const noexcept { return notch != 0 || std::abs (glide) > 0.0f; }
    };

    Move read (const juce::MouseWheelDetails& w, juce::ModifierKeys mods) noexcept
    {
        Move m;
        m.fine = mods.isShiftDown();
        if (w.isInertial) { swipeEnded(); return m; }
        const float turned = w.isReversed ? -1.0f : 1.0f;
        if (! isGlide (w))
        {
            // with Shift held the system hands a wheel's turn over as one to the side, up still positive
            const bool swapped = m.fine && juce::exactlyEqual (w.deltaY, 0.0f);
            const float d = turned * (swapped ? w.deltaX : std::abs (w.deltaY) >= std::abs (w.deltaX) ? w.deltaY : -w.deltaX);
            m.notch = d > 0.0f ? 1 : d < 0.0f ? -1 : 0;
            m.size = std::abs (d);
            return m;
        }
        // the direction of the whole swipe so far, or a slanting one would jump between both
        alongX += std::abs (w.deltaX);
        alongY += std::abs (w.deltaY);
        m.glide = turned * (alongY >= alongX ? w.deltaY : -w.deltaX) * perDelta * (m.fine ? 0.1f : 1.0f);
        return m;
    }

    /** For what has places instead of a travel (a switch, a list): one step for a notch, one for a clear swipe however long it is, none for a
        touch. */
    int step (const Move& m) noexcept
    {
        if (m.notch != 0) return m.notch;
        swiped += m.glide * (m.fine ? 10.0f : 1.0f);
        if (stepped || std::abs (swiped) < clearSwipe) return 0;
        stepped = true;
        return swiped > 0.0f ? 1 : -1;
    }

    /** The fingers have left it, or the turn is over: the next move starts a new swipe. */
    void swipeEnded() noexcept
    {
        alongX = alongY = swiped = 0.0f;
        stepped = false;
    }

private:
   #if JUCE_WINDOWS
    // there a notch is about 0.5, and a touchpad sends pieces of it that nothing marks
    static constexpr float smallestNotch = 0.2f, perDelta = 0.25f;
    static bool isGlide (const juce::MouseWheelDetails& w) noexcept { return w.isSmooth || juce::jmax (std::abs (w.deltaX), std::abs (w.deltaY)) < smallestNotch; }
   #else
    static constexpr float perDelta = 1.0f;
    static bool isGlide (const juce::MouseWheelDetails& w) noexcept { return w.isSmooth; }
   #endif
    static constexpr float clearSwipe = 0.06f;      // some 30 points
    float alongX = 0.0f, alongY = 0.0f, swiped = 0.0f;
    bool stepped = false;
};

} // namespace stg
