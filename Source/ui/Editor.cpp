#include "Editor.h"

using namespace stg;

/** The keys belong to the host: no button of `c` keeps them after a click, where Return or Space would press it again. */
static void leaveKeysToHost (juce::Component& c)
{
    if (auto* button = dynamic_cast<juce::Button*> (&c)) button->setWantsKeyboardFocus (false);
    for (auto* child : c.getChildren()) leaveKeysToHost (*child);
}

StGuitarEditor::StGuitarEditor (StGuitarProcessor& p)
    : EditorBase (p, designWidth, designHeight), proc (p), view (p), bar (p, view), footer (p), tuner (p), gatePanel (p), doublerPanel (p), inputPanel (p, bar.inputLevel)
{
    header.setProductName ("Guitar");
    header.setLogoColour (st::Theme::get().silkMark);
    header.setMultiViewCallback ([this] { openMultiView(); });
    header.extendSettingsMenu = [this] (juce::PopupMenu& m) { m.addSubMenu ("Oversampling", footer.oversamplingMenu()); };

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
    content.addChildComponent (doublerPanel);
    content.addChildComponent (inputPanel);
    bar.gate.onExpand = [this] { turnPanel (gatePanel); };
    bar.doubler.onExpand = [this] { turnPanel (doublerPanel); };
    content.addMouseListener (&outside, true);
    header.setBufferedToImage (true);
    header.toFront (false);
    leaveKeysToHost (content);
    content.setWantsKeyboardFocus (true);           // a click anywhere takes the keys from the EQ or from an open field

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
    // neither may go on behind a closed window: the open tuner mutes, and with Delta only the noise plays that the gate takes away
    proc.getEngine().tunerOpen.store (false);
    gatePanel.endDelta();
    closePanels();
    multiView.reset();
    getContent().removeMouseListener (&outside);
}

void StGuitarEditor::clickedSomewhere (juce::Component& c)
{
    // the views and the tuner lie behind the panels, and the notch changes the view; the rest of the bar, the header (undo, A/B,
    // the presets) and the footer are of use while a panel is open
    const auto within = [&c] (juce::Component& parent) { return &c == &parent || parent.isParentOf (&c); };
    if (&c == &getContent() || within (tuner) || within (bar.notch) || std::any_of (views.begin(), views.end(), [&] (auto& v) { return within (*v); })) closePanels();
}

void StGuitarEditor::turnPanel (BarPanel& panel)
{
    closePanels (&panel);
    if (! panel.isOpen()) tuner.close();
    panel.toggle();
}

bool StGuitarEditor::closeTopmost()
{
    // the prompt for a preset's name covers the window; its field takes Esc itself, its buttons leave it to us
    for (auto* c : getContent().getChildren())
        if (dynamic_cast<st::TextPrompt*> (c) != nullptr)
        {
            for (auto* in : c->getChildren())
                if (auto* button = dynamic_cast<juce::Button*> (in); button != nullptr && button->getButtonText() == "Cancel") button->triggerClick();
            return true;
        }
    if (multiView != nullptr) { multiView.reset(); return true; }
    if (views[(size_t) view.view()]->cancelDrag()) return true;     // it is in the hand, whatever is open over it
    for (BarPanel* panel : std::initializer_list<BarPanel*> { &gatePanel, &doublerPanel, &inputPanel })
        if (panel->isOpen()) { panel->setOpen (false); return true; }
    if (proc.getEngine().tunerOpen.load()) { tuner.close(); return true; }
    return views[(size_t) view.view()]->closeTopmost();
}

bool StGuitarEditor::keyPressed (const juce::KeyPress& key)
{
    return (key == juce::KeyPress::escapeKey && closeTopmost()) || EditorBase::keyPressed (key);
}

void StGuitarEditor::closePanels (const BarPanel* but)
{
    for (BarPanel* panel : std::initializer_list<BarPanel*> { &gatePanel, &doublerPanel, &inputPanel })
        if (panel != but) panel->setOpen (false);
}

void StGuitarEditor::openMultiView()
{
    if (multiView != nullptr) { multiView.reset(); return; }
    closePanels();                                  // it covers everything: neither Delta nor the tuner's silence goes on under it
    tuner.close();
    st::MultiView::Options o;
    o.leftmostKind = "ST Guitar";
    multiView = std::make_unique<st::MultiView> (proc, o);
    multiView->onClose = [this]
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StGuitarEditor> (this)] { if (safe != nullptr) safe->multiView.reset(); });
    };
    leaveKeysToHost (*multiView);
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
    keepPictures (dt);
    const bool tunes = proc.getEngine().tunerOpen.load (std::memory_order_relaxed);
    if (tunes && ! tunerWasOpen) closePanels();     // it opens under them
    tunerWasOpen = tunes;
    tuner.tick (dt);
    if (bar.inputLevel.getState() != InputLevel::State::off && ! inputPanel.isOpen()) closePanels (&inputPanel);
    inputPanel.setOpen (bar.inputLevel.getState() != InputLevel::State::off);
    for (BarPanel* panel : std::initializer_list<BarPanel*> { &gatePanel, &doublerPanel, &inputPanel }) panel->tick (dt);
    bar.gate.setExpanded (gatePanel.isOpen());
    bar.doubler.setExpanded (doublerPanel.isOpen());
    dim.setTarget (proc.param (ids::bypass).getValue() >= 0.5f ? 1.0f : 0.0f);
    if (dim.tick (dt, 10.0f)) getContent().repaint (0, headerHeight, designWidth, footerTop - headerHeight);
}

void StGuitarEditor::keepPictures (double dt)
{
    for (int i = 0; i < kNumViews; ++i)
    {
        auto& p = pictures[(size_t) i];
        if (views[(size_t) i]->isVisible()) p = { true, 0.0 };
        else if (p.there && (p.unseen += dt) > keptFor)
        {
            views[(size_t) i]->release();
            p.there = false;
        }
    }
    const int at = bar.notch.getHovered();
    aiming = at >= 0 && ! pictures[(size_t) at].there ? aiming + dt : 0.0;
    if (aiming > aims) drawAhead (at);
}

/** Draws a hidden view once where nobody sees it. */
void StGuitarEditor::drawAhead (int i)
{
    aiming = 0.0;
    if (backdropScale <= 0.0f) return;
    auto& v = *views[(size_t) i];
    v.tick (0.0);
    juce::Image away (juce::Image::ARGB, juce::roundToInt ((float) v.getWidth() * backdropScale), juce::roundToInt ((float) v.getHeight() * backdropScale), false);
    juce::Graphics g (away);
    g.addTransform (juce::AffineTransform::scale (backdropScale));
    v.paintEntireComponent (g, true);
    pictures[(size_t) i] = { true, 0.0 };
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
        backdrop = juce::Image (juce::Image::RGB, juce::roundToInt ((float) full.getWidth() * pixelScale), juce::roundToInt ((float) full.getHeight() * pixelScale), true);   // (its last row may be half covered)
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
    g.setColour (style::shadow().withAlpha (0.42f * dim.current));
    g.fillRect (0, headerHeight, designWidth, footerTop - headerHeight);
}
