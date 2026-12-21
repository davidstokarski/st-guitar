#pragma once
#include "PedalKit.h"

namespace stg
{

/** The tuner (the footer's Tuner opens it; the output is muted while it is open): a floating panel in the line kit's red over
    the view, the note that rings with its octave, how far it is off in cents ("+3 ct") and a scale from -50 to +50 cents
    with a lit marker that glides to the reading. In tune (within 3 cents) the note and the middle of the scale light up.
    It eases in and out with Engine::tunerOpen; its × closes it.

    A child of the editor's content (window coordinates), drawn in the pictures' units. */
class TunerView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TunerView (StGuitarProcessor&);
    ~TunerView() override;

    /** Once per frame: opens and closes with the engine's tunerOpen, follows the reading. */
    void tick (double dt);
    /** What it shows (the engine's reading, or one held for pictures and tests). */
    void show (Tuner::Reading, double dt);
    /** Shows this reading instead of the engine's (pictures, tests); note -1 lets go. */
    void hold (Tuner::Reading r) { held = r; }

    /** The panel in the pictures' units (1600 x 1018). */
    static juce::Rectangle<float> panel() noexcept { return { 500.0f, 372.0f, 600.0f, 300.0f }; }
    float getPresence() const noexcept { return presence.current; }
    /** "E2", or "" while nothing rings. */
    juce::String noteText() const;
    float getCents() const noexcept { return cents.current; }
    bool isInTune() const noexcept;
    /** The note's name: "C", "C#" .. "B", and its octave. */
    static juce::String noteName (int midi);
    static int noteOctave (int midi) noexcept { return midi / 12 - 1; }

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    /** Closes it (as the footer's Tuner does). */
    void close();

private:
    StGuitarProcessor& proc;
    art::LineArt frame;
    CachedPicture framePicture;                          // the frame at its one level: one image
    st::Animated presence, cents, reading, tuned, closeHover;
    int note = -1;
    float quiet = 0.0f;
    Tuner::Reading held;
    juce::String paintedText;
    float paintedMarker = 0.0f;
    juce::AffineTransform mapping;                       // pictures' units to local

    static constexpr float margin = 30.0f;               // pictures' units of room round the panel for its shadow
    void build();
    void place();
    float markerX (float ct) const noexcept;
    juce::Rectangle<float> closeArea() const noexcept;
};

} // namespace stg
