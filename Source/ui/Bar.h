#pragma once
#include "ViewState.h"
#include "Style.h"

namespace stg
{

/** ST Guitar's global controls, under the header and in the footer (every picture shows them alike):

        meter  Input  Gate (switch)        [ notch: Pedals  Amp  Cab  EQ  Effects ]        Doubler (switch)  Output  meter

    The sliders are the suite's filled sliders (the label above, the value inside, filled up to it with threads and a line
    along its foot; Input and Output from the middle) in the bar's red; a slider whose switch is off is grey. The notch is the
    header reaching down in the middle with S-shaped shoulders; it holds the five views as line icons: white while their section
    plays, faded while it is off, never coloured; the chosen one with a soft light and a short line under it. A double-click
    on an icon turns that section off (its sound passes by) and the view is veiled. Coordinates are the window's (1100 x 700), the pictures' numbers x 0.6875. */

/** A filled slider. Gestures of the family: drag (sideways or up), Shift = fine, double-click types a value, Cmd-click
    (Ctrl on Windows) or Alt-click resets, the wheel nudges, right-click gives the menu. */
class FillSlider : public st::ParameterControl
{
public:
    /** `x`, `width`: the slider in its parent's coordinates; `top`: the label's top there (the bar is 17.7 px below it). */
    FillSlider (StGuitarProcessor&, const juce::String& paramId, const juce::String& label, const juce::String& tooltip, bool bipolar);

    /** The switch that turns it on (Gate, Doubler): while it is off the slider is grey. */
    void setSwitch (const juce::String& switchId);
    /** Where the slider is: the left edge, the label's baseline and the width (parent coordinates). */
    void place (float x, float labelBaseline, float width);
    bool isLit() const;
    /** Eases the colour between grey and red after the switch. */
    void tick (double dt);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    /** A click without a drag (the gate's opens its panel): a small arrow beside the label says that there is more. */
    std::function<void()> onExpand;
    void setExpanded (bool e) { expanded.setTarget (e ? 1.0f : 0.0f); }

    /** The bar itself, in local coordinates. */
    juce::Rectangle<float> barArea() const;
    static constexpr float barHeight = 24.75f, barRadius = 7.5625f, labelToBar = 8.25f;

private:
    StGuitarProcessor& proc;
    juce::String label;
    bool bipolar;
    std::atomic<float>* switchValue = nullptr;
    float x0 = 0.0f, baseline = 0.0f, width = 116.875f;       // parent coordinates
    bool dragging = false;
    float position = 0.0f;
    juce::Point<float> last;
    st::Animated lit, expanded;
    juce::Point<float> origin() const { return { x0 - (float) getX(), baseline - (float) getY() }; }
    void valueChanged() override { repaint(); }
};

/** The small switch right of a slider's label (Gate, Doubler): a pill with its knob, red while on. A click turns it over. */
class MiniSwitch : public st::ParameterControl
{
public:
    MiniSwitch (StGuitarProcessor&, const juce::String& paramId, const juce::String& tooltip);
    /** The pill's area in parent coordinates (the component is a little larger, to be easy to hit). */
    void place (juce::Rectangle<float> pill);
    bool isOn() const noexcept { return normValue >= 0.5f; }
    /** Eases the knob across. */
    void tick (double dt);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

private:
    juce::Rectangle<float> pill;                                // parent coordinates
    st::Animated knob;
    void valueChanged() override { repaint(); }
};

/** Two upright bars (left, right): the level, its held peak as a line. */
class BarMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit BarMeter (const juce::String& tooltip) { setTooltip (tooltip); setInterceptsMouseClicks (true, false); }
    /** Peaks in dB of the last frame (left, right). */
    void update (float leftDb, float rightDb, double dt);
    void paint (juce::Graphics&) override;
    /** Its bars: left edge, top and height (parent coordinates). */
    void place (float x, float top, float height);

private:
    struct Channel { float db = -100.0f, held = -100.0f, age = 0.0f; };
    std::array<Channel, 2> channels;
    float x0 = 0.0f, top = 0.0f, height = 40.0f;
};

/** The notch with the five views. */
class Notch : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Notch (ViewState&);
    void tick (double dt);
    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    /** A double-click on an icon turns its view's section off (its sound passes by) or on again. */
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** Where the component sits in the window (its bounds in the bar: x 330, y 0, 440 x 90). */
    static constexpr float originX = 330.0f, originY = 44.0f;
    /** Geometry in window coordinates. */
    static constexpr float shoulderLeft = 350.625f, shoulderRight = 749.375f, shoulder = 26.125f, bottom = 114.125f;
    static constexpr float iconY = 79.75f, iconStep = 60.5f, iconCentre = 550.0f;
    static float iconX (int i) noexcept { return iconCentre + (float) (i - 2) * iconStep; }
    /** The outline of the notch (window coordinates, from the header's foot at y = top). */
    static juce::Path shape (float top);
    static juce::Path edge (float top);
    /** A view's icon, centred on (0, 0), in the pictures' units (main lines, and fainter ones). */
    static juce::Path icon (View, bool faint);
    /** Which icon is at a point (local), or -1. */
    int iconAt (juce::Point<float>) const;

private:
    ViewState& view;
    std::array<st::Animated, kNumViews> lit, hover, on;    // on: the view's section plays (1) or is passed by (0)
    int hovered = -1;
    void updateTooltip();
    struct Cache { float scale = 0.0f; juce::Image back; std::array<juce::Image, kNumViews> glow; } cache;
    void render (float scale);
};

/** The bar under the header: the four sliders, their switches, the meters and the notch. Clicks between them go through
    to the view below. */
class Bar : public juce::Component
{
public:
    static constexpr int top = 44, height = 90;            // window coordinates: y 44 .. 134
    Bar (StGuitarProcessor&, ViewState&);
    /** Once per frame: the meters, the notch. */
    void tick (double dt);
    void resized() override;

    FillSlider input, gate, doubler, output;
    MiniSwitch gateOn, doublerOn;
    BarMeter inMeter, outMeter;
    Notch notch;

private:
    StGuitarProcessor& proc;
    bool started = false;
};

/** The footer: Bypass and Tuner on the left, the oversampling and latency in the middle (a menu for the factor), the tempo
    on the right. */
class Footer : public juce::Component, private juce::Timer
{
public:
    static constexpr int height = 32;
    explicit Footer (StGuitarProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** "2x oversampling, 1.3 ms latency" */
    juce::String latencyText() const;
    void showOversamplingMenu();

private:
    StGuitarProcessor& proc;
    struct TextToggle : public st::ParameterControl
    {
        TextToggle (StGuitarProcessor&, const juce::String& id, const juce::String& text, const juce::String& tooltip);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        juce::String text;
    } bypass;
    /** The tuner: opens it (a placeholder until the tuner's view exists: it mutes the output and listens). */
    struct TunerText : public juce::Component, public juce::SettableTooltipClient
    {
        explicit TunerText (StGuitarProcessor& p) : proc (p) { setTooltip ("Tuner: mutes the output while it is open"); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        StGuitarProcessor& proc;
    } tuner;
    juce::String latency, tempo;
    bool overLatency = false;
    juce::Rectangle<float> latencyArea() const;
    void timerCallback() override;
};

} // namespace stg
