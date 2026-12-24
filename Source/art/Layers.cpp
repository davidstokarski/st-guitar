#include "Layers.h"
#include "Pixels.h"
#include "../ui/Style.h"

namespace stg::art
{

juce::Font font (float size, st::fonts::Weight w, float tracking)
{
    return juce::Font (juce::FontOptions (st::fonts::typeface (w)).withPointHeight (juce::jmax (0.5f, size)).withKerningFactor (tracking));
}

namespace
{
    /** Three box passes of radius r along lines of n pixels (4 channels each), in floats: no rounding between passes. Four
        lines, `next` bytes apart, go at once; `lines` of them are there. */
    void boxLines (juce::uint8* p, int n, int stride, int next, int lines, int r, std::vector<float>& a, std::vector<float>& b)
    {
        constexpr int wide = 16;
        a.assign ((size_t) (n * wide), 0.0f);
        b.resize ((size_t) (n * wide));
        for (int l = 0; l < lines; ++l)
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 4; ++c) a[(size_t) (i * wide + l * 4 + c)] = (float) p[l * next + i * stride + c];
        const float scale = 1.0f / (float) (2 * r + 1);
        for (int pass = 0; pass < 3; ++pass)
        {
            float sums[wide] {};
            const float* from = a.data();
            float* to = b.data();
            for (int k = 0; k <= r && k < n; ++k)
                for (int c = 0; c < wide; ++c) sums[c] += from[k * wide + c];
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < wide; ++c) to[i * wide + c] = sums[c] * scale;
                const int add = i + r + 1, rem = i - r;
                if (add < n) for (int c = 0; c < wide; ++c) sums[c] += from[add * wide + c];
                if (rem >= 0) for (int c = 0; c < wide; ++c) sums[c] -= from[rem * wide + c];
            }
            std::swap (a, b);
        }
        for (int l = 0; l < lines; ++l)
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 4; ++c)
                    p[l * next + i * stride + c] = (juce::uint8) juce::jlimit (0, 255, (int) (a[(size_t) (i * wide + l * 4 + c)] + 0.5f));
    }

    float scaleOf (const juce::AffineTransform& t) { return std::sqrt (std::abs (t.getDeterminant())); }

    /** dst = `added` x q / 255 over `shown`, where `used` says that `added` has something (all if empty); the rest of dst is
        `shown` already, or it is made here. */
    void merge (juce::Image& dst, const juce::Image& shown, const juce::Image& added, const juce::RectangleList<int>& used, int q)
    {
        if (! dst.isValid()) dst = shown.createCopy();
        const juce::Image::BitmapData under (shown, juce::Image::BitmapData::readOnly), top (added, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (dst, juce::Image::BitmapData::readWrite);
        const auto share = (juce::uint32) (q + (q >> 7));
        auto run = [&] (const juce::Rectangle<int>& r)
        {
            for (int y = r.getY(); y < r.getBottom(); ++y)
            {
                const auto* a = reinterpret_cast<const juce::uint32*> (under.getPixelPointer (r.getX(), y));
                const auto* b = reinterpret_cast<const juce::uint32*> (top.getPixelPointer (r.getX(), y));
                auto* d = reinterpret_cast<juce::uint32*> (to.getPixelPointer (r.getX(), y));
                for (int x = 0, n = r.getWidth(); x < n; ++x) d[x] = over (a[x], part (b[x], share));
            }
        };
        if (used.isEmpty()) run (shown.getBounds());
        else for (auto& r : used) run (r.getIntersection (shown.getBounds()));
    }

    /** The tiles of an image that are not empty, merged along rows; empty if most of it is used (it is then drawn whole). */
    juce::RectangleList<int> usedTiles (const juce::Image& img)
    {
        juce::RectangleList<int> used;
        if (! img.isValid()) return used;
        constexpr int tile = 16;
        const juce::Image::BitmapData d (img, juce::Image::BitmapData::readOnly);
        if (d.pixelFormat != juce::Image::ARGB) return used;
        int area = 0;
        for (int ty = 0; ty < d.height; ty += tile)
        {
            const int th = juce::jmin (tile, d.height - ty);
            int runStart = -1;
            for (int tx = 0; tx < d.width + tile; tx += tile)             // one past the edge, which ends a run that reaches it
            {
                bool any = false;
                if (tx < d.width)
                {
                    const int tw = juce::jmin (tile, d.width - tx);
                    for (int y = ty; y < ty + th && ! any; ++y)
                    {
                        const auto* row = d.getLinePointer (y) + tx * d.pixelStride;
                        for (int x = 0; x < tw; ++x)
                            if (reinterpret_cast<const juce::PixelARGB*> (row + x * d.pixelStride)->getAlpha() != 0) { any = true; break; }
                    }
                }
                if (any && runStart < 0) runStart = tx;
                if (! any && runStart >= 0)
                {
                    const int w = juce::jmin (tx, d.width) - runStart;
                    used.addWithoutMerging ({ runStart, ty, w, th });
                    area += w * th;
                    runStart = -1;
                }
            }
        }
        if (area > (d.width * d.height * 17) / 20) return {};
        if (used.isEmpty()) used.addWithoutMerging ({ 0, 0, 0, 0 });       // nothing at all
        return used;
    }

    /** Multiplies a premultiplied ARGB image by a mask's alpha (same size). */
    void applyMask (juce::Image& img, const juce::Image& m)
    {
        if (! img.isValid() || ! m.isValid()) return;
        juce::Image::BitmapData d (img, juce::Image::BitmapData::readWrite);
        const juce::Image::BitmapData k (m, juce::Image::BitmapData::readOnly);
        if (d.pixelFormat != juce::Image::ARGB || k.pixelFormat != juce::Image::ARGB) return;
        for (int y = 0; y < juce::jmin (d.height, k.height); ++y)
            for (int x = 0; x < juce::jmin (d.width, k.width); ++x)
            {
                auto* p = reinterpret_cast<juce::PixelARGB*> (d.getPixelPointer (x, y));
                const auto a = reinterpret_cast<const juce::PixelARGB*> (k.getPixelPointer (x, y))->getAlpha();
                if (a == 0) p->setARGB (0, 0, 0, 0);
                else if (a < 255) p->multiplyAlpha ((int) a);
            }
    }
}

