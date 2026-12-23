#include "Dock.h"

namespace stg
{

namespace
{
    constexpr float middle = 800.0f;                            // of the window, in the pictures' units
    constexpr float restScale = 0.56f, openScale = 1.0f, swell = 0.42f, reach = 1.7f;      // reach: in items
    constexpr float namesHeight = 48.0f;
    float mix (float a, float b, float t) noexcept { return a + (b - a) * t; }
    float smooth (float a, float b, float x) noexcept { const float t = juce::jlimit (0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
    juce::Font nameFont() { return art::font (14.5f); }
    juce::Font voiceFont() { return art::font (12.0f, st::fonts::Weight::medium); }
}

Dock::Dock()
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setBufferedToImage (true);                                  // still nearly all of the time: drawn again only when it moves
}

Dock::~Dock() = default;

HotSpot& Dock::add (DockPicture p, const juce::String& name, const juce::String& voice, juce::Colour colour, std::unique_ptr<HotSpot> spot)
{
    items.push_back ({ std::move (p), name, voice, colour, std::move (spot), false, {} });
    auto& s = *items.back().spot;
    s.setInterceptsMouseClicks (false, false);                  // the dock is what the pointer is on; it hands clicks over
    addAndMakeVisible (s);
    return s;
}

void Dock::setChosen (int i, bool chosen, const juce::String& mark)
{
    auto& it = items[(size_t) i];
    if (it.chosen == chosen && it.mark == mark) return;
    it.chosen = chosen;
    it.mark = mark;
    repaint();
}

float Dock::tallest() const noexcept
{
    float h = 0.0f;
    for (auto& i : items) h = juce::jmax (h, i.picture.size.y);
    return h;
}

void Dock::place (const juce::AffineTransform& toView)
{
    // room for the strip at its largest, and for a picture swelling out over its top
    const float h = tallest() * openScale * (1.0f + swell) + namesHeight + 16.0f;
    const auto area = juce::Rectangle<float> (middle - 480.0f, foot - h, 960.0f, h + 2.0f).transformedBy (toView).getSmallestIntegerContainer();
    toLocal = toView.translated ((float) -area.getX(), (float) -area.getY());
    setBounds (area);
    update();
}

Dock::Arrangement Dock::arrange() const
{
    Arrangement a;
    const float o = open.current, base = mix (restScale, openScale, o), gap = mix (20.0f, 26.0f, o);
    // the row as it is without the pointer
    std::vector<float> cell;
    float total = 0.0f;
    for (auto& i : items)
    {
        const float names = juce::jmax (juce::GlyphArrangement::getStringWidth (nameFont(), i.name), juce::GlyphArrangement::getStringWidth (voiceFont(), i.voice));
        cell.push_back (juce::jmax (i.picture.size.x * base, names * o) + gap);
        total += cell.back();
    }
    const float left = middle - 0.5f * total;
    const float at = juce::jlimit (left, left + total, pointer.transformedBy (toLocal.inverted()).x);
    // the pictures near the pointer swell; the row moves so that the point under the pointer stays where it is
    float x = left, grown = 0.0f, before = 0.0f;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const float centre = x + 0.5f * cell[i], d = std::abs (at - centre) / (reach * total / (float) items.size());
        const float bell = d < 1.0f ? 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * d) : 0.0f;
        Placed p;
        p.scale = base * (1.0f + swell * bell * near.current * o);
        p.width = cell[i] + items[i].picture.size.x * (p.scale - base);
        p.x = grown + 0.5f * p.width;
        if (at >= x) before = grown + p.width * juce::jmin (1.0f, (at - x) / cell[i]);
        x += cell[i];
        grown += p.width;
        a.items.push_back (p);
    }
    const float start = at - before;
    for (auto& p : a.items) p.x += start;
    const float height = mix (restHeight, tallest() * openScale + namesHeight + 14.0f, o), pad = mix (8.0f, 14.0f, o);
    a.strip = { start - pad, foot - height, grown + 2.0f * pad, height };
    a.ground = foot - mix (13.0f, namesHeight, o);
    return a;
}

void Dock::update()
{
    now = arrange();
    for (size_t i = 0; i < items.size(); ++i) items[i].spot->setBounds (getPictureBounds ((int) i).getSmallestIntegerContainer());
    repaint();
}

juce::Rectangle<float> Dock::getPictureBounds (int item) const
{
    const auto& p = now.items[(size_t) item];
    const auto s = items[(size_t) item].picture.size * p.scale;
    return juce::Rectangle<float> (p.x - 0.5f * s.x, now.ground - s.y, s.x, s.y).transformedBy (toLocal);
}

int Dock::itemAt (juce::Point<float> local) const
{
    const auto q = local.transformedBy (toLocal.inverted());
    for (size_t i = 0; i < now.items.size(); ++i)
    {
        const auto& p = now.items[i];
        if (std::abs (q.x - p.x) > 0.5f * p.width || q.y > now.strip.getBottom()) continue;
        if (q.y >= juce::jmin (now.strip.getY(), now.ground - items[i].picture.size.y * p.scale)) return (int) i;
    }
    return -1;
}

bool Dock::hitTest (int x, int y)
{
    const juce::Point<float> p ((float) x + 0.5f, (float) y + 0.5f);
    return getStrip().contains (p) || itemAt (p) >= 0;
}

//==============================================================================
void Dock::mouseEnter (const juce::MouseEvent& e) { mouseMove (e); }
void Dock::mouseMove (const juce::MouseEvent& e)
{
    inside = true;
    pointer = e.getEventRelativeTo (this).position;
    if (open.current > 0.0f) update();
}
void Dock::mouseExit (const juce::MouseEvent&) { inside = false; away = 0.0; }

