#include "Bar.h"
#include "SpokenPart.h"
#include "../art/Layers.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;                       // window pixels per unit of the pictures

    /** "−62 dB" -> { "−62", "dB" }; "Off" -> { "Off", "" }. */
    std::pair<juce::String, juce::String> splitValue (const juce::String& text)
    {
        const int space = text.lastIndexOfChar (' ');
        if (space <= 0) return { text, {} };
        return { text.substring (0, space), text.substring (space + 1) };
    }

    void drawValue (juce::Graphics& g, const juce::String& text, float x, float baseline, float size, juce::Colour value, juce::Colour unit)
    {
        const auto [v, un] = splitValue (text);
        const auto vf = art::font (size, st::fonts::Weight::semibold), uf = art::font (size, st::fonts::Weight::medium);
        g.setColour (value);
        art::drawText (g, v, x, baseline, vf);
        if (un.isEmpty()) return;
        g.setColour (unit);
        art::drawText (g, un, x + juce::GlyphArrangement::getStringWidth (vf, v + " "), baseline, uf);
    }

    /** The small arrow of what has more to it: points down, or up while that is open (1). */
    void drawArrow (juce::Graphics& g, juce::Point<float> c, float open)
    {
        const float d = 2.0f * u * (1.0f - 2.0f * open);
        juce::Path arrow;
        arrow.startNewSubPath (c.x - 4.0f * u, c.y - d);
        arrow.lineTo (c.x, c.y + d);
        arrow.lineTo (c.x + 4.0f * u, c.y - d);
        g.strokePath (arrow, juce::PathStrokeType (1.6f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    /** Sets a choice from a menu, one undo step with its own name. */
    void choose (StGuitarProcessor& p, const juce::String& id, int index, const juce::String& undoName)
    {
        auto& param = p.param (id);
        p.beginUndoStep (undoName);
        param.beginChangeGesture();
        param.setValueNotifyingHost (param.convertTo0to1 ((float) index));
        param.endChangeGesture();
    }
    int chosen (StGuitarProcessor& p, const juce::String& id)
    {
        auto& param = p.param (id);
        return juce::roundToInt (param.convertFrom0to1 (param.getValue()));
    }
}

//==============================================================================
FillSlider::FillSlider (StGuitarProcessor& p, const juce::String& id, const juce::String& name, const juce::String& tooltip, bool bi)
    : ParameterControl (p.param (id), &p.undoManager), proc (p), label (name), bipolar (bi)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    lit.snap (1.0f);
}

void FillSlider::setSwitch (const juce::String& switchId)
{
    switchValue = proc.apvts.getRawParameterValue (switchId);
    lit.snap (isLit() ? 1.0f : 0.0f);
}

bool FillSlider::isLit() const { return switchValue == nullptr || switchValue->load (std::memory_order_relaxed) >= 0.5f; }

void FillSlider::tick (double dt)
{
    lit.setTarget (isLit() ? 1.0f : 0.0f);
    const bool turns = expanded.tick (dt, 18.0f);
    if (lit.tick (dt, 14.0f) || turns) repaint();
    sinceExpanded += dt;
    if (waiting <= 0.0 || (waiting -= dt) > 0.0) return;
    sinceExpanded = 0.0;
    onExpand();
}

void FillSlider::setNote (const juce::String& n)
{
    if (note == n) return;
    note = n;
    repaint();
}

FillSlider::Opens FillSlider::opens() const
{
    if (onExpand == nullptr) return Opens::nothing;
    if (! barExpands) return Opens::menu;
    return expanded.target > 0.5f ? Opens::openPanel : Opens::closedPanel;
}

bool FillSlider::onLabel (juce::Point<float> p) const { return onExpand != nullptr && p.y < barArea().getY() - 1.0f; }

void FillSlider::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (onLabel (e.position) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::LeftRightResizeCursor);
}

void FillSlider::place (float x, float labelBaseline, float w)
{
    x0 = x;
    baseline = labelBaseline;
    width = w;
    setBounds ((int) std::floor (x) - 2, (int) std::floor (labelBaseline - 11.0f), (int) std::ceil (w) + 4, (int) std::ceil (11.0f + labelToBar + barHeight) + 2);
}

juce::Rectangle<float> FillSlider::barArea() const
{
    const auto o = origin();
    return { o.x, o.y + labelToBar, width, barHeight };
}

