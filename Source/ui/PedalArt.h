#pragma once
#include "PedalKit.h"

namespace stg
{

/** A pedal on the board (picture 1A; `pedal` in docs/design/mockup/gtr/hw.mjs): the enclosure seen a little from above
    with its front band showing, In / 9V / Out jacks on top, its knobs, the lamp, its name in outlined letters with the line
    under it, the footswitch, and lines from the edge in to the controls; all drawn in the pedal's colour, glowing with its
    level, a low tint of it while it is off.

    The Drive is the big one with three knobs. The others are narrower, so that more of them show at once: Growl, Chug and
    Thicken have two knobs over a small picture of what they do, Squeeze six and a row of lights for its gain reduction,
    Transpose one with its semitones in figures under it, Ember three in a row over a fire of nested lines with sparks above it,
    Swirl one large knob in the eye of a whirl of lines, along which small lights run out and back as the sweep goes up and down,
    with a small switch beside the lamp, Bend a treadle (drag it up to press the toe down) with its range and switch above it.

    Built once (art units: the enclosure's top left at 0, 0; the pictures' numbers), then only composited: the component
    moves on the board without drawing again. Its footswitch or a double-click beside its
    controls turns it on and off; drag the enclosure to move it along the
    board, right-click it for its menu (the view does both: onLift / onDrag / onDrop, onMenu). */
class PedalUnit : public Hardware
{
public:
    PedalUnit (StGuitarProcessor&, PedalId);
    PedalId getPedal() const noexcept { return pedal; }

    /** The enclosure (art units): 280 (the Drive), 236 (Bend, Ember), 232 (Squeeze) or 180 x 470, its front band 18 below. */
    static float widthOf (PedalId) noexcept;
    float getArtWidth() const noexcept { return width; }
    static constexpr float height = 470.0f, front = 18.0f, radius = 22.0f;
    /** The lamp and the footswitch (art units). */
    juce::Point<float> lampAt() const noexcept;
    juce::Point<float> footswitchAt() const noexcept;

    /** Dragging the enclosure: x is the pointer in the parent's coordinates. */
    std::function<void (float x)> onLift, onDrag;
    std::function<void()> onDrop, onMenu;
    void setLifted (bool l) { lifted = l; }
    bool isLifted() const noexcept { return lifted; }

    void tick (double dt) override;
    void paintLive (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    const PedalId pedal;
    const float width;
    bool pressed = false, lifted = false;
    // Squeeze's lights: how far it turns down (dB), eased for the eye
    static constexpr std::array<float, 8> reductionSteps { 1.0f, 2.0f, 3.0f, 5.0f, 7.0f, 10.0f, 14.0f, 20.0f };
    st::Animated reduction;
    float shownReduction = 0.0f;                       // only tick() moves it
    juce::Point<float> reductionLight (int) const noexcept;
    void build();
    /** A knob with its caption, `captionY` its baseline (0: right under the knob). */
    HardwareControl& addKnob (const juce::String& id, float x, float y, float r, const char* caption, const juce::String& tooltip, float captionY = 0.0f);
    /** The caption of a control: a knob's gives way to the value while it is touched. */
    void addCaption (HardwareControl&, const char* caption, float x, float baseline);
    void fire (float x, float floor);
    // Swirl's whirl: its arms, and how far out the lights on them are (0..1)
    static constexpr int whirlArms = 7;
    static constexpr float whirlFrom = 45.0f, whirlTo = 71.0f;
    float sweep = 0.5f;
    juce::Point<float> whirlEye() const noexcept { return { width * 0.5f, 108.0f }; }
    juce::Point<float> whirlPoint (int arm, float along) const noexcept;
    void whirl();
    void footswitch (float x, float y, const juce::String& tooltip);
    std::vector<art::Feature> feats;                   // what the lines flow round
};

} // namespace stg
