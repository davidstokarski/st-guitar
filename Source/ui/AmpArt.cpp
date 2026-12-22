#include "AmpArt.h"
#include "MicArt.h"
#include "Style.h"

namespace stg::art
{

namespace
{
    using P = juce::Point<float>;
    constexpr float twoPi = juce::MathConstants<float>::twoPi;

    juce::Path rr (float x, float y, float w, float h, float r) { return roundedBox ({ x, y, w, h }, r); }
    juce::Path seg (P a, P b) { return segment (a.x, a.y, b.x, b.y); }

    /** What of a path lies above `yMax` (flattened finely). A closed outline cut open at the bottom stays one piece, so it
        still fills as the shape's top part. */
    juce::Path cut (const juce::Path& p, float yMax)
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

    /** The top of a box seen from a little above: its front edge is the front's top edge, its back edge further up and a touch
        narrower, a few lines across it. Returns its outline to fill. */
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
        a.line (cut (edge (y + 2.0f), yMax), 0.9f, lw);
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

    /** Letters engraved round the bottom of a control at radius R, standing towards its middle (centred under it). */
    void underText (LineArt& a, float x, float y, float R, const juce::String& text, juce::Colour ink)
    {
        const auto f = font (4.7f, st::fonts::Weight::medium, 0.1f);
        juce::GlyphArrangement ga;
        ga.addLineOfText (f, text.toUpperCase(), 0.0f, 0.0f);
        const float total = juce::GlyphArrangement::getStringWidth (f, text.toUpperCase());
        juce::Path all;
        for (int i = 0; i < ga.getNumGlyphs(); ++i)
        {
            auto& gl = ga.getGlyph (i);
            if (gl.isWhitespace()) continue;
            juce::Path p;
            gl.createPath (p);
            const float mid = 0.5f * (gl.getLeft() + gl.getRight()), s = mid - 0.5f * total, th = s / R;
            p.applyTransform (juce::AffineTransform::translation (-mid, 0.0f).rotated (-th).translated (x + R * std::sin (th), y + R * std::cos (th)));
            all.addPath (p);
        }
        a.top (all, ink);
    }

    struct Obstacle { float x, r; };

    /** Lines across the front that drift and gather, and part round every control on their way (`flow` in amp5.mjs). */
    std::vector<std::vector<P>> flowLines (float x0, float y0, float w, float rowY, int n, const std::vector<Obstacle>& obs)
    {
        const float top = y0 + 6.0f, bot = rowY - 4.5f, mid = (top + bot) * 0.5f;
        std::vector<std::vector<P>> lines;
        for (int k = 0; k < n; ++k)
        {
            const float yb = top + (bot - top) * (float) k / (float) (n - 1), kf = (float) k;
            std::vector<P> pts;
            pts.reserve (261);
            for (int i = 0; i <= 260; ++i)
            {
                const float t = (float) i / 260.0f, x = x0 + 5.0f + t * (w - 10.0f);
                const float damp = juce::jlimit (0.0f, 1.0f, (rowY - 18.0f - yb) / 36.0f);
                const float waist = 1.0f - 0.3f * std::exp (-std::pow ((t - 0.5f) / 0.14f, 2.0f));
                float y = mid + (yb - mid) * waist
                        + damp * (8.0f * std::sin (twoPi * 1.15f * t + 0.9f + 0.05f * kf) + 3.5f * std::sin (twoPi * 2.6f * t + 2.1f - 0.07f * kf));
                float S = 0.0f;
                for (auto& o : obs) { const float u = (x - o.x) / (o.r * 0.78f); S += o.r * o.r * std::exp (-u * u); }
                const float e = juce::jmin (y - rowY, -0.5f);
                y = rowY - std::sqrt (e * e + S);
                pts.push_back ({ x, y });
            }
            for (int pass = 0; pass < 2; ++pass)
            {
                std::vector<float> q;
                q.reserve (pts.size());
                for (auto& p : pts) q.push_back (p.y);
                for (size_t i = 3; i + 3 < pts.size(); ++i)
                    pts[i].y = (q[i - 3] + 2.0f * q[i - 2] + 3.0f * q[i - 1] + 4.0f * q[i] + 3.0f * q[i + 1] + 2.0f * q[i + 2] + q[i + 3]) / 16.0f;
            }
            lines.push_back (std::move (pts));
        }
        return lines;
    }

    juce::Path polyline (const std::vector<P>& pts)
    {
        juce::Path p;
        p.startNewSubPath (pts.front());
        for (size_t i = 1; i < pts.size(); ++i) p.lineTo (pts[i]);
        return p;
    }

    /** A mask in component coordinates: fully shown up to `from`, gone at `to` (a vertical fade). */
    LineArt::Mask fadeDownMask (float from, float to)
    {
        return [from, to] (juce::Image& m, const juce::AffineTransform& toImage)
        {
            juce::Graphics g (m);
            const auto a = P (0.0f, from).transformedBy (toImage), b = P (0.0f, to).transformedBy (toImage);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white, a, juce::Colours::white.withAlpha (0.0f), b, false));
            g.fillAll();
        };
    }

    /** Multiplies the mask's alpha by a horizontal fade (0 at x0, 1 from 12 % to 88 %, 0 at x1; component coordinates). */
    void fadeAcross (juce::Image& m, const juce::AffineTransform& toImage, float x0, float x1)
    {
        const float a = P (x0, 0.0f).transformedBy (toImage).x, b = P (x1, 0.0f).transformedBy (toImage).x;
        juce::Image::BitmapData d (m, juce::Image::BitmapData::readWrite);
        for (int x = 0; x < d.width; ++x)
        {
            const float t = (((float) x + 0.5f) - a) / juce::jmax (1.0f, b - a);
            const float k = juce::jlimit (0.0f, 1.0f, juce::jmin (t / 0.12f, (1.0f - t) / 0.12f));
            if (k >= 1.0f) continue;
            for (int y = 0; y < d.height; ++y)
                reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y))->multiplyAlpha (k);
        }
    }
}