void FillSlider::paint (juce::Graphics& g)
{
    const auto o = origin();
    const float on = lit.current;
    const auto colour = style::grey().interpolatedWith (style::red(), on);

    g.setColour (style::textDim());
    art::drawText (g, label, o.x + 1.0f * u, o.y, art::font (13.5f * u));
    if (onExpand != nullptr)
    {
        g.setColour (isMouseOverOrDragging() || expanded.current > 0.5f ? style::text() : style::textFaint());
        drawArrow (g, { o.x + 11.0f * u + juce::GlyphArrangement::getStringWidth (art::font (13.5f * u), label), o.y - 4.6f * u }, expanded.current);
    }
    if (note.isNotEmpty())
    {
        g.setColour (style::textFaint());
        art::drawText (g, note, o.x + width - 1.0f * u, o.y, art::font (12.5f * u), juce::Justification::right);
    }

    const auto bar = barArea();
    juce::Path well;
    well.addRoundedRectangle (bar, barRadius);
    g.setColour (style::well().withAlpha (0.55f));
    g.fillPath (well);

    // the fill up to the value (from the middle when it goes both ways), its threads, the line along its foot
    const float v = juce::jlimit (0.0f, 1.0f, normValue), m = bar.getCentreX(), xv = bar.getX() + bar.getWidth() * v;
    const float a = bipolar ? juce::jmin (m, xv) : bar.getX(), b = bipolar ? juce::jmax (m, xv) : xv;
    {
        const juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (well);
        g.setColour (colour.withAlpha (0.13f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, bar.getY(), b, bar.getBottom()));
        for (float k : { 0.25f, 0.5f, 0.75f })
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, bar.getY() + bar.getHeight() * k - 0.5f * u, b, bar.getY() + bar.getHeight() * k + 0.5f * u));
        g.setColour (colour);
        if (b - a > 1.0f * u) g.fillRect (juce::Rectangle<float>::leftTopRightBottom (a, bar.getBottom() - 2.6f * u, b, bar.getBottom()));
        else if (bipolar) g.drawLine (m - 5.0f * u, bar.getBottom() - 1.4f * u, m + 5.0f * u, bar.getBottom() - 1.4f * u, 2.8f * u);
    }
    if (bipolar && b - a > 1.0f * u)
    {
        g.setColour (style::white().withAlpha (0.35f));
        g.drawLine (m, bar.getBottom() - 8.0f * u, m, bar.getBottom() - 3.0f * u, 1.4f * u);
    }
    g.setColour (style::white().withAlpha (isMouseOverOrDragging() ? 0.16f : 0.1f));
    g.drawRoundedRectangle (bar.reduced (0.5f * u), barRadius - 0.5f * u, 1.0f * u);

    drawValue (g, param.getText (normValue, 32), bar.getX() + 13.0f * u, bar.getY() + 23.5f * u, 15.0f * u,
               style::textDim().interpolatedWith (style::text(), on), style::textFaint());
}

void FillSlider::mouseDown (const juce::MouseEvent& e)
{
    waiting = 0.0;
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    dragging = true;
    position = normValue;
    last = e.position;
    repaint();
}

void FillSlider::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging) return;
    beginEdit();                                                // not before it moves: a click is no edit
    const auto d = e.position - last;
    last = e.position;
    const float move = d.x / juce::jmax (40.0f, width) - d.y / 200.0f;
    position = juce::jlimit (0.0f, 1.0f, position + move / (e.mods.isShiftDown() ? 8.0f : 1.0f));
    setNormalisedDuringEdit (position);
}

void FillSlider::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging) return;
    dragging = false;
    endEdit();
    repaint();
    if (onExpand == nullptr || e.mouseWasDraggedSinceMouseDown() || e.getNumberOfClicks() != 1) return;
    if (onLabel (e.position)) onExpand();
    else if (barExpands) waiting = clickWait;
}

void FillSlider::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || e.mods.isAltDown() || e.mods.isCommandDown() || onLabel (e.position)) return;
    if (sinceExpanded < 0.6) onExpand();                        // a slow one: its first click was taken for a click, and is taken back
    sinceExpanded = 100.0;
    openValueEntry (barArea().toNearestInt());
}

void FillSlider::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    wheelTurns (e, w);
}

//==============================================================================
MiniSwitch::MiniSwitch (StGuitarProcessor& p, const juce::String& id, const juce::String& tooltip)
    : ParameterControl (p.param (id), &p.undoManager)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    knob.snap (isOn() ? 1.0f : 0.0f);
}

void MiniSwitch::place (juce::Rectangle<float> p)
{
    pill = p;
    setBounds (p.expanded (5.0f, 4.0f).getSmallestIntegerContainer());
}

void MiniSwitch::tick (double dt)
{
    knob.setTarget (isOn() ? 1.0f : 0.0f);
    if (knob.tick (dt, 18.0f)) repaint();
}

void MiniSwitch::paint (juce::Graphics& g)
{
    // the pictures' switch (37 x 20, knob 6.4) at 0.6 of its size
    constexpr float s = 0.6f * u;
    const auto p = pill.translated ((float) -getX(), (float) -getY());
    const float k = knob.current, r = p.getHeight() * 0.5f;
    const auto red = style::red();
    g.setColour (style::well().withAlpha (0.6f).interpolatedWith (red.withAlpha (0.3f), k));
    g.fillRoundedRectangle (p, r);
    g.setColour (style::white().withAlpha (isMouseOver() ? 0.24f : 0.16f).interpolatedWith (style::hot (red, 0.1f).withAlpha (0.85f), k));
    g.drawRoundedRectangle (p.reduced (0.3f), r - 0.3f, 1.2f * s);
    const float cx = p.getX() + (10.0f + 17.0f * k) * s;
    g.setColour (style::switchOffKnob().interpolatedWith (style::white(), k));
    g.fillEllipse (juce::Rectangle<float> (12.8f * s, 12.8f * s).withCentre ({ cx, p.getCentreY() }));
}

void MiniSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (e.mods.isAltDown() || e.mods.isCommandDown()) { resetToDefault(); return; }
    setNormalisedAsGesture (isOn() ? 0.0f : 1.0f);
}

//==============================================================================
BarMark::BarMark (const juce::String& t, const juce::String& tooltip, std::function<bool()> on, std::function<void()> off)
    : text (t), isOn (std::move (on)), end (std::move (off))
{
    setTitle (text);
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setVisible (false);
}

