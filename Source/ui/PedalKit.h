#pragma once
#include "ParameterControl.h"
#include "ViewBase.h"
#include "Shelf.h"

/** What the pedals and the rack units share: the hardware's own knob and lettering (`hwKit` in
    docs/design/mockup/gtr/hw.mjs), pictures that are drawn once and then only composited at any opacity (lettering whose ink
    follows the level, lights that ease in and out), a piece of hardware as a component that moves without drawing again,
    and the controls on it with the family's gestures. */
namespace stg
{

namespace hw
{
    /** A knob as on the pedals and the rack (`knob` of hwKit): its scale on the plate, the knob standing out with its ribbed
        side, rings on its face, the pointer. Every line grey, taking on the part's colour with its level; nothing lit. */
    void knob (art::LineArt&, float x, float y, float r, float value);
    /** The hit area of such a knob (art units): its scale and face. */
    juce::Rectangle<float> knobArea (float x, float y, float r);
    /** The outline of a line of text, placed as SVG anchors it (outlined lettering: the pedal's name). */
    juce::Path textOutline (const juce::String&, float x, float baseline, const juce::Font&, juce::Justification);
    /** Engraved lettering's font (hwKit's E: semibold, spaced by `tracking` em). */
    juce::Font engraved (float size, float tracking = 0.16f);
    /** The captions of knobs, switches and lamps: 9 px high in a window at 100 %, as on the amps. */
    constexpr float captionSize = 12.5f;
    juce::Font captionFont();
    float captionWidth (const juce::String&);
    /** What the contour lines flow round a caption (its middle and baseline). */
    art::Feature roundCaption (const juce::String&, float x, float baseline);
    /** Upper-case engraved text. */
    juce::String upper (const juce::String&);
    /** A dashed outline of a path, to be filled (the places to add a pedal or an effect). */
    juce::Path dashed (const juce::Path&, float dash, float gap, float width);
}

//==============================================================================
/** Something drawn once per mapping and pixel scale into an image (optionally blurred), then composited at any opacity.
    LineArt has fixed opacities per layer; this is for what fades on its own: lights, lettering's ink, readouts. */
class CachedPicture
{
public:
    using Draw = std::function<void (juce::Graphics&)>;          // draws in art units
    /** What to draw and where it lies (art units). Drops the image. */
    void set (Draw, juce::Rectangle<float> artBounds, float blurSigma = 0.0f);
    void clear() { draw = nullptr; image = {}; }
    bool isEmpty() const noexcept { return draw == nullptr; }
    /** Art units to the component it is painted in. Drops the image when it changes. */
    void setTransform (juce::AffineTransform);
    void paint (juce::Graphics&, float opacity);
    void release() { image = {}; }

private:
    Draw draw;
    juce::Rectangle<float> bounds;
    float sigma = 0.0f, scale = 0.0f;
    juce::AffineTransform transform;
    juce::Rectangle<int> area;
    juce::Image image;
};

/** Engraved lettering whose ink takes on a little of the part's colour as it glows (style::ink): one picture in grey ink,
    one in the colour on top at 0.32 x level, so the mix is the ink of any level without drawing the text again. */
class InkText
{
public:
    void clear();
    void setColour (juce::Colour);
    void add (const juce::String&, float x, float baseline, const juce::Font&, juce::Justification = juce::Justification::horizontallyCentred);
    void setTransform (juce::AffineTransform);
    void paint (juce::Graphics&, float level, float opacity = 1.0f);
    void release() { grey.release(); tint.release(); }

private:
    struct Line { juce::String text; float x, baseline; juce::Font font; juce::Justification just; };
    std::vector<Line> lines;
    juce::Colour colour;
    CachedPicture grey, tint;
    bool dirty = true;
    void build();
};

/** A drawing whose look follows a level (LineArt's colour layer, lettering's ink): drawn once at level 0 and once at 1, then
    any level is one pass over the pixels mixing the two and one image to draw, instead of a stack of images every frame.
    (Exact for the layers; where coloured ink crosses a glowing line the true mix is slightly curved: under 2 % there.) */
class LevelComposite
{
public:
    using Draw = std::function<void (juce::Graphics&, float level)>;    // draws in the component's coordinates
    /** Drops the pictures (the drawing or what it is drawn with changed). */
    void invalidate() noexcept { scale = 0.0f; }
    void release() { invalidate(); zero = one = mixed = {}; }
    /** Draws `area` (component coordinates) as it looks at `level`, drawing the two pictures first when needed. */
    void paint (juce::Graphics&, juce::Rectangle<int> area, float level, const Draw&);
    bool isReady() const noexcept { return scale > 0.0f; }

private:
    juce::Image zero, one, mixed;
    float scale = 0.0f;
    int mixedAt = -1;
    juce::Rectangle<int> area;
};

/** A lamp's light (hwKit's led when it is on): a soft radial glow and the lit jewel. `amount` eases it in and out. */
void paintLampLight (juce::Graphics&, juce::Point<float> centre, float r, juce::Colour, float amount, float level);

//==============================================================================
class Hardware;

/** A control drawn on a piece of hardware: it owns the small drawing of itself (rebuilt when its value changes, never per
    frame) and the family's gestures: drag (up or right), Shift = fine, double-click types a value, Cmd-click (Ctrl on
    Windows) or Alt-click resets, the wheel nudges, right-click gives the menu. A switch flips on a click instead of
    dragging; a choice steps. */
class HardwareControl : public ParameterControl
{
public:
    enum class Kind { knob, toggle, choice };
    /** `artArea`: where it lies in the hardware's art units (the component covers it). */
    HardwareControl (Hardware&, juce::RangedAudioParameter&, juce::UndoManager*, Kind, juce::Rectangle<float> artArea, const juce::String& tooltip);

