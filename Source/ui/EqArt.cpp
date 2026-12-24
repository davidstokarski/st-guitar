#include "EqArt.h"
#include "../art/Pixels.h"

namespace stg::eqart
{
using art::part;
using art::over;

juce::Path iconPath (Icon i)
{
    // the pictures' own drawings (mockup/lib.mjs), 20 x 20
    static const std::array<juce::Path, 9> paths = []
    {
        const char* d[] = {
            "M10 3v6M6 5.6a6 6 0 1 0 8 0",                                   // power
            "M3 15l6-6h8M6 4v5M4 6.5L6 4l2 2.5",                             // dynamics
            "M4 12v-2a6 6 0 0 1 12 0v2M4 12h2v4H4zM14 12h2v4h-2z",           // listen
            "M12 5l-5 5 5 5",                                                // left
            "M8 5l5 5-5 5",                                                  // right
            "M10 17v-6M10 11L5 4M10 11l5-7",                                 // split
            "M5.5 5.5l9 9M14.5 5.5l-9 9",                                    // close
            "M4 16l1-4 8-8 3 3-8 8zM11.5 5.5l3 3",                           // pen
            "M4 15v-4M8 15V6M12 15V9M16 15v-7" };                            // bars
        std::array<juce::Path, 9> p;
        for (size_t k = 0; k < p.size(); ++k) p[k] = juce::Drawable::parseSVGPath (d[k]);
        return p;
    }();
    return paths[(size_t) i];
}

void drawIcon (juce::Graphics& g, Icon i, juce::Point<float> c, float size, juce::Colour colour, float width)
{
    const float s = size / 20.0f;
    g.setColour (colour);
    g.strokePath (iconPath (i), juce::PathStrokeType (width / s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                  juce::AffineTransform::translation (-10.0f, -10.0f).scaled (s).translated (c));
}

juce::Path smooth (const std::vector<juce::Point<float>>& p)
{
    juce::Path path;
    if (p.empty()) return path;
    path.startNewSubPath (p[0]);
    constexpr float k = 0.5f / 3.0f;
    for (size_t i = 0; i + 1 < p.size(); ++i)
    {
        const auto a = p[i > 0 ? i - 1 : i], b = p[i], c = p[i + 1], e = p[i + 2 < p.size() ? i + 2 : i + 1];
        path.cubicTo (b + (c - a) * k, c - (e - b) * k, c);
    }
    return path;
}

juce::Path polyline (const std::vector<juce::Point<float>>& p)
{
    juce::Path path;
    if (p.empty()) return path;
    path.startNewSubPath (p[0]);
    for (size_t i = 1; i < p.size(); ++i) path.lineTo (p[i]);
    return path;
}

void SoftLayer::render (juce::Rectangle<float> a, float pixelsPerUnit, float sigma, const std::function<void (juce::Graphics&)>& paint)
{
    area = a;
    faded.clear();
    scale = pixelsPerUnit;
    image = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) std::ceil (a.getWidth() * scale - 0.01f)), juce::jmax (1, (int) std::ceil (a.getHeight() * scale - 0.01f)), true);
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::translation (-a.getX(), -a.getY()).scaled (scale));
        paint (g);
    }
    if (sigma > 0.0f) art::blur (image, sigma * scale);
}

void SoftLayer::set (juce::Image i, juce::Rectangle<float> a, float pixelsPerUnit)
{
    image = std::move (i);
    area = a;
    scale = pixelsPerUnit;
    faded.clear();
}

namespace
{
    constexpr int steps = 48;
    int stepOf (float opacity) noexcept { return juce::jlimit (0, steps, juce::roundToInt (opacity * (float) steps)); }
    juce::uint32 shareOf (int step) noexcept { return (juce::uint32) juce::roundToInt ((float) step / (float) steps * 256.0f); }
}

