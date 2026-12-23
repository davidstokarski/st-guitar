#include "PedalsView.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
    /** The words of the places to add (a light grey between values and labels). */
    juce::Colour placeText() { return style::text().interpolatedWith (style::textDim(), 0.25f); }
}

//==============================================================================
AddPlace::AddPlace (const juce::String& t, const juce::String& tooltip, bool w) : text (t), wide (w)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void AddPlace::place (juce::Rectangle<float> b, const juce::AffineTransform& toParent)
{
    if (b != box)
    {
        box = b;
        dashes = hw::dashed (art::roundedBox (b, wide ? 8.0f : 20.0f), 6.0f, 7.0f, 1.2f);
    }
    const auto area = b.transformedBy (toParent).expanded (2.0f).getSmallestIntegerContainer();
    mapping = toParent.translated ((float) -area.getX(), (float) -area.getY());
    if (area != getBounds()) setBounds (area);
    else repaint();
}

void AddPlace::tick (double dt)
{
    if (hover.tick (dt, 16.0f)) repaint();
}

bool AddPlace::hitTest (int x, int y)
{
    return box.contains (juce::Point<float> ((float) x, (float) y).transformedBy (mapping.inverted()));
}

void AddPlace::paint (juce::Graphics& g)
{
    const float h = hover.current, s = std::sqrt (std::abs (mapping.getDeterminant()));
    g.setColour (style::lines().withAlpha (0.22f + 0.14f * h));
    g.fillPath (dashes, mapping);
    const float cx = box.getCentreX(), cy = box.getCentreY();
    const auto ring = wide ? juce::Point<float> (cx - 62.0f, cy) : juce::Point<float> (cx, cy - 14.0f);
    const float r = wide ? 12.0f : 20.0f, arm = wide ? 5.0f : 7.0f;
    g.setColour (style::lines().withAlpha (0.4f + 0.2f * h));
    g.strokePath (art::circle (ring.x, ring.y, r), juce::PathStrokeType (1.0f), mapping);
    juce::Path plus;
    plus.startNewSubPath (ring.x - arm, ring.y);
    plus.lineTo (ring.x + arm, ring.y);
    plus.startNewSubPath (ring.x, ring.y - arm);
    plus.lineTo (ring.x, ring.y + arm);
    const auto ink = placeText().interpolatedWith (style::text(), h);
    g.setColour (ink);
    g.strokePath (plus, juce::PathStrokeType (wide ? 1.5f : 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), mapping);
    const auto at = (wide ? juce::Point<float> (cx - 40.0f, cy + 5.0f) : juce::Point<float> (cx, cy + 30.0f)).transformedBy (mapping);
    art::drawText (g, text, at.x, at.y, art::font (14.0f * s), wide ? juce::Justification::left : juce::Justification::horizontallyCentred);
}

void AddPlace::mouseUp (const juce::MouseEvent& e)
{
    if (! hitTest (e.x, e.y) || e.mouseWasDraggedSinceMouseDown()) return;
    if (onClick) onClick();
}

//==============================================================================
PedalsView::PedalsView (StGuitarProcessor& p, ViewState& v)
    : ViewBase (p, v, View::pedals), addPlace ("Add pedal", "Add a pedal to the board", false),
      picker ({ 2, 0.6f, 146, 231, 526, "Every pedal is on the board" })
{
    buildBoard (boards[0], boardW);
    buildBoard (boards[1], longBoardW);
    for (int i = 0; i < numPedals; ++i)
    {
        const auto id = (PedalId) i;
        auto& pedal = pedals[(size_t) i];
        pedal = std::make_unique<PedalUnit> (p, id);
        pedal->onLift = [this, id] (float x) { lift (id, x); };
        pedal->onDrag = [this] (float x) { dragTo (x); };
        pedal->onDrop = [this] { drop(); };
        pedal->onMenu = [this, id] { st::showMenu (menuFor (id), pedals[(size_t) id].get(), {}, true); };
        addChildComponent (*pedal);
    }
    addPlace.onClick = [this] { picker.open (choices(), addPlace.getBounds()); };
    addAndMakeVisible (addPlace);
    addChildComponent (shadow);
    addChildComponent (picker);
    arrange (proc.getBoard(), false);
}

PedalsView::~PedalsView() = default;

