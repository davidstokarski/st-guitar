#pragma once
#include "ViewState.h"

namespace stg
{

/** One undo step with a name. Whatever was still waiting to be written into the undo history goes into the step before it,
    whatever happens while this exists goes into its own. */
struct EqStep
{
    EqStep (StGuitarProcessor&, const juce::String& name);
    ~EqStep();
    StGuitarProcessor& proc;
    JUCE_DECLARE_NON_COPYABLE (EqStep)
};

/** What can be done with the bands of the EQ, for the display, its panel and their menus alike (ST AG's `eqbands`). Every
    action is one undo step. Message thread. */
namespace eqbands
{
    struct New { Shape shape = Shape::bell; float hz = 1000.0f, gain = 0.0f, q = 1.0f; int slope = 1; };

    bool isUsed (const StGuitarProcessor&, int band);
    float value (const StGuitarProcessor&, int band, const char* suffix);
    int count (const StGuitarProcessor&);
    /** The next free slot, or -1 when all eight are in use. */
    int nextFree (const StGuitarProcessor&);
    /** The used bands from low to high. */
    juce::Array<int> inOrder (const StGuitarProcessor&);

    inline bool isCut (Shape s) noexcept { return s == Shape::lowCut || s == Shape::highCut; }
    /** The band a place in the display asks for: a low cut at the far left, shelves near the ends, a bell elsewhere. */
    New forPlace (float hz, float gainDb);

    /** Sets a value of a band without a gesture of its own (inside an EqStep). */
    void set (StGuitarProcessor&, int band, const juce::String& suffix, float plain);
    /** Adds and chooses a band. Returns its slot, or -1 when none is free. */
    int add (StGuitarProcessor&, ViewState&, const New&);
    void remove (StGuitarProcessor&, int band);
    /** Two bands out of one, for left and right or mid and side. False when none is free or the band isn't stereo. */
    bool split (StGuitarProcessor&, int band, bool midSide);
    bool canSplit (const StGuitarProcessor&, int band);
    void toggle (StGuitarProcessor&, int band);
    /** Where the dynamics of a band start: no hole in the sound. */
    inline constexpr float newRangeDb = -1.0f;
    /** Dynamics on or off; a band without a range gets newRangeDb. */
    void toggleDynamics (StGuitarProcessor&, int band);
    /** The range has been changed by hand: dynamics that are switched off come on, in the same step. */
    void rangeMoved (StGuitarProcessor&, int band);
    /** What was boosted is cut, and the other way round. Nothing for a band without a gain. */
    void invertGain (StGuitarProcessor&, int band);

    /** The height of a cut's handle (dB at its corner, which is its resonance), and back. */
    float cutDb (float q, int slope) noexcept;
    float qForCutDb (float db) noexcept;

    /** A small drawing of a shape in `area` (stroke it). */
    juce::Path shapeGlyph (Shape, juce::Rectangle<float> area);
    /** Two rings for stereo, a ring for the others (the letter is drawn by the caller). */
    juce::Path placementGlyph (Placement, juce::Point<float> centre, float radius);

    // The menus are of a band that is chosen. What they do can come after the window has closed: it needs the processor only.
    juce::PopupMenu shapeMenu (StGuitarProcessor&, int band, bool withSlope);
    juce::PopupMenu slopeMenu (StGuitarProcessor&, int band);
    juce::PopupMenu placementMenu (StGuitarProcessor&, int band);
    juce::PopupMenu splitMenu (StGuitarProcessor&, int band);
    /** Everything about a band: shape, slope, placement, dynamics, split, delete. `type` opens the field for a value. */
    juce::PopupMenu bandMenu (StGuitarProcessor&, int band, std::function<void()> type);
}

} // namespace stg
