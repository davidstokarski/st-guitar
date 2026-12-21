#include "EqArt.h"

namespace stg::eqart
{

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

void fadeRows (juce::Image& img, float y0, float y1)
{
    if (! img.isValid()) return;
    juce::Image::BitmapData d (img, juce::Image::BitmapData::readWrite);
    const int from = juce::jlimit (0, d.height, (int) std::floor (y0));
    for (int y = from; y < d.height; ++y)
    {
        const float k = y1 > y0 ? juce::jlimit (0.0f, 1.0f, (y1 - ((float) y + 0.5f)) / (y1 - y0)) : 0.0f;
        auto* line = d.getLinePointer (y);
        if (k <= 0.0f) { std::fill (line, line + (size_t) d.width * (size_t) d.pixelStride, (juce::uint8) 0); continue; }
        const int m = juce::roundToInt (k * 256.0f);
        for (int i = 0; i < d.width * d.pixelStride; ++i) line[i] = (juce::uint8) ((line[i] * m) >> 8);
    }
}

void mask (juce::Image& img, const std::vector<float>& columns, const std::vector<float>& rows)
{
    if (! img.isValid()) return;
    juce::Image::BitmapData d (img, juce::Image::BitmapData::readWrite);
    if ((int) columns.size() < d.width || (int) rows.size() < d.height) return;
    std::vector<int> cols ((size_t) d.width);
    for (int y = 0; y < d.height; ++y)
    {
        auto* line = d.getLinePointer (y);
        const float r = rows[(size_t) y];
        if (r <= 0.0f) { std::fill (line, line + (size_t) d.width * (size_t) d.pixelStride, (juce::uint8) 0); continue; }
        if (r >= 1.0f && std::all_of (columns.begin(), columns.begin() + d.width, [] (float c) { return c >= 1.0f; })) continue;
        for (int x = 0; x < d.width; ++x) cols[(size_t) x] = juce::roundToInt (juce::jlimit (0.0f, 1.0f, columns[(size_t) x] * r) * 256.0f);
        for (int x = 0; x < d.width; ++x)
        {
            const int m = cols[(size_t) x];
            if (m >= 256) continue;
            auto* px = line + x * d.pixelStride;
            for (int c = 0; c < d.pixelStride; ++c) px[c] = (juce::uint8) ((px[c] * m) >> 8);
        }
    }
}

void SoftLayer::render (juce::Rectangle<float> a, float pixelsPerUnit, float sigma, const std::function<void (juce::Graphics&)>& paint)
{
    area = a;
    copy = {};
    step = -1;
    scale = pixelsPerUnit;
    image = juce::Image (juce::Image::ARGB, juce::jmax (1, (int) std::ceil (a.getWidth() * scale)), juce::jmax (1, (int) std::ceil (a.getHeight() * scale)), true);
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
    copy = {};
    step = -1;
}

void SoftLayer::draw (juce::Graphics& g, float opacity) const
{
    if (! image.isValid()) return;
    const int s = juce::jlimit (0, 48, juce::roundToInt (opacity * 48.0f));
    if (s == 0) return;
    if (s == 48) copy = image;
    else if (s != step || ! copy.isValid() || copy == image)
    {
        if (! copy.isValid() || copy == image || copy.getBounds() != image.getBounds()) copy = juce::Image (juce::Image::ARGB, image.getWidth(), image.getHeight(), false);
        const juce::Image::BitmapData from (image, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (copy, juce::Image::BitmapData::writeOnly);
        const int m = juce::roundToInt ((float) s / 48.0f * 256.0f);
        const int bytes = from.width * from.pixelStride;
        for (int y = 0; y < from.height; ++y)
        {
            const auto* src = from.getLinePointer (y);
            auto* dst = to.getLinePointer (y);
            for (int i = 0; i < bytes; ++i) dst[i] = (juce::uint8) ((src[i] * m) >> 8);
        }
    }
    step = s;
    g.drawImageTransformed (copy, juce::AffineTransform::scale (1.0f / scale).translated (area.getX(), area.getY()));
}

int Tiles::render (juce::Rectangle<int> bounds, float pixelScale, int tileWidth, int tileMargin,
                   const std::vector<const std::vector<juce::Point<float>>*>& lines,
                   const std::function<void (juce::Graphics&, float, float)>& paint,
                   const std::function<void (juce::Image&, juce::Rectangle<int>)>& post)
{
    // what can be kept: the same tiles, over lines that did not move from where each was drawn
    const bool keep = std::abs (scale - pixelScale) < 0.001f && width == tileWidth && margin == tileMargin && bounds == lastBounds && lastLines == lines.size();
    std::vector<Tile> old;
    if (keep) old = std::move (tiles);
    tiles.clear();
    scale = pixelScale;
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
            const auto& l = *lines[k];
            for (size_t i = 0; i < l.size(); ++i)
            {
                const bool inside = l[i].x >= c0 && l[i].x <= c1;
                const bool next = (i + 1 < l.size() && l[i + 1].x >= c0 && l[i].x < c0) || (i > 0 && l[i - 1].x <= c1 && l[i].x > c1);
                if (! inside && ! next) continue;
                y0 = juce::jmin (y0, l[i].y);
                y1 = juce::jmax (y1, l[i].y);
                seen[k].push_back (l[i]);
            }
        }
        if (keep && (size_t) column < old.size())
        {
            auto& was = old[(size_t) column];
            bool same = was.seen.size() == seen.size();
            for (size_t k = 0; same && k < seen.size(); ++k)
            {
                same = was.seen[k].size() == seen[k].size();
                for (size_t i = 0; same && i < seen[k].size(); ++i)
                    same = std::abs (was.seen[k][i].y - seen[k][i].y) <= 0.04f && std::abs (was.seen[k][i].x - seen[k][i].x) <= 0.04f;
            }
            if (same)
            {
                tiles.push_back (std::move (was));
                continue;
            }
        }
        Tile t;
        t.seen = std::move (seen);
        const int top = juce::jmax (bounds.getY() - margin, (int) std::floor (y0) - margin);
        const int bottom = juce::jmin (bounds.getBottom() + margin, (int) std::ceil (y1) + margin);
        if (y1 >= y0 && bottom > top)
        {
            ++drawn;
            const juce::Rectangle<int> area (x - margin, top, width + 2 * margin, bottom - top);
            juce::Image image (juce::Image::ARGB, juce::roundToInt ((float) area.getWidth() * scale), juce::roundToInt ((float) area.getHeight() * scale), true);
            {
                juce::Graphics g (image);
                g.addTransform (juce::AffineTransform::translation ((float) -area.getX(), (float) -area.getY()).scaled (scale));
                paint (g, c0, c1);
            }
            if (post) post (image, area);
            const int m = juce::roundToInt ((float) margin * scale);
            t.image = image.getClippedImage ({ m, 0, juce::jmin (image.getWidth() - m, juce::roundToInt ((float) width * scale)), image.getHeight() }).createCopy();
            t.area = { x, top, width, bottom - top };
        }
        tiles.push_back (std::move (t));
    }
    return drawn;
}

void Tiles::draw (juce::Graphics& g, float opacity) const
{
    if (opacity <= 0.002f) return;
    const juce::Graphics::ScopedSaveState s (g);
    g.setOpacity (juce::jmin (1.0f, opacity));
    for (auto& t : tiles)
        if (t.image.isValid())
            g.drawImageTransformed (t.image, juce::AffineTransform::scale ((float) t.area.getWidth() / (float) t.image.getWidth(), (float) t.area.getHeight() / (float) t.image.getHeight())
                                                 .translated ((float) t.area.getX(), (float) t.area.getY()));
}

juce::Path section (const std::vector<juce::Point<float>>& l, float x0, float x1)
{
    juce::Path p;
    bool started = false;
    for (size_t i = 0; i < l.size(); ++i)
    {
        const bool inside = l[i].x >= x0 && l[i].x <= x1;
        const bool next = (i + 1 < l.size() && l[i + 1].x >= x0 && l[i].x < x0) || (i > 0 && l[i - 1].x <= x1 && l[i].x > x1);
        if (! inside && ! next) { if (started && l[i].x > x1) break; continue; }
        if (! started) { p.startNewSubPath (l[i]); started = true; }
        else p.lineTo (l[i]);
    }
    return p;
}

} // namespace stg::eqart