void PedalsView::buildBoard (art::LineArt& a, float bw)
{
    // the board: a surface the pedals stand on, its front edge showing, a dark shadow under it; grey lines only
    a.clear();
    a.setColour (style::grey());
    const float bx = rowCentre - 0.5f * bw, by = boardY, bh = boardH, bz = boardZ;
    juce::Path shade;
    shade.addEllipse (bx, by + bh + bz + 10.0f - 22.0f, bw, 44.0f);
    a.shadow (shade, style::shadow().withAlpha (0.35f), 30.0f);
    constexpr float pi = juce::MathConstants<float>::pi;
    auto side = [&] (bool closed)
    {
        juce::Path p;
        p.startNewSubPath (bx, by + bh - 18.0f);
        p.lineTo (bx, by + bh - 18.0f + bz);
        p.addCentredArc (bx + 18.0f, by + bh - 18.0f + bz, 18.0f, 18.0f, 0.0f, -0.5f * pi, -pi);
        p.lineTo (bx + bw - 18.0f, by + bh + bz);
        p.addCentredArc (bx + bw - 18.0f, by + bh - 18.0f + bz, 18.0f, 18.0f, 0.0f, pi, 0.5f * pi);
        p.lineTo (bx + bw, by + bh - 18.0f);
        if (closed) p.closeSubPath();
        return p;
    };
    a.fill (side (true), style::well());
    a.fill (art::roundedBox ({ bx, by, bw, bh }, 18.0f), style::hardwareFace());
    a.line (side (false), 0.6f);
    a.line (art::segment (bx + 12.0f, by + bh + bz * 0.5f, bx + bw - 12.0f, by + bh + bz * 0.5f), 0.18f);
    a.line (art::roundedBox ({ bx, by, bw, bh }, 18.0f), 0.8f);
    a.line (art::roundedBox ({ bx + 3.5f, by + 3.5f, bw - 7.0f, bh - 7.0f }, 14.5f), 0.26f);
    for (int i = 1; i <= 4; ++i)
    {
        const float y = by + (float) i * bh / 5.0f;
        a.line (art::segment (bx + 26.0f, y, bx + bw - 26.0f, y), 0.15f - 0.02f * (float) i);
    }
    a.setTransform (fromMockup());
}

//==============================================================================
PedalsView::Row PedalsView::rowFor (const BoardOrder& o) noexcept
{
    Row r;
    for (int i = 0; i < o.size; ++i) r.pedals += PedalUnit::widthOf (o.slots[(size_t) i]);
    const bool more = o.size < numPedals;
    const float gaps = (float) juce::jmax (0, more ? o.size : o.size - 1);
    r.gap = widestGap;
    // what doesn't fit any more: first the place gets slimmer, then the pedals move closer
    r.place = more ? juce::jlimit (slimPlace, widestPlace, longestRow - r.pedals - gaps * r.gap) : 0.0f;
    if (gaps > 0.0f) r.gap = juce::jlimit (12.0f, widestGap, (longestRow - r.pedals - r.place) / gaps);
    r.width = r.pedals + gaps * r.gap + r.place;
    r.left = rowCentre - 0.5f * r.width;
    return r;
}

std::array<float, (size_t) PedalsView::numPedals> PedalsView::lefts (const BoardOrder& o) const
{
    std::array<float, (size_t) numPedals> x = lastLeft;
    const auto row = rowFor (o);
    float left = row.left;
    for (int i = 0; i < o.size; ++i)
    {
        const auto id = o.slots[(size_t) i];
        x[(size_t) id] = left;
        left += PedalUnit::widthOf (id) + row.gap;
    }
    return x;
}

juce::Range<float> PedalsView::placeFor (const BoardOrder& o) const
{
    const auto row = rowFor (o);
    const float right = row.left + row.width;
    return { right - row.place, right };
}

void PedalsView::arrange (const BoardOrder& o, bool animate)
{
    const auto before = lefts (order), after = lefts (o);
    const auto placeWas = placeFor (order), placeNow = placeFor (o);
    const float placeBefore = placeWas.getStart() + placeGlide.current;
    for (int i = 0; i < numPedals; ++i)
    {
        const auto id = (PedalId) i;
        auto& g = glide[(size_t) i];
        const bool was = order.contains (id), is = o.contains (id);
        if (animate && was && is) { g.current += before[(size_t) i] - after[(size_t) i]; g.setTarget (0.0f); }
        else if (! (animate && was && ! is)) g.snap (0.0f);
        presence[(size_t) i].setTarget (is ? 1.0f : 0.0f);
        if (! animate) presence[(size_t) i].snap (is ? 1.0f : 0.0f);
        pedals[(size_t) i]->setInterceptsMouseClicks (is, is);
    }
    order = o;
    placeWidth.setTarget (placeNow.getLength());
    longer.setTarget (rowFor (o).width > boardW - 24.0f ? 1.0f : 0.0f);
    if (animate) { placeGlide.current = placeBefore - placeNow.getStart(); placeGlide.setTarget (0.0f); }
    else
    {
        placeGlide.snap (0.0f);
        placeWidth.snap (placeWidth.target);
        longer.snap (longer.target);
    }
    layoutPedals();
}

