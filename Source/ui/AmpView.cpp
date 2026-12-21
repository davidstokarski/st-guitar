#include "AmpView.h"

namespace stg
{

AmpView::AmpView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::amp) {}

void AmpView::tick (double) {}

void AmpView::paint (juce::Graphics& g) { paintPlaceholder (g, viewName (which)); }

void AmpView::resized() {}

} // namespace stg
