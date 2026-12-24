#include "AmpArtKit.h"

/*  The Glass head's drawing: a window of cut glass, its facets thin lines that catch the light here and there, over a dark plate
    with a row of eight knobs on skirts, a Bright switch and a cut jewel for a lamp. The light in the glass grows with the
    level. */
namespace stg::art
{

namespace
{
    using P = juce::Point<float>;

    /** The same "random" number (0..1) for the same corner, every time. */
    float chance (int a, int b, int c) noexcept
    {
        const float v = std::sin ((float) a * 127.1f + (float) b * 311.7f + (float) c * 74.7f) * 43758.547f;
        return v - std::floor (v);
    }

    constexpr int columns = 19, rows = 4;
    /** The facets' corners: a grid pushed about, its border staying where it is. */
    P corner (juce::Rectangle<float> w, int i, int j) noexcept
    {
        const float dx = w.getWidth() / (float) columns, dy = w.getHeight() / (float) rows;
        const float shift = j % 2 != 0 ? 0.5f : 0.0f;
        P p (w.getX() + ((float) i + shift) * dx, w.getY() + (float) j * dy);
        if (j > 0 && j < rows) p += P ((chance (i, j, 1) - 0.5f) * dx * 0.9f, (chance (i, j, 2) - 0.5f) * dy * 0.85f);
        return p;
    }