void blur (juce::Image& img, float sigma)
{
    if (sigma < 0.35f || ! img.isValid()) return;
    juce::Image::BitmapData d (img, juce::Image::BitmapData::readWrite);
    if (d.pixelFormat != juce::Image::ARGB) return;
    // three box passes of radius r spread like a Gaussian of sigma^2 = r^2 + r
    const int r = juce::jmax (1, juce::roundToInt (std::sqrt (sigma * sigma + 0.25f) - 0.5f));
    std::vector<float> a, b;
    for (int y = 0; y < d.height; y += 4) boxLines (d.getLinePointer (y), d.width, d.pixelStride, d.lineStride, juce::jmin (4, d.height - y), r, a, b);
    for (int x = 0; x < d.width; x += 4) boxLines (d.getPixelPointer (x, 0), d.height, d.lineStride, d.pixelStride, juce::jmin (4, d.width - x), r, a, b);
}

void drawText (juce::Graphics& g, const juce::String& s, float x, float baseline, const juce::Font& f, juce::Justification j)
{
    if (s.isEmpty()) return;
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, x, baseline);
    if (! j.testFlags (juce::Justification::left))
    {
        const float w = juce::GlyphArrangement::getStringWidth (f, s);
        ga.moveRangeOfGlyphs (0, -1, j.testFlags (juce::Justification::right) ? -w : -w * 0.5f, 0.0f);
    }
    ga.draw (g);
}

