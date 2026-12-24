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
namespace
{
    /** The picture that is bent. Places in it are in 1/65536 of a pixel. */
    struct Source
    {
        const juce::uint8* pixels;
        std::ptrdiff_t stride;
        int w, h;
        const juce::uint32* at (int x, int y) const noexcept { return reinterpret_cast<const juce::uint32*> (pixels + stride * y) + x; }

        /** What is at a place, from the four pixels round it; beyond the picture, what is at its edge. */
        juce::uint32 look (int sx, int sy) const noexcept
        {
            sx = juce::jlimit (0, (w - 1) * 0x10000, sx);
            sy = juce::jlimit (0, (h - 1) * 0x10000, sy);
            const int x = juce::jmin (sx >> 16, w - 2), y = juce::jmin (sy >> 16, h - 2);             // (the last one: all of the way from the one before)
            return between (at (x, y), at (x, y + 1), (juce::uint32) (sx - x * 0x10000) >> 8, (juce::uint32) (sy - y * 0x10000) >> 8);
        }
    };

    /** Where the pixels of a cell come from: the first one's place in the source, how far it is to the next one on the row, and what
        both add from row to row. */
    struct Patch { int x, y, nextX, nextY, rowX, rowY, rowNextX, rowNextY; };

    /** Bends a cell, four pixels at a time, each from its own place: all of them inside the source. `across`, `down`: whether they have
        moved that way at all. Some heads' lines move along one axis only, and then two pixels are to be looked at instead of four. */
    template <bool across, bool down>
    void bendCell (const Source& from, Patch p, juce::uint8* out, std::ptrdiff_t outStride, int size) noexcept
    {
        const auto under = from.stride / (std::ptrdiff_t) sizeof (juce::uint32);
        for (int row = 0; row < size; ++row, out += outStride)
        {
            int sx = p.x, sy = p.y;
            auto ramp = [] (int start, int next) { const auto s = (juce::uint32) start, d = (juce::uint32) next; return four (s, s + d, s + 2 * d, s + 3 * d); };
            Four x = ramp (sx, p.nextX), y = ramp (sy, p.nextY);
            const Four nextX = four ((juce::uint32) (4 * p.nextX)), nextY = four ((juce::uint32) (4 * p.nextY));
            for (int i = 0; i < size; i += 4, x = x + nextX, y = y + nextY)
            {
                const juce::uint32* q[4];
                for (auto& each : q)
                {
                    each = from.at (sx >> 16, sy >> 16);
                    sx += across ? p.nextX : 0x10000;
                    sy += down ? p.nextY : 0;
                }
                const Four shareX = (x >> 8) & four (255u), shareY = (y >> 8) & four (255u);
                Four a, b, c, d, bent;
                if constexpr (across) loadPairs (q, 0, a, b);
                if constexpr (across && down)
                {
                    loadPairs (q, under, c, d);
                    bent = between (a, b, c, d, shareX, shareY);
                }
                else if constexpr (across) bent = between (a, b, shareX);
                else bent = between (four (*q[0], *q[1], *q[2], *q[3]), four (q[0][under], q[1][under], q[2][under], q[3][under]), shareY);
                store (reinterpret_cast<juce::uint32*> (out) + i, bent);
            }
            p.x += p.rowX;
            p.y += p.rowY;
            p.nextX += p.rowNextX;
            p.nextY += p.rowNextY;
        }
    }
}