void BarMark::place (float right, float baseline)
{
    const float w = juce::GlyphArrangement::getStringWidth (art::font (12.0f * u, st::fonts::Weight::semibold), text) + 21.0f;
    setBounds (juce::Rectangle<float> (right - w, baseline - 11.0f, w, 15.0f).getSmallestIntegerContainer());
}

void BarMark::tick (double dt)
{
    presence.setTarget (isOn() ? 1.0f : 0.0f);
    if (! presence.tick (dt, 18.0f) && isVisible() == (presence.current > 0.0f)) return;
    setVisible (presence.current > 0.0f);
    setAlpha (presence.current);
}

void BarMark::paint (juce::Graphics& g)
{
    const auto pill = getLocalBounds().toFloat().reduced (1.0f);
    const auto red = style::red();
    g.setColour (red.withAlpha (isMouseOver() ? 0.42f : 0.28f));
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    g.setColour (style::hot (red, 0.1f).withAlpha (0.85f));
    g.drawRoundedRectangle (pill.reduced (0.4f), pill.getHeight() * 0.5f - 0.4f, 0.8f);
    g.setColour (style::text());
    art::drawText (g, text, pill.getX() + 6.0f, pill.getCentreY() + 3.0f, art::font (12.0f * u, st::fonts::Weight::semibold));
    const auto x = juce::Rectangle<float> (4.4f, 4.4f).withCentre ({ pill.getRight() - 7.6f, pill.getCentreY() });
    juce::Path cross;
    cross.startNewSubPath (x.getTopLeft());
    cross.lineTo (x.getBottomRight());
    cross.startNewSubPath (x.getTopRight());
    cross.lineTo (x.getBottomLeft());
    g.strokePath (cross, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void BarMark::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) end();
}

std::unique_ptr<juce::AccessibilityHandler> BarMark::createAccessibilityHandler() { return SpokenPart::button (*this, [this] { end(); }); }

//==============================================================================
BarMeter::BarMeter (const juce::String& tooltip, bool withTarget) : about (tooltip), target (withTarget)
{
    setTitle (target ? "Input Meter" : "Output Meter");
    setInterceptsMouseClicks (true, false);
    if (target) setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void BarMeter::place (float x, float t, float h)
{
    x0 = x;
    top = t;
    height = h;
    // room for the clip light above and for the zone's mark on the left
    setBounds ((int) std::floor (x) - 6, (int) std::floor (t) - 12, 24, (int) std::ceil (h) + 14);
}

juce::Rectangle<float> BarMeter::barArea (int channel) const
{
    return { x0 + (float) channel * 11.0f * u - (float) getX(), top - (float) getY(), 7.0f * u, height };
}

juce::Rectangle<float> BarMeter::clipLight() const
{
    const auto bars = barArea (0).getUnion (barArea (1));
    return { bars.getX(), bars.getY() - 6.6f, bars.getWidth(), 3.6f };
}

void BarMeter::clear()
{
    highest = -100.0f;
    heldBack = false;
    repaint();
}

void BarMeter::showHeldBack (float db)
{
    highest = juce::jmax (highest, db);
    if (! std::exchange (heldBack, true)) repaint();
}

void BarMeter::update (float leftDb, float rightDb, double dt)
{
    bool moved = false;
    const float now[2] { leftDb, rightDb };
    for (int i = 0; i < 2; ++i)
    {
        auto& c = channels[(size_t) i];
        const float before = c.db, heldBefore = c.held;
        c.db = juce::jmax (now[i], c.db - 40.0f * (float) dt, -100.0f);
        if (c.db >= c.held) { c.held = c.db; c.age = 0.0f; }
        else if ((c.age += (float) dt) > 1.2f) c.held = juce::jmax (c.db, c.held - 24.0f * (float) dt);
        moved = moved || std::abs (c.db - before) > 0.05f || std::abs (c.held - heldBefore) > 0.05f;
    }
    const float held = juce::jmax (channels[0].held, channels[1].held);
    inZone.setTarget (target && held >= targetLowDb && held <= targetHighDb ? 1.0f : 0.0f);
    moved = inZone.tick (dt, 14.0f) || moved;
    highest = juce::jmax (highest, leftDb, rightDb);
    if (moved) repaint();
}

juce::String BarMeter::getTooltip()
{
    juce::String t (about);
    if (highest > -99.0f)
        t << (hasClipped() ? " Too loud: the highest peak was " : " Highest peak: ") << juce::String (highest, 1).replaceCharacter ('-', (juce::juce_wchar) 0x2212) << " dBFS.";
    if (heldBack) t << " The app turns such peaks down so that they don't distort: turn Output down.";
    if (hasClipped()) t << " Click the light to put it out.";
    if (target) t << " Peaks belong in the marked zone, " << juce::String::charToString (0x2212) << "12 to " << juce::String::charToString (0x2212) << "6 dBFS. Click for the input's channel and Set Input Level.";
    return t;
}

void BarMeter::mouseDown (const juce::MouseEvent& e)
{
    // the light, with a little more round it than there is to see
    if (hasClipped() && ! e.mods.isPopupMenu() && (onMenu == nullptr || e.position.y < barArea (0).getY() - 1.0f)) clear();
    else if (onMenu != nullptr) onMenu();
}

/** A press puts the light out, and opens the input's menu: as a click does, without the choice of where. */
std::unique_ptr<juce::AccessibilityHandler> BarMeter::createAccessibilityHandler()
{
    return SpokenPart::button (*this, [this]
    {
        if (hasClipped()) clear();
        if (onMenu != nullptr) onMenu();
    });
}

void BarMeter::paint (juce::Graphics& g)
{
    const float r = 3.5f * u;
    const auto zoneInk = style::lines().withAlpha (0.55f).interpolatedWith (style::inTarget(), inZone.current);
    for (int i = 0; i < 2; ++i)
    {
        const auto& c = channels[(size_t) i];
        const auto bar = barArea (i);
        const auto at = [&bar] (float db) { return bar.getBottom() - bar.getHeight() * onMeter (db); };
        g.setColour (style::shadow().withAlpha (0.5f));
        g.fillRoundedRectangle (bar, r);
        if (target)
        {
            g.setColour (zoneInk.withMultipliedAlpha (0.4f));
            g.fillRect (bar.withTop (at (targetHighDb)).withBottom (at (targetLowDb)));
        }
        if (onMeter (c.db) > 0.005f)
        {
            const auto fill = bar.withTop (at (c.db));
            g.setGradientFill (juce::ColourGradient (style::meterTop(), 0.0f, fill.getY(), style::meterBottom(), 0.0f, bar.getBottom(), false));
            g.fillRoundedRectangle (fill, juce::jmin (r, fill.getHeight() * 0.5f));
        }
        if (onMeter (c.held) > 0.01f)
        {
            const float y = juce::jlimit (bar.getY() + 0.7f, bar.getBottom() - 0.7f, at (c.held));
            g.setColour (c.held >= 0.0f ? style::clipped() : style::white());
            g.drawLine (bar.getX(), y, bar.getRight(), y, 2.0f * u);
        }
    }
    if (target)
    {
        const auto bar = barArea (0);
        g.setColour (zoneInk);
        g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (bar.getX() - 3.4f, bar.getBottom() - height * onMeter (targetHighDb),
                                                                            bar.getX() - 2.0f, bar.getBottom() - height * onMeter (targetLowDb)), 0.7f);
    }

    const auto light = clipLight();
    if (hasClipped())
    {
        const auto glow = light.getCentre();
        juce::ColourGradient c (style::clipped().withAlpha (0.55f), glow.x, glow.y, style::clipped().withAlpha (0.0f), glow.x + 11.0f, glow.y, true);
        g.setGradientFill (c);
        g.fillRect (light.expanded (5.0f, 4.5f));
        g.setColour (style::clipped());
    }
    else g.setColour (style::shadow().withAlpha (0.5f));
    g.fillRoundedRectangle (light, 1.8f);
}

