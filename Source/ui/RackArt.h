#pragma once
#include "PedalKit.h"

namespace stg
{

/** A unit in the rack (picture 1G; `rack` in docs/design/mockup/gtr/hw.mjs): ears with screws and grip dots, the panel lined
    in to its controls, its name engraved, the On lamp, a lit window and the unit's knobs, in its colour, glowing with its
    level, grey and dark while it is off.

        Compressor (orange)  a needle meter of the gain reduction, live from the engine
        Delay (blue)         the time in ms and, while Sync is on, its note, beside them a lamp for each kind of delay to click;
                             Sync and Ping-pong switches
        Reverb (purple)      a lamp for each kind of space to click; Hold, a button with a lamp in it
        Chorus (sea green)   the voices as they sway, live from the engine, beside them a lamp for each mode to click

    The knobs stand in six columns, the same in every unit; where there are more than six, the lesser ones stand two over each
    other. What only some kinds have comes and goes with the kind, and a large knob above it makes room, small and further up:
    Mod for Diffusion or Dwell, Decay for Shimmer's own knob. So no kind leaves a gap. Hold rests where it does nothing. Beside a
    Duck knob a small lamp shows how far the effect is held down; the lamp in Hold burns while a tail is really held.

    Built once (art units: the unit's top left at 0, 0; 1000 x 158, the pictures' numbers), then only composited: the
    component moves in the rack without drawing again. Drag it by its ears to move it, double-click it to turn it
    on or off, right-click it for its menu (the view does both: onLift / onDrag / onDrop, onMenu). */
class RackUnit : public Hardware
{
public:
    RackUnit (StGuitarProcessor&, RackId);
    RackId getUnit() const noexcept { return unit; }

    /** A unit (art units) and its ears. */
    static constexpr float width = 1000.0f, height = 158.0f, ear = 46.0f;
    /** The window (art units). */
    juce::Rectangle<float> window() const noexcept { return { ear + 74.0f, 38.0f, unit == RackId::chorus ? 288.0f : 202.0f, height - 62.0f }; }
    juce::Point<float> lampAt() const noexcept { return { ear + 36.0f, height * 0.5f + 4.0f }; }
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
    juce::String getTooltip() override { return tooltipAt (getMouseXYRelative().toFloat()); }
    /** What it says of itself beside its controls (local coordinates). */
    juce::String tooltipAt (juce::Point<float>) const;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** Where the lamp of choice `i` is (art units). */
    juce::Point<float> lampPoint (int i) const { return lamps.at[(size_t) i]; }
    /** How far a control is there, 0 (gone: another kind) .. 1. */
    float presenceOf (const juce::String& paramId) const;
    /** How brightly the lamp beside Duck burns, 0..1. */
    float getDuckLamp() const noexcept { return ducking.current; }
    /** Likewise the lamp in Hold. */
    float getHoldLamp() const noexcept { return holding.current; }

private:
    const RackId unit;
    bool pressed = false, lifted = false;
    st::Animated needle;                                     // degrees
    /** The lamps in the window that choose a kind (the delay's, the reverb's, the chorus's modes). */
    struct Lamps
    {
        juce::String id;                                     // the choice; empty: this unit has none
        std::vector<juce::Point<float>> at;                  // art units
        std::vector<st::Animated> lit;
        float light = 25.0f;                                 // how far their light reaches
    } lamps;
    int chosenLamp() const;
    /** A control that is not always there, or only rests, with its caption: it eases in and out. */
    struct Guest
    {
        HardwareControl* control;
        std::function<bool()> wanted;
        float rest;                                          // how much of it stays when it isn't
        InkText caption;
        st::Animated amount;
    };
    std::vector<std::unique_ptr<Guest>> guests;
    Guest& addGuest (HardwareControl&, float rest, std::function<bool()> wanted);
    static void showGuest (Guest&);
    bool canHold() const;                                    // this kind of space has Hold
    bool isOnRestingHold (juce::Point<float> local) const;
    juce::Point<float> duckLamp, holdLamp;                   // art units
    static constexpr float duckLampSize = 2.6f, holdLampSize = 5.0f;
    st::Animated ducking, holding;                           // how bright they are
    float shownDucking = 0.0f;                               // (what is shown of what the sound moves: only tick() changes these)
    uint32_t heardTo = 0;                                    // of the engine's level history: whether it runs
    double sinceAudio = 0.0;
    st::Animated swing;                                      // the Chorus's waves: how high, and where in their turn
    float shownTurn = 0.0f;
    void paintWaves (juce::Graphics&);
    int shownKind = -1;                                      // the kind the tooltips speak of
    void speakOf (int kind);
    juce::String shownTime, shownNote;
    CachedPicture timeGlow, timeText;
    InkText noteInk;
    float shownNeedle = 0.0f;
    void build();
    void setReadout (const juce::String& time, const juce::String& note);
    juce::Rectangle<int> windowInLocal() const;
};

} // namespace stg
