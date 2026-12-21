#pragma once
#include "ViewBase.h"

namespace stg
{

/** The EQ (picture 1F): ST EQ's display and band controls in the plug-in's look, after the cab.
    Stub of the foundation: shows its name until branch build/views builds it. */
class EqView : public ViewBase
{
public:
    EqView (StGuitarProcessor&, ViewState&);
    void tick (double dt) override;
    void paint (juce::Graphics&) override;
    void resized() override;
};

} // namespace stg
