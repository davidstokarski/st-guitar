#pragma once
#include "ViewBase.h"
#include "AmpControls.h"

namespace stg
{

/** One side's mic panel of the cab view (pictures 1C - 1E, `side` in docs/design/mockup/gtr/ui10.mjs): the mic's menu (the
    five mics, or an impulse response from a file, whose name it then shows) joined to its power button (outlined like the
    menu, in the same colour, never lit); four knobs drawn like the amp's (Position,
    Distance, Level, Pan: the value, then the engraved caption, the scale lit up to the value, from the middle for Level and
    Pan); the Room send as a filled slider reading "Off" at its left end; Phase, lit when on. Behind them lines run from the
    edge round the knobs, the slider and the button, like the cab's. In the colour of the side's cab (grey with an impulse
    response); while the side is off the whole panel fades to 0.42, nothing is lit and nothing glows.

    The drawing is built in the pictures' units: each part (the frame and its lines, the menu, each knob, the
    slider, the button) is a LineArt rebuilt only when what it shows changes. The controls are HotSpots over it. */
class MicPanel : public juce::Component
{
public:
    MicPanel (StGuitarProcessor&, ViewState&, int side);
    ~MicPanel() override;
    void tick (double dt);
    /** Frees its pictures (see ViewBase::release). */
    void release() { for (auto* p : pieces()) p->art.release(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    int getSide() const noexcept { return side; }
    ViewState& getViewState() const noexcept { return view; }

    /** Where the panel is, in the pictures' units. */
    static juce::Rectangle<float> frameFor (int side) noexcept { return { side == 0 ? 28.0f : 1280.0f, 228.0f, 292.0f, 722.0f }; }
    /** The colour it is drawn in (its cab's; grey with an impulse response or while the side is off). */
    juce::Colour getColour() const noexcept { return colour; }
    /** 1 while the side is on, easing to 0 when it is turned off (the panel's opacity is 0.42 + 0.58 x this). */
    float getOn() const noexcept { return on.current; }
    /** The control of a parameter (tests). */
    HotSpot* getControl (const juce::String& paramId) const;
    /** How often parts of the drawing were rebuilt (tests: not per frame). */
    int getBuilds() const noexcept { return builds; }

    /** Room send in dB <-> how far the slider is filled (an audio taper; the minimum is "Off" at the left end). */
    static float roomToFill (float dB) noexcept;
    static float fillToRoom (float fill) noexcept;
    /** Level in dB <-> the knob's travel: -24 .. 0 dB on the left half, 0 .. +12 dB on the right (0 dB points up). */
    static float levelToKnob (float dB) noexcept { return dB <= 0.0f ? (dB + 24.0f) / 48.0f : 0.5f + dB / 24.0f; }
    static float knobToLevel (float v) noexcept { return v <= 0.5f ? v * 48.0f - 24.0f : (v - 0.5f) * 24.0f; }

    // Impulse responses from files. Where the last one came from is remembered for every window; which file it was, with the
    // session (uiState), so that the files beside it are a step away.
    static bool isImpulseFile (const juce::File& f) { return f.hasFileExtension ("wav;bwf;aif;aiff"); }
    /** Plays a file on this side; one that can't be read is reported to onProblem and changes nothing. */
    bool loadFile (const juce::File&, bool ownUndoStep = true);
    /** The same for one that was brought to this side (dropped on it or chosen in the dialog): a side that is off goes on
        with it, in one undo step. */
    void playFile (const juce::File&);
    /** The file's neighbours by name in its folder: -1 the one before, +1 the one after; none at the ends. */
    juce::File fileBeside (int step) const;
    /** To the next file of the folder in one direction that can be read; false when there is none. */
    bool stepFile (int step, bool ownUndoStep = true);
    /** Where the next file is looked for: this side's folder, else the last one used. */
    juce::File getFolder() const;
    /** A name without its middle where it is too long: the files of a folder often begin alike and differ at the end. */
    static juce::String shortened (const juce::String&, const std::function<bool (const juce::String&)>& fits);
    /** Called with a sentence for the user; an empty one when a file has been read. */
    std::function<void (const juce::String&)> onProblem;

private:
    struct Piece
    {
        art::LineArt art;
        juce::String key;
    };

    StGuitarProcessor& proc;
    ViewState& view;
    const int side;
    st::Animated on;
    float level = 0.0f;
    juce::Colour colour;
    juce::AffineTransform toLocal;
    int builds = 0;

    Piece frame, lines, menu, room, phase;
    std::array<Piece, 4> knobs;
    std::vector<std::unique_ptr<HotSpot>> controls;
    HotSpot* micMenu = nullptr;
    int fileTurn = 0;                                   // the last turn of the wheel that has changed the file: one undo step
    HotSpot* power = nullptr;
    HotSpot* roomSlider = nullptr;
    HotSpot* phaseButton = nullptr;
    std::array<HotSpot*, 4> dials {};
    std::unique_ptr<juce::FileChooser> chooser;

    HotSpot& add (const juce::String& id, HotSpot::Kind, const juce::String& tooltip);
    void refresh();
    void place (HotSpot&, juce::Rectangle<float> mockup);
    void showMicMenu();
    void chooseImpulseResponse();
    juce::Array<juce::File> filesHere (int& now) const;
    std::vector<Piece*> pieces();
};

} // namespace stg
