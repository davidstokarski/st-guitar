#include "EqPanel.h"
#include "SpokenPart.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;                    // window pixels per unit of the pictures

    /** "−3" or "−2.5": a range as the caption writes it. */
    juce::String shortDb (float db)
    {
        const float r = std::round (db * 10.0f) / 10.0f;
        auto s = std::abs (r - std::round (r)) < 0.05f ? juce::String (juce::roundToInt (r)) : juce::String (r, 1);
        if (r > 0.0f) s = "+" + s;
        return withMinus (s);
    }

    /** A line in the low tint it has at rest, and its copy in the part's full colour, as the pictures layer them. */
    void tintedStroke (juce::Graphics& g, const juce::Path& p, float alpha, float level, float width, const juce::AffineTransform& t = {})
    {
        if (alpha <= 0.002f) return;
        const juce::PathStrokeType stroke (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (style::rest (style::red()).withAlpha (juce::jmin (1.0f, alpha)));
        g.strokePath (p, stroke, t);
        if (level > 0.0f)
        {
            g.setColour (style::red().withAlpha (juce::jmin (1.0f, alpha * 0.55f * level)));
            g.strokePath (p, juce::PathStrokeType (width * 1.05f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), t);
        }
    }

    float levelStep (float level) { return std::round (juce::jlimit (0.0f, 1.0f, level) * 4.0f) / 4.0f; }
}

//==============================================================================
EqKnob::EqKnob (EqPanel& p, int b, Kind k)
    : ParameterControl (p.proc.param (ids::band (b, k == Kind::q ? "q" : k == Kind::slope ? "slope" : k == Kind::depth ? "depth" : "gain")), &p.proc.undoManager),
      panel (p), band (b), kind (k)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    if (kind == Kind::gain)
    {
        range = &panel.proc.param (ids::band (band, "dyn_range"));
        rangeAttachment = std::make_unique<juce::ParameterAttachment> (*range, [this] (float v) { rangeDb = v; tick (0.0); });
        rangeAttachment->sendInitialUpdate();
    }
    switch (kind)
    {
        case Kind::q:     setTooltip ("Q: higher is narrower. Drag, double-click types it"); break;
        case Kind::gain:  setTooltip ("Gain of the band. Its scale is the dynamic range: drag it to let the band move with the level"); break;
        case Kind::slope: setTooltip ("How steep the filter is, 6 to 48 dB per octave. Drag or use the wheel"); break;
        case Kind::depth: setTooltip ("Depth: moves what the band boosts further back, wider and softer; what it cuts leaves the middle and stays at the sides"); break;
    }
}

EqKnob::~EqKnob()
{
    finish();
    if (rangeMoves) rangeAttachment->endGesture();
}

float EqKnob::gainToPosition (float db) noexcept
{
    // bent as ST AG's gain dial: the first few dB turn it further
    const float a = std::pow (juce::jmin (1.0f, std::abs (db) / 24.0f), 0.77f);
    return 0.5f + 0.5f * (db < 0.0f ? -a : a);
}

float EqKnob::positionToGain (float p) noexcept
{
    const float d = juce::jlimit (-1.0f, 1.0f, 2.0f * p - 1.0f);
    return (d < 0.0f ? -24.0f : 24.0f) * std::pow (std::abs (d), 1.0f / 0.77f);
}

float EqKnob::position() const
{
    switch (kind)
    {
        case Kind::gain:  return gainToPosition (plainValue());
        case Kind::slope: return juce::jlimit (0.0f, 1.0f, plainValue() / (float) (slopeNames.size() - 1));
        case Kind::q: case Kind::depth: default: return normValue;
    }
}

void EqKnob::place (float x, float y, float r)
{
    radius = r;
    const float w = kind == Kind::gain || kind == Kind::slope ? 168.0f : 84.0f, above = r * 1.54f + 12.0f, below = 2.3f * r + 44.0f;
    const auto area = juce::Rectangle<float> (x - w * 0.5f, y - above, w, above + below).transformedBy (EqPanel::artToLocal()).getSmallestIntegerContainer();
    setBounds (area);
    const auto c = juce::Point<float> (x, y).transformedBy (EqPanel::artToLocal());
    kx = (c.x - (float) area.getX()) / u;
    ky = (c.y - (float) area.getY()) / u;
    builtKey = {};
    rebuild();
}

