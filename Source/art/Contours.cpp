#include "Contours.h"

namespace stg::art
{

float sdRoundRect (float px, float py, juce::Rectangle<float> b, float r) noexcept
{
    const float cx = b.getCentreX(), cy = b.getCentreY();
    const float qx = std::abs (px - cx) - (b.getWidth() * 0.5f - r), qy = std::abs (py - cy) - (b.getHeight() * 0.5f - r);
    return std::hypot (juce::jmax (qx, 0.0f), juce::jmax (qy, 0.0f)) + juce::jmin (juce::jmax (qx, qy), 0.0f) - r;
}

float sdCircle (float px, float py, juce::Point<float> c, float r) noexcept
{
    return std::hypot (px - c.x, py - c.y) - r;
}

float smoothMin (const float* d, int count, float k) noexcept
{
    double e = 0.0;
    for (int i = 0; i < count; ++i) e += std::exp (-(double) d[i] / (double) k);
    return e > 0.0 ? (float) (-(double) k * std::log (e)) : 1.0e9f;
}

float featureDistance (const std::vector<Feature>& features, float x, float y, float k) noexcept
{
    double e = 0.0;
    for (auto& f : features) e += std::exp (-(double) f.distance (x, y) / (double) k);
    return e > 0.0 ? (float) (-(double) k * std::log (e)) : 1.0e9f;
}

namespace
{
    juce::Path makePath (const std::vector<juce::Point<float>>& q, bool closed, bool smooth)
    {
        juce::Path p;
        const int n = (int) q.size();
        if (! smooth)
        {
            p.startNewSubPath (q[0]);
            for (int i = 1; i < n; ++i) p.lineTo (q[(size_t) i]);
            if (closed) p.closeSubPath();
            return p;
        }
        auto mid = [] (juce::Point<float> a, juce::Point<float> b) { return (a + b) * 0.5f; };
        if (closed)
        {
            // the chain repeats its first point at its end
            const int m = q.back().getDistanceFrom (q.front()) < 1.0e-4f ? n - 1 : n;
            if (m < 3) return p;
            p.startNewSubPath (mid (q[(size_t) m - 1], q[0]));
            for (int i = 0; i < m; ++i) p.quadraticTo (q[(size_t) i], mid (q[(size_t) i], q[(size_t) ((i + 1) % m)]));
            p.closeSubPath();
            return p;
        }
        p.startNewSubPath (q[0]);
        for (int i = 1; i + 1 < n; ++i) p.quadraticTo (q[(size_t) i], mid (q[(size_t) i], q[(size_t) i + 1]));
        p.lineTo (q.back());
        return p;
    }
}

std::vector<ContourLine> contours (juce::Rectangle<float> box, const Field& inside, const Field& features, const ContourOptions& o)
{
    const float step = juce::jmax (0.05f, o.step);
    const float x0 = box.getX(), y0 = box.getY();
    const int nx = (int) std::ceil (box.getWidth() / step) + 2, ny = (int) std::ceil (box.getHeight() / step) + 2;
    std::vector<float> v ((size_t) (nx * ny));
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
        {
            const float x = x0 - step + (float) i * step, y = y0 - step + (float) j * step;
            const float a = -inside (x, y);
            const float b = a <= 0.0f ? 0.0f : features (x, y);
            v[(size_t) (j * nx + i)] = a <= 0.0f ? -1.0f : b <= 0.0f ? 2.0f : a / (a + b);
        }
    auto at = [&] (int i, int j) { return v[(size_t) (j * nx + i)]; };
    auto corner = [&] (int i, int j) { return juce::Point<float> (x0 - step + (float) i * step, y0 - step + (float) j * step); };

    std::vector<ContourLine> out;
    for (int k = 1; k <= o.count; ++k)
    {
        const float lv = std::pow ((float) k / (float) (o.count + 1), o.exponent);
        std::unordered_map<int, juce::Point<float>> points;
        std::unordered_map<int, std::vector<int>> adj;
        std::vector<int> order;                  // the keys in the order they were first linked

        auto edge = [&] (int key, int i, int j, bool horizontal)
        {
            if (points.find (key) == points.end())
            {
                const float a = at (i, j), b = horizontal ? at (i + 1, j) : at (i, j + 1);
                const float t = (lv - a) / (b - a);
                const auto p = corner (i, j);
                points[key] = horizontal ? juce::Point<float> (p.x + t * step, p.y) : juce::Point<float> (p.x, p.y + t * step);
            }
            return key;
        };
        auto link = [&] (int p, int q)
        {
            for (int key : { p, q })
                if (adj.find (key) == adj.end()) { adj[key] = {}; order.push_back (key); }
            adj[p].push_back (q);
            adj[q].push_back (p);
        };

        for (int j = 0; j < ny - 1; ++j)
            for (int i = 0; i < nx - 1; ++i)
            {
                const float a = at (i, j), b = at (i + 1, j), c = at (i + 1, j + 1), d = at (i, j + 1);
                const int id = (a > lv ? 8 : 0) | (b > lv ? 4 : 0) | (c > lv ? 2 : 0) | (d > lv ? 1 : 0);
                if (id == 0 || id == 15) continue;
                auto top    = [&] { return edge ((j * nx + i) * 2, i, j, true); };
                auto bottom = [&] { return edge (((j + 1) * nx + i) * 2, i, j + 1, true); };
                auto left   = [&] { return edge ((j * nx + i) * 2 + 1, i, j, false); };
                auto right  = [&] { return edge ((j * nx + i + 1) * 2 + 1, i + 1, j, false); };
                const bool mean = (a + b + c + d) * 0.25f > lv;
                switch (id)
                {
                    case 1: case 14: link (left(), bottom()); break;
                    case 2: case 13: link (bottom(), right()); break;
                    case 3: case 12: link (left(), right()); break;
                    case 4: case 11: link (top(), right()); break;
                    case 6: case 9:  link (top(), bottom()); break;
                    case 7: case 8:  link (left(), top()); break;
                    case 5:  if (mean) { link (left(), top()); link (bottom(), right()); } else { link (top(), right()); link (left(), bottom()); } break;
                    case 10: if (mean) { link (top(), right()); link (left(), bottom()); } else { link (left(), top()); link (bottom(), right()); } break;
                    default: break;
                }
            }

        auto walk = [&] (int start)
        {
            std::vector<int> o2;
            int cur = start;
            for (;;)
            {
                auto& nb = adj[cur];
                if (nb.empty()) break;
                const int next = nb.back();
                nb.pop_back();
                auto& back = adj[next];
                if (auto it = std::find (back.begin(), back.end(), cur); it != back.end()) back.erase (it);
                o2.push_back (next);
                cur = next;
            }
            return o2;
        };

        ContourLine line;
        line.index = k;
        line.level = lv;
        for (int s : order)
        {
            if (adj[s].empty()) continue;
            const auto fw = walk (s);
            auto bw = walk (s);
            std::reverse (bw.begin(), bw.end());
            std::vector<int> chain (bw);
            chain.push_back (s);
            chain.insert (chain.end(), fw.begin(), fw.end());
            const bool closed = ! fw.empty() && fw.back() == s;
            std::vector<juce::Point<float>> q;
            for (int i = 0; i < (int) chain.size(); ++i)
                if (i % 2 == 0 || i == (int) chain.size() - 1) q.push_back (points[chain[(size_t) i]]);
            if (q.size() < 3) continue;
            line.path.addPath (makePath (q, closed, o.smooth));
        }
        out.push_back (std::move (line));
    }
    return out;
}

} // namespace stg::art
