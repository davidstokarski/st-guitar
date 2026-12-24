#pragma once
#include "InputLevel.h"
#include "ViewState.h"
#include "ParameterControl.h"
#include "Style.h"

namespace stg
{

/** ST Guitar's global controls, under the header and in the footer (every picture shows them alike):

        meter  Input  Gate (switch)        [ notch: Pedals  Amp  Cab  EQ  Effects ]        Doubler (switch)  Output  meter

    The sliders are the suite's filled sliders (the label above, the value inside, filled up to it with threads and a line
    along its foot; Input and Output from the middle) in the bar's red; a slider whose switch is off is grey. A slider with an
    arrow by its label has more to it: Gate and Doubler open a panel, Input (and its meter) a menu. The notch is the
    header reaching down in the middle with S-shaped shoulders; it holds the five views as line icons: white while their section
    plays, faded while it is off, never coloured; the chosen one with a soft light and a short line under it. A double-click
    on an icon turns that section off (its sound passes by) and the view is veiled. Coordinates are the window's (1100 x 700), the pictures' numbers x 0.6875. */

/** A filled slider. Gestures of the family: drag (sideways or up), Shift = fine, double-click types a value, Cmd-click
    (Ctrl on Windows) or Alt-click resets, the wheel nudges, right-click gives the menu. A click on its label opens what more
    there is; one on the bar does, too, where that is a panel. */
class FillSlider : public ParameterControl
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
    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }

    /** Opens what more there is, and closes it again: a small arrow beside the label says so. A click on the label does it at
        once; one on the bar, where `barExpands`, a moment later, as it could be the first half of a double-click. */
    std::function<void()> onExpand;
    bool barExpands = false;
    void setExpanded (bool e) { expanded.setTarget (e ? 1.0f : 0.0f); }
    /** A faint word at the right end of the label's row. */
    void setNote (const juce::String&);
    const juce::String& getNote() const noexcept { return note; }
    /** Sets it to a plain value, one undo step, as a gesture on it does. */
    void setTo (float plainValue) { setNormalisedAsGesture (param.convertTo0to1 (plainValue)); }

    /** The bar itself, in local coordinates. */
    juce::Rectangle<float> barArea() const;
    static constexpr float barHeight = 24.75f, barRadius = 7.5625f, labelToBar = 8.25f;
    /** How long a click on the bar waits for a second one. */
    static constexpr double clickWait = 0.2;

private:
    StGuitarProcessor& proc;
    juce::String label, note;
    bool bipolar;
    std::atomic<float>* switchValue = nullptr;
    float x0 = 0.0f, baseline = 0.0f, width = 116.875f;       // parent coordinates
    bool dragging = false;
    float position = 0.0f;
    juce::Point<float> last;
    st::Animated lit, expanded;
    double waiting = 0.0, sinceExpanded = 100.0;              // until a click opens it; since one did
    bool onLabel (juce::Point<float>) const;
    void press() override { if (onExpand != nullptr) onExpand(); }
    Opens opens() const override;
    juce::Point<float> origin() const { return { x0 - (float) getX(), baseline - (float) getY() }; }
    void valueChanged() override { repaint(); }
};

/** The small switch right of a slider's label (Gate, Doubler): a pill with its knob, red while on. A click turns it over. */
class MiniSwitch : public ParameterControl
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

/** A small lit word on a slider's label row while something is on that changes what is heard; a click ends it. */
class BarMark : public juce::Component, public juce::SettableTooltipClient
{
public:
    BarMark (const juce::String& text, const juce::String& tooltip, std::function<bool()> isOn, std::function<void()> end);
    /** Its right end and the slider's label baseline (parent coordinates). */
    void place (float right, float labelBaseline);
    /** Eases it in and out. */
    void tick (double dt);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    const juce::String text;
    const std::function<bool()> isOn;
    const std::function<void()> end;
    st::Animated presence;
};

/** Two upright bars (left, right): the level, its held peak as a line. Over them the clip light: it comes on when a sample
    reaches 0 dBFS, or when the app's ceiling has to hold one back, and stays until it is clicked. The input's has the target zone
    beside the bars (it lights up while the held peak is in it); a click on it, or a right-click, opens the input's menu. */