    /** A spark: four long points and four short ones. */
    juce::Path spark (P c, float r)
    {
        juce::Path p;
        for (int i = 0; i < 8; ++i)
        {
            const float len = i % 4 == 0 ? r : i % 2 == 0 ? r * 0.7f : r * 0.14f;
            const auto q = polar (c.x, c.y, len, 45.0f * (float) i);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }
}

std::vector<AmpArt::Control> AmpArt::glassLayout (const StackGeometry& s)
{
    std::vector<Control> panel;
    using K = Control::Kind;
    auto add = [&panel, &s] (K kind, const juce::String& id, float at, float radius, const juce::String& caption, float size = 0.0f)
    {
        Control c;
        c.kind = kind; c.paramId = id; c.centre = { s.along (at), s.ky + 1.5f }; c.radius = radius; c.caption = caption; c.size = size;
        panel.push_back (c);
    };
    add (K::jack, {}, 20.0f, 9.0f, "Input");                    // the only one there is: nothing to choose
    add (K::toggle, ids::glassBright, 48.0f, 11.0f, "Bright");
    const std::tuple<juce::String, float, const char*> knobs[] {
        { ids::glassGain, 80.0f, "Gain" }, { ids::glassLow, 115.0f, "Low" }, { ids::glassMid, 150.0f, "Mid" }, { ids::glassHigh, 185.0f, "High" },
        { ids::glassReverb, 226.0f, "Reverb" }, { ids::glassSpeed, 267.0f, "Speed" }, { ids::glassDepth, 302.0f, "Depth" }, { ids::glassVolume, 343.0f, "Volume" } };
    for (auto& [id, at, name] : knobs) add (K::knob, id, at, 13.4f, name, 7.6f);
    add (K::lamp, {}, 379.0f, 9.0f, {});
    add (K::rocker, ids::ampStandby, 411.0f, 10.0f, "Standby");
    add (K::rocker, ids::ampPower, 443.0f, 10.0f, "Power");
    return panel;
}

void AmpArt::buildGlassHead()
{
    const float lw = line();
    const auto ink = style::ink (ampColour, 0.7f);
    buildBody();
    const HeadFront f (geo);

    // the window in a bright frame, and the plate: brushed lengthways
    head.fill (roundedBox (f.window, 4.0f), style::hardwareFace());
    head.line (roundedBox (f.window, 4.0f), 0.95f, lw);
    head.line (roundedBox (f.window.reduced (3.0f), 2.4f), 0.55f, lw);
    head.fill (roundedBox (f.plate, 3.0f), style::ampFace (amp.model).brighter (0.05f));
    head.line (roundedBox (f.plate, 3.0f), 0.9f, lw);
    for (int i = 1; i <= 2; ++i)
        for (float y : { f.plate.getY() + 1.6f * (float) i, f.plate.getBottom() - 1.6f * (float) i })
            head.line (segment (f.plate.getX() + 5.0f, y, f.plate.getRight() - 5.0f, y), 0.3f - 0.08f * (float) i, lw);
    head.halo (roundedBox (f.window.reduced (60.0f, 30.0f), 10.0f), 0.14f, 30.0f, 28.0f);
    head.text ("GLASS", f.window.getX() + 13.0f, f.window.getY() + 14.4f, font (7.4f, st::fonts::Weight::semibold, 0.42f), ink);

    for (auto& k : panel)
    {
        const float x = k.centre.x, y = k.centre.y;
        if (k.kind == Control::Kind::knob)
        {
            // a skirt with the marks on it, and a ribbed barrel standing on it
            knobScale (head, k.centre, k.size, lw);
            const float fy = y + 2.0f, r = k.size;
            head.fill (circle (x, fy, r), style::hardwareFace());
            head.line (arc (x, y - 0.2f, r, -80.0f, 80.0f), 0.45f, lw);
            head.line (circle (x, fy, r), 0.95f, lw);
            head.line (circle (x, fy, r * 0.62f), 0.7f, lw);
            for (int i = 0; i < 24; ++i)
            {
                const float an = 15.0f * (float) i;
                head.line (between (polar (x, fy, r * 0.62f, an), polar (x, fy, r * 0.74f, an)), 0.4f, lw);
            }
        }
        else if (k.kind == Control::Kind::jack) jackSocket (head, k.centre, lw);
        else if (k.kind == Control::Kind::lamp)
        {
            // a jewel: eight sides, its table, the facets between them
            juce::Path rim, table;
            for (int i = 0; i < 8; ++i)
            {
                const auto a = polar (x, y, 7.0f, 22.5f + 45.0f * (float) i), b = polar (x, y, 3.4f, 45.0f * (float) i);
                if (i == 0) { rim.startNewSubPath (a); table.startNewSubPath (b); } else { rim.lineTo (a); table.lineTo (b); }
                head.line (between (a, b), 0.36f, lw);
                head.line (between (a, polar (x, y, 3.4f, 45.0f * (float) (i + 1))), 0.36f, lw);
            }
            rim.closeSubPath();
            table.closeSubPath();
            head.line (rim, 0.9f, lw);
            head.line (table, 0.55f, lw);
        }
    }
    plateCaptions (head, panel, ink);
    for (auto& a : lamps) a.clear();
    for (auto& k : panel)
        if (k.kind == Control::Kind::lamp) lampLight (lamps[0], k.centre, 14.0f, ampColour);
}

void AmpArt::buildGlassFlow()
{
    const auto w = HeadFront (geo).window.reduced (3.0f);
    const float lw = line();
    const juce::Rectangle<float> name (w.getX(), w.getY(), 72.0f, 26.0f);
    const auto inside = w.reduced (0.6f);
    auto shown = [=] (P q) { return inside.contains (q) && ! name.contains (q); };
    auto edge = [&] (P a, P b, float o)
    {
        const auto p = keptLine (40, [a, b] (float t) { return a + (b - a) * t; }, shown);
        if (! p.isEmpty()) flow.line (p, o, lw);
    };
    for (int j = 0; j < rows; ++j)
        for (int i = -1; i <= columns; ++i)
        {
            // two facets to a cell; the odd rows sit half a step to the right
            const bool odd = j % 2 != 0;
            const P a = corner (w, i, j), b = corner (w, i + 1, j), c = corner (w, i, j + 1), d = corner (w, i + 1, j + 1);
            const std::array<std::array<P, 3>, 2> cut = odd ? std::array<std::array<P, 3>, 2> {{ { a, b, d }, { a, d, c } }} : std::array<std::array<P, 3>, 2> {{ { a, b, c }, { b, d, c } }};
            for (int k = 0; k < 2; ++k)
            {
                const auto& t = cut[(size_t) k];
                const float light = chance (i, j, 5 + k);
                if (k == 0 && j > 0) edge (t[0], t[1], 0.42f);
                edge (t[1], t[2], 0.24f + 0.3f * light);
                if (k == 1) edge (t[0], t[1], 0.3f);
                // some facets catch the light: lines across them, closer where it falls
                if (light > 0.56f)
                    for (int n = 1; n <= 7; ++n)
                    {
                        const float u = std::pow ((float) n / 8.0f, 1.5f);
                        edge (t[0] + (t[1] - t[0]) * u, t[0] + (t[2] - t[0]) * u, 0.30f - 0.028f * (float) n);
                    }
                if (light > 0.86f)
                {
                    juce::Path p;
                    p.startNewSubPath (t[0]); p.lineTo (t[1]); p.lineTo (t[2]); p.closeSubPath();
                    if (inside.contains (p.getBounds()) && ! name.intersects (p.getBounds())) tube.halo (p, 0.75f, line (1.3f), 0.5f);
                }
            }
        }
    // sparks on a few of the corners
    for (auto [i, j, r] : { std::tuple { 3, 2, 10.0f }, std::tuple { 7, 1, 7.0f }, std::tuple { 10, 3, 6.5f }, std::tuple { 12, 1, 12.0f }, std::tuple { 16, 2, 8.0f } })
    {
        const auto s = spark (corner (w, i, j), r);
        flow.fill (s, style::hardwareFace());
        flow.line (s, 0.9f, lw);
        tube.halo (s, 0.9f, line (1.6f), 0.6f);
        tube.halo (s, 0.4f, line (6.0f), 7.0f);
    }

    // the facets shift against each other, as if the light moved; in the frame the glass is held
    drift.setMotion ({ [w] (P q) { return offEdges (w, q, 18.0f, 16.0f); },
                       [] (P q, double t)
                       {
                           return P (0.8f * wave (q.x / 150.0f + q.y / 120.0f - Drift::turn (t, 14.0)), 0.8f * wave (q.x / 115.0f - q.y / 140.0f + Drift::turn (t, 11.0)));
                       } });
}

void AmpArt::glassPointer (LineArt& a, const Control& c, float value) const
{
    const float x = c.centre.x, fy = c.centre.y + 2.0f, r = c.size, an = knobAngle (value);
    a.line (between (polar (x, fy, r * 0.08f, an), polar (x, fy, r * 0.56f, an)), 0.75f, line());
    a.line (between (polar (x, fy, r * 0.76f, an), polar (x, fy, r * 0.98f, an)), 1.0f, line (1.6f));
}

} // namespace stg::art
