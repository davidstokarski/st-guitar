#pragma once
#include "ViewBase.h"

namespace stg
{

/** The amp (picture 1B): the head on its cab, drawn with art/AmpArt.h; the knobs are amp knobs (art::ampKnob), Hi / Lo inputs, Bright / Crunch toggles, Standby and Power; the row of amps below picks the model.
    Stub of the foundation: shows its name until branch build/amp-view builds it. */
class AmpView : public ViewBase
{
public:
    AmpView (StGuitarProcessor&, ViewState&);
    void tick (double dt) override;
    void paint (juce::Graphics&) override;
    void resized() override;
};

} // namespace stg
