#include "EqView.h"

namespace stg
{

EqView::EqView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::eq) {}

void EqView::tick (double) {}

void EqView::paint (juce::Graphics& g) { paintPlaceholder (g, viewName (which)); }

void EqView::resized() {}

} // namespace stg