//==============================================================================
Notch::Notch (ViewState& v) : view (v)
{
    setTitle ("View");
    for (int i = 0; i < kNumViews; ++i)
    {
        lit[(size_t) i].snap ((int) view.view() == i ? 1.0f : 0.0f);
        on[(size_t) i].snap (view.sectionOn ((View) i) ? 1.0f : 0.0f);
    }
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::Path Notch::edge (float t)
{
    const float xl = shoulderLeft, xl2 = shoulderLeft + 2.0f * shoulder, xr2 = shoulderRight - 2.0f * shoulder, xr = shoulderRight, c = 36.0f * u;
    juce::Path p;
    p.startNewSubPath (xl, t);
    p.cubicTo (xl + c, t, xl2 - c, bottom, xl2, bottom);
    p.lineTo (xr2, bottom);
    p.cubicTo (xr2 + c, bottom, xr - c, t, xr, t);
    return p;
}

juce::Path Notch::shape (float t)
{
    auto p = edge (t);
    p.lineTo (shoulderRight, t - 8.0f * u);
    p.lineTo (shoulderLeft, t - 8.0f * u);
    p.closeSubPath();
    return p;
}

juce::Path Notch::icon (View v, bool faint)
{
    juce::Path p;
    auto rr = [&p] (float x, float y, float w, float h, float r) { p.addRoundedRectangle (x, y, w, h, r); };
    auto circle = [&p] (float x, float y, float r) { p.addEllipse (x - r, y - r, 2.0f * r, 2.0f * r); };
    auto line = [&p] (float x0, float y0, float x1, float y1) { p.startNewSubPath (x0, y0); p.lineTo (x1, y1); };
    switch (v)
    {
        case View::pedals:
            if (faint) break;
            rr (-15, -22, 30, 44, 5);
            circle (-7.5f, -12, 3.6f); circle (7.5f, -12, 3.6f); circle (0, -1, 1.5f); circle (0, 11, 5.4f); circle (0, 11, 2.4f);
            line (-8, -22, -8, -26); line (8, -22, 8, -26);
            break;
        case View::amp:
            if (faint) { rr (-21, -7, 42, 17, 2.5f); break; }
            rr (-25, -11, 50, 25, 4);
            p.startNewSubPath (-9, -11); p.cubicTo (-9, -17, 9, -17, 9, -11);
            for (float d : { -14.0f, -7.0f, 0.0f, 7.0f, 14.0f }) circle (d, 5, 1.6f);
            break;
        case View::cab:
            if (faint) break;
            rr (-21, -21, 42, 42, 5);
            for (auto [dx, dy] : { std::pair { -10.0f, -10.0f }, { 10.0f, -10.0f }, { -10.0f, 10.0f }, { 10.0f, 10.0f } }) { circle (dx, dy, 7.4f); circle (dx, dy, 2.0f); }
            break;
        case View::eq:
            if (faint) break;
            rr (-25, -17, 50, 34, 5);
            p.startNewSubPath (-19, 5);
            p.cubicTo (-13, 5, -11, -8, -5, -8);
            p.cubicTo (1, -8, 1, 8, 7, 8);
            p.cubicTo (13, 8, 14, -1, 19, -1);
            circle (-5, -8, 2.3f); circle (7, 8, 2.3f);
            break;
        case View::effects:
            for (int i = 0; i < 3; ++i)
            {
                const float yy = -19.0f + (float) i * 13.5f;
                if (faint) { rr (-15, yy + 3, 12, 5, 1.5f); continue; }
                rr (-25, yy, 50, 11, 2);
                circle (-21, yy + 5.5f, 1); circle (21, yy + 5.5f, 1); circle (4, yy + 5.5f, 2); circle (12, yy + 5.5f, 2);
            }
            break;
        default: break;
    }
    return p;
}

namespace
{
    juce::Path transformed (juce::Path p, const juce::AffineTransform& t) { p.applyTransform (t); return p; }

    /** From an icon's own units (the pictures', drawn at 0.8) to the notch's local coordinates. */
    juce::AffineTransform iconPlace (int i)
    {
        return juce::AffineTransform::scale (0.8f * u).translated (Notch::iconX (i) - Notch::originX, Notch::iconY - Notch::originY);
    }
    const juce::AffineTransform toLocal = juce::AffineTransform::translation (-Notch::originX, -Notch::originY);
}

int Notch::iconAt (juce::Point<float> p) const
{
    for (int i = 0; i < kNumViews; ++i)
        if (std::abs (p.x - (iconX (i) - originX)) < 27.0f && std::abs (p.y - (iconY - originY)) < 26.0f) return i;
    return -1;
}

bool Notch::hitTest (int x, int y)
{
    return transformed (shape (originY), toLocal).contains ((float) x, (float) y) || iconAt ({ (float) x, (float) y }) >= 0;
}

void Notch::render (float scale)
{
    if (std::abs (cache.scale - scale) < 0.001f && cache.back.isValid()) return;
    cache = {};
    cache.scale = scale;
    const int w = juce::roundToInt ((float) getWidth() * scale), h = juce::roundToInt ((float) getHeight() * scale);
    const auto toImage = toLocal.scaled (scale);
    const auto outline = transformed (shape (originY), toImage);
    auto image = [w, h] { return juce::Image (juce::Image::ARGB, juce::jmax (1, w), juce::jmax (1, h), true); };

    // shadow under the notch (only below the header), its fill, the edge
    cache.back = image();
    {
        auto shade = image();
        {
            juce::Graphics g (shade);
            g.setColour (style::shadow().withAlpha (0.55f));
            g.fillPath (outline, juce::AffineTransform::translation (0.0f, 5.0f * u * scale));
        }
        art::blur (shade, 8.0f * u * scale);
        juce::Graphics g (cache.back);
        g.drawImageAt (shade, 0, 0);
        g.setGradientFill (juce::ColourGradient (style::notchTop(), 0.0f, 0.0f, style::notchBottom(), 0.0f, (bottom - originY) * scale, false));
        g.fillPath (outline);
        g.setColour (style::white().withAlpha (0.08f));
        g.strokePath (edge (originY), juce::PathStrokeType (1.0f * u * scale), toImage);
    }

    // per view, what glows while it is chosen: a soft light in the notch, a blurred copy of the icon, the line's glow (white,
    // no colour)
    const auto ink = style::white();
    for (int i = 0; i < kNumViews; ++i)
    {
        auto light = image(), copy = image();
        const float cx = iconX (i) - originX, cy = iconY - originY;
        {
            juce::Graphics g (light);
            g.setColour (ink.withAlpha (0.07f));
            g.fillEllipse (juce::Rectangle<float> (2.0f * 44.0f * u, 2.0f * 34.0f * u).withCentre ({ cx, cy + 6.0f * u }).transformedBy (juce::AffineTransform::scale (scale)));
        }
        art::blur (light, 14.0f * u * scale);
        {
            juce::Graphics g (copy);
            g.setColour (ink.withAlpha (0.24f));
            const auto at = iconPlace (i).scaled (scale);
            for (bool faint : { false, true })
                g.strokePath (icon ((View) i, faint), juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), at);
            juce::ColourGradient line (ink.withAlpha (0.0f), (cx - 30.0f * u) * scale, 0.0f, ink.withAlpha (0.0f), (cx + 30.0f * u) * scale, 0.0f, false);
            line.addColour (0.5, ink.withAlpha (0.35f));
            g.setGradientFill (line);
            const float ly = (bottom - 8.0f * u - originY) * scale;
            g.drawLine ((cx - 30.0f * u) * scale, ly, (cx + 30.0f * u) * scale, ly, 4.0f * u * scale);
        }
        art::blur (copy, 3.0f * 0.8f * u * scale);
        auto& glow = cache.glow[(size_t) i];
        glow = image();
        juce::Graphics g (glow);
        {
            const juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (outline);
            g.drawImageAt (light, 0, 0);
        }
        g.drawImageAt (copy, 0, 0);
    }
}