std::vector<Drift::P> Drift::layGrid (const LineArt& a)
{
    const int w = lines.getWidth(), h = lines.getHeight();
    const auto area = a.getArea();
    const float scale = a.getImageScale(), unit = std::sqrt (std::abs (a.getTransform().getDeterminant())) * scale;      // image pixels per art unit
    cell = 4 * juce::jmax (1, (int) (4.5f * unit / 4.0f));             // (whole fours: that many pixels are bent at once)
    columns = w / cell + 2;
    rows = h / cell + 2;
    const auto toArt = a.getTransform().translated ((float) -area.getX(), (float) -area.getY()).scaled (scale).inverted();
    const auto points = (size_t) (columns * rows);
    moved.assign (points, {});
    swings.assign (points * motion.waves.size(), {});
    std::vector<P> far (points);
    for (size_t i = 0; i < points; ++i)
    {
        const auto at = P ((float) ((int) i % columns * cell), (float) ((int) i / columns * cell)).transformedBy (toArt);
        const auto loose = motion.loose != nullptr ? motion.loose (at) * unit : P();
        if (loose.isOrigin() || w < 2 || h < 2) continue;
        for (size_t k = 0; k < motion.waves.size(); ++k)
        {
            const auto& wave = motion.waves[k];
            const auto reach = wave.reach (at) * loose;
            const float angle = juce::MathConstants<float>::twoPi * wave.phase (at);
            swings[k * points + i] = { reach * std::sin (angle), reach * std::cos (angle) };
            far[i] += P (std::abs (reach.x), std::abs (reach.y));
        }
    }
    return far;
}

void Drift::findParts (const std::vector<LineArt::Sheet>& drawings, const std::vector<P>& far)
{
    constexpr int tile = 4, shortGap = 2;
    const int w = lines.getWidth(), h = lines.getHeight();
    const auto all = lines.getBounds();
    const int tiles = (w + tile - 1) / tile;
    std::vector<std::vector<juce::uint8>> used;
    for (auto& d : drawings) used.push_back (d.drawing->whereUsed (tile));
    std::vector<juce::uint8> any (used.front());
    for (auto& u : used)
        for (size_t i = 0; i < any.size(); ++i) any[i] |= u[i];
    auto empty = [&all, tiles] (const std::vector<juce::uint8>& where, juce::Rectangle<int> r)
    {
        r = r.getIntersection (all);
        for (int y = r.getY() / tile; y * tile < r.getBottom(); ++y)
            for (int x = r.getX() / tile; x * tile < r.getRight(); ++x)
                if (where[(size_t) (y * tiles + x)] != 0) return false;
        return true;
    };
    // the drawings, strip by strip: the first one with the ground for the others. (Short gaps are laid as well: another part costs more.)
    drawn.clear();
    for (int y = 0; y * tile < h; ++y)
        for (int i = 0; i < (int) used.size(); ++i)
        {
            const auto* here = (i == 0 ? any : used[(size_t) i]).data() + y * tiles;
            for (int x = 0; x < tiles;)
            {
                if (here[x] == 0) { ++x; continue; }
                int end = x + 1;
                for (int k = end; k < tiles && k <= end + shortGap; ++k)
                    if (here[k] != 0) end = k + 1;
                drawn.push_back ({ i, juce::Rectangle<int> (x * tile, y * tile, (end - x) * tile, tile).getIntersection (all) });
                x = end;
            }
        }
    // what is bent: wherever they can get to
    runs.clear();
    for (int r = 0; r * cell < h; ++r)
        for (int c = 0; c * cell < w; ++c)
        {
            P most;
            for (int corner : { r * columns + c, r * columns + c + 1, (r + 1) * columns + c, (r + 1) * columns + c + 1 })
                most = { juce::jmax (most.x, far[(size_t) corner].x), juce::jmax (most.y, far[(size_t) corner].y) };
            const juce::Rectangle<int> here (c * cell, r * cell, cell, cell);
            const auto from = most.isOrigin() ? here : here.expanded ((int) most.x + 2, (int) most.y + 2);
            if (empty (any, from)) continue;
            const auto how = most.isOrigin() ? How::still : ! all.contains (from) ? How::edge
                           : juce::exactlyEqual (most.y, 0.0f) ? How::across : juce::exactlyEqual (most.x, 0.0f) ? How::down : How::both;
            if (! runs.empty() && runs.back().row == r && runs.back().to == c && runs.back().how == how) ++runs.back().to;
            else runs.push_back ({ r, c, c + 1, how });
        }
}