juce::AffineTransform EqKnob::toLocal() const { return juce::AffineTransform::scale (u); }
juce::Point<float> EqKnob::centre() const { return juce::Point<float> (kx, ky + radius * 0.3f).transformedBy (toLocal()); }
juce::Point<float> EqKnob::ringPoint() const { return art::polar (kx, ky, radius * 1.42f, 60.0f).transformedBy (toLocal()); }

bool EqKnob::onRing (juce::Point<float> p) const
{
    if (kind != Kind::gain || dim) return false;
    const float d = p.getDistanceFrom (juce::Point<float> (kx, ky).transformedBy (toLocal())) / u;
    return d > radius * 1.16f && d < radius * 1.8f && p.y < (ky + radius * 0.75f) * u;
}

juce::String EqKnob::key() const
{
    return juce::String (normValue, 5) + "|" + juce::String (rangeDb, 3) + "|" + juce::String ((int) dim) + "|" + juce::String (levelStep (panel.getLevel()), 2)
         + "|" + juce::String ((int) (valueEntry.isOpen() || rangeEntry.isOpen()));
}

void EqKnob::tick (double dt)
{
    if (kind == Kind::gain) dim = ! st::dsp::eq::hasGain (panel.proc.readBand (band).shape);
    sinceBuilt += dt;
    if (key() == builtKey) return;
    // what changes from elsewhere (a handle dragged in the display) is drawn at most 40 times a second: the knob's picture
    // is the dearest part of the panel to draw
    if (dt > 0.0 && ! dragging && ! ringDrag && sinceBuilt < 1.0 / 40.0) return;
    sinceBuilt = 0.0;
    rebuild();
    repaint();
}

void EqKnob::rebuild()
{
    builtKey = key();
    art.clear();
    art.setColour (style::red());
    const float v = position();
    const float bottom = art::ampKnob (art, kx, ky, radius, v, kind == Kind::gain, dim);
    juce::String value, unit, caption;
    switch (kind)
    {
        case Kind::q:
        {
            const float q = plainValue();
            value = juce::String (q, q >= 9.995f ? 1 : 2);
            caption = "Q";
            break;
        }
        case Kind::gain:
        {
            const float g = plainValue();
            value = withMinus ((g > 0.04f ? "+" : "") + juce::String (std::abs (g) < 0.05f ? 0.0f : g, 1));
            unit = "dB";
            caption = "Gain";
            const auto b = panel.proc.readBand (band);
            if (b.isDynamic()) caption << juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 ")) << "Range " << shortDb (b.dynRange);
            break;
        }
        case Kind::slope:
        {
            const auto name = slopeNames[juce::jlimit (0, slopeNames.size() - 1, juce::roundToInt (plainValue()))];
            value = name.upToFirstOccurrenceOf (" ", false, false);
            unit = name.fromFirstOccurrenceOf (" ", false, false);
            caption = "Slope";
            break;
        }
        case Kind::depth:
            value = juce::String (juce::roundToInt (plainValue()));
            unit = "%";
            caption = "Depth";
            break;
    }
    if (! valueEntry.isOpen() && ! rangeEntry.isOpen()) art::valueText (art, kx, bottom + 20.0f, value, unit, 14.0f);
    art::caption (art, kx, bottom + 37.5f, caption, style::ink (style::red(), levelStep (panel.getLevel())).withMultipliedAlpha (dim ? 0.6f : 1.0f), 12.5f, juce::Justification::horizontallyCentred, 0.1f);
    art.setTransform (toLocal());
}

juce::Rectangle<int> EqKnob::valueArea() const
{
    const float bottom = ky + radius * 1.3f;
    return juce::Rectangle<float> (kx - 36.0f, bottom + 6.0f, 72.0f, 20.0f).transformedBy (toLocal()).getSmallestIntegerContainer();
}

void EqKnob::paint (juce::Graphics& g)
{
    art.paint (g, panel.getLevel());
    if (kind == Kind::gain && (ringHover || ringDrag) && ! dim)
    {
        // the dynamic range: a dashed arc from the gain to where the level can take it, a mark at its end
        const float g0 = plainValue(), a0 = art::knobAngle (gainToPosition (g0)), a1 = art::knobAngle (gainToPosition (juce::jlimit (-24.0f, 24.0f, g0 + rangeDb)));
        const float rr = radius * 1.72f;
        const auto hot = style::hot (style::red(), 0.25f);
        g.addTransform (toLocal());
        g.setColour (style::white().withAlpha (0.08f));
        g.strokePath (art::arc (kx, ky, rr, -135.0f, 135.0f), juce::PathStrokeType (1.0f));
        if (std::abs (a1 - a0) > 0.5f)
        {
            juce::Path dashed;
            const float dash[] = { 3.0f, 4.0f };
            juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createDashedStroke (dashed, art::arc (kx, ky, rr, juce::jmin (a0, a1), juce::jmax (a0, a1)), dash, 2);
            g.setColour (hot.withAlpha (0.85f));
            g.fillPath (dashed);
        }
        const auto end = art::polar (kx, ky, rr, a1);
        g.setColour (hot);
        g.fillEllipse (juce::Rectangle<float> (4.4f, 4.4f).withCentre (end));
    }
}