void Notch::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    render (scale);
    const auto place = juce::AffineTransform::scale (1.0f / scale);
    g.drawImageTransformed (cache.back, place);

    const auto white = style::white();
    for (int i = 0; i < kNumViews; ++i)
    {
        const float chosen = lit[(size_t) i].current, h = hover[(size_t) i].current, playing = on[(size_t) i].current;
        const float a = chosen * playing;                   // a section that is off doesn't glow, even when chosen
        if (a > 0.002f)
        {
            g.setOpacity (a);
            g.drawImageTransformed (cache.glow[(size_t) i], place);
            g.setOpacity (1.0f);
        }
        // white while its section plays, faded while it is off (a little brighter under the mouse); never coloured
        const float off = 0.28f + 0.14f * h;
        const auto colour = white.withAlpha (off + (1.0f - off) * playing);
        const juce::PathStrokeType stroke (2.1f * 0.8f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (colour);
        g.strokePath (icon ((View) i, false).createPathWithRoundedCorners (0.0f), stroke, iconPlace (i));
        g.setColour (colour.withMultipliedAlpha (0.55f));
        g.strokePath (icon ((View) i, true), stroke, iconPlace (i));
        if (chosen > 0.002f)
        {
            // the short line under the chosen one (faded too while its section is off)
            const float cx = iconX (i) - originX, ly = bottom - 8.0f * u - originY;
            const auto mark = white.withAlpha (chosen * (0.3f + 0.6f * playing));
            juce::ColourGradient line (mark.withAlpha (0.0f), cx - 30.0f * u, 0.0f, mark.withAlpha (0.0f), cx + 30.0f * u, 0.0f, false);
            line.addColour (0.5, mark);
            g.setGradientFill (line);
            juce::Path p;
            p.startNewSubPath (cx - 30.0f * u, ly);
            p.lineTo (cx + 30.0f * u, ly);
            g.strokePath (p, juce::PathStrokeType (1.6f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }
}

void Notch::tick (double dt)
{
    bool moving = false;
    for (int i = 0; i < kNumViews; ++i)
    {
        lit[(size_t) i].setTarget ((int) view.view() == i ? 1.0f : 0.0f);
        hover[(size_t) i].setTarget (hovered == i ? 1.0f : 0.0f);
        on[(size_t) i].setTarget (view.sectionOn ((View) i) ? 1.0f : 0.0f);
        moving = lit[(size_t) i].tick (dt, 12.0f) || moving;
        moving = hover[(size_t) i].tick (dt, 18.0f) || moving;
        if (on[(size_t) i].tick (dt, 12.0f)) { moving = true; if (hovered == i) updateTooltip(); }
    }
    if (moving) repaint();
}

void Notch::mouseMove (const juce::MouseEvent& e)
{
    hovered = iconAt (e.position);
    updateTooltip();
}

void Notch::updateTooltip()
{
    if (hovered < 0) { setTooltip ({}); return; }
    const juce::String name (viewName ((View) hovered));
    setTooltip (view.sectionOn ((View) hovered) ? name + ": double-click to turn it off (the sound passes by)"
                                                : name + " is off, the sound passes by: double-click to turn it on");
}

/** The views by name: up and down go through them. */
std::unique_ptr<juce::AccessibilityHandler> Notch::createAccessibilityHandler()
{
    return SpokenPart::list (*this, { [] { return kNumViews; }, [this] { return (int) view.view(); }, [this] (int i) { view.setView ((View) i); },
                                      [this] (int i) { return juce::String (viewName ((View) i)) + (view.sectionOn ((View) i) ? "" : ", off"); } });
}

void Notch::mouseExit (const juce::MouseEvent&) { hovered = -1; }

void Notch::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = iconAt (e.position); i >= 0) view.setView ((View) i);
}

void Notch::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int i = iconAt (e.position); i >= 0)
    {
        view.toggleSection ((View) i);
        updateTooltip();
    }
}