//==============================================================================
StackGeometry StackGeometry::make (float cx, float floor, float hw)
{
    StackGeometry s;
    s.cx = cx; s.floor = floor; s.hw = hw;
    s.hh = hw / 2.95f;
    s.cw = hw * 1.13f;
    s.ch = s.cw * 0.98f;
    s.cx0 = cx - s.cw * 0.5f;
    s.cy0 = floor - s.ch;
    s.hb = s.cy0 - 9.0f;
    s.hy = s.hb - s.hh;
    s.hx = cx - hw * 0.5f;
    s.fx0 = s.hx + hw * 0.034f;
    s.fw = hw * 0.932f;
    s.gy0 = s.hy + s.hh * 0.094f;
    s.py1 = s.hy + s.hh * 0.92f;
    s.ky = s.hy + s.hh * 0.765f;
    const float b = s.cw * 0.062f;
    s.gx = s.cx0 + b;
    s.gyc = s.cy0 + b;
    s.gw = s.cw - 2.0f * b;
    s.ghh = s.ch - 2.0f * b;
    s.speakerRadius = s.cw * 0.183f;
    const float ox = s.cw * 0.232f, oy = s.ghh * 0.245f, my = s.cy0 + s.ch * 0.5f;
    s.speakers = { P (cx - ox, my - oy), P (cx + ox, my - oy), P (cx - ox, my + oy), P (cx + ox, my + oy) };
    return s;
}

juce::Rectangle<float> StackGeometry::head() const
{
    const float top = hy - topHead * 0.52f - 14.0f;
    return { hx, top, hw, hb + 5.0f - top };
}

juce::Rectangle<float> StackGeometry::cab() const
{
    const float top = cy0 - topCab;
    return { cx0, top, cw, floor + 9.0f - top };
}

int StackGeometry::nearestSpeaker (P p) const
{
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (p.getDistanceFrom (speakers[(size_t) i]) < p.getDistanceFrom (speakers[(size_t) best])) best = i;
    return best;
}

//==============================================================================
AmpArt::AmpArt()
{
    for (int i = 0; i < 2; ++i) mics[(size_t) i].state.colour = style::red();
    mics[1].state.speaker = 3;
}

std::vector<LineArt*> AmpArt::all()
{
    std::vector<LineArt*> v { &head, &flow, &tube, &cabArt, &cabArtRight, &squiggle, &cable, &lamps[0], &lamps[1] };
    for (auto& p : pointers) v.push_back (&p.art);
    for (auto* group : { &toggles, &rockers })
        for (auto& p : *group) v.push_back (&p.art);
    for (auto& m : mics) { v.push_back (&m.art); v.push_back (&m.target); }
    return v;
}

size_t AmpArt::imageBytes() const
{
    size_t total = 0;
    for (auto* a : const_cast<AmpArt*> (this)->all()) total += a->imageBytes();
    return total;
}

std::vector<AmpArt::Control> AmpArt::layout (AmpModel model, const StackGeometry& s)
{
    if (model == AmpModel::reaper) return reaperLayout (s);
    if (model == AmpModel::chime) return chimeLayout (s);
    if (model == AmpModel::glass) return glassLayout (s);
    std::vector<Control> panel;
    const float ky = s.ky, kr = StackGeometry::knobRadius;
    using K = Control::Kind;
    auto add = [&panel] (K kind, const juce::String& id, float x, float y, float r, const juce::String& caption, float value = 0.0f)
    {
        Control c;
        c.kind = kind; c.paramId = id; c.centre = { x, y }; c.radius = r; c.caption = caption; c.value = value;
        panel.push_back (c);
    };
    add (K::jack, ids::ampInput, s.along (18), ky, 9.0f, "Hi", 0.0f);
    add (K::jack, ids::ampInput, s.along (42), ky, 9.0f, "Lo", 1.0f);
    add (K::lamp, {}, s.along (66), ky - 1.0f, 7.5f, {});
    add (K::knob, ids::ampGain, s.along (88), ky, kr + 6.0f, "Gain");
    add (K::toggle, ids::ampBright, s.along (118), ky, 11.0f, "Bright");
    add (K::toggle, ids::ampCrunch, s.along (145), ky, 11.0f, "Crunch");
    const char* names[] = { "Low", "Mid", "High" };
    const juce::String tone[] = { ids::ampLow, ids::ampMid, ids::ampHigh };
    for (int i = 0; i < 3; ++i) add (K::knob, tone[i], s.along (174.0f + (float) i * 32.0f), ky, kr + 6.0f, names[i]);
    const char* power[] = { "Presence", "Resonance", "Master" };
    const juce::String powerIds[] = { ids::ampPresence, ids::ampResonance, ids::ampMaster };
    for (int i = 0; i < 3; ++i) add (K::knob, powerIds[i], s.along (282.0f + (float) i * 34.0f), ky, kr + 6.0f, power[i]);
    add (K::lamp, {}, s.along (392), ky - 1.0f, 7.5f, {});
    add (K::rocker, ids::ampStandby, s.along (418), ky - 1.0f, 10.0f, "Standby");
    add (K::rocker, ids::ampPower, s.along (446), ky - 1.0f, 10.0f, "Power");
    return panel;
}

