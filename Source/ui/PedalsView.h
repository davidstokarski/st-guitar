#pragma once
#include "ViewBase.h"

namespace stg
{

/** The pedal board (picture 1A): the pedals in their order on a grey board, each drawn in its colour (art/PedalArt.h), glowing with its level; drag to reorder, click a footswitch to turn it on, the knobs are the amp's.
    Stub of the foundation: shows its name until branch build/views builds it. */
class PedalsView : public ViewBase
{
public:
    PedalsView (StGuitarProcessor&, ViewState&);
    void tick (double dt) override;
    void paint (juce::Graphics&) override;
    void resized() override;
};

} // namespace stg
