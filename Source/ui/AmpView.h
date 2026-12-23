#pragma once
#include "ViewBase.h"
#include "AmpArt.h"
#include "AmpControls.h"

namespace stg
{

/** The amp (picture 1B, `ampView` in docs/design/mockup/gtr/one13.mjs): the head drawn 1.86 times larger on the top of its
    cab, which fades out downwards. Every control on the head works: the knobs (drag, Shift for fine, double-click types a
    value, Cmd- or Alt-click resets, the wheel, right-click for the menu), Bright and Crunch, the High and Low inputs (the
    cable moves), Standby and Power; the lamps are lit while the amp is on and not on standby. Below, the row of amps
    (amp_model): only the models there are, the chosen one lit; with more than fit it scrolls with eased motion. */
class AmpView : public ViewBase
{
public:
    AmpView (StGuitarProcessor&, ViewState&);
    ~AmpView() override;
    void tick (double dt) override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Stack units (amp5.mjs) to this view: the head 1.86 times larger, its top under the bar. */
    juce::AffineTransform stackToView() const;
    const art::AmpArt& getArt() const noexcept { return art; }
    HotSpot* getControl (const juce::String& paramId, float selectValue = -1.0f) const;
    /** The place in the row that picks an amp. */
    HotSpot& getAmpSpot (AmpModel m) const noexcept { return *ampSpots[(size_t) m]; }
    /** The row of amps: how many there are, and where the first one is now (pictures' units, eased). */
    int getNumAmps() const noexcept { return (int) amps.size(); }
    float getRowOffset() const noexcept { return scroll.current; }
    /** Scrolls the row by a number of amps (eased). */
    void scrollRow (int amps);

private:
    struct Amp
    {
        AmpModel model;
        juce::String name, voice;
        art::LineArt art, glow;
        juce::AffineTransform shift;                            // where the row has it
        bool selected = false;
    };
    struct Arrow;

    art::AmpArt art;
    std::vector<std::unique_ptr<HotSpot>> controls;             // every head's, only the chosen one's are shown
    struct Place { AmpModel model; art::AmpArt::Control control; };
    std::vector<Place> places;                                 // where they are, in the same order
    std::vector<std::unique_ptr<HotSpot>> ampSpots;
    std::vector<std::unique_ptr<Amp>> amps;
    std::unique_ptr<Arrow> left, right;
    AmpParams shownAmp;
    bool shownOnce = false;
    float ampLevel = 0.0f;
    std::array<float, 2> sideLevels { 0.0f, 0.0f };
    st::Animated lamp, scroll;

    void showControls();
    void buildRow();
    void placeRow();
    void bringCab();
    void paintRow (juce::Graphics&);
    static constexpr float rowY = 806.0f, spacing = 162.0f;
    int visible() const noexcept { return 6; }
};

} // namespace stg
