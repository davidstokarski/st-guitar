#include "Layers.h"
#include "../ui/Style.h"

namespace stg::art
{

juce::Font font (float size, st::fonts::Weight w, float tracking)
{
    return juce::Font (juce::FontOptions (st::fonts::typeface (w)).withPointHeight (juce::jmax (0.5f, size)).withKerningFactor (tracking));
}

namespace
{
    /** Three box passes of radius r along one line of n pixels (4 channels each), in floats: no rounding between passes. */
    void boxLine (juce::uint8* p, int n, int stride, int r, std::vector<float>& a, std::vector<float>& b)
    {
        a.resize ((size_t) n * 4);
        b.resize ((size_t) n * 4);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 4; ++c) a[(size_t) i * 4 + (size_t) c] = (float) p[(size_t) i * (size_t) stride + (size_t) c];
        const float scale = 1.0f / (float) (2 * r + 1);
        for (int pass = 0; pass < 3; ++pass)
        {
            float sums[4] {};
            for (int k = 0; k <= r && k < n; ++k)
                for (int c = 0; c < 4; ++c) sums[c] += a[(size_t) k * 4 + (size_t) c];
            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 4; ++c) b[(size_t) i * 4 + (size_t) c] = sums[c] * scale;
                const int add = i + r + 1, rem = i - r;
                if (add < n) for (int c = 0; c < 4; ++c) sums[c] += a[(size_t) add * 4 + (size_t) c];
                if (rem >= 0) for (int c = 0; c < 4; ++c) sums[c] -= a[(size_t) rem * 4 + (size_t) c];
            }
            std::swap (a, b);
        }
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 4; ++c)
                p[(size_t) i * (size_t) stride + (size_t) c] = (juce::uint8) juce::jlimit (0, 255, (int) (a[(size_t) i * 4 + (size_t) c] + 0.5f));
    }

    float scaleOf (const juce::AffineTransform& t) { return std::sqrt (std::abs (t.getDeterminant())); }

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
    for (int y = 0; y < d.height; ++y) boxLine (d.getLinePointer (y), d.width, d.pixelStride, r, a, b);
    for (int x = 0; x < d.width; ++x) boxLine (d.getPixelPointer (x, 0), d.height, d.lineStride, r, a, b);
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

void LineArt::release() { images = {}; }

void LineArt::setMask (Mask m)
{
    mask = std::move (m);
    release();
}

bool LineArt::isRenderedFor (float pixelScale) const noexcept { return images.base.isValid() && std::abs (images.scale - pixelScale) < 0.001f; }

size_t LineArt::imageBytes() const noexcept
{
    size_t total = 0;
    for (auto* i : { &images.base, &images.tinted, &images.lit, &images.over })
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
    images.scale = pixelScale;
    images.area = getBounds().transformedBy (transform).getSmallestIntegerContainer();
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

    // fills and shadows under the lines, then the grey lines
    images.base = newImage();
    {
        juce::Graphics g (images.base);
        blurred (g, Layer::under, [&] (juce::Graphics& gg, const Op& o) { fillOp (gg, o); });
        for (auto& o : ops)
            if (o.layer == Layer::under && o.blur <= 0.0f) fillOp (g, o);
        for (auto& o : ops)
            if (o.layer == Layer::grey) strokeOp (g, o, style::lines().withAlpha (juce::jlimit (0.0f, 1.0f, o.opacity)), o.width);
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
}

void LineArt::paint (juce::Graphics& g, float level, float litAmount)
{
    if (ops.empty()) return;
    render (juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor()));
    const auto place = juce::AffineTransform::scale (1.0f / images.scale).translated ((float) images.area.getX(), (float) images.area.getY());
    auto put = [&] (const juce::Image& i, float opacity)
    {
        if (! i.isValid() || opacity <= 0.002f) return;
        g.setOpacity (juce::jmin (1.0f, opacity));
        g.drawImageTransformed (i, place);
    };
    put (images.base, 1.0f);
    put (images.tinted, 0.55f * juce::jlimit (0.0f, 1.0f, level));
    put (images.lit, litAmount);
    put (images.over, 1.0f);
    g.setOpacity (1.0f);
}

} // namespace stg::art