    /** Builds the drawing of the value (in the hardware's art units). Called again when the value changes. */
    std::function<void (art::LineArt&, float value01)> drawValue;
    /** A choice: the index under a point (art units), or -1. */
    std::function<int (juce::Point<float>)> choiceAt;
    /** A switch whose lamp doesn't just follow the parameter: what a press does (false: it turns the parameter over, as others
        do), and whether the lamp burns. */
    std::function<bool()> onPress, isLit;
    /** A treadle, which is played: it goes with the pointer. */
    bool played = false;
    /** Where the value is typed (art units). */
    juce::Rectangle<float> entryArea;

    Kind getKind() const noexcept { return kind; }
    juce::Rectangle<float> getArtArea() const noexcept { return artArea; }
    /** Another place than it was made with (before the hardware's finish()). */
    void setArtArea (juce::Rectangle<float> a) noexcept { artArea = a; }
    /** The plain value (for tests and the views). */
    float getValue01() const noexcept { return normValue; }
    /** Shows the value in place of the caption (its baseline, art units) while the control is touched, and lets it be typed there.
        The control grows to hold every value it can show (before the hardware's finish()). */
    void showValueAt (juce::Point<float> artBaseline, float size, float coverWidth = 0.0f);
    /** What a value shown there covers (art units); empty when it shows none. */
    juce::Rectangle<float> valueBox (const juce::String& text) const;
    /** Draw again with a new mapping (the hardware was built for another scale). */
    void place();
    void rebuild();
    void release() { art.release(); }
    /** A switch: turns it over. */
    void flip() { if (onPress == nullptr || ! onPress()) setNormalisedAsGesture (normValue >= 0.5f ? 0.0f : 1.0f); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    Hardware& owner;
    const Kind kind;
    juce::Rectangle<float> artArea;
    art::LineArt art;
    bool showsValue = false;
    juce::Point<float> valueAt;
    float valueSize = 9.0f, valueCover = 0.0f;
    void valueChanged() override;
    juce::Component& fieldHost() override;
    void press() override { flip(); }
    bool isChosen() const override { return isLit != nullptr ? isLit() : ParameterControl::isChosen(); }
    juce::Point<float> toArt (juce::Point<float> local) const;
};

//==============================================================================
/** A piece of hardware on screen (a pedal, a rack unit): its drawing in art units, painted with its part's level, as a
    component that can move (drag, glide) without drawing anything again; its controls are children. */
class Hardware : public juce::Component, public juce::SettableTooltipClient
{
public:
    Hardware (StGuitarProcessor&, juce::Colour, Part);
    ~Hardware() override;

