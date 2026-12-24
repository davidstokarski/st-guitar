#pragma once
#include "PedalKit.h"
#include "SpokenPart.h"
#include "../dsp/TunerNeedle.h"

namespace stg
{

/** The tuner (the footer's Tuner opens it): a floating panel in the line kit's red over the view. Large in its middle the note that
    rings; beside it its frequency and how far it is off; chevrons that point the way the string has to go, more of them the
    further it is off. Under it a strobe: two rows of lines that run to the left while the string is flat and to the right while it is
    sharp, slower the nearer it gets, and stand still in tune; over them a needle on a scale that is wide in the middle. In tune (2 cents
    for a fifth of a second) everything turns green and the lines stand. In the header the reference pitch (430 to 450 Hz) and
    whether the output is muted meanwhile; both are the user's, for every session, and turned, typed and reset like any control.
    It eases in and out with Engine::tunerOpen; its × or Esc (the window) closes it.

    A child of the editor's content (window coordinates), drawn in the pictures' units. */
class TunerView : public juce::Component, public juce::SettableTooltipClient, private st::userSettings::Listener
{
public:
    explicit TunerView (StGuitarProcessor&);
    ~TunerView() override;

    static constexpr int lowestReference = 430, highestReference = 450, usualReference = 440;

    /** Once per frame: opens and closes with the engine's tunerOpen, follows the reading. */
    void tick (double dt);
    /** What it shows (the engine's reading, or one held for pictures and tests). */
    void show (Tuner::Reading, double dt);
    /** Shows a string of this frequency instead of the engine's reading (pictures, tests); 0 lets go. */
    void hold (float hz) { held = hz; }
    /** The frequency of a note that is `ct` cents off, against A4 = 440 Hz. */
    static float hertz (int midi, float ct) noexcept { return 440.0f * std::exp2 (((float) midi + 0.01f * ct - 69.0f) / 12.0f); }

    /** The panel in the pictures' units (1600 x 1018). */
    static juce::Rectangle<float> panel() noexcept { return { 440.0f, 314.0f, 720.0f, 372.0f }; }
    float getPresence() const noexcept { return presence.current; }
    /** "E2", or "" while nothing rings. */
    juce::String noteText() const;
    /** That note and how far off it is, in words. */
    juce::String spokenNote() const;
    float getCents() const noexcept { return needle.cents(); }
    bool isInTune() const noexcept { return needle.isInTune(); }
    /** How far the strobe has run, in lines of its upper row (it grows while the string is sharp). */
    double getStrobe() const noexcept { return strobe; }
    /** The note's name: "C", "C#" .. "B", and its octave. */
    static juce::String noteName (int midi);
    static int noteOctave (int midi) noexcept { return midi / 12 - 1; }

    int getReference() const noexcept { return reference; }
    void setReference (int hz);
    bool mutes() const noexcept { return muting; }
    void setMutes (bool);
    /** The reference pitch is being typed. */
    bool isTyping() const noexcept { return entry.isOpen(); }

    // where its controls are (the pictures' units)
    static juce::Rectangle<float> closeArea() noexcept  { return { panel().getRight() - 46.0f, panel().getY() + 18.0f, 28.0f, 28.0f }; }
    static juce::Rectangle<float> muteArea() noexcept   { return { closeArea().getX() - 92.0f, panel().getY() + 18.0f, 78.0f, 28.0f }; }
    static juce::Rectangle<float> lowerArea() noexcept  { return { 708.0f, panel().getY() + 18.0f, 28.0f, 28.0f }; }
    static juce::Rectangle<float> higherArea() noexcept { return { 864.0f, panel().getY() + 18.0f, 28.0f, 28.0f }; }

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    /** Closes it (as the footer's Tuner does). */
    void close();

private:
    StGuitarProcessor& proc;
    art::LineArt frame;
    CachedPicture framePicture;                          // the frame at its one level: one image
    TunerNeedle needle;
    st::Animated presence, there, tuned, muteKnob;
    enum Spot { nothing, closing, muteSwitch, lower, higher, referenceText, numSpots };
    std::array<st::Animated, numSpots> hover;
    double strobe = 0.0, sinceText = 1.0;
    int reference = usualReference;
    bool muting = true;
    float held = 0.0f;
    Wheel wheel;
    float glided = 0.0f;                                 // Hz of a swipe that are no whole one yet
    double sinceWheel = 0.0;
    st::ValueEntry entry;
    /** While something is typed: a click anywhere else takes it. */
    struct Outside : juce::MouseListener
    {
        explicit Outside (TunerView& t) : tuner (t) {}
        ~Outside() override { listen (false); }
        void listen (bool);
        void mouseDown (const juce::MouseEvent&) override;
        TunerView& tuner;
    } outside { *this };
    void typeReference();
    void finishTyping();
    /** What a screen reader finds where the header's controls are drawn. */
    struct Voice : juce::Component, juce::TooltipClient
    {
        std::function<std::unique_ptr<juce::AccessibilityHandler> (juce::Component&)> make;
        juce::String help;
        std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return make (*this); }
        juce::String getTooltip() override { return help; }
    };
    std::array<Voice, 4> voices;
    static juce::String tooltipOf (Spot);
    juce::String centsText, hertzText;                   // renewed ten times a second at most: numbers that flicker can't be read
    juce::AffineTransform mapping;                       // pictures' units to local

    static constexpr float margin = 30.0f;               // pictures' units of room round the panel for its shadow
    void build();
    void place();
    void userSettingsChanged() override;
    Spot spotAt (juce::Point<float> local) const noexcept;
    void repaintPart (juce::Rectangle<float>);
    void paintHeader (juce::Graphics&) const;
    void paintStrobe (juce::Graphics&) const;
};

} // namespace stg