float AmpArt::knobValue (const AmpParams& a, const juce::String& id) noexcept
{
    const std::pair<const juce::String&, float> knobs[] {
        { ids::ampGain, a.gain }, { ids::ampLow, a.low }, { ids::ampMid, a.mid }, { ids::ampHigh, a.high }, { ids::ampPresence, a.presence },
        { ids::ampResonance, a.resonance }, { ids::ampMaster, a.master },
        { ids::reaperDrive, a.reaper.drive }, { ids::reaperLow, a.reaper.low }, { ids::reaperMid, a.reaper.mid }, { ids::reaperHigh, a.reaper.high },
        { ids::reaperPresence, a.reaper.presence }, { ids::reaperVolume, a.reaper.volume },
        { ids::chimeNormal, a.chime.normal }, { ids::chimeBrilliant, a.chime.brilliant }, { ids::chimeLow, a.chime.low }, { ids::chimeHigh, a.chime.high },
        { ids::chimeCut, a.chime.cut }, { ids::chimeVolume, a.chime.volume },
        { ids::glassGain, a.glass.gain }, { ids::glassLow, a.glass.low }, { ids::glassMid, a.glass.mid }, { ids::glassHigh, a.glass.high },
        { ids::glassReverb, a.glass.reverb }, { ids::glassSpeed, a.glass.speed }, { ids::glassDepth, a.glass.depth }, { ids::glassVolume, a.glass.volume } };
    for (auto& k : knobs)
        if (k.first == id) return k.second;
    return 0.0f;
}

bool AmpArt::toggleValue (const AmpParams& a, const juce::String& id) noexcept
{
    return id == ids::ampBright ? a.bright : id == ids::ampCrunch ? a.crunch : id == ids::glassBright && a.glass.bright;
}

/** The controls of the head that is on the cab now; every piece of them is to be drawn again. */
void AmpArt::layPanel()
{
    ampColour = style::ampColour (amp.model);
    panel = layout (amp.model, geo);
    const auto knobs = std::count_if (panel.begin(), panel.end(), [] (const Control& c) { return c.kind == Control::Kind::knob; });
    pointers.assign ((size_t) knobs, {});
    for (auto* group : { &toggles, &rockers })
        for (auto& p : *group) { p.key = -1.0e9f; p.art.clear(); }
    flowKey = -1.0f;
}

void AmpArt::build (const Options& o)
{
    opts = o;
    geo = StackGeometry::make (o.cx, o.floor, o.hw);
    layPanel();
    cableInput = -1;
    ampBuilt = false;
    cabBuilt = false;
    for (auto& m : mics) m.built = false;

    buildHead();
    const auto keep = amp;
    setAmp (keep);
    buildCab();
    for (int side = 0; side < 2; ++side) if (opts.mics) buildMic (side);
    for (auto* a : all()) a->setTransform (toView);
    applyMasks();
}

//==============================================================================
void AmpArt::buildBody()
{
    const auto& s = geo;
    const float cx = s.cx, hx = s.hx, hy = s.hy, hw = s.hw, hh = s.hh, tH = StackGeometry::topHead, lw = line();
    // the body: its top seen from above, the outline, filled dark, a soft glow round it
    const auto top = topFace (head, hx, hy, hw, tH, tH * 0.22f, lw, 1.0e6f);
    auto outline = top;
    outline.addPath (rr (hx, hy, hw, hh, 11.0f));
    head.fill (outline, style::ampFace (amp.model));
    head.halo (outline, 0.26f, line (5.0f), 8.0f);

    // the handle lies on the top: two caps and the strap arching up from them
    const float hl = hw * 0.15f, hm = hy - tH * 0.52f;
    head.line (rr (cx - hl - 10.0f, hm - 4.0f, 20.0f, 8.0f, 3.0f), 0.8f, lw);
    head.line (rr (cx + hl - 10.0f, hm - 4.0f, 20.0f, 8.0f, 3.0f), 0.8f, lw);
    for (auto [dy, peak, o] : { std::tuple { -1.0f, -19.0f, 0.85f }, std::tuple { 3.0f, -14.0f, 0.45f } })
    {
        juce::Path p;
        p.startNewSubPath (cx - hl + 9.0f, hm + dy);
        p.quadraticTo (cx, hm + peak, cx + hl - 9.0f, hm + dy);
        head.line (p, o, lw);
    }

    head.line (rr (hx, hy, hw, hh, 11.0f), 0.95f, lw);
    head.line (rr (hx + 3.5f, hy + 3.5f, hw - 7.0f, hh - 7.0f, 8.5f), 0.3f, lw);
    {
        ContourOptions co;
        co.count = 5;
        co.step = 1.2f;
        const auto front = juce::Rectangle<float> (s.fx0 - 2.0f, s.gy0 - 2.0f, s.fw + 4.0f, s.py1 - s.gy0 + 4.0f);
        const auto body = juce::Rectangle<float> (hx + 5.0f, hy + 5.0f, hw - 10.0f, hh - 10.0f);
        for (auto& l : contours ({ hx, hy, hw, hh }, [body] (float x, float y) { return sdRoundRect (x, y, body, 8.0f); },
                                 [front] (float x, float y) { return sdRoundRect (x, y, front, 5.0f); }, co))
            head.line (l.path, 0.3f - 0.12f * l.level, lw);
    }
    for (float x : { hx + hw * 0.07f, hx + hw * 0.87f }) head.line (rr (x, s.hb, hw * 0.06f, 5.0f, 2.0f), 0.6f, lw);
}