    /** The drawing (art units; the hardware's own origin at 0, 0). Call finish() after building it. */
    art::LineArt body;
    /** Engraved lettering. */
    InkText ink;
    juce::Colour getColour() const noexcept { return colour; }
    /** Sets the size of the component after the drawing and the controls are added. */
    void finish();
    HardwareControl& addControl (const juce::String& paramId, HardwareControl::Kind, juce::Rectangle<float> artArea, const juce::String& tooltip);
    std::vector<std::unique_ptr<HardwareControl>>& getControls() noexcept { return controls; }
    /** (Of two for the same parameter the one that is shown.) */
    HardwareControl* findControl (const juce::String& paramId) const;

    /** Art units to this component's pixels. */
    juce::AffineTransform toLocal() const noexcept { return mapping; }
    /** Where the art's origin is in the component (pixels). */
    juce::Point<float> originInLocal() const noexcept { return juce::Point<float> (0.0f, 0.0f).transformedBy (mapping); }
    /** The art's bounds (art units) the component covers. */
    juce::Rectangle<float> getArtBounds() const noexcept { return artBounds; }

    /** How much it glows as it is shown: the part's level times how much it is on (eased). What it and its controls draw takes
        these two, never the level or the switch themselves: only tick() moves them, and has all of it painted when it does.
        So a part that is painted alone (a knob, a window) matches what stands around it. */
    float glow() const noexcept { return shownGlow; }
    float isOn() const noexcept { return shownOn; }
    /** Once per frame: the level, the switch; repaints when they changed enough to see. */
    virtual void tick (double dt);
    /** Its switch (its on/off parameter). */
    void setSwitch (const juce::String& paramId);
    bool switchedOn() const;
    /** Turns it over, as its switch does (one undo step). A double-click beside its controls does this. */
    void flipSwitch();
    void mouseDoubleClick (const juce::MouseEvent&) override;

    void paint (juce::Graphics&) override;
    /** Frees its pictures and its controls' (they come back when it is painted). */
    void release();
    /** A picture of it, switched on and glowing at `level`, whatever it is doing now (`scale`: pixels per unit of its size). */
    juce::Image takePicture (float scale, float level);
    /** What it draws over the body and its lettering (lights, readouts), local coordinates. */
    virtual void paintLive (juce::Graphics&) {}

protected:
    StGuitarProcessor& proc;
    const juce::Colour colour;
    const Part part;
    std::vector<std::unique_ptr<HardwareControl>> controls;
    juce::AffineTransform mapping;
    juce::Rectangle<float> artBounds;
    juce::String switchId;
    std::atomic<float>* switchValue = nullptr;
    float shownGlow = 0.0f, shownOn = 0.0f, compositeLit = -1.0f;
    st::Animated onAmount;
    /** Whether something eased is far enough from what is shown of it to be painted: by a step, or where it comes to rest. */
    static bool isUnlike (const st::Animated& now, float shown, float step) noexcept
    {
        return std::abs (now.current - shown) > step || (juce::exactlyEqual (now.current, now.target) && ! juce::exactlyEqual (now.current, shown));
    }
    LevelComposite composite;                     // the body and its lettering at any level, while the switch rests
};

//==============================================================================
/** The soft shadow under a pedal or a unit that is lifted to be moved: just behind it, eased in when it is picked up and out
    when it is let go. */
class LiftShadow : public juce::Component
{
public:
    LiftShadow();
    /** Follows `h` (its body: `artBody`, art units), shown while `lifted`. Call after moving it. */
    void follow (Hardware& h, juce::Rectangle<float> artBody, bool lifted);
    /** Eases; true while it is to be seen. */
    bool tick (double dt);
    bool isFor (const Hardware* h) const noexcept { return h == target; }
    void paint (juce::Graphics&) override;

private:
    const Hardware* target = nullptr;
    st::Animated amount;
    juce::Rectangle<int> body;                       // local
    float painted = -1.0f;
};

} // namespace stg