class BarMeter : public juce::Component, public juce::TooltipClient
{
public:
    BarMeter (const juce::String& tooltip, bool withTarget);
    /** Peaks in dB of the last frame (left, right). */
    void update (float leftDb, float rightDb, double dt);
    /** The ceiling has held back a peak of so many dB: the light comes on, though the bars never get there. */
    void showHeldBack (float db);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    /** Its bars: left edge, top and height (parent coordinates). */
    void place (float x, float top, float height);

    bool hasClipped() const noexcept { return highest >= 0.0f || heldBack; }
    /** The highest peak since the light was last put out (dBFS); -100 while there was none. */
    float getHighest() const noexcept { return highest; }
    /** Puts the light out and forgets the highest peak. */
    void clear();
    std::function<void()> onMenu;

    /** Local coordinates. */
    juce::Rectangle<float> clipLight() const;
    juce::Rectangle<float> barArea (int channel) const;

private:
    struct Channel { float db = -100.0f, held = -100.0f, age = 0.0f; };
    std::array<Channel, 2> channels;
    const juce::String about;
    const bool target;
    float x0 = 0.0f, top = 0.0f, height = 40.0f, highest = -100.0f;
    bool heldBack = false;
    st::Animated inZone;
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
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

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
    /** Which icon the pointer is over, or -1. */
    int getHovered() const noexcept { return hovered; }

private:
    ViewState& view;
    std::array<st::Animated, kNumViews> lit, hover, on;    // on: the view's section plays (1) or is passed by (0)
    int hovered = -1;
    void updateTooltip();
    struct Cache { float scale = 0.0f; juce::Image back; std::array<juce::Image, kNumViews> glow; } cache;
    void render (float scale);
};

/** The bar under the header: the four sliders, their switches and marks, the meters and the notch. Clicks between them go
    through to the view below. */
class Bar : public juce::Component
{
public:
    static constexpr int top = 44, height = 90;            // window coordinates: y 44 .. 134
    Bar (StGuitarProcessor&, ViewState&);
    /** Once per frame: the meters, the notch. */
    void tick (double dt);
    void resized() override;

    /** What the Input fader and its meter open: the input's channel and "Set Input Level". */
    juce::PopupMenu inputMenu();
    void showInputMenu();

    FillSlider input, gate, doubler, output;
    MiniSwitch gateOn, doublerOn;
    BarMark delta, muted;                                       // the gate's Delta; the open tuner
    BarMeter inMeter, outMeter;
    Notch notch;
    InputLevel inputLevel;

private:
    StGuitarProcessor& proc;
    bool started = false;
    bool isStereo() const { return proc.getTotalNumInputChannels() >= 2; }
    int inputChannel() const;
    void addInputChannels (juce::PopupMenu&);
    void addInputLevel (juce::PopupMenu&);
};

/** The footer: Bypass and Tuner on the left, the oversampling and latency in the middle (a menu for the factor; the settings have
    the same one), the tempo on the right. */
class Footer : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    static constexpr int height = 32;
    explicit Footer (StGuitarProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    juce::String getTooltip() override;
    /** "2x oversampling, 1.3 ms latency" */
    juce::String latencyText() const;
    juce::PopupMenu oversamplingMenu();
    void showOversamplingMenu();

private:
    StGuitarProcessor& proc;
    struct TextToggle : public ParameterControl
    {
        TextToggle (StGuitarProcessor&, const juce::String& id, const juce::String& text, const juce::String& tooltip);
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        juce::String text;
    } bypass;
    /** Opens and closes the tuner. */
    struct TunerText : public juce::Component, public juce::SettableTooltipClient
    {
        explicit TunerText (StGuitarProcessor& p) : proc (p) { setTitle ("Tuner"); setTooltip ("Tuner: opens and closes it. While it is open it mutes the output, unless you turn that off in it"); }
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
        void turn();
        StGuitarProcessor& proc;
    } tuner;
    juce::String latency, tempo;
    bool overLatency = false;
    juce::Rectangle<float> latencyArea() const;
    void timerCallback() override;
};

} // namespace stg
