#include "AmpArtKit.h"

/*  The Storm head's drawing: a bank of clouds along the top of the window, rain slanting out of it, and three strokes of lightning
    down to the plate; on the plate six knobs with a whirl on their caps, two inputs, and a bolt in the lamp. The lightning grows
    with the level. */
namespace stg::art
{

namespace
{
    using P = juce::Point<float>;

    /** The same "random" number (0..1) for the same place, every time. */
    float chance (int a, int b) noexcept
    {
        const float v = std::sin ((float) a * 127.1f + (float) b * 311.7f) * 43758.547f;
        return v - std::floor (v);
    }

    /** The clouds: billows side by side across the window, each a circle whose lower half shows. */
    struct Clouds
    {
        struct Billow { P c; float r; };
        std::vector<Billow> all;
        explicit Clouds (juce::Rectangle<float> w)
        {
            constexpr int count = 17;
            for (int i = 0; i < count; ++i)
            {
                const float x = w.getX() + w.getWidth() * ((float) i + 0.5f + 0.5f * (chance (i, 1) - 0.5f)) / (float) count;
                all.push_back ({ { x, w.getY() + w.getHeight() * (0.02f + 0.10f * chance (i, 2)) }, w.getHeight() * (0.22f + 0.17f * chance (i, 3)) });
            }
        }
        /** Their lower edge; `size` below 1 gives a line further in. */
        float edge (float x, float size = 1.0f) const noexcept
        {
            float y = -1.0e6f;
            for (auto& b : all)
                if (const float dx = x - b.c.x, r = b.r * size; std::abs (dx) < r) y = juce::jmax (y, b.c.y + std::sqrt (r * r - dx * dx));
            return y;
        }
    };