void EqKnob::mouseMove (const juce::MouseEvent& e)
{
    const bool r = onRing (e.position);
    if (r != ringHover) { ringHover = r; setMouseCursor (r ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::UpDownResizeCursor); repaint(); }
}

void EqKnob::mouseExit (const juce::MouseEvent&)
{
    if (ringHover && ! ringDrag) { ringHover = false; repaint(); }
}

void EqKnob::beginRange()
{
    panel.proc.beginUndoStep (range->getName (64));
    rangeAttachment->beginGesture();
}

void EqKnob::setRangeOnce (float db)
{
    if (std::abs (rangeDb - db) < 0.005f) return;
    panel.proc.beginUndoStep (range->getName (64));
    rangeAttachment->setValueAsCompleteGesture (db);
    nameUndoStep (*range);
}

void EqKnob::setRange (float db)
{
    if (range == nullptr) return;
    rangeAttachment->setValueAsPartOfGesture (juce::jlimit (-24.0f, 24.0f, db));
}

void EqKnob::mouseDown (const juce::MouseEvent& e)
{
    const bool ring = onRing (e.position);
    if (e.mods.isPopupMenu())
    {
        if (ring)
            showContextMenuFor (*range, {}, {}, [this] { clearRange(); });
        else showContextMenu ({});
        return;
    }
    if (dim) return;
    if (e.mods.isAltDown() || e.mods.isCommandDown())
    {
        if (ring) clearRange();
        else resetToDefault();
        return;
    }
    last = e.position;
    if (ring)
    {
        finish();
        ringDrag = true;
        held = rangeDb;
        repaint();
        return;
    }
    dragging = true;
    held = kind == Kind::slope ? plainValue() : position();
    beginEdit();
}

void EqKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (ringDrag && ! rangeMoves && e.position.getDistanceFrom (last) < 4.0f) return;       // a click is no edit, also in an unsteady hand
    const auto d = e.position - last;
    last = e.position;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    if (ringDrag)
    {
        if (! std::exchange (rangeMoves, true))
        {
            beginRange();
            if (auto& on = panel.proc.param (ids::band (band, "dyn_on")); on.getValue() < 0.5f)
            {
                on.beginChangeGesture();
                on.setValueNotifyingHost (1.0f);
                on.endChangeGesture();
            }
        }
        held = juce::jlimit (-24.0f, 24.0f, held - d.y * 0.12f * fine + d.x * 0.06f * fine);
        setRange (held);
        return;
    }
    if (! dragging) return;
    const float move = (d.x - d.y) / 200.0f * fine;
    switch (kind)
    {
        case Kind::gain:
            held = juce::jlimit (0.0f, 1.0f, held + move);
            setNormalisedDuringEdit (param.convertTo0to1 (positionToGain (held)));
            break;
        case Kind::slope:
            held = juce::jlimit (0.0f, (float) (slopeNames.size() - 1), held + move * 10.0f);
            setNormalisedDuringEdit (param.convertTo0to1 (std::round (held)));
            break;
        case Kind::q: case Kind::depth:
            held = juce::jlimit (0.0f, 1.0f, held + move);
            setNormalisedDuringEdit (held);
            break;
    }
}

void EqKnob::mouseUp (const juce::MouseEvent&)
{
    if (ringDrag)
    {
        ringDrag = false;
        if (std::exchange (rangeMoves, false))
        {
            rangeAttachment->endGesture();
            nameUndoStep (*range);
        }
        repaint();
    }
    if (dragging) { dragging = false; endEdit(); }
}

void EqKnob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown() || dim) return;
    if (onRing (e.position))
    {
        openField (rangeEntry, valueArea(), range->getCurrentValueAsText(), [this] (const juce::String& text)
        {
            setRangeOnce (range->convertFrom0to1 (range->getValueForText (text)));
        });
    }
    else openValueEntry (valueArea());
    tick (0.0);
}