void AmpArt::buildHead()
{
    ++bigBuildCount;
    head.clear();
    head.setColour (ampColour);
    switch (amp.model)
    {
        case AmpModel::reaper: buildReaperHead(); return;
        case AmpModel::chime:  buildChimeHead(); return;
        case AmpModel::glass:  buildGlassHead(); return;
        case AmpModel::tight: case AmpModel::count: default: break;
    }
    const auto& s = geo;
    const float lw = line();
    const auto ink = style::ink (ampColour, 0.7f);

    buildBody();
    // the front sits a little in: from above you see the floor of the recess
    head.line (rr (s.fx0, s.gy0, s.fw, s.py1 - s.gy0, 4.0f), 0.9f, lw);
    {
        juce::Path p;
        p.startNewSubPath (s.fx0 + 0.5f, s.py1 - 0.5f);
        p.lineTo (s.fx0 + 4.0f, s.py1 - 3.0f);
        p.lineTo (s.fx0 + s.fw - 4.0f, s.py1 - 3.0f);
        p.lineTo (s.fx0 + s.fw - 0.5f, s.py1 - 0.5f);
        head.line (p, 0.35f, lw);
    }
    // the valves' light behind the front
    const float by = (s.gy0 + s.ky) * 0.5f;
    head.halo (rr (s.fx0 + 40.0f, by - 16.0f, s.fw - 80.0f, 32.0f, 16.0f), 0.13f, 32.0f, 30.0f);

    // what of the controls never moves: scales, bodies, sockets, bezels, the names
    for (auto& c : panel)
    {
        const float x = c.centre.x, y = c.centre.y;
        switch (c.kind)
        {
            case Control::Kind::knob:
            {
                const float r = StackGeometry::knobRadius, fy = y + 2.8f;
                for (int i = 0; i <= 10; ++i)
                {
                    const float an = knobAngle ((float) i / 10.0f);
                    head.line (seg (polar (x, y, r + 3.6f, an), polar (x, y, r + (i % 5 != 0 ? 4.9f : 6.0f), an)), i % 5 != 0 ? 0.3f : 0.55f, lw);
                }
                head.line (arc (x, y, r, -90.0f, 90.0f), 0.55f, lw);
                head.line (segment (x - r, y, x - r, fy), 0.55f, lw);
                head.line (segment (x + r, y, x + r, fy), 0.55f, lw);
                for (int an = -72; an <= 72; an += 12) head.line (seg (polar (x, y, r, (float) an), polar (x, fy, r, (float) an)), 0.26f, lw);
                head.line (circle (x, fy, r), 0.95f, lw);
                head.line (circle (x, fy, r * 0.74f), 0.42f, lw);
                head.line (circle (x, fy, r * 0.5f), 0.26f, lw);
                head.line (circle (x, fy, r * 0.27f), 0.18f, lw);
                head.line (arc (x, fy, r * 0.87f, -70.0f, -15.0f), 0.6f, lw);
                underText (head, x, y, r + 10.4f, c.caption, ink);
                break;
            }
            case Control::Kind::jack:
            {
                const float fy = y + 1.8f;
                head.line (hexagon (x, y, 6.0f), 0.6f, lw);
                head.line (arc (x, y, 4.0f, -90.0f, 90.0f), 0.5f, lw);
                head.line (segment (x - 4.0f, y, x - 4.0f, fy), 0.5f, lw);
                head.line (segment (x + 4.0f, y, x + 4.0f, fy), 0.5f, lw);
                head.line (circle (x, fy, 4.0f), 0.85f, lw);
                head.line (circle (x, fy, 2.4f), 0.5f, lw);
                head.line (circle (x, fy, 1.2f), 0.3f, lw);
                underText (head, x, y, 11.6f, c.caption, ink);
                break;
            }
            case Control::Kind::lamp:
            {
                head.line (hexagon (x, y, 4.6f), 0.55f, lw);
                head.line (circle (x, y + 1.0f, 3.2f), 0.85f, lw);
                head.line (circle (x, y + 1.0f, 1.9f), 0.45f, lw);
                for (int i = 0; i < 6; ++i)
                    head.line (seg (polar (x, y + 1.0f, 1.9f, (float) (i * 60 + 30)), polar (x, y + 1.0f, 3.2f, (float) (i * 60 + 30))), 0.3f, lw);
                break;
            }
            case Control::Kind::toggle:                 // straight under it, as under the switches on the right
            case Control::Kind::rocker:
                head.text (c.caption.toUpperCase(), x, y + 16.0f, font (4.7f, st::fonts::Weight::medium, 0.1f), ink, juce::Justification::horizontallyCentred);
                break;
        }
    }

    // the lamps' light (shown as bright as the lamp is)
    int lamp = 0;
    for (auto& c : panel)
    {
        if (c.kind != Control::Kind::lamp || lamp > 1) continue;
        auto& a = lamps[(size_t) lamp++];
        a.clear();
        a.setColour (ampColour);
        const float x = c.centre.x, y = c.centre.y + 1.0f;
        juce::ColourGradient light (ampColour.withAlpha (0.45f + 0.35f * 0.7f), x, y, ampColour.withAlpha (0.0f), x + 10.0f, y, true);
        light.addColour (0.35, ampColour.withAlpha (0.25f));
        a.top (circle (x, y, 10.0f), light);
    }
}

