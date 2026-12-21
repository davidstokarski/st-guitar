#pragma once
#include "ViewBase.h"

namespace stg
{

/** The cab and its mics (pictures 1C - 1E): the cab in the middle (split down the middle with a squiggle when the sides differ), a mic panel either side (MicPanel.h) in its cab's colour; a side that is off is faded and does not glow.
    Stub of the foundation: shows its name until branch build/amp-view builds it. */
class CabView : public ViewBase
{
public:
    CabView (StGuitarProcessor&, ViewState&);
    void tick (double dt) override;
    void paint (juce::Graphics&) override;
    void resized() override;
};

} // namespace stg