//==============================================================================
void LineArt::setColour (juce::Colour c)
{
    if (c == colour) return;
    colour = c;
    release();
}

void LineArt::clear()
{
    ops.clear();
    cover = {};
    release();
}

void LineArt::line (const juce::Path& p, float opacity, float width)
{
    Op o; o.layer = Layer::grey; o.path = p; o.opacity = opacity; o.width = width;
    ops.push_back (std::move (o));
}

void LineArt::halo (const juce::Path& p, float opacity, float width, float blurSigma)
{
    Op o; o.layer = Layer::glow; o.path = p; o.opacity = opacity; o.width = width; o.blur = blurSigma;
    ops.push_back (std::move (o));
}

void LineArt::fill (const juce::Path& p, juce::Colour c, float opacity)
{
    Op o; o.layer = Layer::under; o.kind = Op::Kind::fill; o.path = p; o.paint = c; o.opacity = opacity;
    ops.push_back (std::move (o));
}

void LineArt::fill (const juce::Path& p, const juce::ColourGradient& gradient)
{
    Op o; o.layer = Layer::under; o.kind = Op::Kind::gradient; o.path = p; o.gradient = gradient;
    ops.push_back (std::move (o));
}

void LineArt::shadow (const juce::Path& p, juce::Colour c, float blurSigma, juce::Point<float> offset)
{
    Op o; o.layer = Layer::under; o.kind = Op::Kind::fill; o.path = p; o.paint = c; o.blur = blurSigma; o.offset = offset;
    ops.push_back (std::move (o));
}

void LineArt::lit (const juce::Path& p, float width)
{
    Op o; o.layer = Layer::lit; o.path = p; o.width = width;
    ops.push_back (std::move (o));
}

void LineArt::litFill (const juce::Path& p)
{
    Op o; o.layer = Layer::lit; o.kind = Op::Kind::fill; o.path = p;
    ops.push_back (std::move (o));
}

void LineArt::top (const juce::Path& p, juce::Colour c, float opacity)
{
    Op o; o.layer = Layer::top; o.kind = Op::Kind::fill; o.path = p; o.paint = c; o.opacity = opacity;
    ops.push_back (std::move (o));
}

void LineArt::top (const juce::Path& p, const juce::ColourGradient& gradient)
{
    Op o; o.layer = Layer::top; o.kind = Op::Kind::gradient; o.path = p; o.gradient = gradient;
    ops.push_back (std::move (o));
}

void LineArt::topStroke (const juce::Path& p, juce::Colour c, float width)
{
    Op o; o.layer = Layer::top; o.kind = Op::Kind::stroke; o.path = p; o.paint = c; o.width = width;
    ops.push_back (std::move (o));
}

void LineArt::text (const juce::String& s, float x, float baseline, const juce::Font& f, juce::Colour c, juce::Justification j)
{
    Op o; o.layer = Layer::top; o.kind = Op::Kind::text; o.string = s; o.x = x; o.y = baseline; o.typeface = f; o.paint = c; o.justification = j;
    ops.push_back (std::move (o));
}

juce::Rectangle<float> LineArt::opBounds (const Op& o) const
{
    if (o.kind == Op::Kind::text)
    {
        const float w = st::fonts::stringWidth (o.typeface, o.string), h = o.typeface.getHeight();
        const float left = o.justification.testFlags (juce::Justification::horizontallyCentred) ? o.x - w * 0.5f
                         : o.justification.testFlags (juce::Justification::right) ? o.x - w : o.x;
        return { left - 2.0f, o.y - h, w + 4.0f, h * 1.4f };
    }
    const float grow = (o.kind == Op::Kind::stroke ? o.width * 0.5f + (o.layer == Layer::lit ? 1.5f : 0.0f) : 0.0f)
                     + (o.layer == Layer::lit ? 9.0f : o.blur * 3.0f) + 1.0f;
    return o.path.getBounds().translated (o.offset.x, o.offset.y).expanded (grow);
}