void AmpArt::buildFlow()
{
    ++bigBuildCount;
    flow.clear();
    tube.clear();
    flow.setColour (ampColour);
    tube.setColour (ampColour);
    switch (amp.model)
    {
        case AmpModel::reaper: buildReaperFlow(); return;
        case AmpModel::chime:  buildChimeFlow(); return;
        case AmpModel::glass:  buildGlassFlow(); return;
        case AmpModel::tight: case AmpModel::count: default: break;
    }
    const auto& s = geo;
    std::vector<Obstacle> obs;
    for (auto& c : panel)
    {
        const float r = c.kind == Control::Kind::knob ? StackGeometry::knobRadius + 8.5f
                      : c.kind == Control::Kind::jack ? 9.0f
                      : c.kind == Control::Kind::lamp ? 7.5f
                      : c.kind == Control::Kind::rocker ? 11.0f
                      : (c.paramId == ids::ampBright ? amp.bright : amp.crunch) ? 11.5f : 8.5f;
        obs.push_back ({ c.centre.x, r });
    }
    const auto lines = flowLines (s.fx0, s.gy0, s.fw, s.ky, 12, obs);
    for (size_t k = 0; k < lines.size(); ++k)
    {
        const float u = (float) k / (float) (lines.size() - 1);
        const auto p = polyline (lines[k]);
        flow.line (p, 0.4f - 0.12f * std::abs (u - 0.45f), line());
        tube.halo (p, 0.95f, line(), 0.2f);
    }
}

void AmpArt::buildCab()
{
    ++bigBuildCount;
    cabArt.clear();
    cabArt.setColour (cabLeft.isTransparent() ? style::red() : cabLeft);
    const auto& s = geo;
    const float lw = line(), y = opts.cutBelow, tC = StackGeometry::topCab;
    auto ln = [&] (const juce::Path& p, float o) { if (p.getBounds().getY() < y) cabArt.line (cut (p, y), o, lw); };

    const auto top = topFace (cabArt, s.cx0, s.cy0, s.cw, tC, tC * 0.22f, lw, y);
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
    outline.addPath (cut (rr (s.cx0, s.cy0, s.cw, s.ch, 10.0f), y));
    cabArt.fill (outline, style::hardwareFace());
    cabArt.halo (outline, 0.26f, line (5.0f), 8.0f);
    if (s.floor + 8.0f < y)
    {
        juce::Path floorGlow;
        floorGlow.addEllipse (s.cx - s.cw * 0.6f, s.floor + 8.0f - 18.0f, s.cw * 1.2f, 36.0f);
        cabArt.halo (floorGlow, 0.22f, 36.0f, 30.0f);
    }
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
    for (float x : { s.cx0 + s.cw * 0.08f, s.cx0 + s.cw * 0.84f }) ln (rr (x, s.cy0 + s.ch, s.cw * 0.08f, 9.0f, 3.0f), 0.6f);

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
    for (auto c : s.speakers)
    {
        if (c.y - SR - 6.0f > y) continue;
        ln (circle (c.x, c.y, SR + 6.0f), 0.85f);
        ln (circle (c.x, c.y, SR), 0.55f);
        ln (circle (c.x, c.y, SR - 5.0f), 0.3f);
        for (int i = 1; i <= 9; ++i) ln (circle (c.x, c.y, (SR - 5.0f) * (1.0f - (float) i * 0.075f)), 0.24f - 0.015f * (float) i);
        ln (circle (c.x, c.y, SR * 0.26f), 0.45f);
        ln (circle (c.x, c.y, SR * 0.21f), 0.2f);
        for (float an : { 45.0f, 135.0f, 225.0f, 315.0f })
        {
            const auto q = polar (c.x, c.y, SR + 6.0f, an);
            if (q.y > y) continue;
            cabArt.top (circle (q.x, q.y, 3.4f), style::hardwareFace());
            cabArt.topStroke (circle (q.x, q.y, 3.4f), style::rest (cabArt.getColour()).withAlpha (0.8f), line (0.9f));
            cabArt.top (circle (q.x, q.y, 1.0f), style::rest (cabArt.getColour()).withAlpha (0.7f));
        }
    }

    // the halves (same drawing, the right one in its own colour), the wavy line between them
    cabArtRight = cabArt;
    cabArtRight.setColour (cabRight.isTransparent() ? style::red() : cabRight);
    cabArtRight.release();
    squiggle.clear();
    const auto w = wavyLine();
    squiggle.topStroke (w, style::hardwareFace(), 7.0f);
    squiggle.topStroke (w, style::lines().interpolatedWith (style::text(), 0.5f).withAlpha (0.75f), 1.2f);
    cabBuilt = true;
}

juce::Path AmpArt::wavyLine() const
{
    const auto& s = geo;
    const float y0 = s.cy0 - 8.45f, y1 = s.floor + 2.0f;
    juce::Path p;
    p.startNewSubPath (s.cx, y0);
    for (float yy = y0 + 2.0f; yy <= y1 + 0.01f; yy += 2.0f)
        p.lineTo (s.cx + 5.0f * std::sin ((yy - y0) / 17.0f * juce::MathConstants<float>::pi), yy);
    return p;
}

