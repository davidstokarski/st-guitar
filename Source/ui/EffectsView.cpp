#include "EffectsView.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
}

EffectsView::EffectsView (StGuitarProcessor& p, ViewState& v)
    : ViewBase (p, v, View::effects),
      shelf (shelfLayout(), [this] (juce::Graphics& g)
      {
          style::paintBackdrop (g, { 0.0f, (float) -top, 1100.0f, 700.0f });
          rails.paint (g, 0.0f);
          paintHint (g);
      }),
      addPlace ("Add effect", "Add an effect to the rack", true),
      picker ({ 1, 0.74f, 530, 102, 400, "Every effect is in the rack" })
{
    buildRails();
    addAndMakeVisible (shelf);
    for (int i = 0; i < numUnits; ++i)
    {
        const auto id = (RackId) i;
        auto& unit = units[(size_t) i];
        unit = std::make_unique<RackUnit> (p, id);
        unit->onLift = [this, id] (float y) { lift (id, y); };
        unit->onDrag = [this] (float y) { dragTo (y); };
        unit->onDrop = [this] { drop(); };
        unit->onMenu = [this, id] { st::showMenu (menuFor (id), units[(size_t) id].get(), {}, true); };
        shelf.addChildComponent (*unit);
        lastTop[(size_t) i] = firstTop + (float) i * pitch;
    }
    addPlace.onClick = [this] { picker.open (choices(), addPlace.getBounds()); };
    shelf.addAndMakeVisible (addPlace);
    shelf.addChildComponent (shadow);
    addChildComponent (picker);
    arrange (proc.getRack(), false);
}

EffectsView::~EffectsView() = default;

Shelf::Layout EffectsView::shelfLayout()
{
    auto x = [] (float v) { return juce::roundToInt (v * u); };
    auto y = [] (float v) { return juce::roundToInt (v * u) - top; };
    return { Shelf::Axis::down, { y (railTop), y (railBottom) }, { x (rackX - 40.0f), x (rackX + rackW + 20.0f) },
             { x (rackX + rackW + 24.0f), y (railTop + 20.0f), 12, x (railBottom - railTop - 40.0f) } };
}

void EffectsView::buildRails()
{
    // two rails behind the ears, holes every 22 units (the screws of every unit sit on them)
    auto& a = rails;
    a.clear();
    a.setColour (style::grey());
    for (float x : { rackX + 7.0f, rackX + rackW - 39.0f })
    {
        const juce::Rectangle<float> rail (x, railTop, 32.0f, railBottom - railTop);
        a.fill (art::roundedBox (rail, 5.0f), style::hardwareBox());
        a.line (art::roundedBox (rail, 5.0f), 0.6f);
        a.line (art::roundedBox (rail.reduced (3.0f), 3.0f), 0.2f);
        for (float y = railTop + 18.0f; y < railBottom - 8.0f; y += holePitch)
            a.line (art::roundedBox ({ x + 11.0f, y - 3.0f, 10.0f, 6.0f }, 3.0f), 0.38f);
    }
    a.setTransform (fromMockup());
}

//==============================================================================
std::array<float, (size_t) EffectsView::numUnits> EffectsView::tops (const RackOrder& o) const
{
    auto y = lastTop;
    for (int i = 0; i < o.size; ++i) y[(size_t) o.slots[(size_t) i]] = firstTop + (float) i * pitch;
    return y;
}

void EffectsView::arrange (const RackOrder& o, bool animate)
{
    const auto before = tops (order), after = tops (o);
    const float placeBefore = placeTop (order) + placeGlide.current;
    for (int i = 0; i < numUnits; ++i)
    {
        const auto id = (RackId) i;
        auto& g = glide[(size_t) i];
        const bool was = order.contains (id), is = o.contains (id);
        if (animate && was && is) { g.current += before[(size_t) i] - after[(size_t) i]; g.setTarget (0.0f); }
        else if (! (animate && was && ! is)) g.snap (0.0f);
        presence[(size_t) i].setTarget (is ? 1.0f : 0.0f);
        if (! animate) presence[(size_t) i].snap (is ? 1.0f : 0.0f);
        units[(size_t) i]->setInterceptsMouseClicks (is, is);
    }
    order = o;
    shelf.setReach ((placeTop (o) + placeH + 16.0f - railBottom) * u);
    if (animate) { placeGlide.current = placeBefore - placeTop (o); placeGlide.setTarget (0.0f); }
    else
    {
        placeGlide.snap (0.0f);
        shelf.goTo (shelf.getPosition(), false);
    }
    layoutUnits();
}

