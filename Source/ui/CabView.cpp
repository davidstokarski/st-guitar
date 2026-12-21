#include "CabView.h"

namespace stg
{

CabView::CabView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::cab) {}

void CabView::tick (double) {}

void CabView::paint (juce::Graphics& g) { paintPlaceholder (g, viewName (which)); }

void CabView::resized() {}

} // namespace stg
