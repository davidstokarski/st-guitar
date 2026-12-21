#pragma once
#include "PedalKit.h"

namespace stg
{

/** A pedal on the board (picture 1A; `pedal` in docs/design/mockup/gtr/hw.mjs): the enclosure seen a little from above
    with its front band showing, In / 9V / Out jacks on top, its knobs (Drive and Level, Tone between them), the lamp, its
    name in outlined letters with the line under it, the footswitch, and lines from the edge in to the controls; all drawn
    in the pedal's colour, glowing with its level, grey and dark while it is off.

    Built once (art units: the enclosure's top left at 0, 0; the pictures' numbers), then only composited: the component
    moves on the board without drawing again. Its footswitch turns it on and off; drag the enclosure to move it along the
    board, right-click it for its menu (the view does both: onLift / onDrag / onDrop, onMenu). */
class PedalUnit : public Hardware
{
public:
    PedalUnit (StGuitarProcessor&, PedalId);
    PedalId getPedal() const noexcept { return pedal; }

    /** The enclosure (art units): 280 x 470, its front band 18 below. */
    static constexpr float width = 280.0f, height = 470.0f, front = 18.0f, radius = 22.0f;
    /** The lamp and the footswitch (art units). */
    juce::Point<float> lampAt() const noexcept { return { width * 0.5f, 238.0f }; }
    juce::Point<float> footswitchAt() const noexcept { return { width * 0.5f, 400.0f }; }

    /** Dragging the enclosure: x is the pointer in the parent's coordinates. */
    std::function<void (float x)> onLift, onDrag;
    std::function<void()> onDrop, onMenu;
    void setLifted (bool l) { lifted = l; }
    bool isLifted() const noexcept { return lifted; }

    void paintLive (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    const PedalId pedal;
    bool pressed = false, lifted = false;
    void build();
};

} // namespace stg