juce::Rectangle<float> LineArt::getBounds() const
{
    juce::Rectangle<float> all;
    for (auto& o : ops) all = all.isEmpty() ? opBounds (o) : all.getUnion (opBounds (o));
    return all;
}

void LineArt::setTransform (juce::AffineTransform t)
{
    if (t == transform) return;
    transform = t;
    release();
}

void LineArt::setCover (juce::Rectangle<float> r)
{
    if (r == cover) return;
    cover = r;
    release();
}

void LineArt::release() { images = {}; }

void LineArt::setMask (Mask m)
{
    mask = std::move (m);
    release();
}

bool LineArt::isRenderedFor (float pixelScale) const noexcept
{
    return images.shown.isValid() && (images.layers || ! keepLayers) && std::abs (images.scale - pixelScale) < 0.001f;
}

size_t LineArt::imageBytes() const noexcept
{
    size_t total = 0;
    for (auto* i : { &images.base, &images.tinted, &images.lit, &images.over, &images.shown, &images.added, &images.merged })
        if (i->isValid()) total += (size_t) i->getWidth() * (size_t) i->getHeight() * 4;
    return total;
}

juce::Image LineArt::newImage() const
{
    return juce::Image (juce::Image::ARGB, juce::jmax (1, (int) std::ceil ((float) images.area.getWidth() * images.scale)),
                        juce::jmax (1, (int) std::ceil ((float) images.area.getHeight() * images.scale)), true);
}