juce::Path AmpArt::splitRight() const
{
    const auto& s = geo;
    auto p = wavyLine();
    const auto end = p.getCurrentPosition();
    p.lineTo (end.x, s.floor + 62.0f);
    p.lineTo (s.cx + 800.0f, s.floor + 62.0f);
    p.lineTo (s.cx + 800.0f, s.cy0 - 44.45f);
    p.lineTo (s.cx + 242.0f * s.cw / 542.4f, s.cy0 - 44.45f);
    p.lineTo (s.cx + 242.0f * s.cw / 542.4f, s.cy0 - 8.45f);
    p.closeSubPath();
    return p;
}

void AmpArt::buildCable()
{
    cable.clear();
    cable.setColour (ampColour);
    const auto& s = geo;
    float jx = s.along (18.0f), ky = s.ky;
    for (auto& c : panel)                                       // into the input chosen, or the only one there is
        if (c.kind == Control::Kind::jack && (juce::approximatelyEqual (c.value, 0.0f) || (int) amp.input == (int) c.value)) { jx = c.centre.x; ky = c.centre.y; }
    juce::Path p;
    p.startNewSubPath (jx, ky + 2.0f);
    P c2 (s.hx - 8.0f, s.hb - 2.0f), at (s.cx0 - 10.0f, s.cy0 + 30.0f);
    p.cubicTo ({ jx - 2.0f, ky + 24.0f }, c2, at);
    // two smooth curves: the first control point mirrors the last one
    for (auto [next, to] : { std::pair { P (s.cx0 - 16.0f, s.cy0 + s.ch * 0.4f), P (s.cx0 - 18.0f, s.cy0 + s.ch * 0.75f) },
                             std::pair { P (s.cx0 - 40.0f, s.floor + 5.0f), P (s.cx0 - 150.0f, s.floor + 6.0f) } })
    {
        const P c1 = at * 2.0f - c2;
        p.cubicTo (c1, next, to);
        c2 = next;
        at = to;
    }
    const auto shown = cut (p, opts.cutBelow);
    cable.topStroke (shown, style::lines().withAlpha (0.7f), line (5.0f));
    cable.topStroke (shown, style::hardwareFace(), line (3.2f));
}

//==============================================================================
bool AmpArt::setAmp (const AmpParams& a)
{
    const bool modelChanged = ampBuilt && a.model != amp.model;
    amp = a;
    if (panel.empty()) return false;                            // build() shows it
    bool changed = modelChanged;
    if (modelChanged)
    {
        layPanel();
        buildHead();
        head.setTransform (toView);
        for (auto& l : lamps) l.setTransform (toView);
    }
    const float lw = line();
    // the knobs' pointers
    int k = 0, t = 0, r = 0;
    for (auto& c : panel)
    {
        const float x = c.centre.x, y = c.centre.y;
        if (c.kind == Control::Kind::knob && k < (int) pointers.size())
        {
            auto& piece = pointers[(size_t) k++];
            const float v = juce::jlimit (0.0f, 1.0f, knobValue (a, c.paramId) / 10.0f);
            if (juce::approximatelyEqual (piece.key, v)) continue;
            piece.key = v;
            changed = true;
            piece.art.clear();
            piece.art.setColour (ampColour);
            if (a.model == AmpModel::reaper) reaperPointer (piece.art, c, v);
            else if (a.model == AmpModel::chime) chimePointer (piece.art, c, v);
            else if (a.model == AmpModel::glass) glassPointer (piece.art, c, v);
            else
            {
                const float r0 = StackGeometry::knobRadius, fy = y + 2.8f, an = knobAngle (v);
                piece.art.line (seg (polar (x, fy, r0 * 0.22f, an), polar (x, fy, r0 * 0.93f, an)), 0.95f, lw);
            }
            piece.art.setTransform (toView);
        }
        else if (c.kind == Control::Kind::toggle && t < 2)
        {
            auto& piece = toggles[(size_t) t++];
            const bool on = toggleValue (a, c.paramId);
            if (juce::approximatelyEqual (piece.key, on ? 1.0f : 0.0f)) continue;
            piece.key = on ? 1.0f : 0.0f;
            changed = true;
            piece.art.clear();
            piece.art.setColour (ampColour);
            // a round nut, and the lever standing straight up (on) or down out of its middle: the same both ways
            constexpr float base = 1.25f, tip = 2.0f, length = 8.2f, pi = juce::MathConstants<float>::pi;
            const float sgn = on ? -1.0f : 1.0f, ty = y + sgn * length;
            piece.art.line (circle (x, y, 4.9f), 0.7f, lw);
            piece.art.line (circle (x, y, 3.3f), 0.34f, lw);
            juce::Path lever;
            lever.addCentredArc (x, y, base, base, 0.0f, on ? 0.5f * pi : -0.5f * pi, on ? 1.5f * pi : 0.5f * pi, true);
            lever.addCentredArc (x, ty, tip, tip, 0.0f, on ? -0.5f * pi : 0.5f * pi, on ? 0.5f * pi : 1.5f * pi);
            lever.closeSubPath();
            piece.art.fill (lever, style::hardwareFace());
            piece.art.line (lever, 0.95f, lw);
            piece.art.line (segment (x, y + sgn * 1.6f, x, ty - sgn * 0.6f), 0.3f, lw);
            piece.art.setTransform (toView);
        }
        else if (c.kind == Control::Kind::rocker && r < 2)
        {
            auto& piece = rockers[(size_t) r++];
            const bool on = c.paramId == ids::ampStandby ? ! a.standby : a.power;          // up: playing
            if (juce::approximatelyEqual (piece.key, on ? 1.0f : 0.0f)) continue;
            piece.key = on ? 1.0f : 0.0f;
            changed = true;
            piece.art.clear();
            piece.art.setColour (ampColour);
            auto& pa = piece.art;
            if (a.model == AmpModel::reaper)
            {
                reaperRocker (pa, c, on);
                pa.setTransform (toView);
                continue;
            }
            pa.line (rr (x - 5.5f, y - 8.5f, 11.0f, 17.0f, 2.2f), 0.85f, lw);
            pa.line (rr (x - 3.8f, y - 6.8f, 7.6f, 12.4f, 1.6f), 0.45f, lw);
            pa.line (segment (x - 3.8f, y + 6.8f, x + 3.8f, y + 6.8f), 0.3f, lw);
            pa.line (segment (x - 3.8f, y - 0.4f, x + 3.8f, y - 0.4f), 0.3f, lw);
            const float tt = on ? y - 6.8f : y - 0.4f;
            for (int i = 1; i <= 3; ++i) pa.line (segment (x - 3.0f, tt + (float) i * 1.6f, x + 3.0f, tt + (float) i * 1.6f), 0.22f, lw);
            pa.line (segment (x, y - 5.4f, x, y - 2.2f), on ? 0.85f : 0.4f, lw);
            pa.line (circle (x, y + 3.0f, 1.4f), on ? 0.4f : 0.85f, lw);
            pa.setTransform (toView);
        }
    }
    // the lines of the front part round the toggles as they stand
    const float fk = a.model == AmpModel::tight ? (a.bright ? 1.0f : 0.0f) + (a.crunch ? 2.0f : 0.0f) : 0.0f;
    if (! juce::approximatelyEqual (fk, flowKey))
    {
        changed = true;
        flowKey = fk;
        buildFlow();
        flow.setTransform (toView);
        tube.setTransform (toView);
        applyMasks();
    }
    // the cable goes into the input chosen
    if (! ampBuilt || modelChanged || cableInput != (int) a.input)
    {
        changed = true;
        cableInput = (int) a.input;
        buildCable();
        cable.setTransform (toView);
        applyMasks();
    }
    ampBuilt = true;
    return changed;
}