void EqKnob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (dim || ringDrag) return;
    if (const bool ring = onRing (e.position); ring != ringTurn)
    {
        finish();                           // another parameter: another edit
        ringTurn = ring;
    }
    if (ringTurn) wheelTurns (e, w, 0.5f / 48.0f, 0.05f / 48.0f);
    else wheelTurns (e, w);
}

void EqKnob::setTravel (float t)
{
    if (ringTurn) setRange (t * 48.0f - 24.0f);
    else setNormalisedDuringEdit (kind == Kind::gain ? param.convertTo0to1 (positionToGain (t)) : t);
}

void EqKnob::beginTurn()
{
    if (ringTurn) beginRange();
    else beginEdit();
}

void EqKnob::endTurn()
{
    if (! ringTurn) { endEdit(); return; }
    rangeAttachment->endGesture();
    nameUndoStep (*range);
    ringTurn = false;
}

void EqKnob::clearRange()
{
    setRangeOnce (0.0f);
}

juce::String EqKnob::getTooltip()
{
    if (ringHover) return "Dynamic range: how far the band moves with the level. Drag it, double-click types it, Cmd-click clears it";
    return ParameterControl::getTooltip();
}

//==============================================================================
EqArc::EqArc (EqPanel& p, int b) : ParameterControl (p.proc.param (ids::band (b, "freq")), &p.proc.undoManager), panel (p)
{
    setTooltip ("Frequency of the band: drag the scale like a tape (Shift: fine), double-click types it");
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    // the lit mark in the middle
    mark.setColour (style::red());
    mark.lit (art::segment (0.0f, EqPanel::top + 2.0f, 0.0f, EqPanel::top + 20.0f), 2.2f);
    const auto area = juce::Rectangle<float> (-EqPanel::halfWidth, EqPanel::top - 6.0f, 2.0f * EqPanel::halfWidth, 58.0f).transformedBy (EqPanel::artToLocal()).getSmallestIntegerContainer();
    setBounds (area);
    mark.setTransform (EqPanel::artToLocal().translated ((float) -area.getX(), (float) -area.getY()));
}

bool EqArc::hitTest (int x, int y)
{
    const auto a = juce::Point<float> ((float) x, (float) y).transformedBy (EqPanel::artToLocal().translated ((float) -getX(), (float) -getY()).inverted());
    const float R = EqPanel::archRadius();
    if (std::abs (a.x) > EqPanel::halfWidth - 8.0f) return false;
    const float archY = EqPanel::top + R - std::sqrt (R * R - a.x * a.x);
    return a.y > archY - 6.0f && a.y < archY + 48.0f;
}

void EqArc::paint (juce::Graphics& g)
{
    const auto t = EqPanel::artToLocal().translated ((float) -getX(), (float) -getY());
    const float level = panel.getLevel(), hz0 = hz(), R = EqPanel::archRadius(), cy = EqPanel::top + R;
    const float am = juce::radiansToDegrees (std::asin ((EqPanel::halfWidth - EqPanel::corner) / R)), per = juce::radiansToDegrees (perOctave / R);
    const auto font = art::font (12.0f * u, st::fonts::Weight::medium);
    for (float decade : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int k = 1; k < 10; ++k)
        {
            const float f = decade * (float) k;
            if (f < 20.0f || f > 20000.0f) continue;
            const float a = std::log2 (f / hz0) * per;
            if (std::abs (a) > am - 3.0f) continue;
            const bool major = k == 1 || k == 2 || k == 5;
            const float op = juce::jlimit (0.0f, 1.0f, (am - 3.0f - std::abs (a)) / (am * 0.3f));
            const auto p0 = art::polar (0.0f, cy, R - 7.0f, a), p1 = art::polar (0.0f, cy, R - (major ? 18.0f : 13.0f), a);
            tintedStroke (g, art::segment (p0.x, p0.y, p1.x, p1.y), (major ? 0.75f : 0.4f) * op, level, 1.0f * u, t);
            if (major && op > 0.3f && std::abs (R * juce::degreesToRadians (a)) > 62.0f)
            {
                const auto l = art::polar (0.0f, cy, R - 31.0f, a).transformedBy (t);
                g.setColour (style::textFaint().withMultipliedAlpha (op));
                art::drawText (g, f >= 1000.0f ? juce::String (f / 1000.0f) + "k" : juce::String ((int) f), l.x, l.y + 4.0f * u, font, juce::Justification::horizontallyCentred);
            }
        }
    mark.paint (g, level);
    if (! valueEntry.isOpen())
    {
        const auto at = juce::Point<float> (0.0f, EqPanel::top + 40.0f).transformedBy (t);
        g.setColour (style::text());
        art::drawText (g, st::params::formatHz (hz0), at.x, at.y, art::font (15.0f * u), juce::Justification::horizontallyCentred);
    }
}

