#include "AmpArtKit.h"

/*  The Reaper head's drawing, in the same lines as Tight's: cut corners instead of round ones, a window hung with a cloak's
    folds, and across it a scythe, which the folds stop short of and which lights up with the level. One input, six knobs on
    their own plate (Drive and Volume larger), a cut stone for a lamp. */
namespace stg::art
{

namespace
{
    using P = juce::Point<float>;
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    juce::Path seg (P a, P b) { return segment (a.x, a.y, b.x, b.y); }

    juce::Path polygon (std::initializer_list<P> points)
    {
        juce::Path p;
        bool first = true;
        for (auto& q : points) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
        p.closeSubPath();
        return p;
    }

    /** A box with its corners cut off: `top` and `bottom` from the corners along each side. */
    juce::Path cutBox (juce::Rectangle<float> r, float top, float bottom)
    {
        const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom();
        return polygon ({ { x0 + top, y0 }, { x1 - top, y0 }, { x1, y0 + top }, { x1, y1 - bottom }, { x1 - bottom, y1 },
                          { x0 + bottom, y1 }, { x0, y1 - bottom }, { x0, y0 + top } });
    }
    /** Its signed distance (the same cut at every corner). */
    float sdCutBox (float x, float y, juce::Rectangle<float> r, float cut) noexcept
    {
        const auto c = r.getCentre();
        const float dx = std::abs (x - c.x), dy = std::abs (y - c.y), w = r.getWidth() * 0.5f, h = r.getHeight() * 0.5f;
        return juce::jmax (sdRoundRect (x, y, r, 0.0f), (dx + dy - (w + h - cut)) * 0.70710678f);
    }

