#pragma once
#include "ParameterControl.h"
#include "EqBands.h"
#include "EqArt.h"

namespace stg
{

class EqPanel;

/** A knob of the band panel, drawn like the amp's (its scale on the plate, lit up to the value; the knob with its ribbed
    side and rings; value, then the engraved caption). Gestures of the family: drag (up or right), Shift = fine, double-click
    types a value, Cmd-click (Ctrl on Windows) or Alt-click resets, the wheel nudges, right-click gives the menu.

    The gain knob's scale is a second control: the band's dynamic range. Over the scale every gesture acts on the range
    (drag, wheel, double-click types it, Cmd- or Alt-click clears it, right-click its menu), and the range is drawn there as
    a dashed arc from the gain to where the level can take it. */
class EqKnob : public ParameterControl
{
public:
    enum class Kind { q, gain, slope, depth };
    EqKnob (EqPanel&, int band, Kind);
    ~EqKnob() override;

    Kind getKind() const noexcept { return kind; }
    /** Where the knob sits in the panel: its centre (the picture's numbers, relative to the panel's middle) and radius. */
    void place (float x, float y, float radius);
    /** Rebuilds the drawing when something it shows changed. */
    void tick (double dt);

    juce::Point<float> centre() const;              // local: the middle of the knob's face
    juce::Point<float> ringPoint() const;           // local: a point on the scale (the range of the gain knob)
    bool onRing (juce::Point<float>) const;
    /** 0..1: where the pointer stands (the gain knob is bent, so small gains turn it further). */
    float position() const;
    static float gainToPosition (float db) noexcept;
    static float positionToGain (float position) noexcept;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;

private:
    EqPanel& panel;
    const int band;
    const Kind kind;
    juce::RangedAudioParameter* range = nullptr;    // the gain knob's dynamic range
    std::unique_ptr<juce::ParameterAttachment> rangeAttachment;
    float rangeDb = 0.0f;
    float kx = 0.0f, ky = 0.0f, radius = 21.0f;      // art units, relative to the component
    art::LineArt art;
    juce::String builtKey;
    double sinceBuilt = 1.0;
    bool ringHover = false, ringDrag = false, rangeMoves = false, dim = false;       // rangeMoves: the ring's drag has begun its edit
    juce::Point<float> pressed;
    st::ValueEntry rangeEntry;

    juce::AffineTransform toLocal() const;
    juce::String key() const;
    void rebuild();
    /** One edit of the range, an undo step of its own: begins it, moves it, or does the whole of it at once. */
    void beginRange();
    void setRange (float db);
    void setRangeOnce (float db);
    void clearRange();
    // the wheel turns what is under the pointer: the knob or, over its scale, the dynamic range
    bool ringTurn = false;
    juce::RangedAudioParameter& turnedParameter() override { return ringTurn ? *range : param; }
    void beginTurn() override;
    void turnTo (float normalised) override;
    void endTurn() override;
    float getTravel() const override { return position(); }
    void setTravel (float) override;
    // at once when it is turned here; changes from elsewhere (a handle dragged in the display) wait for the next frame
    void valueChanged() override { tick (drag.isActive() ? 0.0 : 1.0e-9); }
    float plainValue() const { return param.convertFrom0to1 (normValue); }
    juce::Rectangle<int> valueArea() const;
};

/** The frequency along the panel's arched top: ticks and labels on the arch fading to its ends, the band's frequency under the
    lit mark in the middle and written under it. Drag it like a tape (Shift = fine), the wheel moves the frequency, double-click
    types it, Cmd- or Alt-click resets it, right-click gives the menu. */
class EqArc : public ParameterControl
{
public:
    explicit EqArc (EqPanel&, int band);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { over = true; }
    void mouseExit (const juce::MouseEvent&) override { over = false; }
    /** The pointer is on it or drags it. */
    bool isHeld() const { return dragging || isTurning() || over; }
    float hz() const { return param.convertFrom0to1 (normValue); }
    /** Once per frame: draws a frequency changed elsewhere again, at most 40 times a second. */
    void tick (double dt);