void EqArc::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    dragging = true;
    startHz = hz();
    moved = 0.0f;
    last = e.position;
    beginEdit();
}

void EqArc::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    const float dx = (e.position.x - last.x) / u;
    last = e.position;
    // a tape: what is dragged right brings lower frequencies under the mark
    moved -= dx / perOctave * (e.mods.isShiftDown() ? 0.15f : 1.0f);
    setNormalisedDuringEdit (param.convertTo0to1 (juce::jlimit (20.0f, 20000.0f, startHz * std::exp2 (moved))));
}

void EqArc::mouseUp (const juce::MouseEvent&)
{
    if (! dragging) return;
    dragging = false;
    endEdit();
}

void EqArc::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown()) return;
    const auto t = EqPanel::artToLocal().translated ((float) -getX(), (float) -getY());
    openValueEntry (juce::Rectangle<float> (-48.0f, EqPanel::top + 24.0f, 96.0f, 22.0f).transformedBy (t).getSmallestIntegerContainer());
}

void EqArc::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    // a semitone or more
    const float semitone = 1.0f / (12.0f * std::log2 (1000.0f));
    wheelTurns (e, w, semitone, 0.1f * semitone);
}

//==============================================================================
EqMenu::EqMenu (EqPanel& p, int b, bool shape)
    : ParameterControl (p.proc.param (ids::band (b, shape ? "shape" : "place")), &p.proc.undoManager), panel (p), band (b), forShape (shape)
{
    setTooltip (shape ? "Shape of the band" : "Where the band works: both channels, left or right, mid or side");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void EqMenu::place (float x, float y)
{
    const auto area = juce::Rectangle<float> (x - 8.0f, y - 8.0f, 144.0f, 50.0f).transformedBy (EqPanel::artToLocal()).getSmallestIntegerContainer();
    setBounds (area);
    art.setTransform (EqPanel::artToLocal().translated ((float) -area.getX(), (float) -area.getY()));
    built = -1;
    rebuild();
}

void EqMenu::rebuild()
{
    const int i = index();
    if (i == built || getWidth() <= 0) return;
    built = i;
    art.clear();
    art.setColour (style::red());
    // the box's place in art units, from the component's position
    const auto origin = juce::Point<float> ((float) getX(), (float) getY()).transformedBy (EqPanel::artToLocal().inverted());
    const float x = origin.x + 8.0f, y = origin.y + 8.0f;
    art::lineBox (art, { x, y, 128.0f, 34.0f }, 12.0f, false);
    juce::String name;
    if (forShape)
    {
        art.line (eqbands::shapeGlyph ((Shape) i, { x + 14.0f, y + 12.0f, 20.0f, 11.0f }), 0.9f, 1.0f);
        name = shapeNames[juce::jlimit (0, shapeNames.size() - 1, i)];
    }
    else
    {
        const auto place = (Placement) juce::jlimit (0, placementNames.size() - 1, i);
        art.line (eqbands::placementGlyph (place, { x + 22.0f, y + 17.0f }, 5.0f), 0.9f, 1.0f);
        if (place != Placement::stereo)
        {
            static const char* letters[] = { "", "L", "R", "M", "S" };
            art.text (letters[(int) place], x + 22.0f, y + 20.5f, art::font (8.5f, st::fonts::Weight::bold), style::textDim(), juce::Justification::horizontallyCentred);
        }
        name = placementNames[(int) place];
    }
    // the name, smaller when it is long
    float size = 14.0f;
    while (size > 10.0f && st::fonts::stringWidth (art::font (size), name) > 60.0f) size -= 0.5f;
    art.text (name, x + 40.0f, y + 22.0f - (14.0f - size) * 0.35f, art::font (size), style::text());
    art.line (art::segment (x + 105.5f, y + 13.8f, x + 110.0f, y + 18.3f), 0.8f);
    art.line (art::segment (x + 110.0f, y + 18.3f, x + 114.5f, y + 13.8f), 0.8f);
}

void EqMenu::paint (juce::Graphics& g)
{
    if (built != index()) rebuild();
    art.paint (g, panel.getLevel());
    if (isMouseOver())
    {
        const auto box = juce::Rectangle<float> (8.0f, 8.0f, 128.0f, 34.0f).transformedBy (juce::AffineTransform::scale (u));
        g.setColour (style::white().withAlpha (0.05f));
        g.fillRoundedRectangle (box.reduced (2.0f * u), 9.0f * u);
    }
}

void EqMenu::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) showContextMenu ({});
    else press();
}

