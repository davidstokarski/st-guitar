#include "Editor.h"

using namespace stg;

StGuitarEditor::StGuitarEditor (StGuitarProcessor& p)
    : EditorBase (p, designWidth, designHeight), proc (p), view (p), bar (p, view), footer (p), tuner (p), gatePanel (p)
{
    header.setProductName ("Guitar");
    header.setLogoColour (st::Theme::get().silkMark);
    header.setMultiViewCallback ([this] { openMultiView(); });

    views[(size_t) View::pedals]  = std::make_unique<PedalsView> (p, view);
    views[(size_t) View::amp]     = std::make_unique<AmpView> (p, view);
    views[(size_t) View::cab]     = std::make_unique<CabView> (p, view);
    views[(size_t) View::eq]      = std::make_unique<EqView> (p, view);
    views[(size_t) View::effects] = std::make_unique<EffectsView> (p, view);

    auto& content = getContent();
    for (auto& v : views) content.addChildComponent (*v);
    content.addChildComponent (veil);
    content.addChildComponent (tuner);
    content.addAndMakeVisible (bar);
    content.addAndMakeVisible (footer);
    content.addChildComponent (gatePanel);
    bar.gate.onExpand = [this] { gatePanel.toggle(); };
    content.addMouseListener (&outside, true);
    header.setBufferedToImage (true);
    header.toFront (false);

    for (int i = 0; i < kNumViews; ++i)
    {
        fades[(size_t) i].snap ((int) view.view() == i ? 1.0f : 0.0f);
        off[(size_t) i].snap (view.sectionOn ((View) i) ? 0.0f : 1.0f);
    }
    applyFades();
    updateVeil();
    views[(size_t) view.view()]->shown (true);
    view.addChangeListener (this);
    dim.snap (proc.param (ids::bypass).getValue() >= 0.5f ? 1.0f : 0.0f);
    clock = std::make_unique<st::FrameClock> (content, [this] (double dt) { onFrame (dt); });
    relayout();
}

StGuitarEditor::~StGuitarEditor()
{
    view.removeChangeListener (this);
    clock.reset();
    multiView.reset();
    getContent().removeMouseListener (&outside);
}

void StGuitarEditor::clickedSomewhere (juce::Component& c)
{
    if (! gatePanel.isOpen()) return;
    // the panel itself and the bar (its fader and switch, the levels) keep it open; the notch, which changes the view, doesn't
    const auto within = [&c] (juce::Component& parent) { return &c == &parent || parent.isParentOf (&c); };
    if (within (gatePanel) || (within (bar) && ! within (bar.notch))) return;
    gatePanel.setOpen (false);
}

void StGuitarEditor::openMultiView()
{
    if (multiView != nullptr) { multiView.reset(); return; }
    st::MultiView::Options o;
    o.leftmostKind = "ST Guitar";
    multiView = std::make_unique<st::MultiView> (proc, o);
    multiView->onClose = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StGuitarEditor> (this)] { if (safe != nullptr) safe->multiView.reset(); });
    };
    getContent().addAndMakeVisible (*multiView);
    multiView->setBounds (getContent().getLocalBounds());
    multiView->toFront (true);
}

void StGuitarEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    const auto v = view.view();
    if (fades[(size_t) v].current < 0.001f) views[(size_t) v]->shown (true);
}

void StGuitarEditor::showViewNow (View v)
{
    view.setView (v);
    for (int i = 0; i < kNumViews; ++i)
    {
        fades[(size_t) i].snap (i == (int) v ? 1.0f : 0.0f);
        off[(size_t) i].snap (view.sectionOn ((View) i) ? 0.0f : 1.0f);
    }
    applyFades();
    updateVeil();
}

void StGuitarEditor::updateVeil()
{
    // how much of what shows is a section that is off: follows the cross-fade between views and each section's own fade
    float amount = 0.0f;
    for (int i = 0; i < kNumViews; ++i) amount += fades[(size_t) i].current * off[(size_t) i].current;
    amount = juce::jlimit (0.0f, 1.0f, amount);
    if (std::abs (amount - veil.amount) < 0.001f && veil.isVisible() == (amount > 0.001f)) return;
    veil.amount = amount;
    veil.setVisible (amount > 0.001f);
    veil.repaint();
}