    /** Art units along the arch per octave. */
    static constexpr float perOctave = 62.0f;

private:
    EqPanel& panel;
    art::LineArt mark;
    bool over = false, dragging = false;
    float startHz = 1000.0f;
    st::PointerTrail trail;
    bool pending = false;
    double sinceShown = 1.0;
    void show() { pending = false; sinceShown = 0.0; repaint(); }
    void valueChanged() override { pending = true; if (dragging || isTurning() || sinceShown >= 1.0 / 40.0) show(); }
};

/** The shape or the stereo placement of the band: a box drawn like the amp's edges with a small drawing, the name and an
    arrow; a click opens the menu, the wheel steps, right-click gives the host's menu. */
class EqMenu : public ParameterControl
{
public:
    EqMenu (EqPanel&, int band, bool shape);
    void place (float x, float y);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    int index() const { return juce::roundToInt (param.convertFrom0to1 (normValue)); }

private:
    EqPanel& panel;
    const int band;
    const bool forShape;
    art::LineArt art;
    int built = -1;
    void rebuild();
    void valueChanged() override { rebuild(); repaint(); }
    Spoken spokenAs() const override { return Spoken::menu; }
    void press() override;
};

/** A small line icon of the panel: lit (in the band's red, on a soft light) when on. */
class EqButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    EqButton (eqart::Icon, const juce::String& tooltip, float size = 0.95f);
    std::function<void()> onClick, onRightClick;
    std::function<bool()> isLit;
    void tick (double dt);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;               // the icon's place; the light round it reaches further
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    bool lit() const noexcept { return light.target > 0.5f; }

private:
    eqart::Icon icon;
    float size;
    st::Animated light;
};

//==============================================================================
/** The chosen band's panel (picture 1F): dark body with an arched top and a soft halo, floating over the display at the band.
    Along the arch the frequency; Q, Gain (its dynamic range round it) and Depth as the amp's knobs; the shape and the stereo
    placement as menus; the band's switches (on, dynamics, listen) on the left, the way through the bands, split and close on
    the right. Its numbers are the picture's, relative to the panel's middle. */
class EqPanel : public juce::Component
{
public:
    EqPanel (StGuitarProcessor&, ViewState&);
    ~EqPanel() override;

    /** The band it edits (-1: none). Rebuilds the controls. */
    void setBand (int band);
    int getBand() const noexcept { return band; }
    /** Its middle at `cx` (the pictures' units). */
    void place (float cx);
    float getMiddle() const noexcept { return middle; }
    /** The pointer is on the frequency, which would move the panel away from under it. */
    bool holdsFrequency() const { return arc != nullptr && arc->isHeld(); }
    /** Once per frame: the EQ's glow, the switches, the knobs. */
    void tick (double dt, float level);
    /** Frees the body's pictures (see ViewBase::release). */
    void release() { bodyArt.release(); flatBody = {}; }
    float getLevel() const noexcept { return level; }

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override {}

    // the picture's geometry (mockup/gtr/eq.mjs): x relative to the middle, y absolute
    static constexpr float halfWidth = 318.0f, top = 698.0f, shoulder = 722.0f, bottom = 900.0f, corner = 20.0f, margin = 40.0f;
    /** Radius of the arched top. */
    static float archRadius() noexcept { return (halfWidth * halfWidth + (shoulder - top) * (shoulder - top)) / (2.0f * (shoulder - top)); }
    /** The body's outline, inset by `inset` (art units). */
    static juce::Path body (float inset);
    /** From art units (x relative to the middle) to this component's coordinates. */
    static juce::AffineTransform artToLocal();
    /** The body in the view's coordinates. */
    juce::Rectangle<float> bodyInView() const;

    StGuitarProcessor& proc;
    ViewState& view;

    // the controls of the band (null while none is chosen); for the view and the tests
    std::unique_ptr<EqArc> arc;
    std::unique_ptr<EqKnob> q, gain, depth;
    std::unique_ptr<EqMenu> shape, placement;
    std::unique_ptr<EqButton> power, dynamics, listen, previous, next, split, close;
    /** Listening to this band alone (cleared when another band is chosen). */
    void setSolo (bool);
    bool isSolo() const noexcept { return solo; }
    /** Steps through the bands from low to high. */
    void step (int by);

private:
    int band = -1;
    float middle = 0.0f, level = 0.7f;
    bool solo = false, cuts = false;
    art::LineArt bodyArt;
    juce::Image flatBody;
    float flatLevel = -1.0f, flatScale = 0.0f;
    juce::String number;
    void makeGainKnob();
};

} // namespace stg