//==============================================================================
Bar::Bar (StGuitarProcessor& p, ViewState& v)
    : input (p, ids::inputGain, "Input", "Input: the level into the gate and the pedals. Click its name for the input's channel and Set Input Level", true),
      gate (p, ids::gateThreshold, "Gate", "Gate: noise quieter than this is turned down, before the pedals. Drag sets it, a click opens all of the gate, a double-click types a value, a right-click gives the menu", false),
      doubler (p, ids::doublerTime, "Doubler", "Doubler: a second take of the guitar, about this much later. Drag sets it, a click opens all of the doubler, a double-click types a value, a right-click gives the menu", false),
      output (p, ids::outputGain, "Output", "Output: the level out of the plug-in", true),
      gateOn (p, ids::gateOn, "Gate on / off"),
      doublerOn (p, ids::doublerOn, "Doubler on / off"),
      delta ("Delta", "Delta is on: only what the gate takes away is heard. Click to hear the guitar again",
             [&p] { return p.param (ids::gateListen).getValue() >= 0.5f; }, [&p] { choose (p, ids::gateListen, 0, "Delta off"); }),
      muted ("Muted", "The tuner is open and mutes the output. Click to close it",
             [&p] { return p.getEngine().tunerOpen.load() && p.getEngine().tunerMutes.load(); }, [&p] { p.getEngine().tunerOpen.store (false); }),
      inMeter ("Input: the level after the Input fader, left and right.", true),
      outMeter ("Output: the level out of the plug-in, left and right.", false),
      notch (v),
      proc (p)
{
    gate.setSwitch (ids::gateOn);
    doubler.setSwitch (ids::doublerOn);
    gate.barExpands = doubler.barExpands = true;
    input.onExpand = inMeter.onMenu = [this] { showInputMenu(); };
    input.extendContextMenu = [this] (juce::PopupMenu& m)
    {
        juce::PopupMenu channels;
        addInputChannels (channels);
        m.addSubMenu ("Input Channel", channels);
        addInputLevel (m);
        m.addSeparator();
    };
    inputLevel.onFound = [this] (float gainDb)
    {
        input.setTo (gainDb);
        inMeter.clear();
    };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &input, &gate, &doubler, &output, &gateOn, &doublerOn, &inMeter, &outMeter, &notch })
        addAndMakeVisible (c);
    addChildComponent (delta);
    addChildComponent (muted);
    for (auto* s : { &input, &gate, &doubler, &output }) s->setBufferedToImage (true);   // the lines and meters beside them move all the time
    setInterceptsMouseClicks (false, true);
}