void Drift::bend()
{
    std::fill (moved.begin(), moved.end(), P());
    for (size_t k = 0; k < motion.waves.size(); ++k)
    {
        const double turns = time / motion.waves[k].period;
        const float angle = juce::MathConstants<float>::twoPi * (float) (turns - std::floor (turns)), s = std::sin (angle), c = std::cos (angle);
        const auto* swing = swings.data() + k * moved.size();
        for (size_t i = 0; i < moved.size(); ++i) moved[i] += swing[i].sine * c - swing[i].cosine * s;
    }

    const int w = lines.getWidth(), h = lines.getHeight();
    if (! bent.isValid()) bent = juce::Image (juce::Image::ARGB, w, h, true);
    const juce::Image::BitmapData from (lines, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData to (bent, juce::Image::BitmapData::readWrite);
    const Source source { from.getLinePointer (0), (std::ptrdiff_t) from.lineStride, w, h };
    const float share = 1.0f / (float) cell;
    auto places = [] (float pixels) { return (int) (pixels * 65536.0f); };          // in 1/65536 of a pixel
    for (auto& run : runs)                                       // (everywhere else there never is anything)
    {
        const int top = run.row * cell, bottom = juce::jmin (h, top + cell);
        if (run.how == How::still)
        {
            const int left = run.from * cell, n = juce::jmin (w, run.to * cell) - left;
            for (int y = top; y < bottom; ++y) std::copy (source.at (left, y), source.at (left, y) + n, reinterpret_cast<juce::uint32*> (to.getPixelPointer (left, y)));
            continue;
        }
        for (int c = run.from; c < run.to; ++c)
        {
            const auto* upper = moved.data() + (size_t) (run.row * columns + c);
            const auto* lower = upper + columns;
            const auto a = upper[0], across = (upper[1] - a) * share, down = (lower[0] - a) * share, twist = (lower[1] - lower[0] - upper[1] + a) * (share * share);
            const int left = c * cell;
            const Patch p { left * 0x10000 - places (a.x), top * 0x10000 - places (a.y), 0x10000 - places (across.x), -places (across.y),
                            -places (down.x), 0x10000 - places (down.y), -places (twist.x), -places (twist.y) };
            auto* out = to.getPixelPointer (left, top);
            if (run.how == How::across)    bendCell<true, false> (source, p, out, to.lineStride, cell);
            else if (run.how == How::down) bendCell<false, true> (source, p, out, to.lineStride, cell);
            else if (run.how == How::both) bendCell<true, true> (source, p, out, to.lineStride, cell);
            else                                                             // at the images' edge: pixel by pixel, no further than they go
                for (int y = top, i = 0; y < bottom; ++y, ++i)
                    for (int x = left, k = 0; x < juce::jmin (w, left + cell); ++x, ++k)
                        reinterpret_cast<juce::uint32*> (to.getLinePointer (y))[x] = source.look (p.x + i * p.rowX + k * (p.nextX + i * p.rowNextX), p.y + i * p.rowY + k * (p.nextY + i * p.rowNextY));
        }
    }
}

void Drift::paint (juce::Graphics& g, std::vector<LineArt::Sheet> drawings, float level)
{
    std::erase_if (drawings, [] (const LineArt::Sheet& s) { return s.drawing->isEmpty(); });
    if (drawings.empty()) return;
    const auto& first = *drawings.front().drawing;
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::int64 of = 0;
    for (auto& d : drawings) { d.drawing->render (scale); of += d.drawing->getRenderings(); }
    if (of != linesOf)                                           // they were drawn anew: another size, other lines
    {
        release();
        linesOf = of;
        lines = first.newImage();
        findParts (drawings, layGrid (first));
    }

    // While they move, another level comes with the next picture of the movement: that one is never far, and bending is what takes time.
    const bool waits = bent.isValid() && speed.current > 0.0f && juce::exactlyEqual (bentAt, time);
    if (const int q = juce::roundToInt (juce::jlimit (0.0f, 1.0f, level) * 255.0f); q != linesLevel && ! waits)
    {
        LineArt::layInto (lines, drawings, level, drawn);
        linesLevel = q;
        bentAt = -1.0;
    }
    if (! juce::exactlyEqual (bentAt, time))
    {
        bend();
        bentAt = time;
    }
    g.setOpacity (1.0f);
    g.drawImageTransformed (bent, juce::AffineTransform::scale (1.0f / first.getImageScale()).translated (first.getArea().getPosition().toFloat()));
}

} // namespace stg::art
