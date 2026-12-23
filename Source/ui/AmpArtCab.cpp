#include "AmpArtKit.h"

/*  The cabs, in the same lines as the heads they belong to, all equally wide, so that any two make one split cab; the 4x12s
    share one outside and so do the 2x12s, two speakers side by side and about half as tall. Next to a 4x12 a 2x12 stands on its side, as tall as that:
    - 4x12 Modern: metal corners, a grille whose lines flow round four speakers;
    - 4x12 Reaper: cut corners, a cloak's folds hanging in front of four speakers with faceted caps;
    - 2x12 Chime: leather corners and a cord, a lattice of cloth that the speakers bend with their rings;
    - 2x12 Glass: a bright frame, a grille of cut glass whose corners spark;
    - 4x12 Storm: a straight frame with a strip of clouds under its top edge, rain behind lightning, whirls for speakers. */
namespace stg::art
{

using P = juce::Point<float>;

juce::Path cutBelow (const juce::Path& p, float yMax)
{
    if (p.getBounds().getBottom() <= yMax) return p;
    juce::Path out;
    std::vector<std::vector<P>> pieces;
    bool closed = false, startInside = false, inPiece = false;
    auto flush = [&]
    {
        if (closed && startInside && pieces.size() > 1 && pieces.back().back().getDistanceFrom (pieces.front().front()) < 0.01f)
        {
            auto& last = pieces.back();
            last.insert (last.end(), pieces.front().begin() + 1, pieces.front().end());
            pieces.erase (pieces.begin());
        }
        for (auto& q : pieces)
        {
            if (q.size() < 2) continue;
            out.startNewSubPath (q[0]);
            for (size_t i = 1; i < q.size(); ++i) out.lineTo (q[i]);
        }
        pieces.clear();
    };
    juce::PathFlatteningIterator it (p, {}, 0.08f);
    while (it.next())
    {
        if (it.subPathIndex == 0) { flush(); closed = false; startInside = it.y1 <= yMax; inPiece = false; }
        if (it.closesSubPath) closed = true;
        const P a (it.x1, it.y1), b (it.x2, it.y2);
        const bool ia = a.y <= yMax, ib = b.y <= yMax;
        if (! ia && ! ib) { inPiece = false; continue; }
        const auto at = [&] { return a + (b - a) * ((yMax - a.y) / (b.y - a.y)); };
        const P from = ia ? a : at(), to = ib ? b : at();
        if (! inPiece || ! ia) pieces.push_back ({ from });
        pieces.back().push_back (to);
        inPiece = ib;
    }
    flush();
    return out;
}

juce::Path topFace (LineArt& a, float x, float y, float w, float depth, float ins, float lw, float yMax)
{
    const float L0 = x + 1.5f, R0 = x + w - 1.5f, L1 = x + ins + 1.0f, R1 = x + w - ins - 1.0f, Y1 = y - depth;
    auto edge = [&] (float yEnd)
    {
        juce::Path p;
        p.startNewSubPath (L0, yEnd);
        p.lineTo (L1, Y1 + 5.0f);
        p.quadraticTo (L1 + 1.0f, Y1, L1 + 8.0f, Y1);
        p.lineTo (R1 - 8.0f, Y1);
        p.quadraticTo (R1 - 1.0f, Y1, R1, Y1 + 5.0f);
        p.lineTo (R0, yEnd);
        return p;
    };
    a.line (cutBelow (edge (y + 2.0f), yMax), 0.9f, lw);
    for (int k = 1; k <= 4; ++k)
    {
        const float q = (float) k / 5.0f, yq = y - depth * q, xl = x + ins * q + 5.0f + (float) k * 2.2f, xr = x + w - ins * q - 5.0f - (float) k * 2.2f;
        juce::Path p;
        p.startNewSubPath (xl, yq);
        p.quadraticTo ((xl + xr) * 0.5f, yq - 1.2f, xr, yq);
        a.line (p, 0.3f - 0.04f * (float) k, lw);
    }
    auto fill = edge (y + 6.0f);
    fill.closeSubPath();
    return fill;
}

namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    juce::Path rr (float x, float y, float w, float h, float r) { return roundedBox ({ x, y, w, h }, r); }

    /** A box with its corners cut off. */
    juce::Path cutBox (juce::Rectangle<float> r, float c)
    {
        const float x0 = r.getX(), x1 = r.getRight(), y0 = r.getY(), y1 = r.getBottom();
        juce::Path p;
        p.startNewSubPath (x0 + c, y0);
        for (auto q : { P (x1 - c, y0), P (x1, y0 + c), P (x1, y1 - c), P (x1 - c, y1), P (x0 + c, y1), P (x0, y1 - c), P (x0, y0 + c) }) p.lineTo (q);
        p.closeSubPath();
        return p;
    }
    bool insideCutBox (P q, juce::Rectangle<float> r, float c) noexcept
    {
        const auto d = q - r.getCentre();
        return r.contains (q) && std::abs (d.x) + std::abs (d.y) < 0.5f * (r.getWidth() + r.getHeight()) - c;
    }