void EqMenu::press()
{
    auto& p = panel.proc;
    st::showMenu (forShape ? eqbands::shapeMenu (p, band, true) : eqbands::placementMenu (p, band), this);
}

void EqMenu::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) { wheelSteps (e, w, -1); }      // up the list

//==============================================================================
EqButton::EqButton (eqart::Icon i, const juce::String& tooltip, float s) : icon (i), size (s)
{
    setTitle (tooltip.initialSectionNotContaining (":;(").trim());
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

std::unique_ptr<juce::AccessibilityHandler> EqButton::createAccessibilityHandler()
{
    auto press = [this] { if (isEnabled() && onClick) onClick(); };
    if (icon != eqart::Icon::power && icon != eqart::Icon::dynamics && icon != eqart::Icon::listen) return SpokenPart::button (*this, press);
    return SpokenPart::toggle (*this, press, [this] { return isLit && isLit(); });
}

void EqButton::tick (double dt)
{
    light.setTarget (isLit && isLit() ? 1.0f : 0.0f);
    if (dt <= 0.0) light.snap (light.target);
    if (light.tick (dt, 18.0f)) repaint();
}

void EqButton::paint (juce::Graphics& g)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    const float k = light.current, over = isMouseOver() ? 1.0f : 0.0f;
    const auto red = style::red();
    if (k > 0.01f)
    {
        // a soft light behind it, as the picture's lit switches
        const float r = 15.0f * u;
        juce::ColourGradient glow (red.withAlpha (0.16f * k), c.x, c.y, red.withAlpha (0.0f), c.x + r * 1.5f, c.y, true);
        glow.addColour (0.6, red.withAlpha (0.12f * k));
        g.setGradientFill (glow);
        g.fillEllipse (juce::Rectangle<float> (3.0f * r, 3.0f * r).withCentre (c));
        g.setColour (style::hot (red, 0.3f).withAlpha (0.1f * k));
        g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c));
    }
    const auto ink = style::rest (red).withAlpha (isEnabled() ? 0.95f : 0.35f).interpolatedWith (style::hot (red, 0.25f), k).brighter (0.25f * over);
    eqart::drawIcon (g, icon, c, 20.0f * size * u, ink, 1.5f * u);
}

bool EqButton::hitTest (int x, int y) { return getLocalBounds().reduced (juce::roundToInt (7.0f * u)).contains (x, y); }

void EqButton::mouseDown (const juce::MouseEvent& e)
{
    if (! isEnabled()) return;
    if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick(); return; }
    if (onClick) onClick();
}

//==============================================================================
EqPanel::EqPanel (StGuitarProcessor& p, ViewState& v) : proc (p), view (v)
{
    setInterceptsMouseClicks (true, true);
    bodyArt.setColour (style::red());
    const auto outline = body (0.0f);
    bodyArt.shadow (outline, style::shadow().withAlpha (0.5f), 8.0f, { 0.0f, 6.0f });
    bodyArt.fill (outline, style::hardwareFace(), 0.96f);
    bodyArt.halo (outline, 0.3f, 5.0f, 8.0f);
    bodyArt.line (outline, 0.95f);
    bodyArt.line (body (3.5f), 0.3f);
    bodyArt.setTransform (artToLocal());
    const auto area = juce::Rectangle<float> (-halfWidth - margin, top - margin, 2.0f * (halfWidth + margin), bottom - top + 2.0f * margin);
    setSize (juce::roundToInt (area.getWidth() * u), juce::roundToInt (area.getHeight() * u));
    // kept as one picture: drawn again when something on it changes, or its glow by a step of the level
    setBufferedToImage (true);
}

EqPanel::~EqPanel() { setSolo (false); }

juce::AffineTransform EqPanel::artToLocal() { return juce::AffineTransform::translation (halfWidth + margin, -(top - margin)).scaled (u); }

