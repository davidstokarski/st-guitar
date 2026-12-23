#include "Dock.h"

namespace stg
{

namespace
{
    constexpr float middle = 800.0f;                            // of the window, in the pictures' units
    constexpr float restScale = 0.56f, openScale = 1.16f;
    constexpr float namesHeight = 48.0f, margin = 14.0f;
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
    lit.emplace_back();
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

float Dock::getOpen() const noexcept { return phase * phase * (3.0f - 2.0f * phase); }

void Dock::place (const juce::AffineTransform& toView)
{
    // room for the open strip and its margin; below, the margin goes to the view's foot
    const auto area = arrange (1.0f).strip.expanded (margin).transformedBy (toView).getSmallestIntegerContainer();
    toLocal = toView.translated ((float) -area.getX(), (float) -area.getY());
    setBounds (area);
    update();
}

Dock::Arrangement Dock::arrange (float o) const
{
    Arrangement a;
    const float gap = mix (20.0f, 28.0f, o), pad = mix (8.0f, 12.0f, o);
    a.scale = mix (restScale, openScale, o);
    float total = 0.0f;
    for (auto& i : items)
    {
        const float names = juce::jmax (juce::GlyphArrangement::getStringWidth (nameFont(), i.name), juce::GlyphArrangement::getStringWidth (voiceFont(), i.voice));
        const float width = mix (i.picture.size.x * restScale, juce::jmax (i.picture.size.x * openScale, names), o) + gap;
        a.items.push_back ({ total + 0.5f * width, width });
        total += width;
    }
    for (auto& p : a.items) p.x += middle - 0.5f * total;
    const float height = mix (restHeight, tallest() * openScale + namesHeight + 14.0f, o);
    a.strip = { middle - 0.5f * total - pad, foot - height, total + 2.0f * pad, height };
    a.ground = foot - mix (13.0f, namesHeight, o);
    return a;
}

void Dock::update()
{
    now = arrange (getOpen());
    for (size_t i = 0; i < items.size(); ++i) items[i].spot->setBounds (getPictureBounds ((int) i).getSmallestIntegerContainer());
    repaint();
}

juce::Rectangle<float> Dock::getPictureBounds (int item) const
{
    const auto& p = now.items[(size_t) item];
    const auto s = items[(size_t) item].picture.size * now.scale;
    return juce::Rectangle<float> (p.x - 0.5f * s.x, now.ground - s.y, s.x, s.y).transformedBy (toLocal);
}

int Dock::itemAt (juce::Point<float> local) const
{
    const auto q = local.transformedBy (toLocal.inverted());
    if (! now.strip.contains (q)) return -1;
    for (size_t i = 0; i < now.items.size(); ++i)
        if (std::abs (q.x - now.items[i].x) <= 0.5f * now.items[i].width) return (int) i;
    return -1;
}

/** What counts as being on it: the strip, a margin round it once it is open, and always the few pixels under it. */
juce::Rectangle<float> Dock::zone() const
{
    const float m = margin * getOpen();
    return now.strip.expanded (m, 0.0f).withTop (now.strip.getY() - m).withBottom (now.strip.getBottom() + margin).transformedBy (toLocal);
}

bool Dock::hitTest (int x, int y) { return zone().contains ((float) x + 0.5f, (float) y + 0.5f); }

/** While it opens the pictures move under a pointer that keeps still: a quick click is for the one it came in on. */
int Dock::itemToPick (juce::Point<float> p) const
{
    return phase < 1.0f && aimedAt >= 0 && p.getDistanceFrom (entered) < 5.0f ? aimedAt : itemAt (p);
}

//==============================================================================
void Dock::mouseEnter (const juce::MouseEvent& e)
{
    pointer = e.getEventRelativeTo (this).position;
    if (inside) return;
    inside = true;
    since = still = 0.0;
    entered = pointer;
    aimedAt = phase <= 0.0f ? itemAt (pointer) : -1;
}

void Dock::mouseMove (const juce::MouseEvent& e)
{
    if (! inside) mouseEnter (e);
    const auto p = e.getEventRelativeTo (this).position;
    if (p.getDistanceFrom (pointer) > 1.0f) still = 0.0;
    pointer = p;
}

void Dock::mouseExit (const juce::MouseEvent&) { inside = false; since = 0.0; }

void Dock::mouseDown (const juce::MouseEvent& e)
{
    still = 0.0;
    if (const int i = itemToPick (e.position); i >= 0)
    {
        auto& s = getSpot (i);
        s.mouseDown (e.getEventRelativeTo (&s));
    }
}

/** Only for a pointer that rests: the names are there to read, and a tip would cover the pictures beside it. */
juce::String Dock::getTooltip()
{
    const int i = inside && still > 0.8 ? itemAt (pointer) : -1;
    return i >= 0 ? getSpot (i).getTooltip() : juce::String();
}

void Dock::close()
{
    wanted = inside = false;
    for (auto& l : lit) l.snap (0.0f);
    if (phase > 0.0f) { phase = 0.0f; update(); }
}

void Dock::tick (double dt)
{
    since += dt;
    still += dt;
    if (inside) wanted = wanted || since >= intent;
    else if (isCurrentlyBlockedByAnotherModalComponent()) since = 0.0;      // in the menu of one of its cabs
    else wanted = wanted && since < linger;

    const float was = phase;
    phase = juce::jlimit (0.0f, 1.0f, phase + (float) (wanted ? dt / opening : -dt / closing));
    const int under = inside && phase > 0.0f ? itemToPick (pointer) : -1;
    bool changed = false;
    for (size_t i = 0; i < lit.size(); ++i)
    {
        const float l = lit[i].current;
        lit[i].setTarget ((int) i == under ? 1.0f : 0.0f);
        lit[i].tick (dt, 18.0f);
        changed = changed || ! juce::exactlyEqual (l, lit[i].current);
    }
    if (! juce::exactlyEqual (was, phase)) update();
    else if (changed) repaint();
}

//==============================================================================
void Dock::paint (juce::Graphics& g)
{
    const float o = getOpen(), unit = art::kMockupUnit;
    const auto strip = getStrip();
    const float radius = mix (15.0f, 20.0f, o) * unit;
    // the strip, darker the more it covers what is behind it
    g.setColour (style::hardwareFace().withAlpha (mix (0.72f, 0.95f, o)));
    g.fillRoundedRectangle (strip, radius);
    g.setColour (style::lines().withAlpha (mix (0.22f, 0.42f, o)));
    g.drawRoundedRectangle (strip.reduced (0.5f), radius, 1.0f);

    const float names = smooth (0.45f, 1.0f, o);
    for (size_t i = 0; i < items.size(); ++i)
    {
        const auto& it = items[i];
        const auto& p = now.items[i];
        const float on = it.chosen ? 1.0f : lit[i].current;      // lit: chosen, or under the pointer
        const auto t = juce::AffineTransform::scale (now.scale).translated (p.x, now.ground).followedBy (toLocal);
        const auto body = getPictureBounds ((int) i);
        if (it.chosen)
        {
            // its glow
            const auto c = body.getCentre();
            const float r = 0.5f * body.getWidth() + 26.0f * unit * now.scale;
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
        const auto ink = it.chosen ? style::hot (it.colour, 0.2f) : style::rest (it.colour).interpolatedWith (it.colour, mix (0.6f, 1.0f, on));
        const float strength = mix (0.72f, 1.0f, on), w = mix (0.8f, 1.0f, juce::jmin (1.0f, now.scale));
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
            g.setColour (style::textFooter().interpolatedWith (style::text(), on).withMultipliedAlpha (names));
            art::drawText (g, it.name, 0.0f, -26.0f, nameFont(), juce::Justification::horizontallyCentred);
            g.setColour (style::textFaint().interpolatedWith (style::textDim(), on).withMultipliedAlpha (names));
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
