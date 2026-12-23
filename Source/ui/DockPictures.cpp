#include "Dock.h"
#include "AmpArtKit.h"

// The small amps and cabs of the dock.
namespace stg
{

namespace
{
    using namespace art;
    using P = juce::Point<float>;

    juce::Path rr (float x, float y, float w, float h, float r) { return roundedBox ({ x, y, w, h }, r); }
    juce::Path cutCorners (juce::Rectangle<float> r, float c)
    {
        juce::Path p;
        p.startNewSubPath (r.getX() + c, r.getY());
        for (auto q : { P (r.getRight() - c, r.getY()), P (r.getRight(), r.getY() + c), P (r.getRight(), r.getBottom() - c), P (r.getRight() - c, r.getBottom()),
                        P (r.getX() + c, r.getBottom()), P (r.getX(), r.getBottom() - c), P (r.getX(), r.getY() + c) }) p.lineTo (q);
        p.closeSubPath();
        return p;
    }
    juce::Path ring (P c, float r, int sides)
    {
        juce::Path p;
        for (int i = 0; i < sides; ++i)
        {
            const auto q = polar (c.x, c.y, r, 360.0f * ((float) i + 0.5f) / (float) sides);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }
}

DockPicture DockPicture::of (AmpModel model)
{
    DockPicture m;
    constexpr float w = 96.0f, h = 40.0f, y = -h;
    m.size = { w, h + 6.0f };
    m.face = style::ampFace (model);
    const bool reaper = model == AmpModel::reaper;
    m.outline = reaper ? cutCorners ({ -w / 2, y, w, h }, 7.0f) : rr (-w / 2, y, w, h, 6.0f);
    m.line (m.outline, 1.0f);
    juce::Path handle;
    handle.startNewSubPath (-14.0f, y);
    if (reaper) { handle.lineTo (-10.0f, y - 5.5f); handle.lineTo (10.0f, y - 5.5f); handle.lineTo (14.0f, y); }
    else handle.cubicTo (-14.0f, y - 7.0f, 14.0f, y - 7.0f, 14.0f, y);
    m.line (handle, 1.0f);
    const juce::Rectangle<float> win (-w / 2 + 5.0f, y + 5.0f, w - 10.0f, 18.0f);
    switch (model)
    {
        case AmpModel::reaper:
        {
            m.line (cutCorners (win, 3.0f), 0.5f);
            juce::Path blade;
            blade.startNewSubPath (-27.0f, y + 20.5f);
            blade.cubicTo (-18.0f, y + 11.0f, 4.0f, y + 6.0f, 22.0f, y + 8.0f);
            blade.lineTo (23.0f, y + 12.0f);
            blade.cubicTo (6.0f, y + 9.5f, -12.0f, y + 13.0f, -27.0f, y + 20.5f);
            blade.closeSubPath();
            m.line (blade, 0.9f);
            m.line (segment (22.0f, y + 6.5f, 28.0f, y + 23.0f), 0.6f);
            break;
        }
        case AmpModel::chime:
        {
            // the lattice, and the bell in the middle of it
            m.line (roundedBox (win, 3.0f), 0.5f);
            for (int side = -1; side <= 1; side += 2)
                for (int j = 0; j < 14; ++j)
                {
                    const float x0 = win.getX() + 4.0f + (float) j * 6.5f, x1 = x0 + (float) side * 9.0f;
                    if (juce::jmin (x0, x1) < win.getX() + 1.0f || juce::jmax (x0, x1) > win.getRight() - 1.0f || std::abs (0.5f * (x0 + x1)) < 14.0f) continue;
                    m.line (segment (x0, win.getY() + 1.5f, x1, win.getBottom() - 1.5f), 0.4f);
                }
            juce::Path bell;
            bell.startNewSubPath (-7.0f, y + 19.5f);
            bell.cubicTo (-4.0f, y + 17.0f, -5.5f, y + 8.0f, 0.0f, y + 8.0f);
            bell.cubicTo (5.5f, y + 8.0f, 4.0f, y + 17.0f, 7.0f, y + 19.5f);
            bell.closeSubPath();
            m.line (bell, 0.95f);
            break;
        }
        case AmpModel::glass:
        {
            // cut glass: facets from edge to edge
            m.line (roundedBox (win, 2.0f), 0.6f);
            const std::array<float, 9> up { 0.0f, 0.10f, 0.24f, 0.37f, 0.49f, 0.62f, 0.75f, 0.88f, 1.0f }, down { 0.05f, 0.17f, 0.30f, 0.44f, 0.56f, 0.68f, 0.82f, 0.95f, 1.0f };
            for (size_t j = 0; j + 1 < up.size(); ++j)
            {
                const float a0 = win.getX() + win.getWidth() * up[j], b0 = win.getX() + win.getWidth() * down[j], a1 = win.getX() + win.getWidth() * up[j + 1];
                m.line (segment (a0, win.getY(), b0, win.getBottom()), j % 3 == 1 ? 0.8f : 0.45f);
                m.line (segment (b0, win.getBottom(), a1, win.getY()), j % 3 == 2 ? 0.8f : 0.45f);
            }
            break;
        }
        case AmpModel::brit:
        {
            // clouds, and a stroke of lightning out of them
            m.line (roundedBox (win, 3.0f), 0.5f);
            juce::Path cloud;
            cloud.startNewSubPath (win.getX() + 1.0f, y + 9.0f);
            for (auto [x, deep] : { std::pair { -28.0f, 13.0f }, { -15.0f, 11.5f }, { 2.0f, 14.0f }, { 15.0f, 11.5f }, { 28.0f, 13.5f }, { 42.0f, 9.0f } })
                cloud.quadraticTo (0.5f * (cloud.getCurrentPosition().x + x), y + deep + 4.0f, x, y + 9.0f);
            m.line (cloud, 0.7f);
            for (auto [x, big] : { std::pair { -24.0f, 0.0f }, { 1.0f, 1.0f }, { 27.0f, 0.0f } })
            {
                juce::Path b;
                b.startNewSubPath (x + 2.0f, y + 11.0f);
                for (auto q : { P (-2.0f, 15.5f), P (2.2f, 16.0f), P (-2.0f, 22.0f) }) b.lineTo (x + q.x, y + q.y);
                m.line (b, big > 0.0f ? 1.0f : 0.7f, big > 0.0f ? 1.4f : 1.0f);
            }
            for (float x : { -36.0f, -31.0f, -14.0f, -8.0f, 11.0f, 17.0f, 36.0f }) m.line (segment (x + 1.4f, y + 15.0f, x - 0.6f, y + 20.5f), 0.4f);
            break;
        }
        case AmpModel::tight:
        case AmpModel::count:
        default:
            m.line (rr (-w / 2 + 5.0f, y + 5.0f, w - 10.0f, h - 10.0f, 3.0f), 0.5f);
            for (int j = 0; j < 3; ++j)
            {
                const float yy = y + 11.0f + (float) j * 5.0f;
                juce::Path q;
                q.startNewSubPath (-w / 2 + 11.0f, yy);
                for (int t = 1; t <= 8; ++t)
                    q.quadraticTo (-w / 2 + 11.0f + ((float) t - 0.5f) * 9.25f, yy + (t % 2 != 0 ? -1.6f : 1.6f), -w / 2 + 11.0f + (float) t * 9.25f, yy);
                m.line (q, 0.45f);
            }
            break;
    }
    for (float dx = -30.0f; dx <= 30.0f; dx += 12.0f) m.line (circle (dx, -(model == AmpModel::tight ? 9.5f : 8.5f), 2.2f), 1.0f);
    return m;
}

DockPicture DockPicture::of (CabModel model)
{
    DockPicture m;
    const bool low = StackGeometry::isTwo (model), faceted = model == CabModel::reaper4x12;
    const float w = 58.0f, h = low ? 33.0f : 58.0f;                 // a 2x12: two speakers side by side
    const juce::Rectangle<float> box (-w / 2, -h, w, h), grille = box.reduced (4.5f);
    m.size = { w, h };
    m.face = style::cabFace (model);
    m.outline = faceted ? cutCorners (box, 6.5f) : rr (box.getX(), box.getY(), w, h, 5.0f);
    m.line (m.outline, 1.0f);
    m.line (faceted ? cutCorners (grille, 5.0f) : roundedBox (grille, model == CabModel::glass2x12 ? 1.5f : 3.0f), 0.55f);
    const float r = 10.2f, off = 11.7f;
    std::vector<P> speakers;
    for (int i = 0; i < limits::numSpeakers; ++i)
        if (cabHasSpeaker (model, i)) speakers.push_back (box.getCentre() + P (i % 2 == 0 ? -off : off, low ? 0.0f : i < 2 ? -off : off));
    auto clear = [&] (P q)
    {
        if (! grille.reduced (1.2f).contains (q)) return false;
        return std::none_of (speakers.begin(), speakers.end(), [&] (P c) { return q.getDistanceFrom (c) < r + 1.6f; });
    };
    for (auto c : speakers)
    {
        m.line (faceted ? ring (c, r, 8) : circle (c.x, c.y, r), 0.9f);
        if (low) m.line (circle (c.x, c.y, 0.72f * r), 0.35f);
        m.line (faceted ? ring (c, 0.36f * r, 6) : circle (c.x, c.y, 0.36f * r), 0.7f);
    }
    if (model == CabModel::chime2x12)
        for (int side = -1; side <= 1; side += 2)
            for (float x = -80.0f; x <= 80.0f; x += 7.0f)
                m.line (keptLine (60, [&] (float t) { return P (x + (float) side * (t - 0.5f) * 44.0f, box.getY() + t * h); }, clear), 0.42f);
    else if (model == CabModel::glass2x12)
    {
        const P a (-24.0f, -52.0f), b (-6.0f, -47.0f), c (-20.0f, -34.0f), d (-1.0f, -29.0f), e (6.0f, -11.0f), f (24.0f, -23.0f), g (17.0f, -5.0f), k (-3.0f, -53.0f), n (3.0f, -5.0f);
        for (auto [p, q] : { std::pair { a, b }, { a, c }, { b, c }, { b, k }, { b, d }, { c, d }, { d, e }, { d, f }, { e, f }, { e, g }, { f, g }, { e, n } })
            m.line (keptLine (40, [from = p, to = q] (float t) { return from + (to - from) * t; }, clear), 0.6f);
    }
    else if (model == CabModel::brit4x12)
    {
        juce::Path b;                                           // lightning down the middle, rain at the sides, whirls for cones
        b.startNewSubPath (1.6f, -52.0f);
        for (auto q : { P (-1.6f, -41.0f), P (1.8f, -36.0f), P (-1.8f, -24.0f), P (1.6f, -18.0f), P (-1.0f, -6.0f) }) b.lineTo (q);
        m.line (b, 0.9f);
        for (auto c : speakers)
            for (int i = 0; i < 5; ++i)
                m.line (keptLine (12, [&] (float t) { return polar (c.x, c.y, r * (0.4f + 0.5f * t), 72.0f * (float) i + 110.0f * t); }, [] (P) { return true; }), 0.5f);
    }
    return m;
}

} // namespace stg
