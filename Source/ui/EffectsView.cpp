#include "EffectsView.h"

namespace stg
{

EffectsView::EffectsView (StGuitarProcessor& p, ViewState& v) : ViewBase (p, v, View::effects) {}

void EffectsView::tick (double) {}

void EffectsView::paint (juce::Graphics& g) { paintPlaceholder (g, viewName (which)); }

void EffectsView::resized() {}

} // namespace stg