juce::Path EqPanel::body (float i)
{
    // `body` in mockup/gtr/eq.mjs: straight sides, rounded corners, an arch over the top
    const float hw = halfWidth, R = archRadius();
    const float a = -hw + i, b2 = hw - i, r2 = corner - i, e2 = shoulder + i, bb = bottom - i;
    juce::Path p;
    p.startNewSubPath (a, bb - r2);
    p.lineTo (a, e2 + r2);
    p.quadraticTo (a, e2 + 1.0f, a + r2, e2 - 2.0f);
    // the arch: a circle of radius R through both ends
    const float half = (b2 - r2 - (a + r2)) * 0.5f, sag = R - std::sqrt (juce::jmax (0.0f, R * R - half * half));
    const float cyArc = e2 - 2.0f - sag + R;
    const float a0 = -std::asin (half / R), a1 = std::asin (half / R);
    p.addCentredArc (0.0f, cyArc, R, R, 0.0f, a0, a1, false);
    p.quadraticTo (b2, e2 + 1.0f, b2, e2 + r2);
    p.lineTo (b2, bb - r2);
    p.quadraticTo (b2, bb, b2 - r2, bb);
    p.lineTo (a + r2, bb);
    p.quadraticTo (a, bb, a, bb - r2);
    p.closeSubPath();
    return p;
}

juce::Rectangle<float> EqPanel::bodyInView() const
{
    return body (0.0f).getBounds().transformedBy (artToLocal().translated ((float) getX(), (float) getY()));
}

bool EqPanel::hitTest (int x, int y)
{
    return band >= 0 && body (0.0f).contains (juce::Point<float> ((float) x, (float) y).transformedBy (artToLocal().inverted()));
}

void EqPanel::place (float cx)
{
    middle = cx;
    const auto at = juce::Point<float> (cx - halfWidth - margin, top - margin).transformedBy (juce::AffineTransform::scale (u).translated (0.0f, -44.0f));
    setTopLeftPosition (juce::roundToInt (at.x), juce::roundToInt (at.y));
}

void EqPanel::setSolo (bool b)
{
    auto& eq = proc.getEngine().eq;
    if (! b && solo && eq.soloBand.load() == band) { eq.soloBand = -1; eq.soloTrigger = false; }
    solo = b && band >= 0;
    if (solo) { eq.soloTrigger = false; eq.soloBand = band; }
}

void EqPanel::step (int by)
{
    const auto order = eqbands::inOrder (proc);
    if (order.isEmpty()) return;
    const int at = order.indexOf (band);
    const int to = at < 0 ? 0 : (at + by + order.size()) % order.size();
    view.setEqBand (order[to]);
}

void EqPanel::makeGainKnob()
{
    const auto b = proc.readBand (band);
    cuts = eqbands::isCut (b.shape);
    gain = std::make_unique<EqKnob> (*this, band, cuts ? EqKnob::Kind::slope : EqKnob::Kind::gain);
    addAndMakeVisible (*gain);
    gain->place (0.0f, 800.0f, 27.0f);
}