    /** A stroke of lightning from one point to another. */
    std::vector<P> bolt (P a, P b, int steps, float spread, int seed)
    {
        std::vector<P> v { a };
        for (int i = 1; i < steps; ++i)
        {
            const float t = (float) i / (float) steps;
            v.push_back (a + (b - a) * t + P ((i % 2 == 0 ? -1.0f : 1.0f) * spread * (0.45f + 0.55f * chance (seed, i)), (chance (seed, i + 20) - 0.5f) * 5.0f));
        }
        v.push_back (b);
        return v;
    }
    juce::Path along (const std::vector<P>& v)
    {
        juce::Path p;
        p.startNewSubPath (v.front());
        for (size_t i = 1; i < v.size(); ++i) p.lineTo (v[i]);
        return p;
    }
    constexpr float strikes[] { 0.235f, 0.545f, 0.81f };      // where they come down, across the window
}

std::vector<AmpArt::Control> AmpArt::britLayout (const StackGeometry& s)
{
    std::vector<Control> panel;
    using K = Control::Kind;
    auto add = [&panel, &s] (K kind, const juce::String& id, float at, float radius, const juce::String& caption, float size = 0.0f, float value = 0.0f)
    {
        Control c;
        c.kind = kind; c.paramId = id; c.centre = { s.along (at), s.ky + 1.5f }; c.radius = radius; c.caption = caption; c.size = size; c.value = value;
        panel.push_back (c);
    };
    add (K::jack, ids::britInput, 20.0f, 9.0f, "High", 0.0f, 0.0f);
    add (K::jack, ids::britInput, 46.0f, 9.0f, "Low", 0.0f, 1.0f);
    const std::tuple<juce::String, float, const char*> knobs[] {
        { ids::britGain, 86.0f, "Gain" }, { ids::britLow, 134.0f, "Low" }, { ids::britMid, 178.0f, "Mid" }, { ids::britHigh, 222.0f, "High" },
        { ids::britPresence, 270.0f, "Presence" }, { ids::britMaster, 318.0f, "Master" } };
    for (auto& [id, at, name] : knobs) add (K::knob, id, at, 14.4f, name, 8.4f);
    add (K::lamp, {}, 365.0f, 9.0f, {});
    add (K::rocker, ids::ampStandby, 407.0f, 10.0f, "Standby");
    add (K::rocker, ids::ampPower, 441.0f, 10.0f, "Power");
    return panel;
}

void AmpArt::buildBritHead()
{
    const float lw = line();
    const auto ink = style::ink (ampColour, 0.7f);
    buildBody();
    const HeadFront f (geo);

    head.fill (roundedBox (f.window, 5.0f), style::hardwareFace());
    head.line (roundedBox (f.window, 5.0f), 0.95f, lw);
    head.line (roundedBox (f.window.reduced (3.0f), 3.2f), 0.4f, lw);
    head.fill (roundedBox (f.plate, 4.0f), style::ampFace (amp.model).brighter (0.06f));
    head.line (roundedBox (f.plate, 4.0f), 0.9f, lw);
    head.line (roundedBox (f.plate.reduced (2.4f), 2.6f), 0.3f, lw);
    head.halo (roundedBox (f.window.reduced (60.0f, 30.0f), 10.0f), 0.12f, 30.0f, 28.0f);
    head.text ("STORM", f.window.getX() + 13.0f, f.window.getBottom() - 9.5f, font (7.4f, st::fonts::Weight::semibold, 0.42f), ink);

    for (auto& k : panel)
    {
        const float x = k.centre.x, y = k.centre.y;
        if (k.kind == Control::Kind::knob)
        {
            // a round cap, and the whirl on it
            knobScale (head, k.centre, k.size, lw);
            const float fy = y + 2.0f, r = k.size;
            head.fill (circle (x, fy, r), style::hardwareFace());
            head.line (arc (x, y - 0.4f, r, -80.0f, 80.0f), 0.45f, lw);
            head.line (circle (x, fy, r), 0.95f, lw);
            head.line (circle (x, fy, r * 0.84f), 0.4f, lw);
            for (int i = 0; i < 6; ++i)
            {
                juce::Path p;
                for (int j = 0; j <= 12; ++j)
                {
                    const float t = (float) j / 12.0f;
                    const auto q = polar (x, fy, r * (0.10f + 0.52f * t), 60.0f * (float) i + 95.0f * t);
                    if (j == 0) p.startNewSubPath (q); else p.lineTo (q);
                }
                head.line (p, 0.34f, lw);
            }
        }
        else if (k.kind == Control::Kind::jack) jackSocket (head, k.centre, lw);
        else if (k.kind == Control::Kind::lamp)
        {
            head.line (circle (x, y, 7.2f), 0.9f, lw);
            head.line (circle (x, y, 5.6f), 0.4f, lw);
            juce::Path p;
            p.startNewSubPath (x + 1.5f, y - 4.3f);
            for (auto q : { P (-2.1f, 0.7f), P (0.0f, 0.7f), P (-1.3f, 4.3f), P (2.3f, -0.8f), P (0.1f, -0.8f) }) p.lineTo (P (x, y) + q);
            p.closeSubPath();
            head.line (p, 0.8f, lw);
        }
    }
    plateCaptions (head, panel, ink);
    for (auto& a : lamps) a.clear();
    for (auto& k : panel)
        if (k.kind == Control::Kind::lamp) lampLight (lamps[0], k.centre, 14.0f, ampColour);
}

void AmpArt::buildBritFlow()
{
    const auto w = HeadFront (geo).window.reduced (3.0f);
    const auto inside = w.reduced (0.6f);
    const float lw = line(), bottom = inside.getBottom();
    const Clouds clouds (w);

    // the clouds: their edge, and lines further in that follow it
    for (int k = 0; k < 6; ++k)
    {
        const float size = 1.0f - 0.135f * (float) k;
        const auto p = keptLine (700, [&] (float t) { const float x = inside.getX() + inside.getWidth() * t; return P (x, clouds.edge (x, size)); }, [&] (P q) { return inside.contains (q); });
        flow.line (p, k == 0 ? 0.85f : 0.46f - 0.06f * (float) k, lw);
        if (k == 0) tube.halo (p, 0.35f, line (1.4f), 1.6f);
    }

    // the lightning
    std::vector<std::vector<P>> bolts;
    auto strike = [&] (const std::vector<P>& v, float o, float width)
    {
        const auto p = along (v);
        flow.line (p, o, line (width));
        tube.halo (p, 0.95f * o, line (1.6f * width), 0.6f);
        tube.halo (p, 0.45f * o, line (6.0f), 7.0f);
        bolts.push_back (v);
    };
    for (int i = 0; i < 3; ++i)
    {
        const float x = w.getX() + w.getWidth() * strikes[i], top = clouds.edge (x), lean = (chance (i, 9) - 0.5f) * 44.0f;
        const auto main = bolt ({ x, top }, { x + lean, bottom - 1.0f }, i == 1 ? 8 : 7, i == 1 ? 9.0f : 7.0f, 31 + i);
        strike (main, 1.0f, i == 1 ? 1.6f : 1.2f);
        for (int b = 0; b < (i == 1 ? 3 : 2); ++b)             // what forks off it dies away before the ground
        {
            const auto from = main[(size_t) (2 + b)];
            const float side = (b + i) % 2 == 0 ? 1.0f : -1.0f;
            strike (bolt (from, { from.x + side * (24.0f + 16.0f * chance (i, 40 + b)), juce::jmin (bottom - 6.0f, from.y + 16.0f + 12.0f * chance (i, 50 + b)) }, 4, 3.4f, 60 + 4 * i + b), 0.62f, 0.9f);
        }
    }

    const auto fromBolts = [bolts] (P q)
    {
        float least = 1.0e6f;
        for (auto& v : bolts)
            for (size_t i = 0; i + 1 < v.size(); ++i) least = juce::jmin (least, juce::Line<float> (v[i], v[i + 1]).findNearestPointTo (q).getDistanceFrom (q));
        return least;
    };

    // the rain: broken lines, not over the lightning or the name
    const juce::Rectangle<float> name (w.getX(), bottom - 21.0f, 78.0f, 24.0f);
    auto dry = [&] (P q)
    {
        return ! inside.contains (q) || name.contains (q) || q.y < clouds.edge (q.x) + 5.0f || fromBolts (q) < 4.6f;
    };
    constexpr float slant = -0.34f;
    int n = 0;
    for (float x = w.getX() - 4.0f; x < w.getRight() + 40.0f; x += 6.2f, ++n)
    {
        float y = w.getY() + 26.0f * chance (n, 5);
        for (int k = 0; y < bottom; ++k)
        {
            const float len = 7.0f + 15.0f * chance (n, 10 + k);
            const P a (x + slant * (y - w.getY()), y), b (a.x + slant * len, y + len);
            const auto p = keptLine (18, [a, b] (float t) { return a + (b - a) * t; }, [&] (P q) { return ! dry (q); });
            if (p.getBounds().getHeight() > 3.0f) flow.line (p, 0.2f + 0.26f * chance (n, 30 + k), lw);
            y += len + 5.0f + 10.0f * chance (n, 50 + k);
        }
    }

    // the clouds drift to and fro; gusts run down the rain, each drop along its own line; the lightning stands
    // (one turns into the other slowly, and by the clouds' edge at large: quicker, or along its every notch, and the drops there would break)
    const auto rain = [clouds, w] (P q)
    {
        float edge = 0.0f;
        for (int k = -4; k <= 4; ++k) edge += clouds.edge (juce::jlimit (w.getX(), w.getRight(), q.x + 3.5f * (float) k)) / 9.0f;
        return ease (2.0f, 30.0f, q.y - edge);
    };
    const auto off = [w] (P q) { return offEdges (w, q, 14.0f, 9.0f); };
    const auto u = [left = w.getX(), wide = w.getWidth()] (P q) { return (q.x - left) / wide; };
    drift.setMotion ({ [fromBolts] (P q) { const float loose = ease (1.0f, 20.0f, fromBolts (q)); return P (loose, loose); },
                       { { 9.4, [rain, off] (P q) { return P (3.5f * (1.0f - rain (q)) * off (q).x, 0.0f); }, [u] (P q) { return 2.1f * u (q); } },
                         { -6.9, [rain, off] (P q) { return P (0.0f, 1.8f * (1.0f - rain (q)) * off (q).y); }, [u] (P q) { return 4.3f * u (q); } },
                         { 2.5, [rain, off] (P q) { return P (slant, 1.0f) * (3.7f * rain (q) * juce::jmin (off (q).x, off (q).y)); }, [u] (P q) { return q.y / 52.0f + 1.7f * wave (0.9f * u (q)); } } } });
}

void AmpArt::britPointer (LineArt& a, const Control& c, float value) const
{
    const float x = c.centre.x, fy = c.centre.y + 2.0f, r = c.size, an = knobAngle (value);
    a.line (between (polar (x, fy, r * 0.62f, an), polar (x, fy, r * 1.0f, an)), 1.0f, line (1.7f));
}

} // namespace stg::art
