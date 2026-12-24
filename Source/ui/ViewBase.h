#pragma once
#include "ViewState.h"
#include "Style.h"
#include "../art/Kit.h"

namespace stg
{

/** What every view is: a component covering the window under the header (window y 44 .. 668; the bar and the notch are
    drawn over its top), told once per frame how much time passed. A view reads the processor, its parameters and the
    shared ViewState it is given; it never keeps a pointer to the engine's parts.

    Coordinates: the pictures' sources are 1600 x 1018 for the 1100 x 700 window. `fromMockup()` maps those numbers to the
    view's own coordinates, so art can be built with the pictures' numbers (see art/Layers.h). */
class ViewBase : public juce::Component
{
public:
    ViewBase (StGuitarProcessor& p, ViewState& v, View w) : proc (p), view (v), apvts (p.apvts), which (w)
    {
        setInterceptsMouseClicks (true, true);
    }

    /** Once per frame while the view is shown (or fading): animate by dt, repaint only what changed. */
    virtual void tick (double /*dt*/) {}
    /** The view was chosen (true) or another one was (false); called before it fades in / after it faded out. */
    virtual void shown (bool) {}
    /** Nobody has looked at it for a while: lets go of its pictures. They are drawn again when it is painted. */
    virtual void release() {}
    /** Esc: puts back what is being dragged from its place. False: there is nothing. */
    virtual bool cancelDrag() { return false; }
    /** Esc: closes the topmost thing that is open in the view. False: there is none. */
    virtual bool closeTopmost() { return false; }
    View getView() const noexcept { return which; }

    /** Window top of the views (the header's foot) and the top of the free area under the bar. */
    static constexpr int top = 44, freeTop = 124, bottom = 668;
    /** From the pictures' numbers (1600 x 1018 frame) to this view's coordinates. */
    juce::AffineTransform fromMockup() const { return juce::AffineTransform::scale (art::kMockupUnit).translated (0.0f, (float) -top); }

protected:
    StGuitarProcessor& proc;
    ViewState& view;
    juce::AudioProcessorValueTreeState& apvts;
    const View which;

    /** Until the view is built: its name, faintly, in the free area. */
    void paintPlaceholder (juce::Graphics& g, const juce::String& what) const
    {
        const auto area = getLocalBounds().toFloat().withTop ((float) (freeTop - top));
        g.setColour (style::textFaint().withAlpha (0.5f));
        art::drawText (g, what, area.getCentreX(), area.getCentreY(), art::font (14.0f, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);
    }
};

} // namespace stg