const juce::Image& Faded::of (const juce::Image& image, float opacity, const juce::Image& top, float topOpacity)
{
    const bool two = top.isValid() && top.getBounds() == image.getBounds();
    const int s = stepOf (opacity), t = two ? stepOf (topOpacity) : 0;
    if (s == steps && t == 0) return image;
    if (s == step && t == topStep && copy.isValid()) return copy;
    step = s;
    topStep = t;
    if (! copy.isValid() || copy.getBounds() != image.getBounds()) copy = juce::Image (juce::Image::ARGB, image.getWidth(), image.getHeight(), false);
    const juce::Image::BitmapData from (image, juce::Image::BitmapData::readOnly), above (two ? top : image, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData to (copy, juce::Image::BitmapData::writeOnly);
    const auto m = shareOf (s), n = shareOf (t);
    for (int y = 0; y < from.height; ++y)
    {
        const auto* src = reinterpret_cast<const juce::uint32*> (from.getLinePointer (y));
        const auto* more = reinterpret_cast<const juce::uint32*> (above.getLinePointer (y));
        auto* dst = reinterpret_cast<juce::uint32*> (to.getLinePointer (y));
        if (t == 0) for (int x = 0; x < from.width; ++x) dst[x] = part (src[x], m);
        else for (int x = 0; x < from.width; ++x) dst[x] = over (part (src[x], m), part (more[x], n));
    }
    return copy;
}

void SoftLayer::draw (juce::Graphics& g, float opacity) const
{
    draw (g, opacity, {}, 0.0f);
}

void SoftLayer::draw (juce::Graphics& g, float opacity, const SoftLayer& top, float topOpacity) const
{
    if (! image.isValid() || (stepOf (opacity) == 0 && stepOf (topOpacity) == 0)) return;
    g.drawImageTransformed (faded.of (image, opacity, top.image, topOpacity), juce::AffineTransform::scale (1.0f / scale).translated (area.getX(), area.getY()));
}

void layOver (juce::Image::BitmapData& to, const juce::Image::BitmapData& from, juce::Point<int> at, const std::vector<float>& across, const std::vector<float>& down)
{
    for (int y = juce::jmax (0, -at.y); y < juce::jmin (from.height, to.height - at.y); ++y)
    {
        const auto* src = reinterpret_cast<const juce::uint32*> (from.getLinePointer (y));
        auto* dst = reinterpret_cast<juce::uint32*> (to.getLinePointer (y + at.y));
        for (int x = juce::jmax (0, -at.x); x < juce::jmin (from.width, to.width - at.x); ++x)
            if (src[x] != 0u) dst[x + at.x] = over (dst[x + at.x], part (src[x], (juce::uint32) juce::roundToInt (256.0f * across[(size_t) (x + at.x)] * down[(size_t) (y + at.y)])));
    }
}

void cutCorners (juce::Image::BitmapData& to, juce::Rectangle<float> box, float radius)
{
    for (const auto corner : { box.withSize (radius, radius), box.withLeft (box.getRight() - radius).withHeight (radius),
                               box.withTop (box.getBottom() - radius).withWidth (radius), box.withLeft (box.getRight() - radius).withTop (box.getBottom() - radius) })
    {
        const auto middle = juce::Point<float> (corner.getX() <= box.getX() ? corner.getRight() : corner.getX(), corner.getY() <= box.getY() ? corner.getBottom() : corner.getY());
        const auto area = corner.getSmallestIntegerContainer().getIntersection ({ to.width, to.height });
        for (int y = area.getY(); y < area.getBottom(); ++y)
        {
            auto* px = reinterpret_cast<juce::uint32*> (to.getLinePointer (y));
            for (int x = area.getX(); x < area.getRight(); ++x)
            {
                const float inside = radius + 0.5f - middle.getDistanceFrom ({ (float) x + 0.5f, (float) y + 0.5f });
                if (inside < 1.0f) px[x] = part (px[x], (juce::uint32) juce::roundToInt (256.0f * juce::jmax (0.0f, inside)));
            }
        }
    }
}

void layEnlarged (juce::Image::BitmapData& to, const juce::Image::BitmapData& small, juce::Point<float> from, float step, const std::vector<float>& down)
{
    constexpr auto odd = art::everyOtherChannel;
    // where each column lies: the pixel before it and how far on to the next one, in 256ths
    std::vector<std::pair<int, juce::uint32>> columns ((size_t) to.width);
    const auto place = [] (float at, int last)
    {
        const float v = juce::jlimit (0.0f, (float) last, at);
        const int whole = juce::jmin (last - 1, (int) v);
        return std::pair<int, juce::uint32> (whole, (juce::uint32) juce::roundToInt ((v - (float) whole) * 256.0f));
    };
    if (small.width < 2 || small.height < 2) return;
    for (int x = 0; x < to.width; ++x) columns[(size_t) x] = place (from.x + (float) x * step, small.width - 1);
    std::vector<juce::uint32> even ((size_t) small.width), uneven ((size_t) small.width);      // a row between two of its own: channels 0 and 2, 1 and 3
    for (int y = 0; y < to.height; ++y)
    {
        const float shown = down[(size_t) y];
        if (shown <= 0.0f) continue;
        const auto [row, part2] = place (from.y + (float) y * step, small.height - 1);
        const auto part1 = 256u - part2;
        const auto* a = reinterpret_cast<const juce::uint32*> (small.getLinePointer (row));
        const auto* b = reinterpret_cast<const juce::uint32*> (small.getLinePointer (row + 1));
        for (size_t x = 0; x < even.size(); ++x)
        {
            even[x] = (((a[x] & odd) * part1 + (b[x] & odd) * part2) >> 8) & odd;
            uneven[x] = ((((a[x] >> 8) & odd) * part1 + ((b[x] >> 8) & odd) * part2) >> 8) & odd;
        }
        const auto share = (juce::uint32) juce::roundToInt (juce::jmin (1.0f, shown) * 256.0f);
        auto* px = reinterpret_cast<juce::uint32*> (to.getLinePointer (y));
        for (int x = 0; x < to.width; ++x)
        {
            const auto [i, right] = columns[(size_t) x];
            const auto left = 256u - right;
            const auto p = (((even[(size_t) i] * left + even[(size_t) i + 1] * right) >> 8) & odd) | ((uneven[(size_t) i] * left + uneven[(size_t) i + 1] * right) & ~odd);
            if (p != 0u) px[x] = over (px[x], share < 256u ? part (p, share) : p);
        }
    }
}

int Tiles::render (juce::Rectangle<int> bounds, float pixelScale, juce::Point<float> pixelPhase, int tileWidth, int tileMargin,
                   const std::vector<const std::vector<juce::Point<float>>*>& lines,
                   const std::function<void (juce::Image::BitmapData&, juce::Rectangle<int>)>& paint)
{
    // what can be kept: the same tiles, over lines that did not move from where each was drawn
    const bool keep = std::abs (scale - pixelScale) < 0.001f && phase == pixelPhase && width == tileWidth && margin == tileMargin && bounds == lastBounds && lastLines == lines.size();
    std::vector<Tile> old;
    if (keep) old = std::move (tiles);
    tiles.clear();
    scale = pixelScale;
    phase = pixelPhase;
    width = tileWidth;
    margin = tileMargin;
    lastBounds = bounds;
    lastLines = lines.size();
    int drawn = 0;
    for (int x = bounds.getX(), column = 0; x < bounds.getRight(); x += width, ++column)
    {
        const float c0 = (float) (x - margin), c1 = (float) (x + width + margin);
        float y0 = 1.0e9f, y1 = -1.0e9f;
        std::vector<std::vector<juce::Point<float>>> seen (lines.size());
        for (size_t k = 0; k < lines.size(); ++k)
        {
            // the points in reach, with one more on each side
            const auto& l = *lines[k];
            const auto before = [] (const juce::Point<float>& p, float v) { return p.x < v; };
            auto first = std::lower_bound (l.begin(), l.end(), c0, before), last = std::lower_bound (first, l.end(), c1, before);
            if (first != l.begin()) --first;
            if (last != l.end()) ++last;
            seen[k].assign (first, last);
            for (auto& p : seen[k]) { y0 = juce::jmin (y0, p.y); y1 = juce::jmax (y1, p.y); }
        }
        if (keep && (size_t) column < old.size())
        {
            auto& was = old[(size_t) column];
            bool same = was.seen.size() == seen.size();
            for (size_t k = 0; same && k < seen.size(); ++k)
            {
                same = was.seen[k].size() == seen[k].size();
                for (size_t i = 0; same && i < seen[k].size(); ++i) same = std::abs (was.seen[k][i].y - seen[k][i].y) <= 0.08f;
            }
            if (same)
            {
                tiles.push_back (std::move (was));
                continue;
            }
        }
        Tile t;
        t.seen = std::move (seen);
        const int top = juce::jmax (bounds.getY(), (int) std::floor (y0) - margin), bottom = juce::jmin (bounds.getBottom(), (int) std::ceil (y1) + margin);
        if (y1 >= y0 && bottom > top)
        {
            ++drawn;
            t.area = { x, top, juce::jmin (width, bounds.getRight() - x), bottom - top };
            t.image = juce::Image (juce::Image::ARGB, t.area.getWidth(), t.area.getHeight(), true);
            juce::Image::BitmapData pixels (t.image, juce::Image::BitmapData::readWrite);
            paint (pixels, t.area);
        }
        tiles.push_back (std::move (t));
    }
    return drawn;
}

void Tiles::draw (juce::Graphics& g, float opacity) const
{
    if (stepOf (opacity) == 0) return;
    const juce::Graphics::ScopedSaveState s (g);
    g.setOpacity (1.0f);
    g.addTransform (juce::AffineTransform::translation (-phase.x, -phase.y).scaled (1.0f / scale));
    for (auto& t : tiles)
        if (t.image.isValid()) g.drawImageAt (t.faded.of (t.image, opacity), t.area.getX(), t.area.getY());
}

} // namespace stg::eqart
