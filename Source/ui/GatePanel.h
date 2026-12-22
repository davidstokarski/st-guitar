#pragma once
#include "../PluginProcessor.h"
#include "../art/Kit.h"
#include "LevelRaster.h"
#include "Style.h"

namespace stg
{

/** What the gate says right now, for the light and the words beside it: one state, so they always agree. "Playing" while the
    guitar is above the threshold, otherwise the live reduction in dB. Each stays long enough to be read. */
class GateReadout
{
public:
    explicit GateReadout (StGuitarProcessor&);
    void tick (double dt);

    float light = 0.0f;             // 0..1
    float reductionDb = 0.0f;       // <= 0
    bool idle = true;               // for a moment now, nothing has been heard or taken away
    bool playing = false;
    juce::String number { "0.0 dB" };

private:
    StGuitarProcessor& proc;
    st::LiveLevels live;
    st::Animated lamp;
    double sincePlaying = 0.0, sinceSwitch = 1.0, sinceNumber = 1.0, sinceAnything = 1.0;
};

//==============================================================================
/** The guitar scrolling by on a dB scale (see LevelRaster): white above the threshold is what goes on to the pedals, red
    below it the noise that is taken away. The threshold is a line to drag, anywhere along it or by its handle: Shift =
    fine, double-click types a value, Cmd-click (Ctrl on Windows) or Alt-click resets, the wheel nudges, right-click gives
    the menu, like every control. The noise floor the gate has learned is the dotted line. */
class GateLevels : public st::ParameterControl
{
public:
    static constexpr float rangeDb = 96.0f;
    explicit GateLevels (StGuitarProcessor&);
    void tick (double dt);
    void setSeconds (float s) { seconds = s; repaint(); }

    /** The threshold's handle, and the y of a level (local). */
    juce::Rectangle<float> handleBounds() const;
    float dbToY (float db) const;

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    StGuitarProcessor& proc;
    st::HistoryReader reader;
    st::SmoothScroll scroll;
    LevelRaster raster;
    st::Animated threshold;         // glides when a preset or automation moves it
    st::Animated lit, noiseShown, on;
    float seconds = 4.0f, floorDb = -120.0f, held = 0.0f, lastY = 0.0f;
    bool hover = false, dragging = false;

    float plotWidth() const;
    bool hits (juce::Point<float>) const;
    void valueChanged() override {}
    juce::ColourGradient across (juce::Colour) const;
};

//==============================================================================
/** How much each part of the spectrum is turned down right now, 60 Hz to 12 kHz, hanging from 0 dB. */
class GateResponse : public juce::Component, public juce::SettableTooltipClient
{
public:
    GateResponse (StGuitarProcessor&, const GateReadout&);
    void tick (double dt);
    void paint (juce::Graphics&) override;

private:
    static constexpr int numPoints = 64;
    static constexpr float minHz = 60.0f, maxHz = 12000.0f, floorDb = -60.0f, depthDb = 64.0f;     // exact down to -60 dB
    StGuitarProcessor& proc;
    const GateReadout& live;
    std::array<float, numPoints> shown {};
};

//==============================================================================
/** A knob drawn like the amp's, with its value and caption under it and the family's gestures. */
class LineKnob : public st::ParameterControl
{
public:
    LineKnob (StGuitarProcessor&, const juce::String& paramId, const juce::String& caption, const juce::String& tooltip);
    /** The middle of the knob (parent coordinates). */
    void place (juce::Point<float> middle);
    static constexpr float radius = 24.0f;              // the pictures' units

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    const juce::String caption;
    art::LineArt art;
    bool dragging = false;
    float position = 0.0f;
    juce::Point<float> last;
    void rebuild();
    void valueChanged() override { rebuild(); repaint(); }
    void childBoundsChanged (juce::Component*) override;
};

/** Plain text that is a switch; a small light comes on in front of it while it is on. */
class TextSwitch : public st::ParameterControl
{
public:
    TextSwitch (StGuitarProcessor&, const juce::String& paramId, const juce::String& text, const juce::String& tooltip);
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;

private:
    const juce::String text;
    void valueChanged() override { repaint(); }
};

//==============================================================================
/** Everything the gate has, under its fader in the bar: a click on the fader opens it, another one, Esc or a click on the
    view behind it closes it (the bar stays usable while it is open). The gate is ST DN's, and so are its controls: the
    levels with the threshold line, Threshold, Strength and Release, the detection light, the live response, the display's
    time, and Delta (hear only what is taken away). It eases in and out from under the fader.

    A child of the editor's content (window coordinates). */
class GatePanel : public juce::Component
{
public:
    explicit GatePanel (StGuitarProcessor&);
    ~GatePanel() override;

    void setOpen (bool);
    void toggle() { setOpen (! open); }
    bool isOpen() const noexcept { return open; }
    float getPresence() const noexcept { return presence.current; }
    void tick (double dt);

    /** The panel in the window (px). */
    static juce::Rectangle<float> area() noexcept { return { 44.0f, 121.0f, 560.0f, 316.0f }; }
    GateLevels& getLevels() noexcept { return levels; }
    LineKnob& getKnob (int i) noexcept { return i == 0 ? threshold : i == 1 ? strength : release; }
    TextSwitch& getDelta() noexcept { return delta; }
    const GateReadout& getReadout() const noexcept { return readout; }
    void setSeconds (float);
    float getSeconds() const noexcept { return seconds; }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override {}

private:
    StGuitarProcessor& proc;
    GateReadout readout;
    GateLevels levels;
    GateResponse response;
    LineKnob threshold, strength, release;
    TextSwitch delta;
    st::FlatButton time { "", "How much time the display shows" };
    st::Animated presence;
    bool open = false;
    float seconds = 4.0f, paintedLight = -1.0f;
    bool paintedPlaying = false;
    juce::String paintedNumber;
    juce::Image frame;                                  // the panel itself for one pixel scale
    float frameScale = 0.0f;

    static constexpr int margin = 26;                   // room for the shadow
    void place();
    void renderFrame (float scale);
    juce::Rectangle<int> lightArea() const;
};

} // namespace stg
