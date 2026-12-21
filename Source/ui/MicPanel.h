#pragma once
#include "ViewBase.h"

namespace stg
{

/** One side's mic panel of the cab view (pictures 1C - 1E): the header with the mic's menu and its power button (outlined
    like the menu, in the same colour), the mic's picture, knobs drawn like the amp's (Position, Distance, Level, Pan), the
    Room send as a filled slider reading "Off" at the left, Phase. In the colour of the side's cab; while the side is off the
    whole panel is faded and does not glow.

    Stub of the foundation: the panel's outline and the mic's name. Branch build/amp-view builds it. */
class MicPanel : public juce::Component
{
public:
    MicPanel (StGuitarProcessor&, ViewState&, int side);
    void tick (double dt);
    void paint (juce::Graphics&) override;
    int getSide() const noexcept { return side; }
    ViewState& getViewState() const noexcept { return view; }

private:
    StGuitarProcessor& proc;
    ViewState& view;
    const int side;
    st::Animated on;
};

} // namespace stg
