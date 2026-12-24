#include "Drift.h"
#include "Pixels.h"

namespace stg::art
{

void Drift::setMotion (Motion m)
{
    motion = std::move (m);
    release();
}

void Drift::release()
{
    lines = bent = {};
    linesLevel = -1;
    linesOf = -1;
    bentAt = -1.0;
    cell = 0;
}

size_t Drift::imageBytes() const noexcept
{
    size_t total = 0;
    for (auto* i : { &lines, &bent })
        if (i->isValid()) total += (size_t) i->getWidth() * (size_t) i->getHeight() * 4;
    return total;
}

bool Drift::tick (double dt, bool wanted)
{
    speed.setTarget (wanted ? 1.0f : 0.0f);
    if (dt <= 0.0) return false;
    speed.tick (dt, 2.0f);
    if (! wanted && speed.current < 0.01f)
    {
        const bool stops = speed.current > 0.0f;
        speed.snap (0.0f);
        return stops;                                            // one last picture, at the level there is now
    }
    ahead += dt * speed.current;
    since += dt;
    if (since < 1.0 / 30.0 - 0.001) return false;
    time += std::exchange (ahead, 0.0);
    since = 0.0;
    return true;
}

//==============================================================================
void Drift::layGrid (const LineArt& a)
{
    const auto area = a.getArea();
    const float scale = a.getImageScale();
    unit = std::sqrt (std::abs (a.getTransform().getDeterminant())) * scale;
    cell = juce::jmax (4, juce::roundToInt (4.5f * unit));
    columns = lines.getWidth() / cell + 2;
    rows = lines.getHeight() / cell + 2;
    const auto toArt = a.getTransform().translated ((float) -area.getX(), (float) -area.getY()).scaled (scale).inverted();
    at.clear();
    looseness.clear();
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c)
        {
            at.push_back (P ((float) (c * cell), (float) (r * cell)).transformedBy (toArt));
            looseness.push_back (motion.loose (at.back()));
        }
    moved.assign (at.size(), {});
}

void Drift::bend()
{
    for (size_t i = 0; i < at.size(); ++i)
        moved[i] = looseness[i].isOrigin() ? P() : motion.sway (at[i], time) * looseness[i] * unit;

    const int w = lines.getWidth(), h = lines.getHeight();
    if (! bent.isValid()) bent = juce::Image (juce::Image::ARGB, w, h, false);
    const juce::Image::BitmapData from (lines, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData to (bent, juce::Image::BitmapData::writeOnly);
    const auto* pixels = from.getLinePointer (0);
    const auto stride = (std::ptrdiff_t) from.lineStride;
    auto row = [pixels, stride] (int y) { return reinterpret_cast<const juce::uint32*> (pixels + stride * y); };
    constexpr float one = 65536.0f;                              // places in 1/65536 of a pixel
    const float share = 1.0f / (float) cell;
    for (int y = 0; y < h; ++y)
    {
        auto* out = reinterpret_cast<juce::uint32*> (to.getLinePointer (y));
        const auto* upper = moved.data() + (size_t) (y / cell * columns);
        const auto* lower = upper + columns;
        const float down = (float) (y % cell) * share;
        for (int c = 0, x = 0; x < w; ++c)
        {
            const int end = juce::jmin (w, x + cell);
            const P l = upper[c] + (lower[c] - upper[c]) * down, r = upper[c + 1] + (lower[c + 1] - upper[c + 1]) * down;
            if (l.isOrigin() && r.isOrigin())
            {
                std::copy (row (y) + x, row (y) + end, out + x);
                x = end;
                continue;
            }
            int sx = juce::roundToInt (((float) x - l.x) * one), sy = juce::roundToInt (((float) y - l.y) * one);
            const int stepX = juce::roundToInt ((1.0f - (r.x - l.x) * share) * one), stepY = juce::roundToInt ((l.y - r.y) * share * one);
            // most heads' lines move along one axis only: two pixels to look at instead of four
            if (juce::exactlyEqual (l.y, 0.0f) && juce::exactlyEqual (r.y, 0.0f))
            {
                const auto* a = row (y);
                for (; x < end; ++x, sx += stepX)
                {
                    const int px = juce::jlimit (0, w - 2, sx >> 16);
                    out[x] = (a[px] | a[px + 1]) == 0 ? 0u : between (a[px], a[px + 1], ((juce::uint32) sx >> 8) & 255u);
                }
                continue;
            }
            if (juce::exactlyEqual (l.x, 0.0f) && juce::exactlyEqual (r.x, 0.0f))
            {
                for (; x < end; ++x, sy += stepY)
                {
                    const int py = juce::jlimit (0, h - 2, sy >> 16);
                    const auto a = row (py)[x], b = row (py + 1)[x];
                    out[x] = (a | b) == 0 ? 0u : between (a, b, ((juce::uint32) sy >> 8) & 255u);
                }
                continue;
            }
            for (; x < end; ++x, sx += stepX, sy += stepY)
            {
                const int px = juce::jlimit (0, w - 2, sx >> 16), py = juce::jlimit (0, h - 2, sy >> 16);
                const auto *a = row (py) + px, *b = row (py + 1) + px;
                out[x] = (a[0] | a[1] | b[0] | b[1]) == 0 ? 0u
                       : between (between (a[0], a[1], ((juce::uint32) sx >> 8) & 255u), between (b[0], b[1], ((juce::uint32) sx >> 8) & 255u), ((juce::uint32) sy >> 8) & 255u);
            }
        }
    }
}

void Drift::paint (juce::Graphics& g, std::initializer_list<LineArt*> drawings, float level)
{
    const auto& first = **drawings.begin();
    if (first.isEmpty()) return;
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::int64 of = 0;
    for (auto* d : drawings) { d->render (scale); of += d->getRenderings(); }
    if (of != linesOf) release();                                // they were drawn anew: another size, other lines

    // While they move, another level comes with the next picture of the movement: that one is never far, and bending is what takes time.
    const bool waits = bent.isValid() && speed.current > 0.0f && juce::exactlyEqual (bentAt, time);
    if (const int q = juce::roundToInt (juce::jlimit (0.0f, 1.0f, level) * 255.0f); q != linesLevel && ! waits)
    {
        bool bottom = true;
        for (auto* d : drawings) d->layInto (lines, level, ! std::exchange (bottom, false));
        linesLevel = q;
        linesOf = of;
        bentAt = -1.0;
    }
    const bool moves = motion.loose != nullptr && motion.sway != nullptr && lines.getWidth() > 1 && lines.getHeight() > 1;
    if (moves && ! juce::exactlyEqual (bentAt, time))
    {
        if (cell == 0) layGrid (first);
        bend();
        bentAt = time;
    }
    g.setOpacity (1.0f);
    g.drawImageTransformed (moves ? bent : lines, juce::AffineTransform::scale (1.0f / first.getImageScale()).translated (first.getArea().getPosition().toFloat()));
}

} // namespace stg::art