void Dock::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = itemAt (e.position); i >= 0)
    {
        auto& s = getSpot (i);
        s.mouseDown (e.getEventRelativeTo (&s));
    }
}

juce::String Dock::getTooltip()
{
    const int i = inside ? itemAt (pointer) : -1;
    return i >= 0 ? getSpot (i).getTooltip() : juce::String();
}

void Dock::tick (double dt)
{
    if (! inside) away += dt;
    const bool wanted = inside || away < 0.18;
    open.setTarget (wanted ? 1.0f : 0.0f);
    near.setTarget (inside ? 1.0f : 0.0f);
    const float o = open.current, n = near.current;
    open.tick (dt, 15.0f);
    near.tick (dt, 15.0f);
    if (! juce::exactlyEqual (o, open.current) || ! juce::exactlyEqual (n, near.current)) update();
}

//==============================================================================
void Dock::paint (juce::Graphics& g)
{
    const float o = open.current, unit = art::kMockupUnit;
    const auto strip = getStrip();
    const float radius = mix (15.0f, 20.0f, o) * unit;
    // the strip, darker the more it covers what is behind it
    g.setColour (style::hardwareFace().withAlpha (mix (0.72f, 0.95f, o)));
    g.fillRoundedRectangle (strip, radius);
    g.setColour (style::lines().withAlpha (mix (0.22f, 0.42f, o)));
    g.drawRoundedRectangle (strip.reduced (0.5f), radius, 1.0f);

    const int hot = near.current > 0.01f ? itemAt (pointer) : -1;
    const float names = smooth (0.45f, 1.0f, o);
    for (size_t i = 0; i < items.size(); ++i)
    {
        const auto& it = items[i];
        const auto& p = now.items[i];
        const bool under = (int) i == hot;
        const auto t = juce::AffineTransform::scale (p.scale).translated (p.x, now.ground).followedBy (toLocal);
        const auto body = getPictureBounds ((int) i);
        if (it.chosen)
        {
            // its glow
            const auto c = body.getCentre();
            const float r = 0.5f * body.getWidth() + 26.0f * unit * p.scale;
            juce::ColourGradient glow (it.colour.withAlpha (0.34f), c.x, c.y, it.colour.withAlpha (0.0f), c.x + r, c.y, true);
            glow.addColour (0.6, it.colour.withAlpha (0.13f));
            juce::Graphics::ScopedSaveState state (g);
            juce::Path clip;
            clip.addRoundedRectangle (strip.getUnion (body.expanded (2.0f)), radius);
            g.reduceClipRegion (clip);
            g.setGradientFill (glow);
            g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c));
        }
        g.setColour (it.picture.face);
        g.fillPath (it.picture.outline, t);
        const auto ink = it.chosen ? style::hot (it.colour, 0.2f) : under ? it.colour : style::rest (it.colour).interpolatedWith (it.colour, 0.6f);
        const float strength = it.chosen || under ? 1.0f : 0.72f, w = mix (0.8f, 1.0f, juce::jmin (1.0f, p.scale));
        for (auto& l : it.picture.lines)
        {
            g.setColour (ink.withAlpha (juce::jmin (1.0f, l.opacity * strength)));
            g.strokePath (l.path, juce::PathStrokeType (l.width * w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), t);
        }
        const juce::Point<float> under0 = juce::Point<float> (p.x, foot).transformedBy (toLocal);
        if (names > 0.0f)
        {
            const float size = unit;
            juce::Graphics::ScopedSaveState state (g);
            g.addTransform (juce::AffineTransform::scale (size).translated (under0.x, under0.y));
            g.setColour ((it.chosen || under ? style::text() : style::textFooter()).withMultipliedAlpha (names));
            art::drawText (g, it.name, 0.0f, -26.0f, nameFont(), juce::Justification::horizontallyCentred);
            g.setColour ((it.chosen || under ? style::textDim() : style::textFaint()).withMultipliedAlpha (names));
            art::drawText (g, it.voice, 0.0f, -11.0f, voiceFont(), juce::Justification::horizontallyCentred);
        }
        // the mark under what is chosen, which its name takes the place of; L and R move beside the picture
        if (it.chosen)
        {
            if (it.mark.isEmpty())
            {
                g.setColour (it.colour.withMultipliedAlpha (1.0f - names));
                g.fillEllipse (juce::Rectangle<float> (3.4f, 3.4f).withCentre (under0.translated (0.0f, -6.2f * unit)));
            }
            else
            {
                const auto c = body.getTopRight().translated (1.0f, 1.0f);
                const float d = mix (13.0f, 17.0f, o) * unit;
                const auto tag = juce::Rectangle<float> (d + (it.mark.length() > 1 ? 0.8f * d : 0.0f), d).withCentre (c);
                g.setColour (style::hardwareFace());
                g.fillRoundedRectangle (tag, 0.5f * d);
                g.setColour (it.colour);
                g.drawRoundedRectangle (tag, 0.5f * d, 1.0f);
                juce::Graphics::ScopedSaveState state (g);
                g.addTransform (juce::AffineTransform::scale (unit).translated (c.x, c.y));
                g.setColour (style::text());
                const float fs = mix (9.0f, 11.5f, o);
                art::drawText (g, it.mark, 0.0f, 0.36f * fs, art::font (fs), juce::Justification::horizontallyCentred);
            }
        }
    }
}

} // namespace stg