void StGuitarEditor::Veil::paint (juce::Graphics& g)
{
    // no hard edge at its top: it comes in over the first 24 px, under the bar
    const auto c = style::offVeil().withMultipliedAlpha (amount);
    juce::ColourGradient top (c.withAlpha (0.0f), 0.0f, 0.0f, c, 0.0f, 24.0f, false);
    g.setGradientFill (top);
    g.fillRect (getLocalBounds().withHeight (24));
    g.setColour (c);
    g.fillRect (getLocalBounds().withTrimmedTop (24));
}

void StGuitarEditor::applyFades()
{
    for (int i = 0; i < kNumViews; ++i)
    {
        auto& c = *views[(size_t) i];
        const float a = fades[(size_t) i].current;
        const bool visible = a > 0.001f;
        if (c.isVisible() && ! visible) c.shown (false);
        c.setVisible (visible);
        c.setAlpha (a);
        // the one being chosen takes the clicks while both are showing
        c.setInterceptsMouseClicks ((int) view.view() == i, (int) view.view() == i);
    }
}

void StGuitarEditor::onFrame (double dt)
{
    bar.tick (dt);
    bool fading = false;
    for (int i = 0; i < kNumViews; ++i)
    {
        fades[(size_t) i].setTarget ((int) view.view() == i ? 1.0f : 0.0f);
        fading = fades[(size_t) i].tick (dt, 12.0f) || fading;
    }
    if (fading) applyFades();
    bool veiling = false;
    for (int i = 0; i < kNumViews; ++i)
    {
        off[(size_t) i].setTarget (view.sectionOn ((View) i) ? 0.0f : 1.0f);
        veiling = off[(size_t) i].tick (dt, 12.0f) || veiling;
    }
    if (fading || veiling) updateVeil();
    for (auto& v : views)
        if (v->isVisible()) v->tick (dt);
    tuner.tick (dt);
    gatePanel.tick (dt);
    bar.gate.setExpanded (gatePanel.isOpen());
    dim.setTarget (proc.param (ids::bypass).getValue() >= 0.5f ? 1.0f : 0.0f);
    if (dim.tick (dt, 10.0f)) getContent().repaint (0, headerHeight, designWidth, footerTop - headerHeight);
}

void StGuitarEditor::layout (juce::Rectangle<int>)
{
    for (auto& v : views) v->setBounds (0, ViewBase::top, designWidth, ViewBase::bottom - ViewBase::top);
    veil.setBounds (0, ViewBase::freeTop, designWidth, ViewBase::bottom - ViewBase::freeTop);
    bar.setBounds (0, Bar::top, designWidth, Bar::height);
    footer.setBounds (0, footerTop, designWidth, Footer::height);
    if (multiView != nullptr) multiView->setBounds (getContent().getLocalBounds());
}

void StGuitarEditor::paintBackground (juce::Graphics& g, juce::Rectangle<int> area)
{
    // static: rendered once per physical scale, then blitted
    const float pixelScale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto full = getContent().getLocalBounds();
    if (backdrop.isNull() || std::abs (pixelScale - backdropScale) > 0.01f)
    {
        backdropScale = pixelScale;
        backdrop = juce::Image (juce::Image::RGB, juce::roundToInt ((float) full.getWidth() * pixelScale), juce::roundToInt ((float) full.getHeight() * pixelScale), false);
        juce::Graphics bg (backdrop);
        bg.addTransform (juce::AffineTransform::scale (pixelScale));
        style::paintBackdrop (bg, full.toFloat());
        style::paintHeader (bg, full.toFloat().withHeight ((float) headerHeight));
    }
    g.drawImage (backdrop, area.toFloat(), juce::RectanglePlacement::stretchToFit);
}

void StGuitarEditor::paintOverlay (juce::Graphics& g, juce::Rectangle<int>)
{
    // bypassed: the window dims (the footer stays bright, so Bypass is easy to find again)
    if (dim.current <= 0.001f) return;
    g.setColour (juce::Colours::black.withAlpha (0.42f * dim.current));
    g.fillRect (0, headerHeight, designWidth, footerTop - headerHeight);
}
