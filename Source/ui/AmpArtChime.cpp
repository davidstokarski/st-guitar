#include "AmpArtKit.h"

/*  The Chime head's drawing: round corners, a window hung with cloth in a lattice of diamonds, and in its middle a bell. Its
    sound runs outwards through the cloth as rings and bends the lattice; bell and rings light up with the level. One input,
    six knobs with long pointers, a round lamp. */
namespace stg::art
{

namespace
{
    using P = juce::Point<float>;

    constexpr float bellHeight = 40.0f, clearRound = 34.0f;    // the lattice stays this far from the bell's middle

    P middleOf (juce::Rectangle<float> w) { return w.getCentre(); }

    /** The bell, seen from the front: crown, shoulders, the flare to its lip. */
    struct Bell
    {
        juce::Path body, lip, band, crown, clapper, shine;
        explicit Bell (P c)
        {
            const float t = c.y - bellHeight * 0.42f, b = c.y + bellHeight * 0.34f, w = bellHeight * 0.5f;
            body.startNewSubPath (c.x - w, b);
            body.cubicTo (c.x - w * 0.62f, b - 6.0f, c.x - w * 0.66f, t + 14.0f, c.x - w * 0.52f, t + 7.0f);
            body.cubicTo (c.x - w * 0.42f, t + 1.0f, c.x - w * 0.2f, t, c.x, t);
            body.cubicTo (c.x + w * 0.2f, t, c.x + w * 0.42f, t + 1.0f, c.x + w * 0.52f, t + 7.0f);
            body.cubicTo (c.x + w * 0.66f, t + 14.0f, c.x + w * 0.62f, b - 6.0f, c.x + w, b);
            body.quadraticTo (c.x, b + 6.5f, c.x - w, b);
            body.closeSubPath();
            lip.startNewSubPath (c.x - w * 0.86f, b - 2.6f);
            lip.quadraticTo (c.x, b + 3.2f, c.x + w * 0.86f, b - 2.6f);
            for (float d : { 9.5f, 12.0f })
            {
                band.startNewSubPath (c.x - w * 0.575f, t + d);
                band.quadraticTo (c.x, t + d + 3.6f, c.x + w * 0.575f, t + d);
            }
            crown.addPath (circle (c.x, t - 3.2f, 3.2f));
            clapper.addPath (circle (c.x, b + 6.2f, 2.7f));
            shine.startNewSubPath (c.x - w * 0.36f, t + 16.5f);
            shine.quadraticTo (c.x - w * 0.36f, b - 9.0f, c.x - w * 0.55f, b - 4.0f);
        }
    };
}

std::vector<AmpArt::Control> AmpArt::chimeLayout (const StackGeometry& s)
{
    std::vector<Control> panel;
    using K = Control::Kind;
    auto add = [&panel, &s] (K kind, const juce::String& id, float at, float radius, const juce::String& caption, float size = 0.0f)
    {
        Control c;
        c.kind = kind; c.paramId = id; c.centre = { s.along (at), s.ky + 1.5f }; c.radius = radius; c.caption = caption; c.size = size;
        panel.push_back (c);
    };
    add (K::jack, {}, 25.0f, 9.0f, "Input");                    // the only one there is: nothing to choose
    add (K::knob, ids::chimeNormal, 78.0f, 14.5f, "Normal", 8.6f);
    add (K::knob, ids::chimeBrilliant, 123.0f, 14.5f, "Brilliant", 8.6f);
    add (K::knob, ids::chimeLow, 173.0f, 14.5f, "Low", 8.6f);
    add (K::knob, ids::chimeHigh, 218.0f, 14.5f, "High", 8.6f);
    add (K::knob, ids::chimeCut, 263.0f, 14.5f, "Cut", 8.6f);
    add (K::knob, ids::chimeVolume, 313.0f, 14.5f, "Volume", 8.6f);
    add (K::lamp, {}, 360.0f, 9.0f, {});
    add (K::rocker, ids::ampStandby, 401.0f, 10.0f, "Standby");
    add (K::rocker, ids::ampPower, 437.0f, 10.0f, "Power");
    return panel;
}

void AmpArt::buildChimeHead()
{
    const float lw = line();
    const auto ink = style::ink (ampColour, 0.7f);
    buildBody();
    const HeadFront f (geo);

    // the window, a cord round it, and the plate
    head.fill (roundedBox (f.window, 7.0f), style::hardwareFace());
    head.line (roundedBox (f.window, 7.0f), 0.9f, lw);
    head.line (roundedBox (f.window.reduced (2.6f), 5.4f), 0.5f, lw);
    head.fill (roundedBox (f.plate, 5.0f), style::ampFace (amp.model).brighter (0.06f));
    head.line (roundedBox (f.plate, 5.0f), 0.9f, lw);
    head.line (roundedBox (f.plate.reduced (2.2f), 3.6f), 0.28f, lw);
    const auto c = middleOf (f.window);
    head.halo (circle (c.x, c.y, 30.0f), 0.22f, 30.0f, 26.0f);
    head.text ("CHIME", f.window.getX() + 13.0f, f.window.getY() + 14.6f, font (7.4f, st::fonts::Weight::semibold, 0.42f), ink);

    for (auto& k : panel)
    {
        const float x = k.centre.x, y = k.centre.y;
        if (k.kind == Control::Kind::knob)
        {
            knobScale (head, k.centre, k.size, lw);
            const float fy = y + 1.8f;
            head.fill (circle (x, fy, k.size), style::hardwareFace());
            head.line (arc (x, y - 0.4f, k.size, -80.0f, 80.0f), 0.45f, lw);
            head.line (circle (x, fy, k.size), 0.8f, lw);
            head.line (circle (x, fy, k.size * 0.84f), 0.26f, lw);
        }
        else if (k.kind == Control::Kind::jack) jackSocket (head, k.centre, lw);
        else if (k.kind == Control::Kind::lamp)
        {
            // a round glass in a ring, with ribs
            for (float r : { 7.4f, 5.6f }) head.line (circle (x, y, r), r > 6.0f ? 0.9f : 0.6f, lw);
            for (int i = -2; i <= 2; ++i)
            {
                const float dx = (float) i * 1.9f, h = std::sqrt (juce::jmax (0.0f, 5.6f * 5.6f - dx * dx));
                head.line (segment (x + dx, y - h, x + dx, y + h), 0.32f, lw);
            }
        }
    }
    plateCaptions (head, panel, ink);
    for (auto& a : lamps) a.clear();
    for (auto& k : panel)
        if (k.kind == Control::Kind::lamp) lampLight (lamps[0], k.centre, 14.0f, ampColour);
}

void AmpArt::buildChimeFlow()
{
    const auto w = HeadFront (geo).window;
    const auto c = middleOf (w);
    const float lw = line();
    const auto inside = w.reduced (4.2f);
    const juce::Rectangle<float> name (w.getX(), w.getY(), 66.0f, 20.0f);
    // not in the slivers above and below the bell, where only stubs would be left
    auto shown = [=] (P q) { return inside.contains (q) && ! name.contains (q) && q.getDistanceFrom (c) > clearRound && std::abs (q.x - c.x) > 0.62f * clearRound; };
    // the bell's sound pushes the cloth's threads out and in
    auto bent = [c] (P q)
    {
        const auto d = q - c;
        const float r = juce::jmax (1.0f, d.getDistanceFromOrigin());
        return q + d * (2.1f * std::sin (r / 6.2f) * std::exp (-r / 95.0f) / r);
    };

    // the lattice: threads both ways, every third pair a little stronger
    constexpr float across = 11.0f, slope = 0.72f;
    const float tall = w.getHeight(), lean = tall * slope;
    const int count = (int) std::ceil ((w.getWidth() + lean) / across);
    for (int side = 0; side < 2; ++side)
        for (int i = 0; i <= count; ++i)
        {
            const float x0 = side == 0 ? w.getX() - lean + (float) i * across : w.getX() + (float) i * across, dx = side == 0 ? lean : -lean;
            const float o = i % 3 == 0 ? 0.40f : 0.22f;
            for (float beside : { 0.0f, 1.7f })
            {
                const auto p = keptLine (90, [&] (float t) { return bent ({ x0 + beside + dx * t, w.getY() + tall * t }); }, shown);
                if (! p.isEmpty()) flow.line (p, beside > 0.0f ? o * 0.6f : o, lw);
            }
        }
    // the rings
    for (int i = 0; i < 4; ++i)
    {
        const float r = clearRound - 1.5f + (float) (i * i) * 2.2f + (float) i * 7.0f;
        const auto ring = keptLine (240, [&] (float t) { return polar (c.x, c.y, r, 360.0f * t); }, [inside] (P q) { return inside.contains (q); });
        flow.line (ring, 0.55f - 0.12f * (float) i, lw);
        tube.halo (ring, 0.62f - 0.13f * (float) i, line (1.4f), 0.8f);
    }
    const Bell bell (c);
    flow.fill (bell.body, style::ampFace (amp.model));
    flow.line (bell.body, 0.95f, lw);
    flow.line (bell.lip, 0.5f, lw);
    flow.line (bell.band, 0.45f, lw);
    flow.line (bell.crown, 0.8f, lw);
    flow.line (bell.clapper, 0.8f, lw);
    flow.line (bell.shine, 0.4f, lw);
    tube.halo (bell.body, 0.8f, line (1.6f), 0.6f);
    tube.halo (bell.body, 0.36f, line (6.0f), 8.0f);
    tube.halo (bell.clapper, 0.8f, line (1.6f), 0.6f);

    // the bell's sound runs outwards through cloth and rings, and dies away; the bell itself is still
    drift.setMotion ({ [w, c] (P q) { return offEdges (w, q, 14.0f, 12.0f) * ease (clearRound - 1.0f, clearRound + 12.0f, q.getDistanceFrom (c)); },
                       { { 4.4, [c] (P q)
                                {
                                    const auto d = q - c;
                                    const float r = juce::jmax (1.0f, d.getDistanceFromOrigin());
                                    return d * (2.2f * std::exp (-r / 190.0f) / r);
                                },
                                [c] (P q) { return q.getDistanceFrom (c) / 58.0f; } } } });
}

void AmpArt::chimePointer (LineArt& a, const Control& c, float value) const
{
    // a long pointer, broad behind, that reaches past the knob's edge
    const float x = c.centre.x, fy = c.centre.y + 1.8f, r = c.size, an = knobAngle (value);
    const auto tip = polar (x, fy, r + 1.6f, an), l = polar (x, fy, r * 0.5f, an - 62.0f), t = polar (x, fy, r * 0.5f, an + 62.0f),
               bl = polar (x, fy, r * 0.92f, an - 158.0f), br = polar (x, fy, r * 0.92f, an + 158.0f), back = polar (x, fy, r * 1.08f, an + 180.0f);
    juce::Path p;
    p.startNewSubPath (tip);
    p.quadraticTo (t, br);
    p.quadraticTo (back, bl);
    p.quadraticTo (l, tip);
    p.closeSubPath();
    a.fill (p, style::ampFace (amp.model));
    a.line (p, 0.95f, line());
    a.line (between (polar (x, fy, r * 0.15f, an), polar (x, fy, r * 1.1f, an)), 0.75f, line());
}

} // namespace stg::art
