#include "PedalsView.h"

namespace stg
{

PedalsView::PedalsView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::pedals) {}

void PedalsView::tick (double) {}

void PedalsView::paint (juce::Graphics& g) { paintPlaceholder (g, viewName (which)); }

void PedalsView::resized() {}

} // namespace stg