void LineArt::render (float pixelScale)
{
    if (isRenderedFor (pixelScale) || ops.empty()) return;
    images = {};
    ++renderings;
    images.scale = pixelScale;
    images.area = (cover.isEmpty() ? getBounds() : getBounds().getUnion (cover)).transformedBy (transform).getSmallestIntegerContainer();
    if (images.area.isEmpty()) images.area = { 0, 0, 1, 1 };
    const auto toImage = transform.translated ((float) -images.area.getX(), (float) -images.area.getY()).scaled (pixelScale);
    const float unit = scaleOf (transform) * pixelScale;           // image pixels per art unit
    const juce::PathStrokeType::JointStyle join = juce::PathStrokeType::curved;
    const auto cap = juce::PathStrokeType::rounded;

    auto has = [this] (auto pred) { return std::any_of (ops.begin(), ops.end(), pred); };
    auto fillOp = [&] (juce::Graphics& g, const Op& o)
    {
        auto p = o.path;
        if (! o.offset.isOrigin()) p.applyTransform (juce::AffineTransform::translation (o.offset));
        p.applyTransform (toImage);
        if (o.kind == Op::Kind::gradient)
        {
            auto gr = o.gradient;
            gr.point1 = gr.point1.transformedBy (toImage);
            gr.point2 = gr.point2.transformedBy (toImage);
            g.setGradientFill (gr);
        }
        else g.setColour (o.paint.withMultipliedAlpha (o.opacity));
        g.fillPath (p);
    };
    auto strokeOp = [&] (juce::Graphics& g, const Op& o, juce::Colour c, float width)
    {
        g.setColour (c);
        g.strokePath (o.path, juce::PathStrokeType (width, join, cap), toImage);
    };
    /** The blurred ops of a layer, a picture per blur: drawn, blurred, put down. */
    auto blurred = [&] (juce::Graphics& target, Layer layer, std::function<void (juce::Graphics&, const Op&)> draw)
    {
        std::vector<float> sigmas;
        for (auto& o : ops)
            if (o.layer == layer && o.blur > 0.0f && std::find (sigmas.begin(), sigmas.end(), o.blur) == sigmas.end()) sigmas.push_back (o.blur);
        for (float s : sigmas)
        {
            auto tmp = newImage();
            {
                juce::Graphics g (tmp);
                for (auto& o : ops)
                    if (o.layer == layer && juce::exactlyEqual (o.blur, s)) draw (g, o);
            }
            blur (tmp, s * unit);
            target.drawImageAt (tmp, 0, 0);
        }
    };

    // fills and shadows under the lines, then the lines as they are at rest
    images.base = newImage();
    {
        const auto atRest = style::rest (colour);
        juce::Graphics g (images.base);
        blurred (g, Layer::under, [&] (juce::Graphics& gg, const Op& o) { fillOp (gg, o); });
        for (auto& o : ops)
            if (o.layer == Layer::under && o.blur <= 0.0f) fillOp (g, o);
        for (auto& o : ops)
            if (o.layer == Layer::grey) strokeOp (g, o, atRest.withAlpha (juce::jlimit (0.0f, 1.0f, o.opacity)), o.width);
    }
    // the colour: halos (blurred; their opacity stands for 0.55 x level, as the layer is shown at that), then the lines
    if (has ([] (const Op& o) { return o.layer == Layer::grey || o.layer == Layer::glow; }))
    {
        images.tinted = newImage();
        juce::Graphics g (images.tinted);
        blurred (g, Layer::glow, [&] (juce::Graphics& gg, const Op& o) { strokeOp (gg, o, colour.withAlpha (juce::jmin (1.0f, o.opacity / 0.55f)), o.width); });
        for (auto& o : ops)
            if (o.layer == Layer::grey) strokeOp (g, o, colour.withAlpha (juce::jlimit (0.0f, 1.0f, o.opacity)), o.width * 1.05f);
    }
    // what is lit: a blurred copy in the colour, the sharp lines mixed toward white over it
    if (has ([] (const Op& o) { return o.layer == Layer::lit; }))
    {
        images.lit = newImage();
        auto glow = newImage();
        {
            juce::Graphics g (glow);
            for (auto& o : ops)
            {
                if (o.layer != Layer::lit) continue;
                if (o.kind == Op::Kind::fill) { g.setColour (colour.withAlpha (0.55f)); g.fillPath (o.path, toImage); }
                else strokeOp (g, o, colour.withAlpha (0.5f), o.width + 3.0f);
            }
        }
        blur (glow, 3.0f * unit);
        juce::Graphics g (images.lit);
        g.drawImageAt (glow, 0, 0);
        for (auto& o : ops)
        {
            if (o.layer != Layer::lit) continue;
            if (o.kind == Op::Kind::fill) { g.setColour (style::hot (colour, 0.3f)); g.fillPath (o.path, toImage); }
            else strokeOp (g, o, style::hot (colour, 0.18f), o.width);
        }
    }
    // on top, then the text
    if (has ([] (const Op& o) { return o.layer == Layer::top; }))
    {
        images.over = newImage();
        juce::Graphics g (images.over);
        for (auto& o : ops)
        {
            if (o.layer != Layer::top || o.kind == Op::Kind::text) continue;
            if (o.kind == Op::Kind::stroke) strokeOp (g, o, o.paint, o.width);
            else fillOp (g, o);
        }
        for (auto& o : ops)
        {
            if (o.kind != Op::Kind::text) continue;
            const juce::Graphics::ScopedSaveState s (g);
            g.addTransform (toImage);
            g.setColour (o.paint);
            drawText (g, o.string, o.x, o.y, o.typeface, o.justification);
        }
    }
    // only in part
    if (mask)
    {
        auto m = newImage();
        mask (m, juce::AffineTransform::translation ((float) -images.area.getX(), (float) -images.area.getY()).scaled (pixelScale));
        for (auto* i : { &images.base, &images.tinted, &images.lit, &images.over }) applyMask (*i, m);
    }
    combine();
}

