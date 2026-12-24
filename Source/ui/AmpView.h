#pragma once
#include "ViewBase.h"
#include "AmpArt.h"
#include "AmpControls.h"
#include "Dock.h"

namespace stg
{

/** The amp (picture 1B, `ampView` in docs/design/mockup/gtr/one13.mjs): the head drawn 1.86 times larger on the top of its
    cab, which fades out downwards. Every control on the head works: the knobs (drag, Shift for fine, double-click types a
    value, Cmd- or Alt-click resets, the wheel, right-click for the menu), Bright and Crunch, the High and Low inputs (the
    cable moves), Standby and Power; the lamps are lit while the amp is on and not on standby. While the pointer is on a knob
    or turns it, its value stands in place of its name. On the cab's front under the head, the button that links the two:
    while it is lit, another amp brings its own cab. At the foot, the dock with the amps (amp_model). */
class AmpView : public ViewBase
{
public:
    AmpView (StGuitarProcessor&, ViewState&);
    ~AmpView() override;
    void tick (double dt) override;
    void shown (bool now) override { if (! now) dock.close(); }
    void release() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    /** Stack units (amp5.mjs) to this view: the head 1.86 times larger, its top under the bar. */
    juce::AffineTransform stackToView() const;
    const art::AmpArt& getArt() const noexcept { return art; }
    HotSpot* getControl (const juce::String& paramId, float selectValue = -1.0f) const;
    Dock& getDock() noexcept { return dock; }
    /** The place in the dock that picks an amp. */
    HotSpot& getAmpSpot (AmpModel m) const noexcept { return dock.getSpot ((int) m); }
    juce::Component& getLink() const noexcept;
    /** Where a knob's value shows, in this view's coordinates, and how much of it does (0 = its name). */
    juce::Rectangle<int> getValueArea (const HotSpot&) const;
    float getValueShown (const HotSpot&) const;

private:
    struct Link;

    art::AmpArt art;
    std::vector<std::unique_ptr<HotSpot>> controls;             // every head's, only the chosen one's are shown
    struct Place { AmpModel model; art::AmpArt::Control control; };
    std::vector<Place> places;                                 // where they are, in the same order
    struct Value { st::Animated shown; bool over = false; juce::String text; };
    std::vector<Value> values;                                 // what the knobs show in place of their names while touched
    size_t indexOf (const HotSpot&) const;
    void tickValues (double dt);
    void paintValue (juce::Graphics&, const art::AmpArt::Control&, const Value&) const;
    std::unique_ptr<Link> link;
    Dock dock;
    AmpParams shownAmp;
    bool shownOnce = false;
    float ampLevel = 0.0f;
    std::array<float, 2> sideLevels { 0.0f, 0.0f };
    st::Animated lamp;

    void showControls();
    void bringCab();
};

} // namespace stg