    juce::Path facets (P c, float r, int sides, float turn)
    {
        juce::Path p;
        for (int i = 0; i < sides; ++i)
        {
            const auto q = polar (c.x, c.y, r, turn + 360.0f * (float) i / (float) sides);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }

    /** The same "random" number (0..1) for the same corner, every time. */
    float chance (int a, int b, int c) noexcept
    {
        const float v = std::sin ((float) a * 127.1f + (float) b * 311.7f + (float) c * 74.7f) * 43758.547f;
        return v - std::floor (v);
    }

    /** What every cab's drawing works with. */
    struct Drawing
    {
        LineArt& art;
        const StackGeometry& s;
        CabModel model;
        float lw, yMax;                                        // line width; nothing below this

        juce::Rectangle<float> front() const { return { s.cx0, s.cy0, s.cw, s.ch }; }
        juce::Rectangle<float> grille() const { return { s.gx, s.gyc, s.gw, s.ghh }; }
        void ln (const juce::Path& p, float o, float w = 1.0f) const
        {
            if (! p.isEmpty() && p.getBounds().getY() < yMax) art.line (cutBelow (p, yMax), o, lw * w);
        }
        std::vector<P> speakers() const
        {
            std::vector<P> v;
            for (int i = 0; i < limits::numSpeakers; ++i) if (cabHasSpeaker (model, i)) v.push_back (s.speakers[(size_t) i]);
            return v;
        }
        /** Not over a speaker, `gap` from its rim. */
        bool clear (P q, float gap) const
        {
            for (auto& c : s.speakers)
                if (cabHasSpeaker (model, (int) (&c - s.speakers.data())) && q.getDistanceFrom (c) < s.rim() + gap) return false;
            return true;
        }
        /** The body: filled dark, a soft glow round it and on the floor. */
        void body (const juce::Path& outline) const
        {
            art.fill (outline, style::cabFace (model));
            art.halo (outline, 0.26f, 5.0f * lw, 8.0f);
            if (s.floor + 8.0f >= yMax) return;
            juce::Path floorGlow;
            floorGlow.addEllipse (s.cabX - s.cw * 0.6f, s.floor + 8.0f - 18.0f, s.cw * 1.2f, 36.0f);
            art.halo (floorGlow, 0.22f, 36.0f, 30.0f);
        }
        /** On its side a cab's inner edge lies under the line down the middle: nothing is put there (sx: 1 = left edge, -1 = right). */
        bool hidden (float sx) const { return s.shape == (sx > 0.0f ? StackGeometry::Shape::uprightRight : StackGeometry::Shape::uprightLeft); }
        void feet() const
        {
            for (float sx : { 1.0f, -1.0f })
                if (const float x = sx > 0.0f ? s.cx0 + s.cw * 0.08f : s.cx0 + s.cw * 0.84f; ! hidden (sx)) ln (rr (x, s.cy0 + s.ch, s.cw * 0.08f, 9.0f, 3.0f), 0.6f);
        }
        /** A round screw on a speaker's rim. */
        void screws (P c, std::initializer_list<float> angles) const
        {
            for (float an : angles)
            {
                const auto q = polar (c.x, c.y, s.rim(), an);
                if (q.y > yMax) continue;
                art.top (circle (q.x, q.y, 3.4f), style::hardwareFace());
                art.topStroke (circle (q.x, q.y, 3.4f), style::rest (art.getColour()).withAlpha (0.8f), 0.9f * lw);
                art.top (circle (q.x, q.y, 1.0f), style::rest (art.getColour()).withAlpha (0.7f));
            }
        }
    };

    void modern (const Drawing& d)
    {
        const auto& s = d.s;
        const float y = d.yMax, lw = d.lw, tC = StackGeometry::topCab;
        auto ln = [&d] (const juce::Path& p, float o) { d.ln (p, o); };

        const auto top = topFace (d.art, s.cx0, s.cy0, s.cw, tC, tC * 0.22f, lw, y);
        // metal corners on the top too
        for (auto [x, sx] : { std::pair { s.cx0 + 1.0f, 1.0f }, std::pair { s.cx0 + s.cw - 1.0f, -1.0f } })
        {
            juce::Path p;
            p.startNewSubPath (x, s.cy0 + 1.0f);
            p.lineTo (x + sx * 24.0f, s.cy0 + 1.0f);
            p.lineTo (x + sx * 26.0f, s.cy0 - tC * 0.32f);
            p.lineTo (x + sx * 3.2f, s.cy0 - tC * 0.32f);
            p.closeSubPath();
            ln (p, 0.55f);
        }
        auto outline = top;
        outline.addPath (cutBelow (rr (s.cx0, s.cy0, s.cw, s.ch, 10.0f), y));
        d.body (outline);
        ln (rr (s.cx0, s.cy0, s.cw, s.ch, 10.0f), 0.95f);
        ln (rr (s.cx0 + 3.5f, s.cy0 + 3.5f, s.cw - 7.0f, s.ch - 7.0f, 7.5f), 0.3f);

        const juce::Rectangle<float> grille (s.gx, s.gyc, s.gw, s.ghh);
        {
            ContourOptions co;
            co.count = 6;
            co.step = 1.4f;
            const auto body = juce::Rectangle<float> (s.cx0 + 6.0f, s.cy0 + 6.0f, s.cw - 12.0f, s.ch - 12.0f), around = grille.expanded (3.0f);
            for (auto& l : contours ({ s.cx0, s.cy0, s.cw, juce::jmin (s.ch, y - s.cy0 + 4.0f) }, [body] (float px, float py) { return sdRoundRect (px, py, body, 7.0f); },
                                     [around] (float px, float py) { return sdRoundRect (px, py, around, 6.0f); }, co))
                ln (l.path, 0.3f - 0.12f * l.level);
        }
        ln (rr (s.gx, s.gyc, s.gw, s.ghh, 5.0f), 0.85f);
        ln (rr (s.gx + 3.0f, s.gyc + 3.0f, s.gw - 6.0f, s.ghh - 6.0f, 3.0f), 0.3f);
        ln (segment (s.gx + 5.0f, s.gyc + s.ghh - 3.0f, s.gx + s.gw - 5.0f, s.gyc + s.ghh - 3.0f), 0.25f);
        // the corners: metal caps with a screw
        auto corner = [&] (float x, float yy, float sx, float sy)
        {
            constexpr float k = 34.0f;
            juce::Path p;
            p.startNewSubPath (x, yy + sy * k);
            p.lineTo (x, yy + sy * 9.0f);
            p.quadraticTo (x, yy, x + sx * 9.0f, yy);
            p.lineTo (x + sx * k, yy);
            p.quadraticTo (x + sx * (k - 2.0f), yy + sy * 12.0f, x + sx * (k - 11.0f), yy + sy * 13.0f);
            p.lineTo (x + sx * 18.0f, yy + sy * 13.0f);
            p.quadraticTo (x + sx * 13.0f, yy + sy * 13.0f, x + sx * 13.0f, yy + sy * 18.0f);
            p.lineTo (x + sx * 13.0f, yy + sy * (k - 11.0f));
            p.quadraticTo (x + sx * 12.0f, yy + sy * (k - 2.0f), x, yy + sy * k);
            ln (p, 0.8f);
            ln (circle (x + sx * 7.5f, yy + sy * 7.5f, 2.0f), 0.7f);
        };
        corner (s.cx0, s.cy0, 1.0f, 1.0f);
        corner (s.cx0 + s.cw, s.cy0, -1.0f, 1.0f);
        corner (s.cx0, s.cy0 + s.ch, 1.0f, -1.0f);
        corner (s.cx0 + s.cw, s.cy0 + s.ch, -1.0f, -1.0f);
        d.feet();

        // the grille's lines flow round the speakers
        const float SR = s.speakerRadius;
        {
            ContourOptions co;
            co.count = 9;
            co.step = 2.0f;
            const auto inner = grille.reduced (4.0f);
            const auto sp = s.speakers;
            for (auto& l : contours ({ s.gx, s.gyc, s.gw, juce::jmin (s.ghh, y - s.gyc + 4.0f) }, [inner] (float px, float py) { return sdRoundRect (px, py, inner, 40.0f); },
                                     [sp, SR] (float px, float py)
                                     {
                                         double e = 0.0;
                                         for (auto& c : sp) e += std::exp (-(double) sdCircle (px, py, c, SR + 6.0f) / 20.0);
                                         return (float) (-20.0 * std::log (e));
                                     }, co))
                ln (l.path, 0.3f - 0.12f * l.level);
        }
        for (auto c : d.speakers())
        {
            if (c.y - SR - 6.0f > y) continue;
            ln (circle (c.x, c.y, SR + 6.0f), 0.85f);
            ln (circle (c.x, c.y, SR), 0.55f);
            ln (circle (c.x, c.y, SR - 5.0f), 0.3f);
            for (int i = 1; i <= 9; ++i) ln (circle (c.x, c.y, (SR - 5.0f) * (1.0f - (float) i * 0.075f)), 0.24f - 0.015f * (float) i);
            ln (circle (c.x, c.y, SR * 0.26f), 0.45f);
            ln (circle (c.x, c.y, SR * 0.21f), 0.2f);
            d.screws (c, { 45.0f, 135.0f, 225.0f, 315.0f });
        }
    }

    //==============================================================================
    void reaper (const Drawing& d)
    {
        const auto& s = d.s;
        const float tC = StackGeometry::topCab, corner = 19.0f, ins = tC * 0.5f, x0 = s.cx0, x1 = s.cx0 + s.cw, y0 = s.cy0, back = y0 - tC;

        // the body with its cut corners, the top seen from above
        juce::Path outline;
        outline.startNewSubPath (x0, y0 + corner);
        for (auto q : { P (x0 + corner * 0.55f, y0 - tC * 0.12f), P (x0 + corner + ins, back), P (x1 - corner - ins, back), P (x1 - corner * 0.55f, y0 - tC * 0.12f),
                        P (x1, y0 + corner), P (x1, y0 + s.ch - corner), P (x1 - corner, y0 + s.ch), P (x0 + corner, y0 + s.ch), P (x0, y0 + s.ch - corner) }) outline.lineTo (q);
        outline.closeSubPath();
        d.body (cutBelow (outline, d.yMax));
        d.ln (segment (x0 + corner + ins, back, x1 - corner - ins, back), 0.9f);
        for (float side : { 1.0f, -1.0f })
        {
            const float x = side > 0 ? x0 : x1;
            d.ln (segment (x + side * corner, y0, x + side * (corner + ins), back), 0.8f);
            juce::Path p;
            p.startNewSubPath (x, y0 + corner);
            p.lineTo (x + side * corner * 0.55f, y0 - tC * 0.12f);
            p.lineTo (x + side * (corner + ins), back);
            d.ln (p, 0.6f);
        }
        for (int k = 1; k <= 4; ++k)
        {
            const float q = (float) k / 5.0f, in = corner + ins * q + 5.0f;
            d.ln (segment (x0 + in, y0 - tC * q, x1 - in, y0 - tC * q), 0.3f - 0.04f * (float) k);
        }
        d.ln (cutBox (d.front(), corner), 0.95f);
        d.ln (cutBox (d.front().reduced (3.5f), corner - 2.0f), 0.3f);

        // plates bolted over the corners
        for (int i = 0; i < 4; ++i)
        {
            const float sx = i % 2 == 0 ? 1.0f : -1.0f, sy = i < 2 ? 1.0f : -1.0f, x = sx > 0 ? x0 : x1, y = sy > 0 ? y0 : y0 + s.ch, k = 46.0f;
            juce::Path p;
            p.startNewSubPath (x, y + sy * k);
            for (auto q : { P (0.0f, corner), P (corner, 0.0f), P (k, 0.0f), P (k - 11.0f, 14.0f), P (corner + 9.0f, 14.0f), P (14.0f, corner + 9.0f), P (14.0f, k - 11.0f) })
                p.lineTo (x + sx * q.x, y + sy * q.y);
            p.closeSubPath();
            d.ln (p, 0.8f);
            for (auto q : { P (7.0f, 31.0f), P (31.0f, 7.0f) }) d.ln (facets ({ x + sx * q.x, y + sy * q.y }, 2.3f, 6, 0.0f), 0.7f);
        }
        d.feet();

        // the opening, and the cloak in front of the speakers: folds that part round them
        const auto g = d.grille();
        constexpr float cut = 26.0f;
        d.art.fill (cutBelow (cutBox (g, cut), d.yMax), style::hardwareFace());
        d.ln (cutBox (g, cut), 0.9f);
        d.ln (cutBox (g.reduced (3.4f), cut - 1.5f), 0.4f);
        const auto inside = g.reduced (6.0f);
        const float R = s.rim();
        const auto speakers = d.speakers();
        constexpr int count = 76;
        for (int i = 0; i < count; ++i)
        {
            const float u = ((float) i + 0.5f) / (float) count;
            auto at = [&] (float v)
            {
                const float fall = 0.35f + 0.65f * v;
                const float gather = 0.012f * std::sin (twoPi * 7.0f * u + 0.6f * std::sin (twoPi * 1.5f * u)) * fall;
                P q (g.getX() + g.getWidth() * (u + gather + 0.006f * v * v * std::sin (twoPi * 1.3f * u + 2.4f * v + 0.7f)), g.getY() + g.getHeight() * v);
                for (auto& c : speakers)                        // pushed aside, the more the nearer
                {
                    const auto o = q - c;
                    const float r = juce::jmax (1.0f, o.getDistanceFromOrigin()), reach = R * 1.45f;
                    if (r < reach) q.x += (o.x < 0.0f ? -1.0f : 1.0f) * (1.0f - r / reach) * R * 0.34f;
                }
                return q;
            };
            const auto p = keptLine (170, at, [&] (P q) { return insideCutBox (q, inside, cut - 3.0f) && d.clear (q, 3.5f); });
            d.ln (p, i % 11 == 5 ? 0.55f : 0.2f + 0.14f * (0.5f + 0.5f * std::sin (twoPi * 7.0f * u)));
        }
        const float SR = s.speakerRadius;
        for (auto c : speakers)
        {
            if (c.y - R > d.yMax) continue;
            d.ln (circle (c.x, c.y, R), 0.9f);
            d.ln (facets (c, SR + 1.0f, 12, 15.0f), 0.55f);
            d.ln (circle (c.x, c.y, SR - 7.0f), 0.42f);
            for (int i = 1; i <= 6; ++i) d.ln (circle (c.x, c.y, (SR - 7.0f) * (1.0f - (float) i * 0.105f)), 0.22f - 0.018f * (float) i);
            for (int i = 0; i < 12; ++i)                        // ribs on the cone
                d.ln (between (polar (c.x, c.y, SR * 0.34f, 15.0f + 30.0f * (float) i), polar (c.x, c.y, SR * 0.86f, 15.0f + 30.0f * (float) i)), 0.2f);
            // the cap: a cut stone, as the head's lamp
            const auto rim = facets (c, SR * 0.29f, 8, 22.5f), table = facets (c, SR * 0.15f, 8, 0.0f);
            d.ln (rim, 0.7f);
            d.ln (table, 0.45f);
            for (int i = 0; i < 8; ++i)
                d.ln (between (polar (c.x, c.y, SR * 0.29f, 22.5f + 45.0f * (float) i), polar (c.x, c.y, SR * 0.15f, 45.0f * (float) i)), 0.3f);
            d.screws (c, { 0.0f, 60.0f, 120.0f, 180.0f, 240.0f, 300.0f });
        }
    }

    //==============================================================================
    void chime (const Drawing& d)
    {
        const auto& s = d.s;
        const float lw = d.lw, tC = StackGeometry::topCab;
        auto outline = topFace (d.art, s.cx0, s.cy0, s.cw, tC, tC * 0.22f, lw, d.yMax);
        outline.addPath (cutBelow (roundedBox (d.front(), 17.0f), d.yMax));
        d.body (outline);
        d.ln (roundedBox (d.front(), 17.0f), 0.95f);
        d.ln (roundedBox (d.front().reduced (3.5f), 14.0f), 0.28f);

        // leather over the corners, stitched
        for (int i = 0; i < 4; ++i)
        {
            const float sx = i % 2 == 0 ? 1.0f : -1.0f, sy = i < 2 ? 1.0f : -1.0f, x = sx > 0 ? s.cx0 : s.cx0 + s.cw, y = sy > 0 ? s.cy0 : s.cy0 + s.ch;
            if (d.hidden (sx)) continue;
            for (float k : { 42.0f, 37.5f })
            {
                juce::Path p;
                p.startNewSubPath (x + sx * 1.0f, y + sy * k);
                p.cubicTo (x + sx * k * 0.46f, y + sy * k * 0.92f, x + sx * k * 0.92f, y + sy * k * 0.46f, x + sx * k, y + sy * 1.0f);
                if (k > 40.0f) { d.ln (p, 0.8f); continue; }
                juce::Path stitches;
                const float dashes[] { 3.0f, 2.4f };
                juce::PathStrokeType (0.3f).createDashedStroke (stitches, p, dashes, 2);
                d.ln (stitches, 0.4f);
            }
            d.ln (circle (x + sx * 12.5f, y + sy * 12.5f, 2.6f), 0.7f);
        }
        d.feet();

        // the cord round the cloth
        const auto g = d.grille();
        d.art.fill (cutBelow (roundedBox (g, 13.0f), d.yMax), style::hardwareFace());
        d.ln (roundedBox (g.expanded (2.6f), 15.0f), 0.5f);
        d.ln (roundedBox (g, 13.0f), 0.9f);
        d.ln (roundedBox (g.reduced (2.6f), 11.0f), 0.5f);

        // the lattice, bent by the rings that run out from the speakers
        const float R = s.rim(), SR = s.speakerRadius;
        const auto speakers = d.speakers();
        const auto inside = g.reduced (3.0f);
        auto shown = [&] (P q) { return sdRoundRect (q.x, q.y, inside, 11.0f) < 0.0f && d.clear (q, 0.6f); };
        auto bent = [&] (P q)
        {
            auto to = q;
            for (auto& c : speakers)
            {
                const auto o = q - c;
                const float r = juce::jmax (1.0f, o.getDistanceFromOrigin());
                to += o * (3.0f * std::sin ((r - R) / 7.0f) * std::exp (-juce::jmax (0.0f, r - R) / 85.0f) / r);
            }
            return to;
        };
        constexpr float across = 21.0f, slope = 0.62f;
        const float tall = g.getHeight(), lean = tall * slope;
        const int count = (int) std::ceil ((g.getWidth() + lean) / across);
        for (int way = 0; way < 2; ++way)
            for (int i = 0; i <= count; ++i)
            {
                const float from = way == 0 ? g.getX() - lean + (float) i * across : g.getX() + (float) i * across, dx = way == 0 ? lean : -lean;
                const float o = i % 3 == 0 ? 0.42f : 0.24f;
                for (float beside : { 0.0f, 2.2f })
                    d.ln (keptLine (300, [&] (float t) { return bent ({ from + beside + dx * t, g.getY() + tall * t }); }, shown), beside > 0.0f ? o * 0.6f : o);
            }
        for (auto c : speakers)
        {
            for (int i = 0; i < 4; ++i)                         // the rings
            {
                const float r = R + 9.0f + (float) i * 10.0f + (float) (i * i) * 2.6f;
                d.ln (keptLine (360, [&] (float t) { return polar (c.x, c.y, r, 360.0f * t); }, [&] (P q) { return sdRoundRect (q.x, q.y, inside, 11.0f) < 0.0f && d.clear (q, 0.6f); }), 0.5f - 0.11f * (float) i);
            }
            if (c.y - R > d.yMax) continue;
            d.ln (circle (c.x, c.y, R), 0.9f);
            d.ln (circle (c.x, c.y, SR), 0.5f);
            // a light cone: fine rings close together, a small domed cap, the bell of its magnet showing through
            for (int i = 0; i < 4; ++i) d.ln (circle (c.x, c.y, SR - 4.0f - 2.6f * (float) i), 0.36f - 0.05f * (float) i);
            for (int i = 0; i < 9; ++i) d.ln (circle (c.x, c.y, SR * (0.78f - 0.052f * (float) i)), 0.2f - 0.01f * (float) i);
            d.ln (circle (c.x, c.y, SR * 0.24f), 0.7f);
            d.ln (circle (c.x, c.y, SR * 0.2f), 0.3f);
            d.ln (arc (c.x, c.y, SR * 0.13f, -70.0f, 20.0f), 0.5f);
            d.screws (c, { 45.0f, 135.0f, 225.0f, 315.0f });
        }
    }

    //==============================================================================
    /** A spark: four long points and four short ones. */
    juce::Path spark (P c, float r)
    {
        juce::Path p;
        for (int i = 0; i < 8; ++i)
        {
            const auto q = polar (c.x, c.y, i % 4 == 0 ? r : i % 2 == 0 ? r * 0.7f : r * 0.14f, 45.0f * (float) i);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }

    void glass (const Drawing& d)
    {
        const auto& s = d.s;
        const float lw = d.lw, tC = StackGeometry::topCab;
        auto outline = topFace (d.art, s.cx0, s.cy0, s.cw, tC, tC * 0.22f, lw, d.yMax);
        outline.addPath (cutBelow (roundedBox (d.front(), 6.0f), d.yMax));
        d.body (outline);
        d.ln (roundedBox (d.front(), 6.0f), 0.95f);
        d.ln (roundedBox (d.front().reduced (3.5f), 3.5f), 0.28f);
        // small polished corners
        for (int i = 0; i < 4; ++i)
        {
            const float sx = i % 2 == 0 ? 1.0f : -1.0f, sy = i < 2 ? 1.0f : -1.0f, x = sx > 0 ? s.cx0 : s.cx0 + s.cw, y = sy > 0 ? s.cy0 : s.cy0 + s.ch;
            if (d.hidden (sx)) continue;
            d.ln (segment (x, y + sy * 27.0f, x + sx * 27.0f, y), 0.8f);
            d.ln (segment (x, y + sy * 22.0f, x + sx * 22.0f, y), 0.35f);
            d.ln (circle (x + sx * 7.5f, y + sy * 7.5f, 2.0f), 0.7f);
        }
        d.feet();

        // a bright frame, brushed lengthways, and the glass in it
        const auto g = d.grille();
        d.art.fill (cutBelow (roundedBox (g, 4.0f), d.yMax), style::hardwareFace());
        d.ln (roundedBox (g.expanded (6.0f), 6.0f), 0.8f);
        d.ln (roundedBox (g.expanded (4.0f), 5.5f), 0.3f);
        d.ln (roundedBox (g.expanded (2.0f), 5.0f), 0.3f);
        d.ln (roundedBox (g, 4.0f), 0.95f);
        const auto w = g.reduced (4.0f);
        const int columns = s.isUpright() ? 7 : 13, rows = s.isUpright() ? 13 : 7;
        auto at = [&] (int i, int j)
        {
            const float dx = w.getWidth() / (float) columns, dy = w.getHeight() / (float) rows;
            P p (w.getX() + ((float) i + (j % 2 != 0 ? 0.5f : 0.0f)) * dx, w.getY() + (float) j * dy);
            if (j > 0 && j < rows) p += P ((chance (i, j, 1) - 0.5f) * dx * 0.8f, (chance (i, j, 2) - 0.5f) * dy * 0.75f);
            return p;
        };
        auto shown = [&] (P q) { return w.contains (q) && d.clear (q, 5.0f); };
        auto edge = [&] (P a, P b, float o)
        {
            const auto p = keptLine (60, [a, b] (float t) { return a + (b - a) * t; }, shown);
            const auto size = p.getBounds();
            if (size.getWidth() + size.getHeight() > 4.0f) d.ln (p, o);          // (no specks left beside a rim)
        };
        for (int j = 0; j < rows; ++j)
            for (int i = -1; i <= columns; ++i)
            {
                // two facets to a cell; the odd rows sit half a step to the right
                const P a = at (i, j), b = at (i + 1, j), c = at (i, j + 1), e = at (i + 1, j + 1);
                const std::array<std::array<P, 3>, 2> cut = j % 2 != 0 ? std::array<std::array<P, 3>, 2> {{ { a, b, e }, { a, e, c } }} : std::array<std::array<P, 3>, 2> {{ { a, b, c }, { b, e, c } }};
                for (int k = 0; k < 2; ++k)
                {
                    const auto& t = cut[(size_t) k];
                    const float light = chance (i, j, 5 + k);
                    if (k == 0 && j > 0) edge (t[0], t[1], 0.42f);
                    edge (t[1], t[2], 0.24f + 0.3f * light);
                    if (k == 1) edge (t[0], t[1], 0.3f);
                    if (light > 0.6f)                           // some catch the light: lines across them, closer where it falls
                        for (int n = 1; n <= 8; ++n)
                        {
                            const float u = std::pow ((float) n / 9.0f, 1.5f);
                            edge (t[0] + (t[1] - t[0]) * u, t[0] + (t[2] - t[0]) * u, 0.30f - 0.026f * (float) n);
                        }
                }
            }
        using Spark = std::tuple<int, int, float>;
        const auto sparks = s.isUpright() ? std::vector<Spark> { { 3, 6, 12.0f }, { 1, 6, 9.0f }, { 6, 7, 9.0f }, { 0, 1, 7.0f }, { 6, 12, 7.0f } }
                                          : std::vector<Spark> { { 6, 1, 13.0f }, { 6, 5, 11.0f }, { 12, 6, 7.0f }, { 0, 1, 7.0f } };
        for (auto [i, j, r] : sparks)
        {
            const auto c = at (i, j);
            if (! d.clear (c, r + 5.0f) || ! w.reduced (0.6f * r).contains (c) || c.y > d.yMax) continue;
            const auto p = spark (c, r);
            d.art.fill (p, style::hardwareFace());
            d.ln (p, 0.95f);
            d.art.halo (p, 0.6f, 5.0f * lw, 6.0f);
        }

        const float R = s.rim(), SR = s.speakerRadius;
        for (auto c : d.speakers())
        {
            if (c.y - R > d.yMax) continue;
            d.ln (circle (c.x, c.y, R + 3.0f), 0.4f);
            d.ln (circle (c.x, c.y, R), 0.95f);
            d.ln (circle (c.x, c.y, SR - 1.0f), 0.55f);
            d.ln (circle (c.x, c.y, SR - 9.0f), 0.5f);
            for (int i = 0; i < 48; ++i)                        // the pleated edge
                d.ln (between (polar (c.x, c.y, SR - 9.0f, 7.5f * (float) i), polar (c.x, c.y, SR - 1.0f, 7.5f * (float) i)), 0.2f);
            for (int i = 1; i <= 5; ++i) d.ln (circle (c.x, c.y, (SR - 9.0f) * (1.0f - 0.085f * (float) i)), 0.2f);
            // a wide polished cap with a gleam
            d.ln (circle (c.x, c.y, SR * 0.38f), 0.8f);
            d.ln (circle (c.x, c.y, SR * 0.33f), 0.3f);
            for (int i = 0; i < 3; ++i) d.ln (arc (c.x, c.y, SR * (0.27f - 0.045f * (float) i), -75.0f + 6.0f * (float) i, 5.0f - 6.0f * (float) i), 0.6f - 0.14f * (float) i);
            d.screws (c, { 0.0f, 45.0f, 90.0f, 135.0f, 180.0f, 225.0f, 270.0f, 315.0f });
        }
    }

    //==============================================================================
    void brit (const Drawing& d)
    {
        const auto& s = d.s;
        const float lw = d.lw, tC = StackGeometry::topCab;
        auto outline = topFace (d.art, s.cx0, s.cy0, s.cw, tC, tC * 0.22f, lw, d.yMax);
        outline.addPath (cutBelow (roundedBox (d.front(), 8.0f), d.yMax));
        d.body (outline);
        d.ln (roundedBox (d.front(), 8.0f), 0.95f);
        d.ln (roundedBox (d.front().reduced (3.5f), 5.5f), 0.28f);
        // moulded corners: a quarter round with two ribs
        for (int i = 0; i < 4; ++i)
        {
            const float sx = i % 2 == 0 ? 1.0f : -1.0f, sy = i < 2 ? 1.0f : -1.0f, x = sx > 0 ? s.cx0 : s.cx0 + s.cw, y = sy > 0 ? s.cy0 : s.cy0 + s.ch;
            for (float k : { 36.0f, 30.0f, 25.0f })
            {
                juce::Path p;
                p.startNewSubPath (x, y + sy * k);
                p.lineTo (x + sx * k * 0.42f, y + sy * k);
                p.quadraticTo (x + sx * k, y + sy * k, x + sx * k, y + sy * k * 0.42f);
                p.lineTo (x + sx * k, y);
                d.ln (p, k > 35.0f ? 0.8f : 0.35f);
            }
            d.ln (circle (x + sx * 11.0f, y + sy * 11.0f, 2.3f), 0.7f);
        }
        d.feet();

        const auto g = d.grille();
        d.art.fill (cutBelow (roundedBox (g, 5.0f), d.yMax), style::hardwareFace());
        d.ln (roundedBox (g.expanded (3.0f), 7.0f), 0.4f);
        d.ln (roundedBox (g, 5.0f), 0.9f);
        const auto w = g.reduced (4.0f);
        const float R = s.rim(), SR = s.speakerRadius;
        const auto speakers = d.speakers();

        // clouds along the top
        constexpr int billows = 15;
        auto edge = [&] (float x, float size)
        {
            float y = -1.0e6f;
            for (int i = 0; i < billows; ++i)
            {
                const float bx = w.getX() + w.getWidth() * ((float) i + 0.5f + 0.6f * (chance (i, 3, 1) - 0.5f)) / (float) billows, r = (17.0f + 13.0f * chance (i, 3, 2)) * size;
                if (std::abs (x - bx) < r) y = juce::jmax (y, w.getY() - 1.0f + std::sqrt (r * r - (x - bx) * (x - bx)));
            }
            return y;
        };
        for (int k = 0; k < 5; ++k)
        {
            // (piece by piece: no scraps left beside a speaker or in a corner between two billows)
            std::vector<P> piece;
            constexpr int steps = 900;
            for (int i = 0; i <= steps; ++i)
            {
                const float x = w.getX() + w.getWidth() * (float) i / (float) steps;
                const P q (x, edge (x, 1.0f - 0.15f * (float) k));
                const bool shown = w.contains (q) && d.clear (q, 3.0f);
                if (shown) piece.push_back (q);
                if (shown && i < steps) continue;
                if (piece.size() > 1 && piece.back().x - piece.front().x > 14.0f)
                {
                    juce::Path p;
                    p.startNewSubPath (piece.front());
                    for (size_t n = 1; n < piece.size(); ++n) p.lineTo (piece[n]);
                    d.ln (p, k == 0 ? 0.8f : 0.42f - 0.06f * (float) k);
                }
                piece.clear();
            }
        }

        // lightning down between the speakers, a fork of it to either side
        const P c = g.getCentre();
        std::vector<std::vector<P>> bolts;
        auto strike = [&] (P a, P b, int steps, float spread, int seed, float o)
        {
            std::vector<P> v { a };
            for (int i = 1; i < steps; ++i)
                v.push_back (a + (b - a) * ((float) i / (float) steps) + P ((i % 2 == 0 ? -1.0f : 1.0f) * spread * (0.45f + 0.55f * chance (seed, i, 1)), (chance (seed, i, 2) - 0.5f) * 8.0f));
            v.push_back (b);
            juce::Path p;
            for (size_t i = 0; i + 1 < v.size(); ++i)
                p.addPath (keptLine (40, [&] (float t) { return v[i] + (v[i + 1] - v[i]) * t; }, [&] (P q) { return w.contains (q) && d.clear (q, 3.0f); }));
            d.ln (p, o, 1.3f);
            if (const auto shown = cutBelow (p, d.yMax); ! shown.isEmpty()) d.art.halo (shown, 0.55f * o, 5.0f * lw, 6.0f);
            bolts.push_back (v);
            return v;
        };
        const float off = 0.25f * g.getWidth();
        for (float side : { -1.0f, 1.0f })                      // (the middle itself is where two cabs part)
        {
            const auto main = strike ({ c.x + side * 17.0f, edge (c.x + side * 17.0f, 1.0f) }, { c.x + side * 13.0f, w.getBottom() }, 14, 9.0f, side > 0.0f ? 71 : 72, 0.95f);
            strike (main[7], { c.x + side * (off + 6.0f), c.y + 9.0f }, 6, 5.0f, side > 0.0f ? 73 : 74, 0.7f);
        }

        // the rain
        auto wet = [&] (P q)
        {
            if (! w.contains (q) || q.y < edge (q.x, 1.0f) + 6.0f || ! d.clear (q, 6.0f)) return false;
            for (auto& v : bolts)
                for (size_t i = 0; i + 1 < v.size(); ++i)
                    if (juce::Line<float> (v[i], v[i + 1]).findNearestPointTo (q).getDistanceFrom (q) < 6.0f) return false;
            return true;
        };
        int n = 0;
        for (float x = w.getX(); x < w.getRight() + 0.34f * w.getHeight(); x += 9.0f, ++n)
        {
            float y = w.getY() + 30.0f * chance (n, 7, 1);
            for (int k = 0; y < w.getBottom(); ++k)
            {
                const float len = 12.0f + 26.0f * chance (n, k, 2);
                const P a (x - 0.34f * (y - w.getY()), y), b (a.x - 0.34f * len, y + len);
                const auto p = keptLine (30, [a, b] (float t) { return a + (b - a) * t; }, wet);
                if (p.getBounds().getHeight() > 5.0f) d.ln (p, 0.2f + 0.26f * chance (n, k, 3));
                y += len + 7.0f + 13.0f * chance (n, k, 4);
            }
        }

        // the speakers: whirls, turning in to a small cap
        for (auto q : speakers)
        {
            if (q.y - R > d.yMax) continue;
            d.ln (circle (q.x, q.y, R), 0.9f);
            d.ln (circle (q.x, q.y, SR), 0.55f);
            d.ln (circle (q.x, q.y, SR - 4.0f), 0.3f);
            constexpr int arms = 14;
            for (int i = 0; i < arms; ++i)
            {
                const float from = 360.0f * (float) i / (float) arms;
                d.ln (keptLine (60, [&] (float t) { return polar (q.x, q.y, SR * (0.27f + 0.64f * t), from + 150.0f * std::pow (t, 0.75f)); }, [] (P) { return true; }), i % 7 == 0 ? 0.6f : 0.26f);
            }
            d.ln (circle (q.x, q.y, SR * 0.24f), 0.75f);
            d.ln (circle (q.x, q.y, SR * 0.19f), 0.3f);
            d.screws (q, { 45.0f, 135.0f, 225.0f, 315.0f });
        }
    }
}

AmpArt::CabFace AmpArt::CabFace::of (CabModel m, bool impulseResponse)
{
    return { impulseResponse ? CabModel::modern4x12 : m, style::sideColour (m, impulseResponse) };
}

void AmpArt::drawCab (LineArt& a, int side) const
{
    const auto& cab = cabs[(size_t) side];
    a.clear();
    a.setColour (cab.colour);
    const Drawing d { a, cabGeo[(size_t) side], cab.model, line(), opts.cutBelow };
    switch (cab.model)
    {
        case CabModel::reaper4x12: reaper (d); break;
        case CabModel::chime2x12:  chime (d); break;
        case CabModel::glass2x12:  glass (d); break;
        case CabModel::brit4x12:   brit (d); break;
        case CabModel::modern4x12:
        case CabModel::count:
        default:                   modern (d); break;
    }
}

} // namespace stg::art