void EqPanel::setBand (int b)
{
    if (b == band) return;
    setSolo (false);
    arc.reset(); q.reset(); gain.reset(); depth.reset(); shape.reset(); placement.reset();
    power.reset(); dynamics.reset(); listen.reset(); previous.reset(); next.reset(); split.reset(); close.reset();
    band = b;
    number = b >= 0 ? juce::String (b + 1) : juce::String();
    if (b < 0) { repaint(); return; }

    arc = std::make_unique<EqArc> (*this, b);
    addAndMakeVisible (*arc);
    q = std::make_unique<EqKnob> (*this, b, EqKnob::Kind::q);
    depth = std::make_unique<EqKnob> (*this, b, EqKnob::Kind::depth);
    for (auto* k : { q.get(), depth.get() }) addAndMakeVisible (*k);
    q->place (-122.0f, 806.0f, 21.0f);
    depth->place (122.0f, 806.0f, 21.0f);
    makeGainKnob();

    shape = std::make_unique<EqMenu> (*this, b, true);
    placement = std::make_unique<EqMenu> (*this, b, false);
    addAndMakeVisible (*shape);
    addAndMakeVisible (*placement);
    shape->place (-halfWidth + 22.0f, 772.0f);
    placement->place (halfWidth - 22.0f - 128.0f, 772.0f);

    using I = eqart::Icon;
    power = std::make_unique<EqButton> (I::power, "Band on or off");
    dynamics = std::make_unique<EqButton> (I::dynamics, "Dynamics: the band moves with the level, by its range (the gain knob's scale)");
    listen = std::make_unique<EqButton> (I::listen, "Listen to this band alone; click again to stop");
    previous = std::make_unique<EqButton> (I::left, "The band below", 0.75f);
    next = std::make_unique<EqButton> (I::right, "The band above", 0.75f);
    split = std::make_unique<EqButton> (I::split, "Split into two bands: left and right, or mid and side");
    close = std::make_unique<EqButton> (I::close, "Close (the band stays)", 0.9f);
    const std::pair<EqButton*, float> row[] = { { power.get(), -278.0f }, { dynamics.get(), -236.0f }, { listen.get(), -194.0f },
                                                { previous.get(), 182.0f }, { next.get(), 226.0f }, { split.get(), 258.0f }, { close.get(), 288.0f } };
    for (auto [button, x] : row)
    {
        addAndMakeVisible (*button);
        button->setBounds (juce::Rectangle<float> (46.0f, 46.0f).withCentre ({ x, 834.0f }).transformedBy (artToLocal()).getSmallestIntegerContainer());
    }

    auto& p = proc;
    auto& v = view;
    auto menu = [&p, b]
    {
        st::showMenu (eqbands::bandMenu (p, b, {}), nullptr, {}, true);
    };
    for (auto [button, x] : row) { juce::ignoreUnused (x); button->onRightClick = menu; }
    power->isLit = [&p, b] { return p.readBand (b).on; };
    power->onClick = [&p, b] { eqbands::toggle (p, b); };
    dynamics->isLit = [&p, b] { return p.readBand (b).isDynamic(); };
    dynamics->onClick = [&p, b] { eqbands::toggleDynamics (p, b); };
    listen->isLit = [this] { return solo; };
    listen->onClick = [this] { setSolo (! solo); };
    previous->onClick = [this] { step (-1); };
    next->onClick = [this] { step (1); };
    split->onClick = [this, &p, b] { st::showMenu (eqbands::splitMenu (p, b), split.get()); };
    close->onClick = [&v] { v.setEqBand (-1); };
    for (auto [button, x] : row) { juce::ignoreUnused (x); button->tick (0.0); }
    repaint();
}

void EqArc::tick (double dt)
{
    sinceShown += dt;
    if (pending && sinceShown >= 1.0 / 40.0) show();
}

void EqPanel::tick (double dt, float lv)
{
    // the glow follows the level in steps too small to see (and not back and forth over one), so the picture is not drawn
    // again every frame
    const float to = juce::jlimit (0.0f, 1.0f, lv);
    const bool glowMoved = std::abs (to - level) >= 1.0f / 32.0f || (to <= 0.0f && level > 0.0f) || (to >= 1.0f && level < 1.0f);
    if (glowMoved) level = to;
    if (band < 0) { if (glowMoved) repaint(); return; }
    const auto b = proc.readBand (band);
    if (eqbands::isCut (b.shape) != cuts) makeGainKnob();
    dynamics->setEnabled (st::dsp::eq::hasGain (b.shape));
    for (auto* k : { q.get(), gain.get(), depth.get() }) k->tick (dt);
    arc->tick (dt);
    for (auto* button : { power.get(), dynamics.get(), listen.get(), previous.get(), next.get(), split.get(), close.get() }) button->tick (dt);
    if (glowMoved) repaint();
}

void EqPanel::paint (juce::Graphics& g)
{
    if (band < 0) return;
    // the body flattened into one picture for its level: put down whenever something on the panel is drawn again
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! flatBody.isValid() || ! juce::exactlyEqual (flatLevel, level) || ! juce::exactlyEqual (flatScale, scale))
    {
        flatLevel = level;
        flatScale = scale;
        flatBody = juce::Image (juce::Image::ARGB, juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), true);
        juce::Graphics f (flatBody);
        f.addTransform (juce::AffineTransform::scale (scale));
        bodyArt.paint (f, level);
    }
    g.drawImageTransformed (flatBody, juce::AffineTransform::scale ((float) getWidth() / (float) flatBody.getWidth(), (float) getHeight() / (float) flatBody.getHeight()));
    // the band's number between the arrows
    const auto at = juce::Point<float> (204.0f, 839.0f).transformedBy (artToLocal());
    g.setColour (style::text());
    art::drawText (g, number, at.x, at.y, art::font (14.0f * u), juce::Justification::horizontallyCentred);
}

} // namespace stg