void EffectsView::layoutUnits()
{
    const auto y = tops (order);
    const auto toShelf = fromMockup().translated (0.0f, -shelf.getPosition());
    for (int i = 0; i < numUnits; ++i)
    {
        const auto id = (RackId) i;
        auto& unit = *units[(size_t) i];
        const float alpha = presence[(size_t) i].current;
        unit.setVisible (alpha > 0.001f);
        if (! unit.isVisible()) continue;
        if (! juce::exactlyEqual (unit.getAlpha(), alpha)) unit.setAlpha (alpha);
        const float top = id == lifted ? liftY : order.contains (id) ? y[(size_t) i] + glide[(size_t) i].current : lastTop[(size_t) i];
        if (order.contains (id) || id == lifted) lastTop[(size_t) i] = top;
        // a lifted unit stands a little out of the rack
        const float out = id == lifted ? 4.0f : 0.0f;
        const auto origin = juce::Point<float> (rackX - out, top).transformedBy (toShelf) - unit.originInLocal();
        unit.setTopLeftPosition (juce::roundToInt (origin.x), juce::roundToInt (origin.y));
        shadow.follow (unit, { 0.0f, 0.0f, RackUnit::width, RackUnit::height }, id == lifted);
    }
    addPlace.place ({ rackX, placeTop (order) + placeGlide.current, rackW, placeH }, toShelf);
}

void EffectsView::resized()
{
    shelf.setBounds (getLocalBounds());
    picker.setBounds (getLocalBounds());
    layoutUnits();
}

void EffectsView::shown (bool now)
{
    if (! now) { cancelDrag(); picker.dismiss(); return; }
    arrange (proc.getRack(), false);
    placed = true;
}

//==============================================================================
void EffectsView::lift (RackId id, float y)
{
    if (! order.contains (id)) return;
    lifted = id;
    liftY = tops (order)[(size_t) id] + glide[(size_t) id].current;
    liftGrab = (y + (float) top + shelf.getPosition()) / u - liftY;
    pointer = y;
    units[(size_t) id]->setLifted (true);
    units[(size_t) id]->toFront (false);
    layoutUnits();
}

void EffectsView::dragTo (float y)
{
    if (lifted == RackId::count) return;
    pointer = y;
    liftY = juce::jlimit (railTop - 30.0f, railBottom - RackUnit::height + 30.0f, (y + (float) top) / u - liftGrab) + shelf.getPosition() / u;
    int best = order.placeOf (lifted);
    float nearest = 1.0e9f;
    for (int place = 0; place < order.size; ++place)
    {
        auto o = order;
        o.move (lifted, place);
        if (const float d = std::abs (tops (o)[(size_t) lifted] - liftY); d < nearest) { nearest = d; best = place; }
    }
    if (best != order.placeOf (lifted))
    {
        auto o = order;
        o.move (lifted, best);
        arrange (o, true);
    }
    layoutUnits();
}

void EffectsView::drop()
{
    if (lifted == RackId::count) return;
    const auto id = std::exchange (lifted, RackId::count);
    units[(size_t) id]->setLifted (false);
    glide[(size_t) id].current = liftY - tops (order)[(size_t) id];
    glide[(size_t) id].setTarget (0.0f);
    proc.setRack (order, "Move " + juce::String (rackName (id)));
    layoutUnits();
}

bool EffectsView::closeTopmost() { return picker.closeIfOpen(); }

bool EffectsView::cancelDrag()
{
    if (lifted == RackId::count) return false;
    const auto id = lifted;
    arrange (proc.getRack(), true);
    lifted = RackId::count;
    units[(size_t) id]->setLifted (false);
    glide[(size_t) id].current = liftY - tops (order)[(size_t) id];
    glide[(size_t) id].setTarget (0.0f);
    layoutUnits();
    return true;
}