int Bar::inputChannel() const { return chosen (proc, ids::inputChannel); }

void Bar::addInputChannels (juce::PopupMenu& m)
{
    const int now = inputChannel();
    for (int i = 0; i < inputChannelNames.size(); ++i)
    {
        auto name = inputChannelNames[i];
        if (i == (int) InputChannel::automatic && ! isStereo()) name << " (the input is mono)";
        else if (i == (int) InputChannel::automatic && i == now)
        {
            const auto playing = proc.getEngine().getInputPlaying();
            name << (playing == InputChannel::left ? " (left now)" : playing == InputChannel::right ? " (right now)" : " (both now)");
        }
        m.addItem (juce::PopupMenu::Item (name).setEnabled (isStereo()).setTicked (i == now).setAction ([this, i, safe = SafePointer<Bar> (this)]
        {
            if (safe != nullptr) choose (proc, ids::inputChannel, i, "Input Channel  " + inputChannelNames[i]);
        }));
    }
}

void Bar::addInputLevel (juce::PopupMenu& m)
{
    const bool listens = inputLevel.getState() == InputLevel::State::listening;
    m.addItem (listens ? "Stop Setting the Input Level" : "Set Input Level", [this, listens, safe = SafePointer<Bar> (this)]
    {
        if (safe == nullptr) return;
        if (listens) inputLevel.stop();
        else inputLevel.start();
    });
}

juce::PopupMenu Bar::inputMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Input channel");
    addInputChannels (m);
    m.addSeparator();
    addInputLevel (m);
    return m;
}

void Bar::showInputMenu() { st::showMenu (inputMenu(), &input); }

void Bar::resized()
{
    // the pictures: Input at 62, Gate 256, Doubler 1174, Output 1368 (170 wide, label at y 112); meters at 32 and 1550
    const float baseline = 112.0f * u - (float) top, w = 170.0f * u;
    input.place (62.0f * u, baseline, w);
    gate.place (256.0f * u, baseline, w);
    doubler.place (1174.0f * u, baseline, w);
    output.place (1368.0f * u, baseline, w);
    const float pillY = 100.5f * u - (float) top, pillW = 37.0f * 0.6f * u, pillH = 20.0f * 0.6f * u;
    gateOn.place ({ (256.0f + 170.0f - 23.0f) * u, pillY, pillW, pillH });
    doublerOn.place ({ (1174.0f + 170.0f - 23.0f) * u, pillY, pillW, pillH });
    delta.place ((float) gateOn.getX() + 1.0f, baseline);
    muted.place ((float) output.getRight() - 2.0f, baseline);
    inMeter.place (32.0f * u, 102.0f * u - (float) top, 58.0f * u);
    outMeter.place (1550.0f * u, 102.0f * u - (float) top, 58.0f * u);
    notch.setBounds ((int) Notch::originX, (int) Notch::originY - top, 440, height);
}

void Bar::tick (double dt)
{
    const auto a = proc.inputMeter.read(), b = proc.outputMeter.read();
    // the first reading holds the loudest peak since the window was last closed: not something to show
    auto db = [this] (float v) { return started ? juce::jmin (juce::Decibels::gainToDecibels (v, -100.0f), 60.0f) : -100.0f; };
    inMeter.update (db (a.peak[0]), db (a.peak[1]), dt);
    outMeter.update (db (b.peak[0]), db (b.peak[1]), dt);
    if (const float held = proc.getEngine().takeHeldBack(); started && held > 0.0f) outMeter.showHeldBack (db (held));
    inputLevel.add (db (juce::jmax (a.peak[0], a.peak[1])), proc.apvts.getRawParameterValue (ids::inputGain)->load (std::memory_order_relaxed), dt);
    started = true;
    // which side of the input plays, where it is not both
    const auto playing = inputChannel() == (int) InputChannel::automatic ? proc.getEngine().getInputPlaying() : (InputChannel) inputChannel();
    input.setNote (isStereo() && (playing == InputChannel::left || playing == InputChannel::right) ? inputChannelNames[(int) playing] : juce::String());
    input.setExpanded (inputLevel.getState() != InputLevel::State::off);
    delta.tick (dt);
    muted.tick (dt);
    for (auto* s : { &input, &gate, &doubler, &output }) s->tick (dt);
    gateOn.tick (dt);
    doublerOn.tick (dt);
    notch.tick (dt);
}