bool AmpArt::setCab (juce::Colour left, juce::Colour right, bool s)
{
    if (left == cabLeft && right == cabRight && s == split) return false;
    cabLeft = left;
    cabRight = right;
    split = s;
    if (cabArt.getColour() != left) cabArt.setColour (left);
    if (cabArtRight.getColour() != right) cabArtRight.setColour (right);
    return true;
}

bool AmpArt::setMic (int side, const Mic& m)
{
    auto& piece = mics[(size_t) side];
    if (piece.built && piece.state == m) return false;
    piece.state = m;
    if (opts.mics && ! panel.empty()) buildMic (side);
    return true;
}

void AmpArt::setTarget (int side, int speaker)
{
    auto& piece = mics[(size_t) side];
    if (piece.targetSpeaker == speaker) return;
    piece.targetSpeaker = speaker;
    piece.target.clear();
    if (speaker >= 0 && speaker < 4)
    {
        piece.target.setColour (piece.state.colour);
        const auto c = geo.speakers[(size_t) speaker];
        const auto ring = circle (c.x, c.y, geo.rim());
        piece.target.halo (ring, 0.3f, line (5.0f), 8.0f);
        piece.target.lit (ring, 1.4f);
        piece.target.setTransform (toView);
    }
}

void AmpArt::buildMic (int side)
{
    auto& piece = mics[(size_t) side];
    auto& a = piece.art;
    const auto& m = piece.state;
    a.clear();
    a.setColour (m.colour);
    const auto centre = micCentre (side);
    if (m.hot) a.shadow (micSilhouette (m.model, centre, micTilt (side), micScale), m.colour.withAlpha (0.35f), 7.0f);
    micDrawing (a, m.model, centre, micTilt (side), micScale, m.hot ? style::white() : style::pointer(), line());
    // the tag: L or R in a ring of the side's colour
    const auto t = tagCentre (side);
    juce::Path ring;
    juce::PathStrokeType (4.0f).createStrokedPath (ring, circle (t.x, t.y, 11.0f));
    a.shadow (ring, m.colour.withAlpha (0.5f), 3.0f);
    a.top (circle (t.x, t.y, 11.0f), style::hardwareFace().withAlpha (0.9f));
    a.topStroke (circle (t.x, t.y, 11.0f), m.colour.withAlpha (0.75f), 1.3f);
    a.text (side == 0 ? "L" : "R", t.x, t.y + 4.6f, font (12.5f, st::fonts::Weight::bold), style::text(), juce::Justification::horizontallyCentred);
    a.setTransform (toView);
    piece.built = true;
}

//==============================================================================
P AmpArt::micAnchor (int side) const
{
    const auto& m = mics[(size_t) side].state;
    const auto c = geo.speakers[(size_t) juce::jlimit (0, 3, m.speaker)];
    return polar (c.x, c.y, juce::jlimit (0.0f, 1.0f, m.position) * geo.rim(), m.angle);
}

P AmpArt::micCentre (int side) const
{
    const auto v = P (0.0f, micCapsuleY * micScale).transformedBy (juce::AffineTransform::rotation (juce::degreesToRadians (micTilt (side))));
    return micAnchor (side) - v;
}

P AmpArt::tagCentre (int side) const
{
    return micCentre (side) + P (side == 0 ? -30.0f : 30.0f, -36.0f);
}

juce::Path AmpArt::micHitArea (int side) const
{
    auto p = micSilhouette (mics[(size_t) side].state.model, micCentre (side), micTilt (side), micScale);
    const auto t = tagCentre (side);
    p.addEllipse (t.x - 13.0f, t.y - 13.0f, 26.0f, 26.0f);
    return p;
}