juce::PopupMenu EffectsView::menuFor (RackId id)
{
    juce::PopupMenu m;
    juce::Component::SafePointer<EffectsView> safe (this);
    const auto now = proc.getRack();
    auto move = [safe, id] (int place) { return [safe, id, place] { if (safe != nullptr) { auto o = safe->proc.getRack(); o.move (id, place); safe->proc.setRack (o, "Move " + juce::String (rackName (id))); } }; };
    m.addItem ("Take out of the rack", [safe, id] { if (safe != nullptr) safe->takeOut (id); });
    if (now.size > 1)
    {
        m.addSeparator();
        m.addItem ("Move to the top", now.placeOf (id) > 0, false, move (0));
        m.addItem ("Move to the bottom", now.placeOf (id) < now.size - 1, false, move (now.size - 1));
    }
    return m;
}

std::vector<RackId> EffectsView::missing() const
{
    std::vector<RackId> ids;
    const auto now = proc.getRack();
    for (int i = 0; i < numUnits; ++i)
        if (const auto id = (RackId) i; ! now.contains (id)) ids.push_back (id);
    return ids;
}

std::vector<AddPicker::Choice> EffectsView::choices()
{
    std::vector<AddPicker::Choice> all;
    for (const auto id : missing())
        all.push_back ({ units[(size_t) id].get(), { 0.0f, 0.0f, RackUnit::width, RackUnit::height }, rackName (id), {}, [this, id] { add (id); } });
    return all;
}

void EffectsView::takeOut (RackId id)
{
    auto o = proc.getRack();
    if (! o.contains (id)) return;
    o.remove (id);
    proc.setRack (o, "Take out " + juce::String (rackName (id)));
}

void EffectsView::add (RackId id)
{
    auto o = proc.getRack();
    if (o.contains (id)) return;
    o.add (id);
    proc.setRack (o, "Add " + juce::String (rackName (id)));
}

//==============================================================================
void EffectsView::tick (double dt)
{
    bool moves = false;
    if (lifted != RackId::count) shelf.pull (pointer, dt);
    else if (const auto now = proc.getRack(); ! (now == order))
    {
        // a unit comes into the rack where it will sit
        const auto there = tops (now);
        auto added = RackId::count;
        int count = 0;
        for (int i = 0; i < now.size; ++i)
            if (const auto id = now.slots[(size_t) i]; ! order.contains (id)) { lastTop[(size_t) id] = there[(size_t) id]; added = id; ++count; }
        arrange (now, placed);
        if (count == 1)
        {
            if (now.slots[(size_t) now.size - 1] == added) shelf.goTo (shelf.getReach(), true);
            else shelf.reveal (there[(size_t) added] * u - (float) top, (there[(size_t) added] + RackUnit::height) * u - (float) top);
        }
        else if (count > 1) shelf.goTo (0.0f, true);
        moves = true;
        if (picker.isOpen()) picker.setChoices (choices());     // undo or a preset, behind it
    }
    placed = true;
    for (auto& p : presence)
        if (! juce::exactlyEqual (p.current, p.target)) { p.tick (dt, 12.0f); moves = true; }
    for (auto& g : glide)
        if (! juce::exactlyEqual (g.current, g.target)) { g.tick (dt, 14.0f); if (std::abs (g.current) < 0.2f) g.snap (0.0f); moves = true; }
    if (! juce::exactlyEqual (placeGlide.current, placeGlide.target)) { placeGlide.tick (dt, 14.0f); if (std::abs (placeGlide.current) < 0.2f) placeGlide.snap (0.0f); moves = true; }
    if (shelf.tick (dt))
    {
        moves = true;
        if (lifted != RackId::count) dragTo (pointer);
    }
    if (moves) layoutUnits();
    for (auto& unit : units)
        if (unit->isVisible()) unit->tick (dt);
    shadow.tick (dt);
    addPlace.tick (dt);
    picker.tick (dt);
}

void EffectsView::paint (juce::Graphics& g)
{
    rails.paint (g, 0.0f);
    paintHint (g);
}

void EffectsView::paintHint (juce::Graphics& g) const
{
    const auto at = juce::Point<float> (800.0f, hintY).transformedBy (fromMockup());
    g.setColour (style::textFaint());
    art::drawText (g, "Drag a unit by its ears to change the order. Double-click it to turn it on or off.", at.x, at.y, art::font (13.0f * u, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);
}

} // namespace stg