void LineArt::combine()
{
    // over = lit, then what is on top; shown = base, then over
    juce::Image over;
    if (images.lit.isValid() || images.over.isValid())
    {
        over = newImage();
        juce::Graphics g (over);
        if (images.lit.isValid()) g.drawImageAt (images.lit, 0, 0);
        if (images.over.isValid()) g.drawImageAt (images.over, 0, 0);
    }
    images.shown = images.base.createCopy();
    if (over.isValid())
    {
        juce::Graphics g (images.shown);
        g.drawImageAt (over, 0, 0);
    }
    // added = (1 - over's alpha) x colour + colour's alpha x over, the colour layer at its full 0.55. Painted at the level over
    // `shown` it gives what painting the colour layer at 0.55 x level between the base and what is over it gives.
    images.added = {};
    if (images.tinted.isValid())
    {
        images.added = newImage();
        const juce::Image::BitmapData t (images.tinted, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData a (images.added, juce::Image::BitmapData::writeOnly);
        std::unique_ptr<juce::Image::BitmapData> o;
        if (over.isValid()) o = std::make_unique<juce::Image::BitmapData> (over, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < a.height; ++y)
            for (int x = 0; x < a.width; ++x)
            {
                const auto* tp = reinterpret_cast<const juce::PixelARGB*> (t.getPixelPointer (x, y));
                auto* ap = reinterpret_cast<juce::PixelARGB*> (a.getPixelPointer (x, y));
                const int ta = (tp->getAlpha() * 141 + 128) >> 8;                          // x 0.55
                if (ta == 0) { ap->setARGB (0, 0, 0, 0); continue; }
                const int tr = (tp->getRed() * 141 + 128) >> 8, tg = (tp->getGreen() * 141 + 128) >> 8, tb = (tp->getBlue() * 141 + 128) >> 8;
                if (o == nullptr) { ap->setARGB ((juce::uint8) ta, (juce::uint8) tr, (juce::uint8) tg, (juce::uint8) tb); continue; }
                const auto* op = reinterpret_cast<const juce::PixelARGB*> (o->getPixelPointer (x, y));
                const int oa = op->getAlpha(), keep = 255 - oa;
                auto mix = [&] (int tc, int oc) { return (juce::uint8) juce::jmin (ta, (keep * tc + ta * oc + 127) / 255); };
                ap->setARGB ((juce::uint8) ta, mix (tr, op->getRed()), mix (tg, op->getGreen()), mix (tb, op->getBlue()));
            }
    }
    images.usedAdded = usedTiles (images.added);
    images.layers = keepLayers;
    if (! keepLayers) images.base = images.tinted = images.lit = images.over = {};
}

std::vector<juce::uint8> LineArt::whereUsed (int tile) const
{
    const int across = (images.shown.getWidth() + tile - 1) / tile, down = (images.shown.getHeight() + tile - 1) / tile;
    std::vector<juce::uint8> used ((size_t) (across * down));
    for (auto* i : { &images.shown, &images.added })
    {
        if (! i->isValid()) continue;
        const juce::Image::BitmapData d (*i, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < d.height; ++y)
        {
            const auto* p = reinterpret_cast<const juce::uint32*> (d.getLinePointer (y));
            auto* flags = used.data() + y / tile * across;
            for (int x = 0; x < d.width; ++x)
                if (p[x] != 0) flags[x / tile] = 1;
        }
    }
    return used;
}

void LineArt::layInto (juce::Image& picture, const std::vector<Sheet>& sheets, float level, const std::vector<Part>& parts)
{
    const auto q = (juce::uint32) juce::roundToInt (juce::jlimit (0.0f, 1.0f, level) * 255.0f), share = q + (q >> 7);
    using Pixels = juce::Image::BitmapData;
    struct Open { std::unique_ptr<Pixels> shown, added; };
    std::vector<Open> open;
    for (auto& s : sheets)
    {
        const auto& i = s.drawing->images;
        jassert (i.shown.getBounds() == picture.getBounds());
        if (i.shown.getBounds() != picture.getBounds()) return;
        // (glows alone show nothing at level 0)
        const bool rests = open.empty() || std::any_of (s.drawing->ops.begin(), s.drawing->ops.end(), [] (const Op& o) { return o.layer != Layer::glow; });
        open.push_back ({ rests ? std::make_unique<Pixels> (i.shown, Pixels::readOnly) : nullptr,
                          q > 0 && i.added.isValid() ? std::make_unique<Pixels> (i.added, Pixels::readOnly) : nullptr });
    }
    Pixels to (picture, Pixels::readWrite);
    const Four shares = four (share | (share << 16));
    for (auto& p : parts)
    {
        const auto& sheet = open[(size_t) p.sheet];
        const bool bottom = p.sheet == 0, rests = sheet.shown != nullptr, tinted = sheet.added != nullptr, twice = sheets[(size_t) p.sheet].twice;
        if (! rests && ! tinted) continue;
        // four pixels of the picture, with those of the drawing at rest and of its colour over them
        auto lay = [=] (juce::uint32* d, const juce::uint32* rest, const juce::uint32* tint)
        {
            Four v = load (bottom ? rest : d);
            if (rests && ! bottom) v = art::over (v, load (rest));
            if (tinted)
            {
                const Four c = art::part (load (tint), shares);
                v = art::over (v, c);
                if (twice) v = art::over (v, c);
            }
            store (d, v);
        };
        const int left = p.area.getX(), n = p.area.getWidth();
        for (int y = p.area.getY(); y < p.area.getBottom(); ++y)
        {
            auto* d = reinterpret_cast<juce::uint32*> (to.getPixelPointer (left, y));
            auto row = [&] (const Pixels* i) { return i != nullptr ? reinterpret_cast<const juce::uint32*> (i->getPixelPointer (left, y)) : d; };
            const auto *rest = row (sheet.shown.get()), *tint = row (sheet.added.get());
            int x = 0;
            for (; x + 4 <= n; x += 4) lay (d + x, rest + x, tint + x);
            if (x == n) continue;
            juce::uint32 last[3][4] {};                          // the picture's edge
            std::copy (d + x, d + n, last[0]);
            std::copy (rest + x, rest + n, last[1]);
            std::copy (tint + x, tint + n, last[2]);
            lay (last[0], last[1], last[2]);
            std::copy (last[0], last[0] + (n - x), d + x);
        }
    }
}

void LineArt::paint (juce::Graphics& g, float level, float litAmount)
{
    if (ops.empty()) return;
    const bool combined = litAmount >= 0.999f;
    if (! combined && ! keepLayers)
    {
        keepLayers = true;                        // the four layers are needed from now on
        images = {};
    }
    render (juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor()));
    const auto place = juce::AffineTransform::scale (1.0f / images.scale).translated ((float) images.area.getX(), (float) images.area.getY());
    auto put = [&] (const juce::Image& i, float opacity)
    {
        if (! i.isValid() || opacity <= 0.002f) return;
        g.setOpacity (juce::jmin (1.0f, opacity));
        g.drawImageTransformed (i, place);
    };
    if (combined)
    {
        // with the colour at the level in one picture, which is made again only when the level changes: putting down two, or
        // one at an opacity below 1, takes much longer
        const int q = juce::roundToInt (juce::jlimit (0.0f, 1.0f, level) * 255.0f);
        const bool coloured = q > 0 && images.added.isValid() && images.shown.isValid();
        if (coloured && q != images.mergedLevel)
        {
            merge (images.merged, images.shown, images.added, images.usedAdded, q);
            images.mergedLevel = q;
        }
        put (coloured ? images.merged : images.shown, 1.0f);
    }
    else
    {
        put (images.base, 1.0f);
        put (images.tinted, 0.55f * juce::jlimit (0.0f, 1.0f, level));
        put (images.lit, litAmount);
        put (images.over, 1.0f);
    }
    g.setOpacity (1.0f);
}

} // namespace stg::art