void PedalsView::layoutPedals()
{
    const auto x = lefts (order);
    for (int i = 0; i < numPedals; ++i)
    {
        const auto id = (PedalId) i;
        auto& pedal = *pedals[(size_t) i];
        const float alpha = presence[(size_t) i].current;
        pedal.setVisible (alpha > 0.001f);
        if (! pedal.isVisible()) continue;
        if (! juce::exactlyEqual (pedal.getAlpha(), alpha)) pedal.setAlpha (alpha);
        const float left = id == lifted ? liftX : order.contains (id) ? x[(size_t) i] + glide[(size_t) i].current : lastLeft[(size_t) i];
        if (order.contains (id) || id == lifted) lastLeft[(size_t) i] = left;
        // the art's origin goes to the pedal's top left on the board; a lifted pedal rises a little
        const float rise = id == lifted ? 6.0f : 0.0f;
        const auto origin = juce::Point<float> (left, pedalTop - rise).transformedBy (fromMockup()) - pedal.originInLocal();
        pedal.setTopLeftPosition (juce::roundToInt (origin.x), juce::roundToInt (origin.y));
        shadow.follow (pedal, { 0.0f, 0.0f, pedal.getArtWidth(), PedalUnit::height + PedalUnit::front }, id == lifted);
    }
    // the place goes once every pedal is on the board
    addPlace.setVisible (placeWidth.current > 60.0f);
    addPlace.setAlpha (juce::jlimit (0.0f, 1.0f, (placeWidth.current - 60.0f) / (slimPlace - 60.0f)));
    addPlace.place ({ placeFor (order).getStart() + placeGlide.current, pedalTop + placeDrop, juce::jmax (60.0f, placeWidth.current), placeH }, fromMockup());
}

void PedalsView::resized()
{
    picker.setBounds (getLocalBounds());
    layoutPedals();
}

void PedalsView::shown (bool now)
{
    if (! now) { cancelDrag(); picker.dismiss(); return; }
    arrange (proc.getBoard(), false);
    placed = true;
}

//==============================================================================
void PedalsView::lift (PedalId id, float x)
{
    if (! order.contains (id)) return;
    lifted = id;
    liftX = lefts (order)[(size_t) id] + glide[(size_t) id].current;
    liftGrab = x / u - liftX;
    pedals[(size_t) id]->setLifted (true);
    pedals[(size_t) id]->toFront (false);
    layoutPedals();
}

void PedalsView::dragTo (float x)
{
    if (lifted == PedalId::count) return;
    const float half = 0.5f * (longer.target > 0.5f ? longBoardW : boardW) + 40.0f;
    liftX = juce::jlimit (rowCentre - half, rowCentre + half - PedalUnit::widthOf (lifted), x / u - liftGrab);
    // the place whose spot is nearest to where the pedal is held
    int best = order.placeOf (lifted);
    float nearest = 1.0e9f;
    for (int place = 0; place < order.size; ++place)
    {
        auto o = order;
        o.move (lifted, place);
        if (const float d = std::abs (lefts (o)[(size_t) lifted] - liftX); d < nearest) { nearest = d; best = place; }
    }
    if (best != order.placeOf (lifted))
    {
        auto o = order;
        o.move (lifted, best);
        arrange (o, true);
    }
    layoutPedals();
}

void PedalsView::drop()
{
    if (lifted == PedalId::count) return;
    const auto id = std::exchange (lifted, PedalId::count);
    pedals[(size_t) id]->setLifted (false);
    glide[(size_t) id].current = liftX - lefts (order)[(size_t) id];
    glide[(size_t) id].setTarget (0.0f);
    proc.setBoard (order, "Move " + juce::String (pedalName (id)));
    layoutPedals();
}

void PedalsView::cancelDrag()
{
    if (lifted == PedalId::count) return;
    const auto id = lifted;
    arrange (proc.getBoard(), true);
    lifted = PedalId::count;
    pedals[(size_t) id]->setLifted (false);
    glide[(size_t) id].current = liftX - lefts (order)[(size_t) id];
    glide[(size_t) id].setTarget (0.0f);
    layoutPedals();
}