void AmpArt::placeFor (P anchor, int& speaker, float& position, float& angle) const
{
    speaker = geo.nearestSpeaker (anchor);
    const auto d = anchor - geo.speakers[(size_t) speaker];
    position = juce::jlimit (0.0f, 1.0f, d.getDistanceFromOrigin() / geo.rim());
    angle = d.getDistanceFromOrigin() < 0.01f ? mics[0].state.angle : juce::radiansToDegrees (std::atan2 (d.x, -d.y));
}

juce::Path AmpArt::headOutline() const
{
    const auto& s = geo;
    juce::Path p;
    const float tH = StackGeometry::topHead;
    p.addRoundedRectangle (s.hx, s.hy - tH, s.hw, s.hh + tH + 5.0f, 11.0f);
    return p;
}

//==============================================================================
void AmpArt::setTransform (const juce::AffineTransform& t)
{
    if (t == toView && ! head.isEmpty()) return;
    toView = t;
    for (auto* a : all()) a->setTransform (t);
    applyMasks();
}

void AmpArt::setFadeDown (float from, float to)
{
    if (juce::approximatelyEqual (from, fadeFrom) && juce::approximatelyEqual (to, fadeTo)) return;
    fadeFrom = from;
    fadeTo = to;
    applyMasks();
}

void AmpArt::applyMasks()
{
    const auto& s = geo;
    // the front's lines fade at both ends; the valves' light on them is brightest in the middle
    const float x0 = P (s.fx0, 0.0f).transformedBy (toView).x, x1 = P (s.fx0 + s.fw, 0.0f).transformedBy (toView).x;
    flow.setMask ([x0, x1] (juce::Image& m, const juce::AffineTransform& toImage)
    {
        { juce::Graphics g (m); g.fillAll (juce::Colours::white); }
        fadeAcross (m, toImage, x0, x1);
    });
    const auto centre = P (s.cx, (s.gy0 + s.ky) * 0.5f).transformedBy (toView), edge = P (s.cx + s.fw * 0.5f, (s.gy0 + s.ky) * 0.5f).transformedBy (toView);
    if (amp.model != AmpModel::tight) tube.setMask ({});
    else tube.setMask ([x0, x1, centre, edge] (juce::Image& m, const juce::AffineTransform& toImage)
    {
        {
            juce::Graphics g (m);
            juce::ColourGradient light (juce::Colours::white, centre.transformedBy (toImage), juce::Colours::white.withAlpha (0.0f), edge.transformedBy (toImage), true);
            light.addColour (0.6, juce::Colours::white.withAlpha (0.35f / 0.95f));
            g.setGradientFill (light);
            g.fillAll();
        }
        fadeAcross (m, toImage, x0, x1);
    });
    const LineArt::Mask down = fadeTo > fadeFrom ? fadeDownMask (fadeFrom, fadeTo) : LineArt::Mask {};
    cabArt.setMask (down);
    cabArtRight.setMask (down);
    cable.setMask (down);
}

void AmpArt::paint (juce::Graphics& g, const Levels& lv)
{
    // the cab: whole, or its halves either side of the wavy line
    if (split)
    {
        const auto right = splitRight();
        {
            juce::Graphics::ScopedSaveState state (g);
            juce::Path left;
            left.addRectangle (-1.0e4f, -1.0e4f, 2.0e4f, 2.0e4f);
            left.addPath (right);
            left.setUsingNonZeroWinding (false);
            g.reduceClipRegion (left, toView);
            cabArt.paint (g, lv.sides[0]);
        }
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (right, toView);
            cabArtRight.paint (g, lv.sides[1]);
        }
        squiggle.paint (g, 0.0f);
    }
    else cabArt.paint (g, juce::jmax (lv.sides[0], lv.sides[1]));

    // the head and what is on it
    head.paint (g, lv.amp);
    flow.paint (g, lv.amp);
    tube.paint (g, lv.amp);
    tube.paint (g, lv.amp);
    for (auto& p : pointers) p.art.paint (g, lv.amp);
    for (auto& p : toggles) p.art.paint (g, lv.amp);
    for (auto& p : rockers) p.art.paint (g, lv.amp);
    if (lv.lamp > 0.002f)
        for (auto& l : lamps)
        {
            if (l.isEmpty()) continue;
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (l.getBounds().transformedBy (toView).getSmallestIntegerContainer().expanded (1));
            if (lv.lamp >= 0.998f) l.paint (g, 1.0f);
            else
            {
                g.beginTransparencyLayer (lv.lamp);
                l.paint (g, 1.0f);
                g.endTransparencyLayer();
            }
        }
    cable.paint (g, 0.0f);

    // the mics, over everything
    if (! opts.mics) return;
    for (int side = 0; side < 2; ++side)
    {
        auto& m = mics[(size_t) side];
        const float a = lv.micAlpha[(size_t) side];
        m.target.paint (g, lv.sides[(size_t) side]);
        if (a <= 0.002f || m.art.isEmpty()) continue;
        if (a >= 0.998f) { m.art.paint (g, lv.sides[(size_t) side]); continue; }
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (m.art.getBounds().transformedBy (toView).getSmallestIntegerContainer().expanded (1));
        g.beginTransparencyLayer (a);
        m.art.paint (g, lv.sides[(size_t) side]);
        g.endTransparencyLayer();
    }
}

} // namespace stg::art
