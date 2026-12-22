#include "Kit.h"
#include "../ui/Style.h"

namespace stg::art
{

juce::Path arc (float cx, float cy, float r, float a0, float a1)
{
    juce::Path p;
    p.addCentredArc (cx, cy, r, r, 0.0f, juce::degreesToRadians (a0), juce::degreesToRadians (a1), true);
    return p;
}

juce::Path roundedBox (juce::Rectangle<float> b, float r)
{
    juce::Path p;
    p.addRoundedRectangle (b, juce::jmin (r, b.getWidth() * 0.5f, b.getHeight() * 0.5f));
    return p;
}

juce::Path segment (float x0, float y0, float x1, float y1)
{
    juce::Path p;
    p.startNewSubPath (x0, y0);
    p.lineTo (x1, y1);
    return p;
}

juce::Path circle (float cx, float cy, float r)
{
    juce::Path p;
    p.addEllipse (cx - r, cy - r, 2.0f * r, 2.0f * r);
    return p;
}

juce::Path hexagon (float cx, float cy, float r)
{
    juce::Path p;
    for (int i = 0; i < 6; ++i)
    {
        const float t = juce::MathConstants<float>::pi / 3.0f * (float) i;
        const juce::Point<float> q (cx + r * std::cos (t), cy + r * std::sin (t));
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    p.closeSubPath();
    return p;
}

float ampKnob (LineArt& a, float x, float y, float r, float v, bool bipolar, bool dim)
{
    const float fy = y + r * 0.3f, va = knobAngle (v);
    const float lo = bipolar ? juce::jmin (0.0f, va) : -135.0f, hi = bipolar ? juce::jmax (0.0f, va) : va;
    for (int i = 0; i <= 10; ++i)
    {
        const float an = knobAngle ((float) i / 10.0f);
        const auto p0 = polar (x, y, r * 1.28f, an), p1 = polar (x, y, r * (i % 5 != 0 ? 1.42f : 1.54f), an);
        const auto d = segment (p0.x, p0.y, p1.x, p1.y);
        if (! dim && an >= lo - 0.5f && an <= hi + 0.5f && (bipolar || v > 0.0f)) a.lit (d, i % 5 != 0 ? 1.4f : 1.7f);
        else a.line (d, i % 5 != 0 ? 0.3f : 0.55f);
    }
    a.line (arc (x, y, r, -90.0f, 90.0f), 0.55f);
    a.line (segment (x - r, y, x - r, fy), 0.55f);
    a.line (segment (x + r, y, x + r, fy), 0.55f);
    for (int an = -75; an <= 75; an += 10)
    {
        const auto p0 = polar (x, y, r, (float) an), p1 = polar (x, fy, r, (float) an);
        a.line (segment (p0.x, p0.y, p1.x, p1.y), 0.24f);
    }
    a.fill (circle (x, fy, r), style::hardwareFace());
    a.line (circle (x, fy, r), 0.95f);
    a.line (circle (x, fy, r * 0.74f), 0.42f);
    a.line (circle (x, fy, r * 0.5f), 0.26f);
    a.line (circle (x, fy, r * 0.27f), 0.18f);
    a.line (arc (x, fy, r * 0.87f, -70.0f, -15.0f), 0.6f);
    const auto tip = polar (x, fy, r * 0.93f, va), from = polar (x, fy, r * 0.22f, va);
    a.topStroke (segment (from.x, from.y, tip.x, tip.y), dim ? style::grey() : style::pointer(), 2.0f);
    return fy + r;
}

void led (LineArt& a, float x, float y, bool on, float r, float level)
{
    a.line (hexagon (x, y, r * 1.5f), 0.55f);
    a.line (circle (x, y, r), 0.85f);
    a.line (circle (x, y, r * 0.55f), 0.45f);
    if (! on) return;
    const auto c = a.getColour();
    juce::ColourGradient light (style::hot (c, 0.35f).withAlpha (juce::jlimit (0.0f, 1.0f, 0.55f + 0.35f * level)), x, y, c.withAlpha (0.0f), x + r * 5.0f, y, true);
    light.addColour (0.3, c.withAlpha (0.35f));
    a.top (circle (x, y, r * 5.0f), light);
    a.top (circle (x, y, r * 0.55f), style::hot (c, 0.5f));
}

void miniToggle (LineArt& a, float x, float y, bool on)
{
    a.line (hexagon (x, y, 6.0f), 0.6f);
    a.line (circle (x, y, 3.2f), 0.6f);
    const float ty = on ? y - 12.0f : y + 8.0f;
    a.line (segment (x - 1.3f, y, x - 0.7f, ty), 0.85f);
    a.line (segment (x + 1.3f, y, x + 0.7f, ty), 0.85f);
    a.line (circle (x, ty, 2.1f), 0.9f);
}

void jack (LineArt& a, float x, float y, float r)
{
    a.line (hexagon (x, y, r), 0.6f);
    a.line (circle (x, y, r * 0.62f), 0.85f);
    a.line (circle (x, y, r * 0.36f), 0.45f);
}

void screw (LineArt& a, float x, float y, float r)
{
    a.line (circle (x, y, r), 0.6f);
    a.line (segment (x - r * 0.6f, y - r * 0.6f, x + r * 0.6f, y + r * 0.6f), 0.5f);
}

void grip (LineArt& a, float x, float y, int columns, int rows)
{
    for (int i = 0; i < columns; ++i)
        for (int j = 0; j < rows; ++j)
            a.top (circle (x + ((float) i - (float) (columns - 1) * 0.5f) * 6.0f, y + ((float) j - (float) (rows - 1) * 0.5f) * 6.0f, 1.5f),
                   style::rest (a.getColour()).brighter (0.3f), 0.7f);
}

void body (LineArt& a, const juce::Path& outline)
{
    a.fill (outline, style::hardwareFace());
    a.halo (outline);
}

void lineBox (LineArt& a, juce::Rectangle<float> b, float r, bool isLit)
{
    const auto box = roundedBox (b, r);
    a.fill (box, style::hardwareBox());
    a.halo (box, isLit ? 0.34f : 0.16f, 4.0f, 6.0f);
    if (isLit) a.lit (box, 1.1f);
    else a.line (box, 0.85f);
    a.line (roundedBox (b.reduced (3.0f), juce::jmax (2.0f, r - 3.0f)), 0.26f);
}

void lineSlider (LineArt& a, juce::Rectangle<float> b, float f, const juce::String& value, const juce::String& unit)
{
    lineBox (a, b, 12.0f, false);
    const float x1 = b.getX() + b.getWidth() * juce::jlimit (0.0f, 1.0f, f);
    const auto c = a.getColour();
    if (f > 0.0f)
    {
        // the fill and its threads, inside the inner outline
        const auto ib = b.reduced (3.0f);
        auto clip = [ib] (juce::Rectangle<float> r)
        {
            juce::Path p;
            const auto rr = r.getIntersection (ib);
            if (rr.isEmpty()) return p;
            const float rad = 9.0f;
            // the left end follows the inner box's rounding, the right end is square (the value)
            p.addRoundedRectangle (rr.getX(), rr.getY(), rr.getWidth(), rr.getHeight(), juce::jmin (rad, rr.getWidth() * 0.5f), juce::jmin (rad, rr.getHeight() * 0.5f),
                                   true, rr.getRight() >= ib.getRight() - 0.01f, true, rr.getRight() >= ib.getRight() - 0.01f);
            return p;
        };
        a.fill (clip (b.withRight (x1)), c, 0.16f);
        for (float k : { 0.3f, 0.5f, 0.7f })
        {
            const float yy = b.getY() + b.getHeight() * k;
            a.fill (clip ({ b.getX(), yy - 0.5f, x1 - b.getX(), 1.0f }), c, 0.16f);
        }
        a.lit (segment (b.getX() + 9.0f, b.getBottom() - 5.0f, x1 - 1.0f, b.getBottom() - 5.0f), 1.8f);
        a.lit (segment (x1 - 1.0f, b.getY() + 7.0f, x1 - 1.0f, b.getBottom() - 7.0f), 1.4f);
    }
    const float ty = b.getCentreY() + 5.5f;
    if (f > 0.0f) valueText (a, b.getX() + 15.0f, ty, value, unit, 15.0f, juce::Justification::left);
    else a.text ("Off", b.getX() + 15.0f, ty, font (15.0f), style::textFaint());
}

void caption (LineArt& a, float x, float baseline, const juce::String& t, juce::Colour ink, float size, juce::Justification j, float tracking)
{
    a.text (t.toUpperCase(), x, baseline, font (size, st::fonts::Weight::semibold, tracking), ink, j);
}

void valueText (LineArt& a, float x, float baseline, const juce::String& value, const juce::String& unit, float size, juce::Justification j)
{
    const auto vf = font (size, st::fonts::Weight::semibold), uf = font (size, st::fonts::Weight::medium);
    const float space = juce::GlyphArrangement::getStringWidth (vf, " ");
    const float wv = juce::GlyphArrangement::getStringWidth (vf, value);
    const float wu = unit.isEmpty() ? 0.0f : space + juce::GlyphArrangement::getStringWidth (uf, unit);
    const float total = wv + wu;
    const float left = j.testFlags (juce::Justification::horizontallyCentred) ? x - total * 0.5f : j.testFlags (juce::Justification::right) ? x - total : x;
    a.text (value, left, baseline, vf, style::text());
    if (unit.isNotEmpty()) a.text (unit, left + wv + space, baseline, uf, style::textFaint());
}

void fadingLine (LineArt& a, float x0, float x1, float y, float opacity)
{
    const auto c = style::rest (a.getColour());
    juce::ColourGradient g (c.withAlpha (0.0f), x0, y, c.withAlpha (0.0f), x1, y, false);
    g.addColour (0.25, c.withAlpha (opacity));
    g.addColour (0.75, c.withAlpha (opacity));
    juce::Path p;
    p.addRectangle (x0, y - 0.5f, x1 - x0, 1.0f);
    a.top (p, g);
}

void fadingLineDown (LineArt& a, float x, float y0, float y1, float opacity)
{
    const auto c = style::rest (a.getColour());
    juce::ColourGradient g (c.withAlpha (0.0f), x, y0, c.withAlpha (0.0f), x, y1, false);
    g.addColour (0.3, c.withAlpha (opacity));
    g.addColour (0.7, c.withAlpha (opacity));
    juce::Path p;
    p.addRectangle (x - 0.5f, y0, 1.0f, y1 - y0);
    a.top (p, g);
}

void field (LineArt& a, juce::Rectangle<float> box, const Field& inside, const std::vector<Feature>& feats, int count, float o0, float o1, float step)
{
    ContourOptions o;
    o.count = count;
    o.step = step;
    o.exponent = 1.1f;
    const auto lines = contours (box, inside, [&feats] (float x, float y) { return featureDistance (feats, x, y, 14.0f); }, o);
    for (auto& l : lines) a.line (l.path, o0 - o1 * l.level);
}

} // namespace stg::art