//==============================================================================
Footer::TextToggle::TextToggle (StGuitarProcessor& p, const juce::String& id, const juce::String& t, const juce::String& tooltip)
    : ParameterControl (p.param (id), &p.undoManager), text (t)
{
    setTooltip (tooltip);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Footer::TextToggle::paint (juce::Graphics& g)
{
    const bool on = normValue >= 0.5f;
    if (on)
    {
        g.setColour (style::red());
        g.fillEllipse (juce::Rectangle<float> (4.8f, 4.8f).withCentre ({ 9.0f, (float) getHeight() * 0.5f }));
    }
    g.setColour (on || isMouseOver() ? style::text() : style::textFooter());
    art::drawText (g, text, 18.4f, 29.0f * u, art::font (16.0f * u));
}

void Footer::TextToggle::mouseUp (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showContextMenu ({}); return; }
    if (getLocalBounds().contains (e.getPosition())) setNormalisedAsGesture (normValue >= 0.5f ? 0.0f : 1.0f);
}

void Footer::TunerText::paint (juce::Graphics& g)
{
    const bool open = proc.getEngine().tunerOpen.load();
    if (open)
    {
        g.setColour (style::red());
        g.fillEllipse (juce::Rectangle<float> (4.8f, 4.8f).withCentre ({ 2.0f, (float) getHeight() * 0.5f }));
    }
    g.setColour (open || isMouseOver() ? style::text() : style::textFooter());
    art::drawText (g, "Tuner", 8.0f, 29.0f * u, art::font (16.0f * u));
}

void Footer::TunerText::mouseUp (const juce::MouseEvent& e)
{
    if (getLocalBounds().contains (e.getPosition())) turn();
}

void Footer::TunerText::turn()
{
    auto& open = proc.getEngine().tunerOpen;
    open.store (! open.load());
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> Footer::TunerText::createAccessibilityHandler()
{
    return SpokenPart::toggle (*this, [this] { turn(); }, [this] { return proc.getEngine().tunerOpen.load(); });
}

Footer::Footer (StGuitarProcessor& p)
    : proc (p), bypass (p, ids::bypass, "Bypass", "Bypass: click-free, latency compensated"), tuner (p)
{
    addAndMakeVisible (bypass);
    addAndMakeVisible (tuner);
    timerCallback();
    startTimerHz (4);
}

juce::String Footer::latencyText() const
{
    const int os = juce::jlimit (0, kMaxOversamplingIndex, proc.param (ids::oversampling).convertFrom0to1 (proc.param (ids::oversampling).getValue()) > 0.0f
                                                             ? juce::roundToInt (proc.param (ids::oversampling).convertFrom0to1 (proc.param (ids::oversampling).getValue())) : 0);
    const double ms = 1000.0 * proc.getLatencySamples() / proc.getSampleRateOrDefault();
    return oversamplingNames[os] + " oversampling, " + juce::String (ms, 1) + " ms latency";
}

void Footer::timerCallback()
{
    const auto l = latencyText(), b = juce::String (proc.getBpm(), 1) + " BPM";
    if (l == latency && b == tempo) return;
    latency = l;
    tempo = b;
    repaint();
}

juce::String Footer::getTooltip()
{
    if (! overLatency) return {};
    return "How finely the pedals and the amp are calculated: more is cleaner in the highs and takes more of the computer. Click to choose. The host makes up for the latency; playing through it, you hear it";
}

juce::Rectangle<float> Footer::latencyArea() const
{
    const float w = juce::GlyphArrangement::getStringWidth (art::font (14.5f * u, st::fonts::Weight::medium), latency) + 16.0f;
    return { 550.0f - w * 0.5f, 0.0f, w, (float) getHeight() };
}

void Footer::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    style::paintTray (g, r);
    const float baseline = 28.0f * u;
    g.setColour (overLatency ? style::textDim() : style::textFaint());
    art::drawText (g, latency, 550.0f, baseline, art::font (14.5f * u, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);
    drawArrow (g, { latencyArea().getRight() - 1.0f, baseline - 4.8f * u }, 0.0f);
    g.setColour (style::textFaint());
    art::drawText (g, tempo, 1567.0f * u, baseline, art::font (14.5f * u, st::fonts::Weight::regular), juce::Justification::right);
}

void Footer::resized()
{
    bypass.setBounds (18, 0, 76, getHeight());
    tuner.setBounds (95, 0, 56, getHeight());
}

void Footer::mouseMove (const juce::MouseEvent& e)
{
    const bool over = latencyArea().contains (e.position);
    if (over == overLatency) return;
    overLatency = over;
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void Footer::mouseExit (const juce::MouseEvent&)
{
    if (! overLatency) return;
    overLatency = false;
    repaint();
}

void Footer::mouseDown (const juce::MouseEvent& e)
{
    if (latencyArea().contains (e.position)) showOversamplingMenu();
}

juce::PopupMenu Footer::oversamplingMenu()
{
    const int now = chosen (proc, ids::oversampling);
    juce::PopupMenu m;
    m.addSectionHeader ("Oversampling of the pedals and the amp");
    for (int i = 0; i < oversamplingNames.size(); ++i)
        m.addItem (oversamplingNames[i], true, i == now, [safe = juce::Component::SafePointer<Footer> (this), i]
        {
            if (safe == nullptr) return;
            choose (safe->proc, ids::oversampling, i, "Oversampling");
            safe->timerCallback();
        });
    return m;
}

void Footer::showOversamplingMenu() { st::showMenu (oversamplingMenu(), this); }

} // namespace stg
