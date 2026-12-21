#include "TunerView.h"

namespace stg
{

namespace
{
    constexpr float u = art::kMockupUnit;
    constexpr float scaleLeft = 560.0f, scaleRight = 1040.0f, scaleBase = 622.0f, noteBase = 524.0f, centsBase = 560.0f;
    juce::String signedCents (int ct) { return (ct > 0 ? "+" : "") + withMinus (juce::String (ct)); }
}

juce::String TunerView::noteName (int midi)
{
    static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return names[((midi % 12) + 12) % 12];
}

TunerView::TunerView (StGuitarProcessor& p) : proc (p)
{
    setTooltip ("Tuner: the note that rings and how far it is off. The output is muted while it is open.");
    setInterceptsMouseClicks (true, false);
    const auto area = panel().expanded (margin);
    mapping = juce::AffineTransform::translation (-area.getX(), -area.getY()).scaled (u);
    setSize ((int) std::ceil (area.getWidth() * u), (int) std::ceil (area.getHeight() * u));
    build();
    presence.snap (0.0f);
    setVisible (false);
    place();
}

TunerView::~TunerView() = default;

float TunerView::markerX (float ct) const noexcept
{
    return (scaleLeft + scaleRight) * 0.5f + juce::jlimit (-1.0f, 1.0f, ct / 50.0f) * (scaleRight - scaleLeft) * 0.5f;
}

juce::Rectangle<float> TunerView::closeArea() const noexcept
{
    const auto b = panel();
    return { b.getRight() - 46.0f, b.getY() + 18.0f, 28.0f, 28.0f };
}

void TunerView::build()
{
    auto& a = frame;
    a.clear();
    a.setColour (style::red());
    const auto b = panel();
    const auto box = art::roundedBox (b, 18.0f);
    a.shadow (box, style::shadow().withAlpha (0.55f), 16.0f, { 0.0f, 10.0f });
    a.fill (box, style::hardwareBox());
    a.halo (box);
    a.line (box, 0.85f);
    a.line (art::roundedBox (b.reduced (3.5f), 14.5f), 0.26f);

    // the header: its name, the reference pitch
    a.text ("TUNER", b.getX() + 30.0f, b.getY() + 42.0f, hw::engraved (10.5f, 0.24f), style::ink (style::red(), 0.7f));
    a.text ("A4 = 440 Hz", closeArea().getX() - 12.0f, b.getY() + 42.0f, art::font (11.0f, st::fonts::Weight::medium), style::textFaint(), juce::Justification::right);

    // the scale: every 5 cents, longer at 25, the middle longest (it lights up in tune: drawn live)
    for (int ct = -50; ct <= 50; ct += 5)
    {
        if (ct == 0) continue;
        const bool major = ct % 25 == 0;
        const float x = markerX ((float) ct), h = major ? 14.0f : 9.0f;
        a.line (art::segment (x, scaleBase - h, x, scaleBase), major ? 0.7f : 0.4f, major ? 1.2f : 1.0f);
    }
    a.line (art::segment (markerX (0.0f), scaleBase - 24.0f, markerX (0.0f), scaleBase + 2.0f), 0.9f, 1.4f);
    art::fadingLine (a, scaleLeft - 30.0f, scaleRight + 30.0f, scaleBase + 6.0f, 0.18f);
    for (int ct = -50; ct <= 50; ct += 25)
        a.text (ct == 0 ? juce::String ("0") : signedCents (ct), markerX ((float) ct), scaleBase + 24.0f, art::font (9.0f), style::textFaint(), juce::Justification::horizontallyCentred);

    // lines from the edge in to what it shows, as on the hardware
    const auto inner = b.reduced (7.0f);
    const std::vector<art::Feature> feats { art::Feature::box ({ 640.0f, 440.0f, 320.0f, 132.0f }, 34.0f),
                                            art::Feature::box ({ scaleLeft - 26.0f, scaleBase - 40.0f, scaleRight - scaleLeft + 52.0f, 70.0f }, 22.0f),
                                            art::Feature::box ({ b.getX() + 16.0f, b.getY() + 16.0f, b.getWidth() - 32.0f, 38.0f }, 14.0f) };
    art::field (a, b, [inner] (float x, float y) { return art::sdRoundRect (x, y, inner, 12.0f); }, feats, 6, 0.2f, 0.1f);
    a.setTransform (mapping);
    framePicture.set ([this] (juce::Graphics& g) { frame.paint (g, 0.7f); }, getLocalBounds().toFloat());
}

void TunerView::place()
{
    const auto area = panel().expanded (margin);
    const auto at = juce::Point<float> (area.getX() * u, area.getY() * u + (1.0f - presence.current) * 10.0f);
    setTopLeftPosition (juce::roundToInt (at.x), juce::roundToInt (at.y));
}

juce::String TunerView::noteText() const
{
    if (note < 0 || reading.current < 0.04f) return {};
    return noteName (note) + juce::String (noteOctave (note));
}

bool TunerView::isInTune() const noexcept { return note >= 0 && reading.current > 0.5f && std::abs (cents.current) < 3.0f; }

void TunerView::tick (double dt)
{
    const bool open = proc.getEngine().tunerOpen.load (std::memory_order_relaxed);
    presence.setTarget (open ? 1.0f : 0.0f);
    if (presence.tick (dt, 14.0f) || open != isVisible())
    {
        setVisible (presence.current > 0.001f);
        setAlpha (presence.current);
        place();
    }
    if (closeHover.tick (dt, 18.0f)) repaint (closeArea().expanded (4.0f).transformedBy (mapping).getSmallestIntegerContainer());
    if (! isVisible()) return;
    show (held.note >= 0 ? held : proc.getEngine().tuner.read(), dt);
}

void TunerView::show (Tuner::Reading r, double dt)
{
    const bool reads = r.note >= 0;
    if (reads)
    {
        // a new note comes in at its place, the one that rings glides
        if (r.note != note || reading.current < 0.02f) cents.snap (r.cents);
        note = r.note;
        cents.setTarget (r.cents);
        quiet = 0.0f;
    }
    else quiet += (float) dt;
    cents.tick (dt, 11.0f);
    // between two strokes the reading stays, then it leaves quietly
    reading.setTarget (reads || (quiet < 0.5f && note >= 0) ? 1.0f : 0.0f);
    reading.tick (dt, reads ? 22.0f : 4.0f);
    tuned.setTarget (reads && std::abs (r.cents) < 3.0f ? 1.0f : 0.0f);
    tuned.tick (dt, 12.0f);

    const auto text = noteText() + "|" + (reading.current > 0.01f ? juce::String (juce::roundToInt (cents.current)) : juce::String());
    const float moved = std::abs (markerX (cents.current) - paintedMarker);
    if (text != paintedText || moved > 0.15f || ! juce::exactlyEqual (reading.current, reading.target) || ! juce::exactlyEqual (tuned.current, tuned.target))
        repaint();
}

void TunerView::paint (juce::Graphics& g)
{
    framePicture.paint (g, 1.0f);
    const auto red = style::red();
    const float there = reading.current, lit = tuned.current * there;
    paintedText = noteText() + "|" + (there > 0.01f ? juce::String (juce::roundToInt (cents.current)) : juce::String());

    // the middle of the scale lights up in tune
    if (lit > 0.002f)
    {
        juce::Path mid;
        mid.startNewSubPath (markerX (0.0f), scaleBase - 24.0f);
        mid.lineTo (markerX (0.0f), scaleBase + 2.0f);
        mid.applyTransform (mapping);
        for (auto [w, al] : { std::pair<float, float> { 9.0f, 0.08f }, { 5.0f, 0.16f } })
        {
            g.setColour (red.withAlpha (al * lit));
            g.strokePath (mid, juce::PathStrokeType (w * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (style::hot (red, 0.3f).withAlpha (lit));
        g.strokePath (mid, juce::PathStrokeType (1.8f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // the note and its octave
    const auto noteFont = art::font (72.0f * u, st::fonts::Weight::semibold), octaveFont = art::font (24.0f * u, st::fonts::Weight::semibold);
    const auto centre = juce::Point<float> (800.0f, noteBase).transformedBy (mapping);
    if (note >= 0 && there > 0.04f)
    {
        const auto name = noteName (note), octave = juce::String (noteOctave (note));
        const float wn = juce::GlyphArrangement::getStringWidth (noteFont, name), wo = juce::GlyphArrangement::getStringWidth (octaveFont, octave);
        const float left = centre.x - (wn + 3.0f * u + wo) * 0.5f;
        const auto ink = style::text().interpolatedWith (style::hot (red, 0.35f), tuned.current).withMultipliedAlpha (there);
        if (lit > 0.002f)
        {
            // a soft light behind the note while it is in tune
            const auto c = centre.translated (0.0f, -26.0f * u);
            juce::ColourGradient halo (red.withAlpha (0.13f * lit), c, red.withAlpha (0.0f), c.translated (120.0f * u, 0.0f), true);
            halo.addColour (0.45, red.withAlpha (0.06f * lit));
            g.setGradientFill (halo);
            g.fillEllipse (juce::Rectangle<float> (240.0f * u, 240.0f * u).withCentre (c));
        }
        g.setColour (ink);
        art::drawText (g, name, left, centre.y, noteFont);
        g.setColour (style::textDim().interpolatedWith (style::hot (red, 0.35f), tuned.current).withMultipliedAlpha (there));
        art::drawText (g, octave, left + wn + 3.0f * u, centre.y, octaveFont);

        // how far off
        const int ct = juce::roundToInt (cents.current);
        const auto vf = art::font (15.0f * u, st::fonts::Weight::semibold), uf = art::font (15.0f * u, st::fonts::Weight::medium);
        const auto number = ct == 0 ? juce::String ("0") : signedCents (ct);
        const float wv = juce::GlyphArrangement::getStringWidth (vf, number), wu = juce::GlyphArrangement::getStringWidth (uf, " ct");
        const auto at = juce::Point<float> (800.0f, centsBase).transformedBy (mapping);
        g.setColour ((ct == 0 ? style::text() : style::textDim()).withMultipliedAlpha (there));
        art::drawText (g, number, at.x - (wv + wu) * 0.5f, at.y, vf);
        g.setColour (style::textFaint().withMultipliedAlpha (there));
        art::drawText (g, " ct", at.x - (wv + wu) * 0.5f + wv, at.y, uf);
    }
    else
    {
        g.setColour (style::textFaint().withAlpha (0.6f));
        art::drawText (g, juce::String::charToString (0x2013), centre.x, centre.y, noteFont, juce::Justification::horizontallyCentred);
        const auto at = juce::Point<float> (800.0f, centsBase).transformedBy (mapping);
        art::drawText (g, "Play a string", at.x, at.y, art::font (13.0f * u, st::fonts::Weight::medium), juce::Justification::horizontallyCentred);
    }

    // the marker: lit, gliding to the reading
    paintedMarker = markerX (cents.current);
    if (there > 0.01f)
    {
        juce::Path m;
        m.startNewSubPath (paintedMarker, scaleBase - 30.0f);
        m.lineTo (paintedMarker, scaleBase + 4.0f);
        m.applyTransform (mapping);
        for (auto [w, al] : { std::pair<float, float> { 11.0f, 0.07f }, { 7.0f, 0.12f }, { 4.4f, 0.2f } })
        {
            g.setColour (red.withAlpha (al * there));
            g.strokePath (m, juce::PathStrokeType (w * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (style::hot (red, 0.3f).withAlpha (there));
        g.strokePath (m, juce::PathStrokeType (2.2f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // close
    const auto c = closeArea().reduced (8.0f);
    juce::Path x;
    x.startNewSubPath (c.getTopLeft());
    x.lineTo (c.getBottomRight());
    x.startNewSubPath (c.getTopRight());
    x.lineTo (c.getBottomLeft());
    g.setColour (style::textFaint().interpolatedWith (style::text(), closeHover.current));
    g.strokePath (x, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), mapping);
}

bool TunerView::hitTest (int x, int y)
{
    return panel().contains (juce::Point<float> ((float) x, (float) y).transformedBy (mapping.inverted()));
}

void TunerView::mouseMove (const juce::MouseEvent& e)
{
    const bool over = closeArea().contains (e.position.transformedBy (mapping.inverted()));
    closeHover.setTarget (over ? 1.0f : 0.0f);
    setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void TunerView::mouseExit (const juce::MouseEvent&) { closeHover.setTarget (0.0f); }

void TunerView::mouseDown (const juce::MouseEvent& e)
{
    if (closeArea().contains (e.position.transformedBy (mapping.inverted()))) close();
}

void TunerView::close()
{
    proc.getEngine().tunerOpen.store (false);
    // the footer's Tuner shows whether it is open
    if (auto* parent = getParentComponent()) parent->repaint (0, ViewBase::bottom, parent->getWidth() / 4, parent->getHeight() - ViewBase::bottom);
}

} // namespace stg
