#pragma once
#include "PedalKit.h"

namespace stg
{

/** A unit in the rack (picture 1G; `rack` in docs/design/mockup/gtr/hw.mjs): ears with screws and grip dots, the panel lined
    in to its controls, its name engraved, the On lamp, a lit window and the unit's knobs, in its colour, glowing with its
    level, grey and dark while it is off.

        Compressor (orange)  a needle meter of the gain reduction, live from the engine
        Delay (blue)         the time in ms and, while Sync is on, its note; Sync and Ping-pong switches
        Reverb (purple)      Room / Hall / Plate lamps to click

    Built once (art units: the unit's top left at 0, 0; 1000 x 158, the pictures' numbers), then only composited: the
    component moves in the rack without drawing again. Drag it by its ears to move it, double-click it to turn it
    on or off, right-click it for its menu (the view
    does both: onLift / onDrag / onDrop, onMenu). */
class RackUnit : public Hardware
{
public:
    RackUnit (StGuitarProcessor&, RackId);
    RackId getUnit() const noexcept { return unit; }

    /** A unit (art units) and its ears. */
    static constexpr float width = 1000.0f, height = 158.0f, ear = 46.0f;
    /** The window (art units). */
    static juce::Rectangle<float> window() noexcept { return { ear + 86.0f, 38.0f, 180.0f, height - 62.0f }; }
    juce::Point<float> lampAt() const noexcept { return { ear + 38.0f, height * 0.5f + 4.0f }; }
    /** The needle's angle for a gain reduction (dB <= 0): 38 degrees at rest, -38 at -20 dB. */
    static float needleAngle (float reductionDb) noexcept;
    float getNeedle() const noexcept { return needle.current; }
    /** What the delay's window says: the time, and the note or "Not synced". */
    std::pair<juce::String, juce::String> readout() const;

    std::function<void (float y)> onLift, onDrag;
    std::function<void()> onDrop, onMenu;
    void setLifted (bool l) { lifted = l; }
    bool isLifted() const noexcept { return lifted; }
    /** Over its ears (local coordinates). */
    bool isOnEar (juce::Point<float>) const;

    void tick (double dt) override;
    void paintLive (juce::Graphics&) override;
    juce::String getTooltip() override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    const RackId unit;
    bool pressed = false, lifted = false;
    st::Animated needle;                                     // degrees
    std::array<st::Animated, 3> choice;                      // the reverb's lamps
    juce::String shownTime, shownNote;
    CachedPicture timeGlow, timeText;
    InkText noteInk;
    HardwareControl* timeKnob = nullptr;
    HardwareControl* noteKnob = nullptr;
    float paintedNeedle = 0.0f;
    void build();
    void setReadout (const juce::String& time, const juce::String& note);
    juce::Rectangle<int> windowInLocal() const;
};

} // namespace stg
