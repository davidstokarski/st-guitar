#pragma once
#include "ViewBase.h"

namespace stg
{

/** The rack (picture 1G): grey rails, a unit per effect in its colour (art/RackArt.h): Compressor (orange) with gain reduction, Delay (blue), Reverb (purple); drag to reorder.
    Stub of the foundation: shows its name until branch build/views builds it. */
class EffectsView : public ViewBase
{
public:
    EffectsView (StGuitarProcessor&, ViewState&);
    void tick (double dt) override;
    void paint (juce::Graphics&) override;
    void resized() override;
};

} // namespace stg