    juce::Path facets (float x, float y, float r, int sides, float turn)
    {
        juce::Path p;
        for (int i = 0; i < sides; ++i)
        {
            const auto q = polar (x, y, r, turn + 360.0f * (float) i / (float) sides);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }

    /** The front's two parts: the window, and under it the plate with the controls. */
    struct Front
    {
        juce::Rectangle<float> window, plate;
        explicit Front (const StackGeometry& s)
        {
            const float split = s.ky - 21.0f;
            window = { s.fx0, s.gy0, s.fw, split - 3.5f - s.gy0 };
            plate = { s.fx0, split, s.fw, s.py1 + 3.5f - split };
        }
    };

    /** The scythe across the window: the blade's outline, its spine and edge apart, and the shaft it sits on. */
    struct Scythe
    {
        juce::Path blade, back, edge, shaft, bevel;
        explicit Scythe (juce::Rectangle<float> w)
        {
            const float x = w.getX(), y = w.getY(), W = w.getWidth(), H = w.getHeight();
            auto at = [&] (float u, float v) { return P (x + W * u, y + H * v); };
            const P tip = at (0.115f, 0.93f), heel = at (0.735f, 0.13f), foot = at (0.752f, 0.37f);
            back.startNewSubPath (tip);
            back.cubicTo (at (0.205f, 0.40f), at (0.42f, -0.02f), heel);
            edge.startNewSubPath (foot);
            edge.cubicTo (at (0.50f, 0.20f), at (0.28f, 0.52f), tip);
            blade = back;
            blade.lineTo (foot);
            blade.cubicTo (at (0.50f, 0.20f), at (0.28f, 0.52f), tip);
            blade.closeSubPath();
            // where the edge was ground: a line that stays near it
            bevel.startNewSubPath (at (0.728f, 0.285f));
            bevel.cubicTo (at (0.49f, 0.125f), at (0.27f, 0.44f), at (0.135f, 0.885f));
            // the shaft: a long, slightly bent pole that runs out of the window at the bottom
            const P a = at (0.722f, 0.045f), b = at (0.742f, 0.035f), c = at (0.838f, 1.0f), d = at (0.816f, 1.0f);
            shaft.startNewSubPath (a);
            shaft.quadraticTo (at (0.752f, 0.50f), d);
            shaft.lineTo (c);
            shaft.quadraticTo (at (0.774f, 0.48f), b);
            shaft.closeSubPath();
        }
        /** What the folds keep clear of. */
        std::vector<juce::Path> around (float gap) const
        {
            std::vector<juce::Path> shapes { blade, shaft };
            for (auto* p : { &blade, &shaft })
            {
                juce::Path wide;
                juce::PathStrokeType (2.0f * gap, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (wide, *p);
                shapes.push_back (std::move (wide));
            }
            return shapes;
        }
    };

    constexpr int foldCount = 104;
    /** The cloak: lines that hang from the window's top, gather into folds and swing a little further down. */
    std::vector<juce::Path> folds (juce::Rectangle<float> w, const std::vector<juce::Path>& clear)
    {
        std::vector<juce::Path> lines;
        constexpr int count = foldCount, steps = 96;
        for (int i = 0; i < count; ++i)
        {
            const float u = ((float) i + 0.5f) / (float) count;
            juce::Path p;
            bool drawing = false;
            for (int k = 0; k <= steps; ++k)
            {
                const float v = (float) k / (float) steps, fall = 0.25f + 0.75f * v;
                // gathered: closer together at the folds' edges; swinging: more towards the hem
                const float gather = 0.0125f * std::sin (twoPi * 7.0f * u + 0.6f * std::sin (twoPi * 1.5f * u)) * fall;
                const float swing = 0.011f * v * v * std::sin (twoPi * 1.3f * u + 2.4f * v + 0.7f);
                const P q (w.getX() + w.getWidth() * (u + gather + swing), w.getY() + 1.5f + (w.getHeight() - 3.0f) * v);
                const bool inside = q.x > w.getX() + 2.0f && q.x < w.getRight() - 2.0f 
                                 && std::none_of (clear.begin(), clear.end(), [q] (const juce::Path& c) { return c.contains (q); });
                if (inside) { if (drawing) p.lineTo (q); else p.startNewSubPath (q); }
                drawing = inside;
            }
            lines.push_back (std::move (p));
        }
        return lines;
    }
}

std::vector<AmpArt::Control> AmpArt::reaperLayout (const StackGeometry& s)
{
    std::vector<Control> panel;
    using K = Control::Kind;
    const float ky = s.ky + 1.5f;
    auto add = [&panel, &s, ky] (K kind, const juce::String& id, float at, float radius, const juce::String& caption, float size = 0.0f)
    {
        Control c;
        c.kind = kind; c.paramId = id; c.centre = { s.along (at), ky }; c.radius = radius; c.caption = caption; c.size = size;
        panel.push_back (c);
    };
    add (K::jack, {}, 25.0f, 9.0f, "Input");                    // the only one there is: nothing to choose
    add (K::knob, ids::reaperDrive, 75.0f, 16.0f, "Drive", 10.2f);
    add (K::knob, ids::reaperLow, 128.0f, 14.0f, "Low", 8.0f);
    add (K::knob, ids::reaperMid, 171.0f, 14.0f, "Mid", 8.0f);
    add (K::knob, ids::reaperHigh, 214.0f, 14.0f, "High", 8.0f);
    add (K::knob, ids::reaperPresence, 257.0f, 14.0f, "Presence", 8.0f);
    add (K::knob, ids::reaperVolume, 310.0f, 16.0f, "Volume", 10.2f);
    add (K::lamp, {}, 360.0f, 9.0f, {});
    add (K::rocker, ids::ampStandby, 401.0f, 10.0f, "Standby");
    add (K::rocker, ids::ampPower, 437.0f, 10.0f, "Power");
    return panel;
}

void AmpArt::buildReaperHead()
{
    const auto& s = geo;
    const float cx = s.cx, hx = s.hx, hy = s.hy, hw = s.hw, hh = s.hh, tH = StackGeometry::topHead, lw = line();
    const auto ink = style::ink (ampColour, 0.7f);
    const auto face = style::ampFace (amp.model);
    const juce::Rectangle<float> box (hx, hy, hw, hh);
    constexpr float corner = 15.0f;
    const auto front = cutBox (box, corner, corner);

    // the body: its top seen from above, with the same cut corners
    const float ins = tH * 0.55f, back = hy - tH;
    const auto top = polygon ({ { hx + corner, hy }, { hx + corner + ins, back }, { hx + hw - corner - ins, back }, { hx + hw - corner, hy } });
    auto outline = polygon ({ { hx, hy + corner }, { hx + corner * 0.55f, hy - tH * 0.12f }, { hx + corner + ins, back }, { hx + hw - corner - ins, back },
                              { hx + hw - corner * 0.55f, hy - tH * 0.12f }, { hx + hw, hy + corner }, { hx + hw, hy + hh - corner },
                              { hx + hw - corner, hy + hh }, { hx + corner, hy + hh }, { hx, hy + hh - corner } });
    head.fill (outline, face);
    head.halo (outline, 0.28f, line (5.0f), 8.0f);
    head.line (seg ({ hx + corner, hy }, { hx + corner + ins, back }), 0.8f, lw);
    head.line (seg ({ hx + hw - corner, hy }, { hx + hw - corner - ins, back }), 0.8f, lw);
    head.line (seg ({ hx + corner + ins, back }, { hx + hw - corner - ins, back }), 0.9f, lw);
    for (float side : { 1.0f, -1.0f })                      // the cut corners' own faces on the top
    {
        const float x0 = side > 0 ? hx : hx + hw;
        juce::Path p;
        p.startNewSubPath (x0, hy + corner);
        p.lineTo (x0 + side * corner * 0.55f, hy - tH * 0.12f);
        p.lineTo (x0 + side * (corner + ins), back);
        head.line (p, 0.6f, lw);
    }
    // ribs across the top, gathered to its middle
    for (int k = 1; k <= 4; ++k)
    {
        const float q = (float) k / 5.0f, y = hy - tH * q, in = corner + ins * q + 5.0f;
        for (float side : { 1.0f, -1.0f })
        {
            const float x0 = side > 0 ? hx : hx + hw;
            head.line (seg ({ x0 + side * in, y }, { cx - side * (hw * 0.175f + 6.0f * q), y }), 0.3f - 0.04f * (float) k, lw);
        }
    }
    // the handle: a straight bar on two bent feet
    {
        const float hl = hw * 0.145f, y = hy - tH * 0.40f, rise = 15.0f;
        for (float d : { 0.0f, 3.6f })
        {
            juce::Path p;
            p.startNewSubPath (cx - hl + d, y);
            p.lineTo (cx - hl + 13.0f + d * 0.6f, y - rise + d);
            p.lineTo (cx + hl - 13.0f - d * 0.6f, y - rise + d);
            p.lineTo (cx + hl - d, y);
            head.line (p, d > 0.0f ? 0.45f : 0.9f, lw);
        }
        for (float side : { -1.0f, 1.0f })
            head.line (polygon ({ { cx + side * (hl - 7.0f), y }, { cx + side * (hl + 9.0f), y }, { cx + side * (hl + 12.0f), y + 5.0f }, { cx + side * (hl - 8.0f), y + 5.0f } }), 0.8f, lw);
    }

    head.line (front, 0.95f, lw);
    head.line (cutBox (box.reduced (3.5f), corner - 1.5f, corner - 1.5f), 0.3f, lw);
    const Front f (s);
    const auto opening = f.window.getUnion (f.plate).expanded (2.0f);
    {
        ContourOptions co;
        co.count = 4;
        co.step = 1.2f;
        const auto in = box.reduced (5.0f);
        for (auto& l : contours (box, [in] (float x, float y) { return sdCutBox (x, y, in, corner - 2.0f); },
                                 [opening] (float x, float y) { return sdCutBox (x, y, opening, 8.0f); }, co))
            head.line (l.path, 0.3f - 0.12f * l.level, lw);
    }

    // the window, and the plate under it with a screw at each end
    const auto window = cutBox (f.window, 7.0f, 4.0f), plate = cutBox (f.plate, 4.0f, 7.0f);
    head.fill (window, style::hardwareFace());
    head.line (window, 0.9f, lw);
    head.fill (plate, face.brighter (0.06f));
    head.line (plate, 0.9f, lw);
    head.line (cutBox (f.plate.reduced (2.2f), 3.2f, 6.0f), 0.28f, lw);
    for (float x : { f.plate.getX() + 7.5f, f.plate.getRight() - 7.5f })
    {
        head.line (circle (x, f.plate.getY() + 7.0f, 1.7f), 0.55f, lw);
        head.line (seg ({ x - 1.1f, f.plate.getY() + 8.1f }, { x + 1.1f, f.plate.getY() + 5.9f }), 0.45f, lw);
    }
    for (float x : { hx + hw * 0.07f, hx + hw * 0.87f })
        head.line (polygon ({ { x, s.hb }, { x + hw * 0.06f, s.hb }, { x + hw * 0.06f - 3.0f, s.hb + 5.0f }, { x + 3.0f, s.hb + 5.0f } }), 0.6f, lw);
    head.halo (cutBox (f.window.reduced (46.0f, 26.0f), 10.0f, 10.0f), 0.15f, 30.0f, 28.0f);
    // its name, cut into the window's frame at the upper left
    head.text ("REAPER", f.window.getX() + 13.0f, f.window.getY() + 12.6f, font (7.4f, st::fonts::Weight::semibold, 0.42f), ink);

    // what of the controls never moves
    const float baseline = panel.front().centre.y + 20.6f;
    for (auto& c : panel)
    {
        const float x = c.centre.x, y = c.centre.y;
        switch (c.kind)
        {
            case Control::Kind::knob:
            {
                const float r = c.size, fy = y + 2.2f;
                head.line (arc (x, y, r + 3.6f, -135.0f, 135.0f), 0.34f, lw);
                for (int i = 0; i <= 10; ++i)
                {
                    const float an = knobAngle ((float) i / 10.0f);
                    if (i % 5 == 0) head.line (seg (polar (x, y, r + 2.6f, an), polar (x, y, r + 5.6f, an)), 0.7f, lw);
                    else head.line (seg (polar (x, y, r + 3.6f, an), polar (x, y, r + 4.8f, an)), 0.34f, lw);
                }
                // twelve sides, seen a little from above, and a flat cap
                const auto rim = facets (x, fy, r, 12, 15.0f);
                head.fill (rim, style::hardwareFace());
                for (int i = -3; i <= 2; ++i)
                {
                    const float an = 15.0f + 30.0f * (float) i;
                    head.line (seg (polar (x, fy, r, an), polar (x, y - 0.6f, r, an)), 0.5f, lw);
                    head.line (seg (polar (x, y - 0.6f, r, an), polar (x, y - 0.6f, r, an + (i < 2 ? 30.0f : 0.0f))), 0.45f, lw);
                }
                head.line (rim, 0.95f, lw);
                head.line (facets (x, fy, r * 0.74f, 12, 15.0f), 0.42f, lw);
                for (int i = 0; i < 12; ++i)
                {
                    const float an = 15.0f + 30.0f * (float) i;
                    head.line (seg (polar (x, fy, r * 0.74f, an), polar (x, fy, r, an)), 0.24f, lw);
                }
                break;
            }
            case Control::Kind::jack:
            {
                const float fy = y + 1.8f;
                head.line (hexagon (x, y, 7.0f), 0.6f, lw);
                head.line (circle (x, fy, 4.4f), 0.85f, lw);
                head.line (circle (x, fy, 2.6f), 0.5f, lw);
                head.line (circle (x, fy, 1.2f), 0.3f, lw);
                break;
            }
            case Control::Kind::lamp:
            {
                // a stone cut to a point
                const float ly = y + 0.6f, a = 6.4f, b = 8.6f;
                const auto stone = [x, ly] (float w, float h) { return polygon ({ { x, ly - h }, { x + w, ly }, { x, ly + h }, { x - w, ly } }); };
                head.fill (stone (a, b), style::hardwareFace());
                head.line (stone (a, b), 0.9f, lw);
                head.line (stone (a * 0.52f, b * 0.52f), 0.5f, lw);
                for (auto [ux, uy] : { std::pair { 0.0f, -1.0f }, std::pair { 1.0f, 0.0f }, std::pair { 0.0f, 1.0f }, std::pair { -1.0f, 0.0f } })
                    head.line (seg ({ x + ux * a * 0.52f, ly + uy * b * 0.52f }, { x + ux * a, ly + uy * b }), 0.4f, lw);
                break;
            }
            case Control::Kind::toggle:
            case Control::Kind::rocker: break;
        }
        if (c.caption.isNotEmpty())
            head.text (c.caption.toUpperCase(), x, c.kind == Control::Kind::jack ? y - 10.0f : baseline,        // the cable hangs under a jack
                       font (4.7f, st::fonts::Weight::medium, 0.12f), ink, juce::Justification::horizontallyCentred);
    }

    // the stone's light
    for (auto& a : lamps) a.clear();
    for (auto& c : panel)
    {
        if (c.kind != Control::Kind::lamp) continue;
        auto& a = lamps[0];
        a.setColour (ampColour);
        const float x = c.centre.x, y = c.centre.y + 0.6f;
        const auto bright = style::hot (ampColour, 0.25f);
        juce::ColourGradient light (bright.withAlpha (0.85f), x, y, bright.withAlpha (0.0f), x + 14.0f, y, true);
        light.addColour (0.35, bright.withAlpha (0.32f));
        a.top (circle (x, y, 14.0f), light);
    }
}

void AmpArt::buildReaperFlow()
{
    const auto w = Front (geo).window;
    const Scythe scythe (w);
    const float lw = line();

    // the folds stop short of the blade, and of the name
    auto clear = scythe.around (2.6f);
    juce::Path name;
    name.addRectangle (w.getX() + 9.0f, w.getY(), 58.0f, 16.5f);
    clear.push_back (name);
    int i = 0;
    for (auto& p : folds (w, clear))
    {
        if (! p.isEmpty()) flow.line (p, 0.17f + 0.13f * (0.5f + 0.5f * std::sin (twoPi * 7.0f * ((float) i + 0.5f) / (float) foldCount)), lw);
        ++i;
    }
    // the scythe
    flow.fill (scythe.shaft, style::hardwareFace());
    flow.line (scythe.shaft, 0.55f, lw);
    flow.fill (scythe.blade, style::ampFace (amp.model));
    flow.line (scythe.blade, 0.95f, lw);
    flow.line (scythe.bevel, 0.42f, lw);
    // the collar that holds the blade on the shaft
    for (float v : { 0.44f, 0.475f, 0.51f })
    {
        const float x = w.getX() + w.getWidth() * (0.7525f + 0.10f * (v - 0.44f)), y = w.getY() + w.getHeight() * v;
        flow.line (seg ({ x - 0.8f, y + 1.4f }, { x + 9.2f, y - 1.4f }), 0.55f, lw);
    }
    // and its light: the edge more than the back
    tube.halo (scythe.edge, 0.95f, line (1.5f), 0.4f);
    tube.halo (scythe.blade, 0.42f, line (3.0f), 5.0f);
    juce::Path inside (scythe.blade);
    tube.halo (inside, 0.20f, line (9.0f), 11.0f);

    // the cloak sways from its upper edge, the scythe hangs still in it
    drift.setMotion ({ [w, still = std::vector<juce::Path> { scythe.blade, scythe.shaft, name }] (P q)
                       {
                           const float v = juce::jlimit (0.0f, 1.0f, (q.y - w.getY()) / w.getHeight());
                           return P (offEdges (w, q, 16.0f, 1.0f).x * (0.12f + 0.88f * std::pow (v, 1.3f)) * ease (1.0f, 22.0f, distanceTo (still, q)), 0.0f);
                       },
                       [w] (P q, double t)
                       {
                           const float u = (q.x - w.getX()) / w.getWidth(), v = (q.y - w.getY()) / w.getHeight();
                           return P (1.7f * wave (1.3f * u - 0.22f * v - Drift::turn (t, 9.0)) + 0.7f * wave (3.1f * u + 0.3f * v + Drift::turn (t, 6.5)), 0.0f);
                       } });
}

void AmpArt::reaperPointer (LineArt& a, const Control& c, float value) const
{
    // a blade: broad at the middle, sharp at the edge
    const float fy = c.centre.y + 2.2f, r = c.size, an = knobAngle (value);
    const auto tip = polar (c.centre.x, fy, r * 0.93f, an), l = polar (c.centre.x, fy, r * 0.30f, an - 38.0f), t = polar (c.centre.x, fy, r * 0.30f, an + 38.0f),
               tail = polar (c.centre.x, fy, r * 0.34f, an + 180.0f);
    a.fill (polygon ({ tip, t, tail, l }), style::ampFace (amp.model));
    a.line (polygon ({ tip, t, tail, l }), 0.95f, line());
    a.line (seg (tip, tail), 0.4f, line());
}

void AmpArt::reaperRocker (LineArt& a, const Control& c, bool on) const
{
    // a lever between two stops on a plate with cut corners
    const float x = c.centre.x, y = c.centre.y - 0.5f, lw = line();
    a.line (cutBox ({ x - 6.0f, y - 9.0f, 12.0f, 18.0f }, 3.0f, 3.0f), 0.85f, lw);
    a.line (cutBox ({ x - 2.6f, y - 6.4f, 5.2f, 12.8f }, 1.4f, 1.4f), 0.4f, lw);
    const float d = on ? -1.0f : 1.0f;
    const auto lever = polygon ({ { x - 1.7f, y }, { x - 2.7f, y + d * 6.0f }, { x, y + d * 8.4f }, { x + 2.7f, y + d * 6.0f }, { x + 1.7f, y } });
    a.fill (lever, style::hardwareFace());
    a.line (lever, 0.95f, lw);
    a.line (seg ({ x, y + d * 1.0f }, { x, y + d * 7.0f }), 0.35f, lw);
}

} // namespace stg::art