juce::PopupMenu PedalsView::menuFor (PedalId id)
{
    juce::PopupMenu m;
    juce::Component::SafePointer<PedalsView> safe (this);
    const auto now = proc.getBoard();
    auto move = [safe, id] (int place) { return [safe, id, place] { if (safe != nullptr) { auto o = safe->proc.getBoard(); o.move (id, place); safe->proc.setBoard (o, "Move " + juce::String (pedalName (id))); } }; };
    m.addItem ("Take off the board", [safe, id] { if (safe != nullptr) safe->takeOff (id); });
    if (now.size > 1)
    {
        m.addSeparator();
        m.addItem ("Move to the start", now.placeOf (id) > 0, false, move (0));
        m.addItem ("Move to the end", now.placeOf (id) < now.size - 1, false, move (now.size - 1));
    }
    return m;
}

std::vector<PedalId> PedalsView::missing() const
{
    // in the order they belong in the signal
    std::vector<PedalId> ids;
    const auto now = proc.getBoard();
    for (int rank = 0; rank < numPedals; ++rank)
        for (int i = 0; i < numPedals; ++i)
            if (const auto id = (PedalId) i; pedalRank (id) == rank && ! now.contains (id)) ids.push_back (id);
    return ids;
}

std::vector<AddPicker::Choice> PedalsView::choices()
{
    std::vector<AddPicker::Choice> all;
    for (const auto id : missing())
        all.push_back ({ pedals[(size_t) id].get(), { 0.0f, -21.0f, PedalUnit::widthOf (id), PedalUnit::height + PedalUnit::front + 21.0f },
                         pedalName (id), pedalPurpose (id), [this, id] { add (id); } });
    return all;
}

void PedalsView::takeOff (PedalId id)
{
    auto o = proc.getBoard();
    if (! o.contains (id)) return;
    o.remove (id);
    proc.setBoard (o, "Take off " + juce::String (pedalName (id)));
}

void PedalsView::add (PedalId id)
{
    auto o = proc.getBoard();
    if (o.contains (id)) return;
    addWhereItBelongs (o, id);
    lastLeft[(size_t) id] = lefts (o)[(size_t) id];
    proc.setBoard (o, "Add " + juce::String (pedalName (id)));
}

//==============================================================================
void PedalsView::tick (double dt)
{
    bool moves = false;
    if (lifted != PedalId::count)
    {
        if (juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::escapeKey)) cancelDrag();
    }
    else if (const auto now = proc.getBoard(); ! (now == order))
    {
        // a pedal comes onto the board where it will stand
        for (int i = 0; i < now.size; ++i)
            if (const auto id = now.slots[(size_t) i]; ! order.contains (id)) lastLeft[(size_t) id] = lefts (now)[(size_t) id];
        arrange (now, placed);
        moves = true;
        if (picker.isOpen())                        // undo or a preset, behind it
        {
            if (now.size < numPedals) picker.setChoices (choices());
            else picker.close();
        }
    }
    placed = true;
    for (auto& p : presence)
        if (! juce::exactlyEqual (p.current, p.target)) { p.tick (dt, 12.0f); moves = true; }
    for (auto& g : glide)
        if (! juce::exactlyEqual (g.current, g.target)) { g.tick (dt, 14.0f); if (std::abs (g.current) < 0.2f) g.snap (0.0f); moves = true; }
    if (! juce::exactlyEqual (placeGlide.current, placeGlide.target)) { placeGlide.tick (dt, 14.0f); if (std::abs (placeGlide.current) < 0.2f) placeGlide.snap (0.0f); moves = true; }
    if (! juce::exactlyEqual (placeWidth.current, placeWidth.target)) { placeWidth.tick (dt, 14.0f); if (std::abs (placeWidth.current - placeWidth.target) < 0.2f) placeWidth.snap (placeWidth.target); moves = true; }
    if (! juce::exactlyEqual (longer.current, longer.target))
    {
        longer.tick (dt, 12.0f);
        if (std::abs (longer.current - longer.target) < 0.004f) longer.snap (longer.target);
        repaint();
    }
    if (moves) layoutPedals();
    for (auto& p : pedals)
        if (p->isVisible()) p->tick (dt);
    shadow.tick (dt);
    addPlace.tick (dt);
    picker.tick (dt);
}

void PedalsView::paint (juce::Graphics& g)
{
    if (longer.current < 1.0f) boards[0].paint (g, 0.0f, 1.0f - longer.current);
    if (longer.current > 0.0f) boards[1].paint (g, 0.0f, longer.current);
    const auto at = juce::Point<float> (rowCentre, hintY).transformedBy (fromMockup());
    g.setColour (style::textFaint());
    art::drawText (g, "Drag a pedal to change the order. Click its footswitch to turn it on or off.", at.x, at.y,
                   art::font (13.0f * u, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);
}

} // namespace stg
